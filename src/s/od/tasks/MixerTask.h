#pragma once

#include <od/tasks/Task.h>
#include <od/objects/Object.h>
#ifndef SWIGLUA
#include <od/mixer/Mixer.h>
#include <od/sampler/Engine.h>
#include <od/sampler/Recorder.h>
#include <od/sampler/Bounce.h>
#include <od/sampler/Reel.h>
#include <od/synth/Bezier.h>
#include <od/synth/Fogg.h>
#include <od/mixer/Meter.h>
#include <od/tasks/GrooveTask.h>
#endif

namespace od
{
  // Ultimo del giro: prende le uscite dell'ER-301 e gli ingressi fisici e riempie le 6 uscite della MPC.
  // Mandate e submix tornano nell'ER-301 come sorgenti, un blocco dopo.
  class MixerTask : public Task
  {
  public:
    MixerTask(GrooveTask *g);
    virtual ~MixerTask();

    Outlet mSndAL{"sndA.L"};
    Outlet mSndAR{"sndA.R"};
    Outlet mSndBL{"sndB.L"};
    Outlet mSndBR{"sndB.R"};
    Outlet mSndCL{"sndC.L"};
    Outlet mSndCR{"sndC.R"};
    Outlet mSndDL{"sndD.L"};
    Outlet mSndDR{"sndD.R"};
    Outlet mSub1L{"sub1.L"};
    Outlet mSub1R{"sub1.R"};
    Outlet mSub2L{"sub2.L"};
    Outlet mSub2R{"sub2.R"};
    Outlet mSub3L{"sub3.L"};
    Outlet mSub3R{"sub3.R"};
    Outlet mSub4L{"sub4.L"};
    Outlet mSub4R{"sub4.R"};

#ifndef SWIGLUA
    virtual void process(float *inputs, float *outputs);
    GrooveTask *mGroove;
    static void kick(void *me);                      // appena il sequencer ha finito: gli altri core possono cominciare
    static void assist(void *me);
    void front();
    static mix::Mixer *current();
    static smp::Engine *sampler();
    static smp::Recorder *recorder();
    static smp::Bounce *bounce();
    static smp::Reel *reel();
    static bez::Synth *bezier();
    static fog::Synth *fogg();
    static meter::Analyzer *analyzer();
#endif
  };
}
