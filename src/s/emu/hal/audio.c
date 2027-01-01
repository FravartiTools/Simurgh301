#include <hal/audio.h>
#include <hal/log.h>
#include <od/config.h>
#include <SDL2/SDL.h>
#include <stdlib.h>
#include <stdio.h>
#ifdef __linux__
#include <pthread.h>
#include <sched.h>
#endif

// Carico misurato: tempo di calcolo del blocco rispetto alla sua durata
static volatile int loadPercent = 0;
static volatile uint32_t lateBlocks = 0;

int Audio_loadNow(void) { return loadPercent; }   // per lo schermo
// Un blocco in ritardo da solo non si sente: c'e' una scorta di due blocchi. Due di fila si', quindi si guarda la coppia peggiore
static volatile int pairWorst = 0;
int Audio_pairTake(void) { const int p = pairWorst; pairWorst = 0; return p; }
unsigned Audio_lateNow(void) { return lateBlocks; }
static void measure(Uint64 t0, Uint64 t1)
{
  static double sum = 0, peak = 0;
  static int n = 0;
  static uint32_t late = 0;
  double load = (double)(t1 - t0) / SDL_GetPerformanceFrequency() * globalConfig.sampleRate / FRAMELENGTH;
  sum += load;
  static double before = 0;
  const int pair = (int)(50 * (load + before) + 0.5);
  before = load;
  if (pair > pairWorst)
    pairWorst = pair;
  if (load > peak)
    peak = load;
  if (load >= 1)
    late++;
  if (++n * FRAMELENGTH < globalConfig.sampleRate / 2)
    return;
  loadPercent = (int)(100 * sum / n + 0.5);
  lateBlocks = late;
  static double msum = 0, mpeak = 0;
  static int m = 0;
  msum += sum / n;
  if (peak > mpeak)
    mpeak = peak;
  if (++m == 20)
  {
    if (getenv("ER301_LIVE"))
    {
      printf("live: audio, average load %.1f%% peak %.1f%% late blocks %u\n", 100 * msum / m, 100 * mpeak, late);
      fflush(stdout);
    }
    msum = mpeak = 0;
    m = 0;
  }
  sum = peak = 0;
  n = 0;
}

#include <hal/pump.h>
#include <string.h>
// Dal mixer (od/tasks/MixerTask.cpp)
extern float Mixer_input[2][256];
extern bool Mixer_fresh;
extern const float *Mixer_output(int c);
// Uscita diretta a 6 canali (emu/LiveAudio.cpp); se non si apre si usa SDL in stereo
extern bool LiveAudio_start(int rate, int frames);
extern void LiveAudio_stop(void);
extern bool LiveAudio_running(void);

#define MAX_AUDIO_BUFFER_BYTES (AUDIO_NUM_CHANNELS * MAX_AUDIO_FRAME_LENGTH * sizeof(int))

static struct AudioLocals
{
  int buffer[CACHE_ALIGNED_SIZE(MAX_AUDIO_BUFFER_BYTES) / sizeof(int)] __attribute__((aligned(CACHELINE_SIZE_MAX)));
  SDL_AudioSpec playSpec;
  SDL_AudioDeviceID playDev;
} local;

// Un blocco di suono: ingressi gia' in Mixer_input, uscite intercalate a 32 bit
void Audio_block(int *out, int channels)
{
  Uint64 t0 = SDL_GetPerformanceCounter();
  Mixer_fresh = false;
  Audio_callback(local.buffer);
  measure(t0, SDL_GetPerformanceCounter());
  const float scale = Pump_outputScale() * 8388607.0f;
  for (int c = 0; c < channels; c++)
  {
    const float *s = Mixer_fresh ? Mixer_output(c < 8 ? c : c & 1) : 0;   // oltre l'ottava ci sono le cuffie della X: come 1/2
    for (int i = 0; i < FRAMELENGTH; i++)
    {
      float v = s ? s[i] * scale : 0;
      out[i * channels + c] = (int)(v > 8388607.0f ? 8388607.0f : v < -8388608.0f ? -8388608.0f : v) * 256;
    }
  }
}

void playCallback(void *userdata,
                  Uint8 *stream,
                  int len)
{
#ifdef __linux__
  static bool first = true;
  if (first)
  {
    first = false;
    if (getenv("ER301_LIVE"))
    {
      struct sched_param sp = {.sched_priority = 60};
      int r = pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp);
      printf("live: audio, real-time priority %s\n", r ? "refused" : "on");
    }
  }
#endif
  Audio_block((int *)stream, 2);
}

void Audio_init()
{
  SDL_InitSubSystem(SDL_INIT_AUDIO);
  SDL_zero(local);

  for (int i = 0; i < SDL_GetNumAudioDrivers(); ++i)
  {
    logInfo("Audio driver %d: %s", i, SDL_GetAudioDriver(i));
  }

#if BUILDOPT_FORCE_ALSA
  if (SDL_AudioInit("alsa"))
  {
    logError("Failed to initialize alsa driver: %s", SDL_GetError());
    logInfo("Opening default driver...");
  }
#endif

  const char *driver_name = SDL_GetCurrentAudioDriver();

  if (driver_name)
  {
    logInfo("Audio subsystem initialized, driver = %s.", driver_name);
  }
  else
  {
    logError("Audio subsystem not initialized.");
  }
}

void Audio_restart(void)
{
  Audio_stop();
  SDL_Delay(200);
  Audio_start();
}

void Audio_start(void)
{
  if (LiveAudio_start(globalConfig.sampleRate, FRAMELENGTH))
    return;
  SDL_AudioSpec want;
  SDL_zero(want);
  want.freq = globalConfig.sampleRate;
  want.format = AUDIO_S32;
  want.channels = 2;
  want.samples = globalConfig.frameLength;
  want.callback = playCallback;

  local.playDev = SDL_OpenAudioDevice(NULL, 0, &want, &local.playSpec, 0);
  if (local.playDev == 0)
  {
    logError("Failed to open audio: %s", SDL_GetError());
    printf("live: audio not opened: %s\n", SDL_GetError());
  }
  else
  {
    logInfo("Audio Specs: %dHz %dch", local.playSpec.freq, local.playSpec.channels);
    if (getenv("ER301_LIVE"))
      printf("live: audio %s open, %d Hz, %d channels, %d samples per block\n", SDL_GetCurrentAudioDriver(), local.playSpec.freq, local.playSpec.channels, local.playSpec.samples);
    SDL_PauseAudioDevice(local.playDev, 0); /* start audio playing. */
  }
}

void Audio_stop(void)
{
  if (LiveAudio_running())
  {
    LiveAudio_stop();
    return;
  }
  SDL_CloseAudioDevice(local.playDev);
}

uint32_t Audio_errorCount(void)
{
  return lateBlocks;
}

int Audio_getRate(void)
{
  return globalConfig.sampleRate;
}

void Audio_printErrorStatus(void)
{
  switch (SDL_GetAudioDeviceStatus(local.playDev))
  {
  case SDL_AUDIO_STOPPED:
    logInfo("audio stopped");
    break;
  case SDL_AUDIO_PLAYING:
    logInfo("audio playing");
    break;
  case SDL_AUDIO_PAUSED:
    logInfo("audio paused");
    break;
  default:
    logInfo("audio ???");
    break;
  }
}

int Audio_getLoad()
{
  return loadPercent;
}

bool Audio_running()
{
  if (LiveAudio_running())
    return true;
  return SDL_GetAudioDeviceStatus(local.playDev) == SDL_AUDIO_PLAYING;
}