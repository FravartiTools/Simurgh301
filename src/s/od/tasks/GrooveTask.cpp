#include <od/mixer/Gauge.h>
#include <od/tasks/GrooveTask.h>
#include <od/config.h>
#include <atomic>
#include <string.h>
#include <hal/channels.h>

namespace od
{
  static std::atomic<seq::Groove *> theGroove(0);
  seq::Groove *GrooveTask::current() { return theGroove.load(); }

  GrooveTask::GrooveTask() : Task("GrooveTask"), mGroove(globalConfig.sampleRate)
  {
    own(mPad1);
    own(mVel1);
    own(mPad2);
    own(mVel2);
    own(mPad3);
    own(mVel3);
    own(mPad4);
    own(mVel4);
    own(mPad5);
    own(mVel5);
    own(mPad6);
    own(mVel6);
    own(mPad7);
    own(mVel7);
    own(mPad8);
    own(mVel8);
    own(mPad9);
    own(mVel9);
    own(mPad10);
    own(mVel10);
    own(mPad11);
    own(mVel11);
    own(mPad12);
    own(mVel12);
    own(mPad13);
    own(mVel13);
    own(mPad14);
    own(mVel14);
    own(mPad15);
    own(mVel15);
    own(mPad16);
    own(mVel16);
    own(mKeyCv);
    own(mKeyGate);
    own(mKeyVel);
    own(mKey2Cv);
    own(mKey2Gate);
    own(mKey2Vel);
    own(mKey3Cv);
    own(mKey3Gate);
    own(mKey3Vel);
    own(mKey4Cv);
    own(mKey4Gate);
    own(mKey4Vel);
    own(mKey5Cv);
    own(mKey5Gate);
    own(mKey5Vel);
    own(mKey6Cv);
    own(mKey6Gate);
    own(mKey6Vel);
    own(mKey7Cv);
    own(mKey7Gate);
    own(mKey7Vel);
    own(mKey8Cv);
    own(mKey8Gate);
    own(mKey8Vel);
    own(mKnob1);
    own(mKnob2);
    own(mKnob3);
    own(mKnob4);
    own(mAuto1);
    own(mAuto2);
    own(mAuto3);
    own(mAuto4);
    own(mAuto5);
    own(mAuto6);
    own(mAuto7);
    own(mAuto8);
    own(mAuto9);
    own(mAuto10);
    own(mAuto11);
    own(mAuto12);
    own(mAuto13);
    own(mAuto14);
    own(mAuto15);
    own(mAuto16);
    own(mClkBar);
    own(mClk4);
    own(mClk8);
    own(mClk16);
    own(mClk32);
    own(mClk8T);
    own(mClk16T);
    own(mClk24);
    own(mClkStart);
    own(mClkSeq);
    own(mClkRun);
    own(mClk8Sw);
    own(mClk16Sw);
    own(mClk32Sw);
    own(mClk24Sw);
    memset(mClick, 0, sizeof mClick);
    mMidi.groove = &mGroove;
    theGroove = &mGroove;
  }
  GrooveTask::~GrooveTask() { theGroove = 0; }

  void GrooveTask::process(float *, float *)
  {
    const int64_t from = gauge::ns();
    seq::Groove::Buffers b;
    b.gate[0] = mPad1.buffer();
    b.vel[0] = mVel1.buffer();
    b.gate[1] = mPad2.buffer();
    b.vel[1] = mVel2.buffer();
    b.gate[2] = mPad3.buffer();
    b.vel[2] = mVel3.buffer();
    b.gate[3] = mPad4.buffer();
    b.vel[3] = mVel4.buffer();
    b.gate[4] = mPad5.buffer();
    b.vel[4] = mVel5.buffer();
    b.gate[5] = mPad6.buffer();
    b.vel[5] = mVel6.buffer();
    b.gate[6] = mPad7.buffer();
    b.vel[6] = mVel7.buffer();
    b.gate[7] = mPad8.buffer();
    b.vel[7] = mVel8.buffer();
    b.gate[8] = mPad9.buffer();
    b.vel[8] = mVel9.buffer();
    b.gate[9] = mPad10.buffer();
    b.vel[9] = mVel10.buffer();
    b.gate[10] = mPad11.buffer();
    b.vel[10] = mVel11.buffer();
    b.gate[11] = mPad12.buffer();
    b.vel[11] = mVel12.buffer();
    b.gate[12] = mPad13.buffer();
    b.vel[12] = mVel13.buffer();
    b.gate[13] = mPad14.buffer();
    b.vel[13] = mVel14.buffer();
    b.gate[14] = mPad15.buffer();
    b.vel[14] = mVel15.buffer();
    b.gate[15] = mPad16.buffer();
    b.vel[15] = mVel16.buffer();
    b.keyCv[0] = mKeyCv.buffer();
    b.keyGate[0] = mKeyGate.buffer();
    b.keyVel[0] = mKeyVel.buffer();
    b.keyCv[1] = mKey2Cv.buffer();
    b.keyGate[1] = mKey2Gate.buffer();
    b.keyVel[1] = mKey2Vel.buffer();
    b.keyCv[2] = mKey3Cv.buffer();
    b.keyGate[2] = mKey3Gate.buffer();
    b.keyVel[2] = mKey3Vel.buffer();
    b.keyCv[3] = mKey4Cv.buffer();
    b.keyGate[3] = mKey4Gate.buffer();
    b.keyVel[3] = mKey4Vel.buffer();
    b.keyCv[4] = mKey5Cv.buffer();
    b.keyGate[4] = mKey5Gate.buffer();
    b.keyVel[4] = mKey5Vel.buffer();
    b.keyCv[5] = mKey6Cv.buffer();
    b.keyGate[5] = mKey6Gate.buffer();
    b.keyVel[5] = mKey6Vel.buffer();
    b.keyCv[6] = mKey7Cv.buffer();
    b.keyGate[6] = mKey7Gate.buffer();
    b.keyVel[6] = mKey7Vel.buffer();
    b.keyCv[7] = mKey8Cv.buffer();
    b.keyGate[7] = mKey8Gate.buffer();
    b.keyVel[7] = mKey8Vel.buffer();
    b.click = mClick;
    b.clock[0] = mClkBar.buffer();
    b.clock[1] = mClk4.buffer();
    b.clock[2] = mClk8.buffer();
    b.clock[3] = mClk16.buffer();
    b.clock[4] = mClk32.buffer();
    b.clock[5] = mClk8T.buffer();
    b.clock[6] = mClk16T.buffer();
    b.clock[7] = mClk24.buffer();
    b.clock[8] = mClkStart.buffer();
    b.clock[9] = mClkSeq.buffer();
    b.clock[10] = mClkRun.buffer();
    b.clock[11] = mClk8Sw.buffer();
    b.clock[12] = mClk16Sw.buffer();
    b.clock[13] = mClk32Sw.buffer();
    b.clock[14] = mClk24Sw.buffer();
    b.knob[0] = mKnob1.buffer();
    b.knob[1] = mKnob2.buffer();
    b.knob[2] = mKnob3.buffer();
    b.knob[3] = mKnob4.buffer();
    b.aux[0] = mAuto1.buffer();
    b.aux[1] = mAuto2.buffer();
    b.aux[2] = mAuto3.buffer();
    b.aux[3] = mAuto4.buffer();
    b.aux[4] = mAuto5.buffer();
    b.aux[5] = mAuto6.buffer();
    b.aux[6] = mAuto7.buffer();
    b.aux[7] = mAuto8.buffer();
    b.aux[8] = mAuto9.buffer();
    b.aux[9] = mAuto10.buffer();
    b.aux[10] = mAuto11.buffer();
    b.aux[11] = mAuto12.buffer();
    b.aux[12] = mAuto13.buffer();
    b.aux[13] = mAuto14.buffer();
    b.aux[14] = mAuto15.buffer();
    b.aux[15] = mAuto16.buffer();
    seq::ExtSync sync;
    mMidi.before(seq::Groove::now(), FRAMELENGTH, globalConfig.sampleRate, sync);
    mGroove.process(FRAMELENGTH, b, &sync);
    int notes, clocks;
    const seq::MidiHit *n = mGroove.midi(notes);
    const seq::ClockHit *c = mGroove.clock(clocks);
    mMidi.after(n, notes, c, clocks);
    gauge::now[gauge::Seq] += (int)((gauge::ns() - from) / 100);
    if (mAfter) mAfter(mAfterFor);
  }

}
