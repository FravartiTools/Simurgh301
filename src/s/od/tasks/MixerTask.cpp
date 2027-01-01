#include <od/midi/Rack.h>
#include <od/tasks/MixerTask.h>
#include <od/config.h>
#include <hal/constants.h>
#include <math.h>
#include <od/mixer/Crew.h>
#include <od/mixer/Gauge.h>
#include <string.h>

// Scambio con la scheda audio, tutto nel thread audio
extern "C"
{
  float Mixer_input[2][mix::MaxFrames];
  bool Mixer_fresh = false;
  const float *Mixer_output(int c);
}

namespace od
{
  static mix::Mixer *mixer = 0;
  static smp::Engine *engine = 0;
  static smp::Recorder *tape = 0;
  static smp::Bounce *file = 0;
  static smp::Reel *disk = 0;
  smp::Reel *MixerTask::reel() { return disk; }
  static bez::Synth *synth = 0;
  bez::Synth *MixerTask::bezier() { return synth; }
  static fog::Synth *cloud = 0;
  fog::Synth *MixerTask::fogg() { return cloud; }
  static meter::Analyzer *look = 0;
  meter::Analyzer *MixerTask::analyzer() { return look; }
  smp::Recorder *MixerTask::recorder() { return tape; }
  smp::Bounce *MixerTask::bounce() { return file; }
  smp::Engine *MixerTask::sampler() { return engine; }
  mix::Mixer *MixerTask::current() { return mixer; }

  MixerTask::MixerTask(GrooveTask *g) : Task("MixerTask"), mGroove(g)
  {
    if (!mixer)
      mixer = new mix::Mixer();
    if (!engine)
      engine = new smp::Engine();
    if (!tape)
      tape = new smp::Recorder();
    if (!file)
      file = new smp::Bounce();
    if (!synth)
      synth = new bez::Synth(), synth->setRate(globalConfig.sampleRate);
    if (!cloud)
      cloud = new fog::Synth(), cloud->setRate(globalConfig.sampleRate);
    if (!disk)
      disk = new smp::Reel(globalConfig.sampleRate);
    if (!look)
      look = new meter::Analyzer();
    engine->setRate(globalConfig.sampleRate);
    fx::Rack::rate = globalConfig.sampleRate;
    static_assert(mix::Strips == seq::MixStrips, "canali del mixer");
    mGroove->mAfter = kick, mGroove->mAfterFor = this;
    crew::hire();
    seq::Groove::jumps = [](int t) { return t >= seq::CvParam ? cv::stepped(t - seq::CvParam) : t >= seq::FoggParam ? fog::stepped(t - seq::FoggParam) : t >= seq::SynthParam ? bez::stepped(t - seq::SynthParam) : t >= seq::SamplerParam ? smp::stepped((t - seq::SamplerParam) & 255) : seq::isMix(t) ? (t - seq::MixTarget) % seq::MixValues == seq::MixMute : seq::isFx(t) && mixer->fxSteps((t - seq::FxTarget) / 128, (t & 127) / 32, t & 31) > 0; };
    own(mSndAL);
    own(mSndAR);
    own(mSndBL);
    own(mSndBR);
    own(mSndCL);
    own(mSndCR);
    own(mSndDL);
    own(mSndDR);
    own(mSub1L);
    own(mSub1R);
    own(mSub2L);
    own(mSub2R);
    own(mSub3L);
    own(mSub3R);
    own(mSub4L);
    own(mSub4R);
  }
  MixerTask::~MixerTask() {}

  // Cio' che non aspetta l'ER-301: campionatore, tracce AUDIO, e i canali che non lo ascoltano. Comincia appena il sequencer ha deciso cosa suona,
  // su un altro core se ce n'e' uno libero; altrimenti lo fa il thread audio quando arriva al mixer, come sempre
  static float line[2][mix::MaxFrames];
  static int aimed = 0;
  static std::atomic<bool> taken(false), planned(false), joining(false), ready(false);
  static int firstCloud = 1;                         // scritto da chi decide, prima di planned
  static std::atomic<int> jobs(0), nextJob(0), doneJobs(0);

  void MixerTask::kick(void *me)
  {
    for (auto *x : {&taken, &planned, &joining, &ready}) x->store(false, std::memory_order_relaxed);
    nextJob.store(0, std::memory_order_relaxed), doneJobs.store(0, std::memory_order_relaxed);
    crew::call(assist, me);
  }
  void MixerTask::assist(void *me)
  {
    ((MixerTask *)me)->front();
    mixer->serve();
  }
  void MixerTask::front()
  {
    // Primo: decidere. Poi i lavori che non dipendono fra loro, a chi arriva: il campionatore, BEZIER a gruppi di quattro voci, FOGG una nota alla volta. Infine uno mette insieme
    if (!taken.exchange(true, std::memory_order_acq_rel))
    {
      int moved = 0;
      const seq::ParamHit *a = mGroove->mGroove.params(moved);
      engine->setTempo((float)mGroove->mGroove.heard());      // qui, non dallo schermo: TEMPO LOCK segue il tempo al blocco
      engine->automate(a, moved);
      for (int i = 0; i < moved; i++)
        if (seq::isMix(a[i].target))
          mixer->automate((a[i].target - seq::MixTarget) / seq::MixValues, (a[i].target - seq::MixTarget) % seq::MixValues, a[i].value);
        else if (seq::isFx(a[i].target))
          mixer->automateFx((a[i].target - seq::FxTarget) / 128, (a[i].target & 127) / 32, a[i].target & 31, a[i].value);
      synth->automate(a, moved);
      int notes;
      const seq::DrumHit *b = mGroove->mGroove.synths(notes);
      cloud->automate(a, moved);
      cv::Rack::get().automate(a, moved);
      cloud->setTempo((float)mGroove->mGroove.heard());
      static seq::DrumHit mist[2048];                // i colpi di FOGG vengono dopo i program di BEZIER; -1 = tutto zitto, per tutti e due
      int drops = 0;
      for (int i = 0; i < notes && drops < 2048; i++)
        if (b[i].program < 0 || b[i].program >= seq::SynthPrograms) mist[drops] = b[i], mist[drops].program = b[i].program < 0 ? -1 : b[i].program - seq::SynthPrograms, drops++;
      firstCloud = 1 + synth->plan(b, notes, FRAMELENGTH);
      jobs.store(firstCloud + cloud->plan(mist, drops, FRAMELENGTH), std::memory_order_relaxed);
      planned.store(true, std::memory_order_release);
    }
    else for (int k = 0; !planned.load(std::memory_order_acquire);) crew::rest(k);
    for (int k; (k = nextJob.fetch_add(1, std::memory_order_acq_rel)) < jobs.load(std::memory_order_relaxed);)
    {
      gauge::Span spent(!k ? gauge::Sampler : k < firstCloud ? gauge::Bezier : gauge::Fogg);
      int hits = 0;
      const seq::DrumHit *h = mGroove->mGroove.drums(hits);
      if (k >= firstCloud) cloud->render(k - firstCloud);
      else if (k) synth->render(k - 1);
      else engine->process(h, hits, FRAMELENGTH);
      doneJobs.fetch_add(1, std::memory_order_release);
    }
    if (joining.exchange(true, std::memory_order_acq_rel))
    {
      for (int k = 0; !ready.load(std::memory_order_acquire);) crew::rest(k);
      return;
    }
    for (int k = 0; doneJobs.load(std::memory_order_acquire) < jobs.load(std::memory_order_relaxed);) crew::rest(k);
    gauge::Span spent(gauge::Sampler);
    synth->finish();
    cloud->finish();
    const float *drum[smp::Buses][2];
    for (int b = 0; b < smp::Buses; b++)
      for (int c = 0; c < 2; c++)
        drum[b][c] = engine->bus(b, c);
    // Le tracce AUDIO entrano negli stessi bus. Un file a fondo scala esce a fondo scala: il bus dimezza, qui si raddoppia
    aimed = disk->aim;
    {
      const float k = powf(10, disk->gains[aimed] / 20.0f);
      const int src = disk->sources[aimed];
      for (int i = 0; i < FRAMELENGTH; i++)
        line[0][i] = Mixer_input[src == smp::Recorder::InR][i] * k, line[1][i] = Mixer_input[src != smp::Recorder::InL][i] * k;
      int n;
      const seq::AudioHit *a = mGroove->mGroove.audio(n);
      disk->setTempo(mGroove->mGroove.heard());
      disk->read(a, n, mGroove->mGroove.audioMask(), line[0], line[1], disk->watch, FRAMELENGTH);
      static float sum[smp::Reel::Slots][2][mix::MaxFrames];
      for (int s = 0; s < smp::Reel::Slots; s++)
      {
        const int b = disk->outs[s] - 1;
        if (b < 0 || b >= smp::Buses || !disk->out(s, 0)) continue;
        for (int c = 0; c < 2; c++)
        {
          const float *x = disk->out(s, c), *had = drum[b][c];
          for (int i = 0; i < FRAMELENGTH; i++) sum[s][c][i] = x[i] * (1 / mix::Mixer::ErScale) + (had ? had[i] : 0);
          drum[b][c] = sum[s][c];
        }
      }
    }
    {
      static float sum[bez::Programs][2][mix::MaxFrames];
      for (int p = 0; p < bez::Programs; p++)
      {
        const int b = (int)synth->v[p][bez::Out] - 1;
        if (b < 0 || b >= smp::Buses || !synth->out(p, 0)) continue;
        for (int c = 0; c < 2; c++)
        {
          const float *x = synth->out(p, c), *had = drum[b][c];
          for (int i = 0; i < FRAMELENGTH; i++) sum[p][c][i] = x[i] + (had ? had[i] : 0);
          drum[b][c] = sum[p][c];
        }
      }
      static float add[fog::Programs][2][mix::MaxFrames];
      for (int p = 0; p < fog::Programs; p++)
      {
        const int b = (int)cloud->v[p][fog::Out] - 1;
        if (b < 0 || b >= smp::Buses || !cloud->out(p, 0)) continue;
        for (int c = 0; c < 2; c++)
        {
          const float *x = cloud->out(p, c), *had = drum[b][c];
          for (int i = 0; i < FRAMELENGTH; i++) add[p][c][i] = x[i] + (had ? had[i] : 0);
          drum[b][c] = add[p][c];
        }
      }
    }
    {
      typedef smp::Recorder R;
      const int src = tape->source, st = tape->state();
      const bool on = tape->monitor && R::physical(src) && (tape->watching || st == R::Waiting || st == R::Recording);
      mixer->listen(Mixer_input[src == R::InR], Mixer_input[src != R::InL], on ? tape->gain.load() : 0);
    }
    fx::Rack::bpm.store((float)mGroove->mGroove.heard(), std::memory_order_relaxed);
    fx::Rack::beat.store(mGroove->mGroove.heardBeat(), std::memory_order_relaxed);
    const bool printing = file->wants();
    mixer->printing = printing;
    const bool looking = look->on();
    mixer->looking = looking ? look->point.load() : -1;
    mixer->begin(Mixer_input[0], Mixer_input[1], FRAMELENGTH, drum);
    ready.store(true, std::memory_order_release);
  }

  void MixerTask::process(float *, float *outputs)
  {
    if (taken.load(std::memory_order_acquire) && !ready.load(std::memory_order_acquire))
    {
      gauge::Span t(gauge::Waiting);
      front();
    }
    else front();
    const bool printing = mixer->printing, looking = mixer->looking >= 0;
    mixer->end(outputs, mGroove->mClick);
    Mixer_fresh = true;
    if (looking)
    {
      int from, to;
      mGroove->mGroove.edges(from, to);
      look->push(mixer->look(0), mixer->look(1), FRAMELENGTH, from >= 0);
    }
    if (printing)
    {
      int from, to;
      const bool on = mGroove->mGroove.edges(from, to);
      file->process(mixer->print(0), mixer->print(1), FRAMELENGTH, from, to, on);
    }
    // Registratore. I punti interni tornano alla scala dei pad: ricampionato e risuonato a 0 dB, il livello e' lo stesso
    {
      typedef smp::Recorder R;
      const int src = tape->source;
      const float *l = Mixer_input[0], *r = Mixer_input[1];
      if (src == R::InL) r = l;
      else if (src == R::InR) l = r;
      else if (src >= R::Er12)
      {
        if (src == R::Er12 || src == R::Er34) l = mixer->erIn((src - R::Er12) * 2), r = mixer->erIn((src - R::Er12) * 2 + 1);
        else if (src <= R::Er4) l = r = mixer->erIn(src - R::Er1);
        else if (src >= R::Out12) l = mixer->out((src - R::Out12) * 2), r = mixer->out((src - R::Out12) * 2 + 1);
        else l = mixer->tapBus(0), r = mixer->tapBus(1);
        static float t[2][mix::MaxFrames];
        for (int i = 0; i < FRAMELENGTH; i++)
          t[0][i] = l[i] * (1 / mix::Mixer::ErScale), t[1][i] = r[i] * (1 / mix::Mixer::ErScale);
        l = t[0], r = t[1];
      }
      // La traccia AUDIO da registrare: gli ingressi con il loro guadagno, o un punto interno com'e'
      const int from = disk->sources[aimed];
      const float *p = line[0], *q = line[1];
      const bool point = from >= R::Channel1 && from <= R::Master;
      if (from == R::Er12 || from == R::Er34) p = mixer->erIn((from - R::Er12) * 2), q = mixer->erIn((from - R::Er12) * 2 + 1);
      else if (from >= R::Er1 && from <= R::Er4) p = q = mixer->erIn(from - R::Er1);
      else if (from >= R::Out12) p = mixer->out((from - R::Out12) * 2), q = mixer->out((from - R::Out12) * 2 + 1);
      else if (point) p = mixer->tapBus(0), q = mixer->tapBus(1);
      disk->record(mGroove->mGroove.tape(), p, q, FRAMELENGTH);
      const bool sampling = tape->watching || tape->state() == R::Waiting || tape->state() == R::Recording;
      const int want = point && !sampling ? from : src;                       // il mixer ha una presa sola: il registratore passa avanti
      mixer->tap = want >= R::Channel1 && want <= R::Master ? want - R::Channel1 : -1;
      tape->process(l, r, mGroove->mClkBar.buffer(), FRAMELENGTH);
    }
    // Verso l'ER-301 si torna alla sua scala: mandata e ritorno a 0 dB non cambiano il livello
    float *to[16] = {mSndAL.buffer(), mSndAR.buffer(), mSndBL.buffer(), mSndBR.buffer(), mSndCL.buffer(), mSndCR.buffer(), mSndDL.buffer(), mSndDR.buffer(), mSub1L.buffer(), mSub1R.buffer(), mSub2L.buffer(), mSub2R.buffer(), mSub3L.buffer(), mSub3R.buffer(), mSub4L.buffer(), mSub4R.buffer()};
    for (int k = 0; k < 16; k++)
    {
      const float *s = k < 8 ? mixer->sendBus(k / 2, k & 1) : mixer->subBus((k - 8) / 2, k & 1);
      for (int i = 0; i < FRAMELENGTH; i++)
        to[k][i] = s[i] * (1 / mix::Mixer::ErScale);
    }
  }
}

extern "C" const float *Mixer_output(int c) { return od::mixer ? od::mixer->out(c) : 0; }
