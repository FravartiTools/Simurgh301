// Scheda audio della MPC senza intermediari: 6 uscite e 2 ingressi (Live), 8 (X), 2 (One, a 44100 Hz), 24 bit.
// Il ritmo lo danno le uscite. Gli ingressi passano da una piccola coda: se tardano manca un attimo
// d'ingresso, mai d'uscita.
extern "C"
{
  bool LiveAudio_start(int rate, int frames);
  void LiveAudio_stop(void);
  bool LiveAudio_running(void);
  unsigned LiveAudio_gaps(void);
  void Audio_block(int *out, int channels);
  extern float Mixer_input[2][256];
  int LiveAudio_outs(void);
  int LiveAudio_latency(void);
  void LiveAudio_volume(float g);
}
#ifndef __linux__
bool LiveAudio_start(int, int) { return false; }
void LiveAudio_stop(void) {}
bool LiveAudio_running(void) { return false; }
unsigned LiveAudio_gaps(void) { return 0; }
int LiveAudio_outs(void) { return 6; }
void LiveAudio_volume(float) {}
int LiveAudio_latency(void) { return 540; }
#else
#include <alsa/asoundlib.h>
#include <emu/Model.h>
#include <emu/Resample.h>
#include <algorithm>
#include <string>
#include <pthread.h>
#include <atomic>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SAY(...) do { printf("live: " __VA_ARGS__); printf("\n"); fflush(stdout); } while (0)

static snd_pcm_t *play = 0, *capture = 0;
static pthread_t thread;
static std::atomic<bool> go(false);
static int block = 128, outs = 6, ins = 2, sr = 48000;
static int dev = 48000;                    // la frequenza della scheda: se non e' la nostra si converte
static Resample toDevice, toEngine;
static std::string deviceName;
static const int Ring = 1024;
static float ring[2][Ring];
static int fill = 2;                       // blocchi nella coda d'uscita
static int have = 0;                       // campioni in coda, dal piu' vecchio (posizione 0)
static bool primed = false;
// Dove la manopola del volume generale e' letta dal pannello e non dall'elettronica (Key 37): si regola qui, per ultimo
static std::atomic<float> volume(1);
static std::atomic<bool> volumeOn(false);
static const bool pace = getenv("ER301_PCM_PACE") != 0;

// Che cosa accetta la scheda, per il log
static void limits(snd_pcm_t *p, const char *what)
{
  snd_pcm_hw_params_t *hw;
  snd_pcm_hw_params_alloca(&hw);
  unsigned c0 = 0, c1 = 0, r0 = 0, r1 = 0;
  if (snd_pcm_hw_params_any(p, hw) < 0) return;
  snd_pcm_hw_params_get_channels_min(hw, &c0), snd_pcm_hw_params_get_channels_max(hw, &c1);
  snd_pcm_hw_params_get_rate_min(hw, &r0, 0), snd_pcm_hw_params_get_rate_max(hw, &r1, 0);
  std::string f;
  for (snd_pcm_format_t k : {SND_PCM_FORMAT_S16_LE, SND_PCM_FORMAT_S24_LE, SND_PCM_FORMAT_S24_3LE, SND_PCM_FORMAT_S32_LE})
    if (!snd_pcm_hw_params_test_format(p, hw, k)) f += std::string(" ") + snd_pcm_format_name(k);
  SAY("audio card, %s: channels %u-%u, rate %u-%u, formats%s", what, c0, c1, r0, r1, f.c_str());
}

// I comandi della scheda (volumi, interruttori), solo letti: per il log
static void controls(const std::string &hw)
{
  snd_hctl_t *h;
  if (snd_hctl_open(&h, hw.substr(0, hw.find(',')).c_str(), SND_CTL_NONBLOCK) < 0) return;
  std::string o;
  int n = 0;
  if (snd_hctl_load(h) >= 0)
    for (snd_hctl_elem_t *e = snd_hctl_first_elem(h); e && n < 40; e = snd_hctl_elem_next(e), n++)
    {
      snd_ctl_elem_info_t *i;
      snd_ctl_elem_value_t *v;
      snd_ctl_elem_info_alloca(&i);
      snd_ctl_elem_value_alloca(&v);
      o += std::string(n ? "; " : " ") + snd_hctl_elem_get_name(e);
      if (snd_hctl_elem_info(e, i) < 0 || snd_hctl_elem_read(e, v) < 0) continue;
      const int type = snd_ctl_elem_info_get_type(i);
      for (unsigned k = 0; k < std::min(snd_ctl_elem_info_get_count(i), 2u); k++)
        if (type == SND_CTL_ELEM_TYPE_INTEGER) o += " " + std::to_string(snd_ctl_elem_value_get_integer(v, k)) + "/" + std::to_string(snd_ctl_elem_info_get_max(i));
        else if (type == SND_CTL_ELEM_TYPE_BOOLEAN) o += snd_ctl_elem_value_get_boolean(v, k) ? " on" : " off";
        else if (type == SND_CTL_ELEM_TYPE_ENUMERATED) o += " #" + std::to_string(snd_ctl_elem_value_get_enumerated(v, k));
    }
  snd_hctl_close(h);
  SAY("audio card, %d controls:%s", n, o.c_str());
}

static int setup(snd_pcm_t *p, int channels, bool out)
{
  snd_pcm_hw_params_t *hw;
  snd_pcm_sw_params_t *sw;
  snd_pcm_hw_params_alloca(&hw);
  snd_pcm_sw_params_alloca(&sw);
  unsigned rate = dev, periods = 2;
  snd_pcm_uframes_t period = block, buffer = block * 8;
  int e;
  if ((e = snd_pcm_hw_params_any(p, hw)) < 0 || (e = snd_pcm_hw_params_set_access(p, hw, SND_PCM_ACCESS_RW_INTERLEAVED)) < 0 ||
      (e = snd_pcm_hw_params_set_format(p, hw, SND_PCM_FORMAT_S32_LE)) < 0 || (e = snd_pcm_hw_params_set_channels(p, hw, channels)) < 0 ||
      (e = snd_pcm_hw_params_set_rate(p, hw, rate, 0)) < 0 || (e = snd_pcm_hw_params_set_period_size_near(p, hw, &period, 0)) < 0)
    return e;
  if (out)
  {
    // come prima con SDL: il minimo, due blocchi
    if ((e = snd_pcm_hw_params_set_periods_min(p, hw, &periods, 0)) < 0 || (e = snd_pcm_hw_params_set_periods_first(p, hw, &periods, 0)) < 0)
      return e;
  }
  else
    snd_pcm_hw_params_set_buffer_size_near(p, hw, &buffer);
  if ((e = snd_pcm_hw_params(p, hw)) < 0)
    return e;
  snd_pcm_hw_params_get_period_size(hw, &period, 0);
  snd_pcm_hw_params_get_buffer_size(hw, &buffer);
  if ((e = snd_pcm_sw_params_current(p, sw)) < 0 || (e = snd_pcm_sw_params_set_avail_min(p, sw, out ? block : 1)) < 0 ||
      (e = snd_pcm_sw_params_set_start_threshold(p, sw, out ? buffer : 0x7FFFFFFF)) < 0 || (e = snd_pcm_sw_params(p, sw)) < 0)
    return e;
  SAY("direct audio, %s: %d channels, %d Hz, period %d, buffer %d", out ? "outputs" : "inputs", channels, dev, (int)period, (int)buffer);
  if (out)
    fill = (int)(buffer / block);
  return (int)buffer;
}

static void readInputs(uint32_t *lost)
{
  static int32_t in[Ring * 8];
  if (capture)
  {
    snd_pcm_sframes_t n = snd_pcm_avail_update(capture);
    if (n < 0)
    {
      ++*lost;
      snd_pcm_recover(capture, (int)n, 1);
      snd_pcm_start(capture);
      n = have = 0;
      primed = false;
    }
    if (n > (pace ? block : Ring))
      n = pace ? block : Ring;
    if (n > 0 && (n = snd_pcm_readi(capture, in, n)) > 0)
    {
      static float fresh[2][Ring * 2];
      if (dev != sr)
      {
        for (int i = 0; i < n && toEngine.space() > 0; i++)
          toEngine.push(in[i * ins] * (1 / 2147483648.0f), in[i * ins + 1] * (1 / 2147483648.0f));
        n = toEngine.pull(fresh[0], fresh[1], Ring);
      }
      else
        for (int i = 0; i < n; i++)
          for (int c = 0; c < 2; c++)
            fresh[c][i] = in[i * ins + c] * (1 / 2147483648.0f);
      int drop = have + (int)n - Ring;       // la coda non cresce mai oltre misura
      if (drop > 0)
      {
        if (drop > have)
          drop = have;
        for (int c = 0; c < 2; c++)
          memmove(ring[c], ring[c] + drop, (have - drop) * sizeof(float));
        have -= drop;
      }
      for (int i = 0; i < n && have < Ring; i++, have++)
        for (int c = 0; c < 2; c++)
          ring[c][have] = fresh[c][i];
    }
  }
  // Convertendo, ogni tanto servono due blocchi uno dietro l'altro: un blocco di margine in piu'
  const int spare = dev != sr ? block : 0;
  if (!primed && have >= block + block / 2 + spare)
    primed = true;
  if (primed && have > block * 4 + spare)            // recupero dopo un ritardo: si torna vicini
  {
    int drop = have - block * 2 - spare;
    for (int c = 0; c < 2; c++)
      memmove(ring[c], ring[c] + drop, (have - drop) * sizeof(float));
    have -= drop;
  }
  if (primed && have < block)
    primed = false, ++*lost;
  for (int c = 0; c < 2; c++)
  {
    if (!primed)
    {
      memset(Mixer_input[c], 0, block * sizeof(float));
      continue;
    }
    memcpy(Mixer_input[c], ring[c], block * sizeof(float));
    memmove(ring[c], ring[c] + block, (have - block) * sizeof(float));
  }
  if (primed)
    have -= block;
}

static volatile unsigned broken = 0;
static void *run(void *)
{
  struct sched_param sp = {60};
  SAY("audio, real-time priority %s", pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) ? "refused" : "on");
  static int32_t out[256 * 16], made[256 * 2];
  static float left[256], right[256];
  uint32_t gaps = 0, lost = 0, saidGaps = 0, saidLost = 0, count = 0, errors = 0;
  // Coda piena di silenzio, poi si parte: da qui in avanti c'e' sempre un blocco di margine
  memset(out, 0, sizeof out);
  for (int i = 0; i < fill && snd_pcm_state(play) == SND_PCM_STATE_PREPARED; i++)
    snd_pcm_writei(play, out, block);
  if (snd_pcm_state(play) == SND_PCM_STATE_PREPARED)
    snd_pcm_start(play);
  if (capture)
    snd_pcm_start(capture);
  while (go)
  {
    if (dev == sr)
    {
      readInputs(&lost);
      Audio_block(out, outs);
    }
    else
    {
      // La scheda chiede 128 campioni suoi: si calcolano i blocchi nostri che servono (di solito uno, ogni tanto due)
      for (int got = 0; got < block && go;)
      {
        got += toDevice.pull(left + got, right + got, block - got);
        if (got >= block) break;
        readInputs(&lost);
        Audio_block(made, 2);
        for (int i = 0; i < block; i++)
          toDevice.push(made[i * 2] * (1 / 2147483648.0f), made[i * 2 + 1] * (1 / 2147483648.0f));
      }
      const float top = 2147483392.0f;       // il filtro puo' superare di poco il massimo
      for (int i = 0; i < block; i++)
      {
        const int32_t a = (int32_t)(left[i] >= 1 ? top : left[i] <= -1 ? -top : left[i] * top), b = (int32_t)(right[i] >= 1 ? top : right[i] <= -1 ? -top : right[i] * top);
        for (int c = 0; c < outs; c++)
          out[i * outs + c] = c & 1 ? b : a;
      }
    }
    if (volumeOn)
    {
      static float g = volume;
      const float to = volume;
      for (int i = 0; i < block; i++)
      {
        g += (to - g) * 0.003f;
        if (to == 0 && g < 1e-5f) g = 0;
        for (int c = 0; c < outs; c++) out[i * outs + c] = (int32_t)(out[i * outs + c] * (double)g);
      }
    }
    for (int done = 0; go && done < block;)
    {
      snd_pcm_sframes_t n = snd_pcm_writei(play, out + done * outs, block - done);
      if (n >= 0)
      {
        done += (int)n;
        errors = 0;
        continue;
      }
      gaps++, broken = gaps;
      if (snd_pcm_recover(play, (int)n, 1) < 0 && ++errors > 200)
      {
        SAY("audio interrupted: %s", snd_strerror((int)n));
        go = false;
      }
      else if (errors)
        snd_pcm_wait(play, 10);
    }
    if (pace)                                // solo per le prove senza scheda audio
    {
      struct timespec t = {0, (long)(1e9 * block / dev)};
      nanosleep(&t, 0);
    }
    if (++count % (10 * dev / block) == 0 && (gaps != saidGaps || lost != saidLost))
    {
      saidGaps = gaps;
      saidLost = lost;
      SAY("audio: %u output dropouts, %u input dropouts since start", gaps, lost);
    }
  }
  return 0;
}

void LiveAudio_volume(float g) { volume = g < 0 ? 0 : g > 1 ? 1 : g; volumeOn = true; }
bool LiveAudio_running(void) { return play != 0; }
unsigned LiveAudio_gaps(void) { return broken; }      // quante volte il suono si e' interrotto davvero

static void closeAll()
{
  if (play)
    snd_pcm_close(play);
  if (capture)
    snd_pcm_close(capture);
  play = capture = 0;
}

// La scheda audio interna, cercata per numero USB o per nome. "" = non trovata
static std::string findCard()
{
  for (int card = -1; !snd_card_next(&card) && card >= 0;)
  {
    char *n = 0;
    const std::string name = snd_card_get_name(card, &n) < 0 ? "?" : n;
    free(n);
    const bool mine = emu::Model::here().audioCard(card, name);
    SAY("card %d \"%s\" %s%s", card, name.c_str(), emu::Model::usbId(card).c_str(), mine ? " = internal audio" : "");
    if (mine)
      return "hw:" + std::to_string(card) + ",0";
  }
  return "";
}

int LiveAudio_outs(void)
{
  static const char *test = getenv("ER301_OUTS");
  return test ? atoi(test) : play ? std::max(2, std::min(outs, 8)) : emu::Model::here().outs;
}

// Da quando un suono parte dalle uscite a quando chi ci suona sopra arriva nel nostro ingresso, in campioni: coda d'uscita, blocco e coda d'ingresso, convertitori
int LiveAudio_latency(void) { return play ? fill * block + block * 7 / 4 + 60 + (dev != sr ? block + 64 : 0) : 540; }

bool LiveAudio_start(int rate, int frames)
{
  const char *name = getenv("ER301_PCM");
  if (!name || !*name || play)
    return play != 0;
  if (!strcmp(name, "auto"))
  {
    if (deviceName.empty())
      deviceName = findCard();
    if (deviceName.empty())
    {
      SAY("audio: the internal card was not found");
      return false;
    }
    name = deviceName.c_str();
    setenv("AUDIODEV", ("plug" + deviceName).c_str(), 1);
  }
  sr = rate;
  block = frames;
  have = 0;
  primed = false;
  int e = snd_pcm_open(&play, name, SND_PCM_STREAM_PLAYBACK, 0);
  if (e < 0)
    play = 0;
  else
  {
    // Prima la nostra frequenza, poi 44100 con la conversione; per ognuna le uscite del modello, poi il massimo della scheda, poi 2
    const emu::Model &m = emu::Model::here();
    const char *force = getenv("ER301_PCM_RATE");      // per le prove
    unsigned most = 0;
    if (!m.original)
    {
      limits(play, "outputs");
      controls(name);
      snd_pcm_hw_params_t *hw;
      snd_pcm_hw_params_alloca(&hw);
      if (snd_pcm_hw_params_any(play, hw) >= 0) snd_pcm_hw_params_get_channels_max(hw, &most);
    }
    e = -EINVAL;
    for (int r : {rate, 44100})
    {
      if (force && atoi(force) != r) continue;
      dev = r;
      for (int c : {getenv("ER301_OUTS") ? atoi(getenv("ER301_OUTS")) : m.outs, most >= 2 && most <= 16 ? (int)most : 2, 2})
        if (e < 0)
          outs = c, e = setup(play, outs, true);
      if (e >= 0) break;
    }
    if (e >= 0 && dev != sr)
    {
      toDevice.set(sr, dev), toEngine.set(dev, sr);
      SAY("audio: the card runs at %d Hz, converting from and to %d", dev, sr);
    }
  }
  if (e < 0)
  {
    SAY("direct audio not available (%s): using outputs 1/2 only", snd_strerror(e));
    closeAll();
    return false;
  }
  e = snd_pcm_open(&capture, name, SND_PCM_STREAM_CAPTURE, SND_PCM_NONBLOCK);
  if (e < 0)
    capture = 0;
  else
  {
    ins = 2;
    if ((e = setup(capture, 2, false)) < 0 && !emu::Model::here().original)
    {
      limits(capture, "inputs");
      for (int c : {4, 6, 8})                    // si usano i primi due
        if (e < 0)
          ins = c, e = setup(capture, c, false);
    }
    if (e < 0)
      snd_pcm_close(capture), capture = 0;
  }
  if (e < 0)
    SAY("audio inputs not available: %s", snd_strerror(e));
  go = true;
  if (pthread_create(&thread, 0, run, 0))
  {
    go = false;
    closeAll();
    return false;
  }
  return true;
}

void LiveAudio_stop(void)
{
  if (!play)
    return;
  go = false;
  pthread_join(thread, 0);
  snd_pcm_drop(play);
  closeAll();
}
#endif
