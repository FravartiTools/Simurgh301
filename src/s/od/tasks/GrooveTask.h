#pragma once

#include <od/tasks/Task.h>
#include <od/objects/Outlet.h>
#ifndef SWIGLUA
#include <od/groove/Groove.h>
#include <od/midi/Midi.h>
#endif

namespace od
{
  // Espone pad, tastiera, Q-Link e sequencer della MPC come sorgenti dell'ER-301.
  class GrooveTask : public Task
  {
  public:
    GrooveTask();
    virtual ~GrooveTask();

    Outlet mPad1{"pad1"};
    Outlet mVel1{"vel1"};
    Outlet mPad2{"pad2"};
    Outlet mVel2{"vel2"};
    Outlet mPad3{"pad3"};
    Outlet mVel3{"vel3"};
    Outlet mPad4{"pad4"};
    Outlet mVel4{"vel4"};
    Outlet mPad5{"pad5"};
    Outlet mVel5{"vel5"};
    Outlet mPad6{"pad6"};
    Outlet mVel6{"vel6"};
    Outlet mPad7{"pad7"};
    Outlet mVel7{"vel7"};
    Outlet mPad8{"pad8"};
    Outlet mVel8{"vel8"};
    Outlet mPad9{"pad9"};
    Outlet mVel9{"vel9"};
    Outlet mPad10{"pad10"};
    Outlet mVel10{"vel10"};
    Outlet mPad11{"pad11"};
    Outlet mVel11{"vel11"};
    Outlet mPad12{"pad12"};
    Outlet mVel12{"vel12"};
    Outlet mPad13{"pad13"};
    Outlet mVel13{"vel13"};
    Outlet mPad14{"pad14"};
    Outlet mVel14{"vel14"};
    Outlet mPad15{"pad15"};
    Outlet mVel15{"vel15"};
    Outlet mPad16{"pad16"};
    Outlet mVel16{"vel16"};
    Outlet mKeyCv{"key.oct"};
    Outlet mKeyGate{"key.gate"};
    Outlet mKeyVel{"key.vel"};
    Outlet mKey2Cv{"key2.oct"};
    Outlet mKey2Gate{"key2.gate"};
    Outlet mKey2Vel{"key2.vel"};
    Outlet mKey3Cv{"key3.oct"};
    Outlet mKey3Gate{"key3.gate"};
    Outlet mKey3Vel{"key3.vel"};
    Outlet mKey4Cv{"key4.oct"};
    Outlet mKey4Gate{"key4.gate"};
    Outlet mKey4Vel{"key4.vel"};
    Outlet mKey5Cv{"key5.oct"};
    Outlet mKey5Gate{"key5.gate"};
    Outlet mKey5Vel{"key5.vel"};
    Outlet mKey6Cv{"key6.oct"};
    Outlet mKey6Gate{"key6.gate"};
    Outlet mKey6Vel{"key6.vel"};
    Outlet mKey7Cv{"key7.oct"};
    Outlet mKey7Gate{"key7.gate"};
    Outlet mKey7Vel{"key7.vel"};
    Outlet mKey8Cv{"key8.oct"};
    Outlet mKey8Gate{"key8.gate"};
    Outlet mKey8Vel{"key8.vel"};
    Outlet mKnob1{"q1"};
    Outlet mKnob2{"q2"};
    Outlet mKnob3{"q3"};
    Outlet mKnob4{"q4"};
    Outlet mAuto1{"auto1"};
    Outlet mAuto2{"auto2"};
    Outlet mAuto3{"auto3"};
    Outlet mAuto4{"auto4"};
    Outlet mAuto5{"auto5"};
    Outlet mAuto6{"auto6"};
    Outlet mAuto7{"auto7"};
    Outlet mAuto8{"auto8"};
    Outlet mAuto9{"auto9"};
    Outlet mAuto10{"auto10"};
    Outlet mAuto11{"auto11"};
    Outlet mAuto12{"auto12"};
    Outlet mAuto13{"auto13"};
    Outlet mAuto14{"auto14"};
    Outlet mAuto15{"auto15"};
    Outlet mAuto16{"auto16"};
    // Clock del sequencer, sempre dritti
    Outlet mClkBar{"clk.bar"};
    Outlet mClk4{"clk.4"};
    Outlet mClk8{"clk.8"};
    Outlet mClk16{"clk.16"};
    Outlet mClk32{"clk.32"};
    Outlet mClk8T{"clk.8T"};
    Outlet mClk16T{"clk.16T"};
    Outlet mClk24{"clk.24"};
    Outlet mClkStart{"clk.start"};
    Outlet mClkSeq{"clk.seq"};
    Outlet mClkRun{"clk.run"};
    // Gli stessi con lo swing della sequenza
    Outlet mClk8Sw{"clk.8sw"};
    Outlet mClk16Sw{"clk.16sw"};
    Outlet mClk32Sw{"clk.32sw"};
    Outlet mClk24Sw{"clk.24sw"};

#ifndef SWIGLUA
    virtual void process(float *inputs, float *outputs);
    void (*mAfter)(void *) = 0; void *mAfterFor = 0;  // chiamato alla fine di process()
    seq::Groove mGroove;
    midi::Hub mMidi;
    static seq::Groove *current(); // 0 finche' l'audio non e' inizializzato
    float mClick[256];
#endif
  };

}
