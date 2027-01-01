#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <od/mixer/Crew.h>
#include <od/midi/Cv.h>
#include <emu/Model.h>
#include <od/sampler/Import.h>
#include <unistd.h>
#include <emu/SeqScreen.h>
#include <lodepng.h>
#include <emu/Window.h>
#include <emu/Live.h>
#include <emu/constants.h>
#include <od/tasks/GrooveTask.h>
#include <od/tasks/MixerTask.h>
#include <od/config.h>
#include <math.h>
#include <hal/gpio.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <dirent.h>
#include <strings.h>
#include <functional>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>

extern "C" int Audio_loadNow(void);
extern "C" int Audio_pairTake(void);
extern "C" unsigned LiveAudio_gaps(void);
extern "C" unsigned Audio_lateNow(void);
extern "C" int LiveAudio_outs(void);
extern "C" int LiveAudio_latency(void);

namespace emu
{
  using namespace seq;
  // Un tema = una fila di colori, nell'ordine delle variabili qui sotto. Grigi, arancio e rosso.
  // Green e' il colore "attivo/principale", Teal e Violet le note di pad e tastiera, Blue le condizioni.
  static uint32_t Bg, Panel, Panel2, Line, Text, Dim, Amber, Green, Red, Teal, Violet, Blue, Ink, OnRed, Danger, Well, RowA, RowB, KeyWhite, KeyBlack, Fine, Beat, BarLine, Fade, ErKey, Led;
  static const char *themeNames[] = {"GRAPHITE", "SILVER", "LED"};
  static const int NThemes = 3;
  static const uint32_t themes[NThemes][26] = {
      {0x131313, 0x242424, 0x363636, 0x4A4A4A, 0xEDEBE7, 0x9D9A95, 0xFF8A1C, 0xD9D6D0, 0xD8382C, 0xC4C1BB, 0xB0977A, 0xB35A10, 0x131313, 0xFFFFFF, 0x4A2623, 0x1B1B1B, 0x262626, 0x1F1F1F, 0x5C5A57, 0x0E0E0E, 0x313131, 0x545250, 0xA3A09A, 0x101010, 0x45423E, 0xFF8A1C},
      {0xA9A7A1, 0xC3C1BA, 0xDAD8D1, 0x8A8882, 0x1D1C1A, 0x4C4A46, 0xEA6A0E, 0xF8F6F0, 0xCC3126, 0x4B4945, 0x85663F, 0xB35A10, 0x1D1C1A, 0xFFFFFF, 0xD39A92, 0xB5B3AC, 0xC3C1BA, 0xB8B6AF, 0xEDEBE4, 0x4A4844, 0xAFADA6, 0x918F88, 0x4E4C48, 0xC9C7C0, 0x9A978F, 0xFF8A1C},
      {0x080706, 0x171411, 0x2B241D, 0x4D3E2E, 0xFFB45C, 0xA9784A, 0xFF7F11, 0xFFC988, 0xE03A28, 0xE39A48, 0x9C6C3C, 0x8C4310, 0x120B04, 0xFFE9D0, 0x45201A, 0x100E0B, 0x1A1612, 0x13100D, 0x4B3C2C, 0x080706, 0x292119, 0x4D3E2E, 0x9C7446, 0x0A0806, 0x3B3026, 0xFF7F11}};
  static uint32_t *const slots[26] = {&Bg, &Panel, &Panel2, &Line, &Text, &Dim, &Amber, &Green, &Red, &Teal, &Violet, &Blue, &Ink, &OnRed, &Danger, &Well, &RowA, &RowB, &KeyWhite, &KeyBlack, &Fine, &Beat, &BarLine, &Fade, &ErKey, &Led};
  static const char *steps[] = {"1/4", "1/8", "1/8 T", "1/16", "1/16 T", "1/32", "1/32 T", "1/64"};
  static const char *whens[] = {"NOW", "GRID", "BEAT", "BAR", "END OF SEQ"};
  static const struct { const char *n; int page; } tabs[] = {{"MENU", SeqScreen::Menu}, {"MAIN", SeqScreen::Main}, {"GRID", SeqScreen::Grid}, {"MUTE", SeqScreen::Mute}, {"SEQ", SeqScreen::Seqs}, {"MIX", SeqScreen::Mix}, {"ER-301", SeqScreen::Er301}};
  // Menu: il numero e' il pad (da 0, in basso a sinistra)
  static const struct { int pad; const char *n, *sub; int page; } menus[] = {
      {12, "MAIN", "Tracks, tempo, sequence", SeqScreen::Main}, {13, "GRID", "Notes of the track", SeqScreen::Grid},
      {14, "MUTE", "Mute and solo with the pads", SeqScreen::Mute}, {15, "SEQ", "Next sequence with the pads", SeqScreen::Seqs},
      {8, "EDIT", "Copy, clear, names", SeqScreen::Edit}, {9, "SONG", "Sequences one after the other", SeqScreen::Song},
      {10, "TIMING CORRECT", "Quantize, swing, shift", SeqScreen::Tc}, {11, "ER-301", "Chains, units, packages", SeqScreen::Er301},
      {7, "PROGRAM", "Drum pads and keygroups: the sound", SeqScreen::Prog}, {3, "TRIM / CHOP", "Start, end, slices, edits", SeqScreen::Trim}, {2, "SAMPLES", "Load from the disks", SeqScreen::Files},
      {1, "RECORD", "Inputs, ER-301, any mixer point", SeqScreen::Rec},
      {4, "PROJECT", "Save, load, new", SeqScreen::Proj}, {5, "PADS / COLORS", "Threshold, sensitivity, curve", SeqScreen::Pads}, {6, "MIXER", "Levels, sends, submix, outputs", SeqScreen::Mix},
      {0, "MIDI", "Ports, clock in and out", SeqScreen::Midi}};
  static const char *noteNames[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  static const int zooms[] = {1, 2, 4, 8};
  static const int audioSpans[] = {1, 2, 4, 8, 16, 32, 64, 128, 256, 512, MaxBars};

  enum Key { KNone, KTc, KClick, KTrackMinus, KTrackPlus, KMutePage, KSolo, KDraw, KCopy, KPaste, KDelete, KAll, KRatchet, KFreeze,
             KAllMute, KClear, KPadMute, KActTrack, KUnsolo, KSoloMode, KSudden, KHold, KCancelNext, KFull, KLevels, KTcPage, KTcOff, KDoIt, KQReset, KQSwingGrid, KFeelReset, KSave, KSaveAs, KLoad, KNew, KCollect,
             ERenameSeq, ECopySeq, EClearSeq, EDouble, EInsert, EDelete, EFreeze, ERenameTrack, ECopyTrack, EClearTrack, EUp, EDown, EQuant, EUndo, ERedo, ESwingGrid, ETempo, EOctUp, EOctDown, EBars, ESig, BGoPrev, BGoNext, BToEnd, BAll, SigMinus, SigPlus, SigDen, SigSet, BCopy, BInsert, BDelete, BPlus, BMinus, BPrev, BNext, GPrev, GNext,
             SUseDrum, SUseKeys, SLib, SLibSave, SLibAs, SLibNew, SLibHere, SLibCopy, SPlaceHome, SPlaceDisks, SPlaceUp, SAddZone, SDropZone, SMap, SLearn, SRootsDown, SRootsUp, STab0, STab1, STab2, STab3, STab4, STab5, STab6, SClearLayer, SLoad, STrim, SProg, SCopyPad, SPastePad, SClearPad, SAll, SRename, SModeTrim, SModeChop, SPlay, SZoomIn, SZoomOut, SZoomAll, SSnap, SLink,
             SCrop, SNormalize, SFlip, SMonoSum, SMonoL, SMonoR, SDuplicate, SDoChop, SLazy, SCut, SJoin, SClearSlices, SAssign, SAssignNew, SLoadPad, SLoadFolder, SNextPad, SAutoPlay, SUp, SPageUp, SPageDown, SUnused, SPadPrev, SPadNext, SRec, SRecPlay, SRecDrop, SRecEdit, SRecName, SMonitor, SListen0, SListen1, SListen2, SListen3, SListen4, SListen5, SListen6, SEdit, SOnPad, SBackToPad, SSamplePrev, SSampleNext, SRenameSample, SListDisks, SListPool, SPoolDup, SPoolDrop, SPoolName, SPoolToPad, SHush, MParam };   // MParam + 0..5: livello, pan, mandate

  // Griglia
  static const int GX = 150, GW = 1114, SY = 111, StripX = 150, StripW = 866, GY = 146, GH = 480, LY = 634, LH = 98, FY = 740, FH = 54, TopH = 54;

  static std::string midiName(int slot);
  static std::string programName(int p) { return isCv(p) ? std::string("CV ") + (char)('A' + p - FirstCv) : isFogg(p) ? "FOGG " + std::to_string(p - FirstFogg + 1) : isSynth(p) ? "BEZIER " + std::to_string(p - FirstSynth + 1) : isAudio(p) ? "AUDIO " + std::to_string(p - FirstAudio + 1) : isMidi(p) ? midiName(p - FirstMidi) : isKeygroup(p) ? "KEYS " + std::to_string(p - FirstKeygroup + 1) : isDrum(p) ? "DRUM " + std::to_string(p - FirstDrum + 1) : p ? "KEY " + std::to_string(p) : "PADS"; }
  static std::string padName(int id) { char b[8]; snprintf(b, sizeof b, "%c%02d", 'A' + id / 16, id % 16 + 1); return b; }
  static const int usualSig[6][2] = {{4, 4}, {3, 4}, {5, 4}, {6, 8}, {7, 8}, {12, 8}};
  static const char *typeNames[] = {"ER-301", "DRUM", "KEYS", "MIDI", "MIDI DR", "AUDIO", "BEZIER", "FOGG", "CV"};
  void SeqScreen::typeRange(int t, int &from, int &to)
  {
    if (t == AudioType) { from = FirstAudio, to = FirstSynth - 1; return; }
    if (t == SynthType) { from = FirstSynth, to = FirstFogg - 1; return; }
    if (t == FoggType) { from = FirstFogg, to = FirstCv - 1; return; }
    if (t == CvType) { from = FirstCv, to = Programs - 1; return; }
    if (t >= MidiType) { from = t == MidiType ? FirstMidi : FirstMidiDrum, to = t == MidiType ? FirstMidiDrum - 1 : FirstAudio - 1; return; }
    from = t == KeysType ? FirstKeygroup : t == DrumType ? FirstDrum : 0;
    to = t == KeysType ? FirstMidi - 1 : t == DrumType ? FirstKeygroup - 1 : FirstDrum - 1;
  }
  void SeqScreen::setType(Groove *g, int t)
  {
    if (t == typeOf(s.program))
      return;
    int from, to, (&last)[NTypes] = lastProgram[s.sequence][s.track];
    last[typeOf(s.program)] = s.program + 1;
    typeRange(t, from, to);
    if (t == AudioType && !last[t])                  // otto in tutto, una traccia ciascuna: il primo che qui nessuno usa
    {
      bool busy[AudioPrograms] = {false};
      for (int i = 0; i < MaxTracks; i++) { TrackView v; g->trackView(i, v); if (isAudio(v.program)) busy[v.program - FirstAudio] = true; }
      int k = 0;
      while (k < AudioPrograms && busy[k]) k++;
      if (k == AudioPrograms) { say("8 AUDIO TRACKS IS THE LIMIT"); k = 0; }
      from += k;
    }
    if (t == CvType && !last[t])                     // il primo che nessuna traccia usa: ognuno ha gia' le sue uscite
    {
      bool busy[CvPrograms] = {false};
      for (int i = 0; i < MaxTracks; i++) { TrackView v; g->trackView(i, v); if (isCv(v.program)) busy[v.program - FirstCv] = true; }
      int k = 0;
      while (k < CvPrograms && busy[k]) k++;
      from += k % CvPrograms;
    }
    g->setProgram(last[t] ? last[t] - 1 : from);
    g->state(s);
    lowKey = -1;
  }
  static uint32_t mix(uint32_t a, uint32_t b, int t) // t = 0..256 di a
  {
    uint32_t o = 0;
    for (int k = 0; k < 24; k += 8)
      o |= (((a >> k & 255) * t + (b >> k & 255) * (256 - t)) >> 8) << k;
    return o;
  }
  std::string SeqScreen::programLabel(int p) const { return isCv(p) ? (volts ? volts->nameOf(p - FirstCv) : programName(p)) : isFogg(p) ? (cloud ? cloud->nameOf(p - FirstFogg) : programName(p)) : isSynth(p) ? (synth ? synth->nameOf(p - FirstSynth) : programName(p)) : isAudio(p) ? (reel ? reel->label(p - FirstAudio) : programName(p)) : isSampler(p) ? (kit ? kit->state().programs[p - FirstDrum].name : programName(p)) : isMidi(p) ? programName(p) : "ER-301 " + programName(p); }
  uint32_t SeqScreen::programColor(int p) const { return isCv(p) ? mix(Amber, Red, 110) : isFogg(p) ? mix(Teal, Text, 110) : isSynth(p) ? mix(Blue, Violet, 128) : isAudio(p) ? Blue : isMidi(p) ? Green : isSampler(p) ? Amber : p ? Violet : Teal; }
  static std::string chanceName(int c)
  {
    int a, b;
    return condition(c, a, b) ? std::to_string(a) + ":" + std::to_string(b) : std::to_string(c) + "%";
  }

  SeqScreen::SeqScreen()
  {
    for (auto &q : qlink)
      q = 0;
    setTheme(0);
    memset(fingers, 0, sizeof fingers);
    memset(&s, 0, sizeof s);
  }

  void SeqScreen::say(const char *fmt, ...)
  {
    va_list a;
    va_start(a, fmt);
    vsnprintf(message, sizeof message, fmt, a);
    va_end(a);
    messageAt = SDL_GetTicks();
  }

  void SeqScreen::setPage(int p)
  {
    if (exporting == ExRun)
      return;                                        // prima si ferma l'esportazione
    if (asBox && asBox->running() && p != Samp) { say("AUTOSAMPLE IS RUNNING: STOP IT FIRST"); return; }
    if (exporting == ExDone)
      od::MixerTask::bounce()->close();
    picking = exporting = 0;
    if (page() == Stems && p != Stems && stemHearing) stemHear(0);
    Groove *g = od::GrooveTask::current();
    if (p != Er301 && p != Menu)
      last = p;
    samplePage(p);
    confirm = 0;
    current = p;
    keyboard = false;
    if (!g)
      return;
    if (p != Auto && p != List)
      g->viewLanes(-1);                              // le tracce fantasma si vedono solo in AUTO e LIST
    static const int picks[] = {Groove::TrackMute, Groove::PadMute, Groove::TrackPick, Groove::TrackSolo};
    g->setPadMode(p == Mute ? picks[mutePick] : p == Seqs ? Groove::NextSeq : Groove::Play);
    if (p == Seqs)
      focus = FWhen;
    else if (p == Find)
      focus = FFindList;
    else if (p == Edit)
      focus = FDstSeq;
    else if (p == Main)
      focus = FTrack;
    else if (p == Tc)
    {
      focus = FQGrid;
      scope = s.selection ? Groove::Selected : scope == Groove::Selected ? (int)Groove::WholeTrack : scope;
      barA = std::min(barA, s.bars - 1);
      barB = std::min(std::max(barA, barB), s.bars - 1);
    }
    else if (p == Pads)
      focus = FSense;
    else if (p == Lib)
      focus = FProj, libRefresh();
    else if (p == Proj)
    {
      focus = FProj;
      projects.refresh();
      for (size_t i = 0; i < projects.items.size(); i++)
        if (projects.idOf(projects.items[i].path) == projects.current())
          projPick = (int)i;
    }
    else if (p == Grid)
    {
      focus = FNone;
      follow = true;
      viewBar = s.bar / span() * span();
    }
    else if (p == Mix)
      focus = FNone;
    else if (p == Look)
      focus = FLookPoint;
    else if (p == Fx)
      fxPick(fxSlot), fxChoose = false, fxScan();
    else if (p == Arp)
      focus = FArpRate;
    else if (p == List)
      focus = FStepRow, stepSee = true;
    else if (p == Song)
      focus = FSongPick, songPick = s.songStep;
    else if (p == Scale)
    {
      focus = FScaleList;
      scaleWas = scales;
      if (scaleRows.empty()) scaleOpen("", "");
      scaleShow();
    }
    else if (p == Auto)
      focus = FLaneWhat, follow = true, viewBar = s.bar / span() * span();
    else if (p == BarsPg)
    {
      focus = FCopyFrom;
      cFrom = cTo = s.bar, barPage = s.bar / 128;
      after = s.bar + 1;
      copies = empties = 1, sigFor = -1;
    }
  }

  // ------------------------------------------------------------ comandi

  void SeqScreen::change(Groove *g, int f, int d)
  {
    if (!d)
      return;
    int one = d > 0 ? 1 : -1;
    switch (f)
    {
    case FTrack: if (laneView()) autoStep(g, d); else g->setTrack(s.track + d); break;
    case FSeq: g->addSequence(d); break;
    case FBpm: g->addBpm(shift ? d * 0.1 : d); break;
    case FBars: g->addBars(one); break;
    case FBarAt: if (!g->goBar(d)) say("STOP TO GO TO ANOTHER BAR"); break;
    case FNum: sigNow.num = std::min(std::max(sigNow.num + one, 1), 16); break;
    case FDen: sigNow.den = std::min(std::max(one > 0 ? sigNow.den * 2 : sigNow.den / 2, 2), 16); break;
    case FLoopA: g->addLoopFrom(d); break;
    case FLoopB: g->addLoopTo(d); break;
    case FTc: g->addStep(one); break;
    case FSwing: g->addSwing(d); break;
    case FClick: g->addClick(one); break;
    case FCount: g->toggleCountIn(); break;
    case FOctave: g->addOctave(one); break;
    case FProgram:
    {
      // Si scorre solo dentro il tipo scelto con TYPE
      int from, to;
      typeRange(typeOf(s.program), from, to);
      if (isMidi(s.program) && page() != Prog && midi::Hub::current())
      {
        // In MAIN si sceglie dove va la traccia: ogni porta, ogni canale. I program uno per uno stanno in PROGRAM
        const int n = midi::Hub::current()->step(s.program - FirstMidi, d, [&](int i) { return g->tracksOn(FirstMidi + i); });
        if (n < 0) say("NO FREE MIDI PROGRAM");
        else if (n != s.program - FirstMidi) g->setProgram(FirstMidi + n);
        break;
      }
      g->setProgram(std::min(std::max(s.program + d, from), to));
      break;
    }
    case FType: setType(g, std::min(std::max(typeOf(s.program) + one, 0), (int)NTypes - (Model::here().cv ? 1 : 2))); break;      // CV e' l'ultimo: chi non ha le uscite non lo vede
    case FWhen: g->addWhen(one); break;
    case FFrom: g->toggleFrom(); break;
    case FDstSeq: dstSeq = std::min(std::max(dstSeq + d, 0), Sequences - 1); break;
    case FDstTrack: dstTrack = std::min(std::max(dstTrack + d, 0), MaxTracks - 1); break;
    case FAmount: amount = std::min(std::max(amount + d, 1), 24); break;
    case FStrength: strength = std::min(std::max(strength + d * 5, 5), 100); break;
    case FScope: scope = std::min(std::max(scope + one, 0), 3); break;
    case FBarA: barA = std::min(std::max(barA + d, 0), s.bars - 1); barB = std::max(barA, barB); break;
    case FBarB: barB = std::min(std::max(barB + d, 0), s.bars - 1); barA = std::min(barA, barB); break;
    case FQGrid: qGrid = std::min(std::max(qGrid + one, 0), (int)Groove::NSteps); break;
    case FQSwing: qSwing = std::min(std::max(qSwing + d, 50), 75); break;
    case FQShift: qShift = std::min(std::max(qShift + d, -480), 480); break;
    case FThreshold: feel.change(feel.threshold, d, 0, 60); break;
    case FSense: feel.change(feel.sense, d * 5, 25, 400); break;
    case FFeel: feel.change(feel.curve, d * 5, -100, 100); break;
    case FProj: if (page() == Lib) { libPick = std::min(std::max(libPick + d, 0), std::max(0, (int)library.size() - 1)); break; }
      projPick = std::min(std::max(projPick + d, 0), std::max(0, (int)projects.items.size() - 1)); break;
    case FMixIn: case FMixOut: mixChange(f, one); break;
    case FCopyFrom: cFrom = std::min(std::max(cFrom + d, 0), s.bars - 1); cTo = std::max(cFrom, cTo); break;
    case FCopyTo: cTo = std::min(std::max(cTo + d, 0), s.bars - 1); cFrom = std::min(cFrom, cTo); break;
    case FAfter: after = std::min(std::max(after + d, 0), s.bars); break;
    case FCopies: copies = std::min(std::max(copies + d, 1), 64); break;
    case FEmpty: empties = std::min(std::max(empties + d, 1), 64); break;
    case FZoom: zoom = std::min(std::max(zoom + one, 0), 3); break;
    default: if (!findChange(f, d) && !tempoChange(f, d) && !overChange(f, d) && !arpChange(g, f, d) && !audioChange(g, f, d) && !bezChange(g, f, d) && !fogChange(g, f, d) && !asChange(g, f, d) && !mapChange(f, d) && !cvChange(f, d) && !cvpChange(g, f, d) && !stepChange(g, f, d) && !fxChange(f, d) && !lookChange(f, d) && !autoChange(g, f, d) && !scaleChange(g, f, d) && !songChange(g, f, d) && !midiChange(g, f, d)) sampleChange(g, f, d, 1);
    }
  }

  void SeqScreen::action(Groove *g, int k)
  {
    if (k == MMain) { setPage(Main); return; }
    if (k == MGrid) { setPage(Grid); return; }
    if (k == SgSeqs) { setPage(Seqs); return; }
    if (k == StPrev || k == StNext) { stepShow(g, k == StNext ? 1 : -1), focus = FStepShow; return; }
    if (bezAction(g, k) || fogAction(g, k) || asAction(g, k) || mapAction(g, k) || cvpAction(k) || cvAction(k) || aboutAction(k) || findAction(g, k) || stemAction(g, k) || tempoAction(g, k)) return;
    if (k == AuMixer) { if (reel && isAudio(s.program)) { const int o = reel->strip[s.program - FirstAudio].out - 1; if (o >= 0 && o < mix::Channels) mixSel = o, mixView = o / 8; } setPage(Mix); return; }
    if (k >= AuCut && audioAction(g, k)) return;
    if (k == ArProg) { setPage(Prog); return; }
    if (k >= ArOpen && arpAction(g, k)) return;
    if (k >= StOpen && stepAction(g, k))
      return;
    if (k >= LkOpen && lookAction(k))
      return;
    if (k >= FxOpen && fxAction(k))
      return;
    if (k >= PkTake && overAction(g, k))
      return;
    if (k >= SgOpen && songAction(g, k))
      return;
    if (k >= ScOpen && scaleAction(g, k))
      return;
    if (k >= ATool && autoAction(g, k))
      return;
    if (k >= MPanic && midiAction(g, k))
      return;
    if (k >= MParam)
    {
      mixParam = k - MParam;
      focus = FNone;
      return;
    }
    if ((k == EUndo || k == ERedo) && page() == Song)
    {
      if (!songBack(g, k == EUndo)) say(k == EUndo ? "NOTHING TO UNDO" : "NOTHING TO REDO");
      return;
    }
    if ((k == EUndo || k == ERedo) && page() == Fx)
    {
      if (!fxBack(k == EUndo)) say(k == EUndo ? "NOTHING TO UNDO" : "NOTHING TO REDO");
      return;
    }
    if ((k == EUndo || k == ERedo) && page() == Prog && isCv(s.program))
    {
      if (!cvBack(k == EUndo)) say(k == EUndo ? "NOTHING TO UNDO" : "NOTHING TO REDO");
      return;
    }
    if ((k == EUndo || k == ERedo) && page() == Prog && isFogg(s.program))
    {
      if (!fogBack(k == EUndo)) say(k == EUndo ? "NOTHING TO UNDO" : "NOTHING TO REDO");
      return;
    }
    if ((k == EUndo || k == ERedo) && page() == Prog && isSynth(s.program))
    {
      if (!bezBack(k == EUndo)) say(k == EUndo ? "NOTHING TO UNDO" : "NOTHING TO REDO");
      return;
    }
    if ((k == EUndo || k == ERedo) && ownUndo())
    {
      if (kit && !(k == EUndo ? kit->undo() : kit->redo()))
        say(k == EUndo ? "NOTHING TO UNDO" : "NOTHING TO REDO");
      return;
    }
    if (sampleAction(g, k))
      return;
    switch (k)
    {
    case KTc: case KTcPage: setPage(Tc); break;
    case KTcOff: g->toggleTc(); break;
    case KQSwingGrid: qSwingGrid = qSwingGrid == G1_16 ? G1_8 : G1_16; break;
    case KQReset: qGrid = 4; strength = 100; qSwing = 50; qSwingGrid = G1_16; qShift = 0; break;
    case KDoIt:
    {
      Groove::Correct c = {scope, barA, barB, qGrid ? Groove::StepValues[qGrid - 1] : 0, strength, qSwing, qSwingGrid, qShift};
      int n = g->correct(c);
      if (n) say("%d NOTE%s DONE  (OR UNDO)", n, n == 1 ? "" : "S");
      else say(scope == Groove::Selected && !s.selection ? "SELECT NOTES IN GRID FIRST" : !qGrid && qSwing == 50 && !qShift ? "ALL VALUES ARE OFF" : "NO NOTES THERE");
      break;
    }
    case KFeelReset: feel.reset(); break;
    case KSave:
      if (!projects.current().empty()) { projects.save(g, projects.current()); break; } // senza nome: come SAVE AS
      // fallthrough
    case KSaveAs: keyboard = true; keyboardFor = 2; text = Projects::shortName(projects.current()); break;
    case KLoad:
      if (projPick < (int)projects.items.size())
      {
        const Projects::Item q = projects.items[projPick];
        if (q.folder) goTo(q.path);
        else confirmPath = projects.idOf(q.path), ask(1, "LOAD THIS PROJECT?", q.name);
      }
      break;
    case KNew: ask(2, "START A NEW, EMPTY PROJECT?", ""); break;
    case KCollect: projects.collect = !projects.collect; break;
    case KClick: g->addClick(1); break;
    case KTrackMinus: if (laneView()) autoStep(g, -1); else g->setTrack(s.track - 1); break;
    case KTrackPlus: if (laneView()) autoStep(g, 1); else g->setTrack(s.track + 1); break;
    case KMutePage: g->toggleMute(s.track); break;
    case KSolo: g->toggleSolo(s.track); break;
    case KDraw: drawMode = !drawMode; break;
    case KCopy: g->copyNotes(); if (s.selection) say("%d NOTES COPIED", s.selection); else say("SELECT SOME NOTES FIRST"); break;
    case KPaste: g->pasteNotes(); break;
    case KDelete: g->deleteNotes(); break;
    case KRatchet:
      if (!ratchet && !s.selection) say("SELECT SOME NOTES FIRST");
      else ratchet = !ratchet, focus = FNone;
      break;
    case KAll: s.selection ? g->deselect() : g->selectAll(); break;
    case KFreeze: case EFreeze:
      pickOpen(g, PickFreeze);
      break;
    case KAllMute: g->muteAll(); break;
    case KClear: g->unmuteAll(); break;
    case KPadMute: mutePick = mutePick == 1 ? 0 : 1; setPage(Mute); break;
    case KActTrack: mutePick = mutePick == 2 ? 0 : 2; setPage(Mute); break;
    case KSoloMode: mutePick = mutePick == 3 ? 0 : 3; setPage(Mute); break;
    case KUnsolo: g->clearSolo(); if (mutePick == 3) { mutePick = 0; setPage(Mute); } break;
    case KSudden: g->sudden(); break;
    case KHold: g->toggleHold(); break;
    case KCancelNext: g->cancelNext(); break;
    case KFull: g->toggleFull(); break;
    case KLevels: g->toggleLevels(); break;
    case ERenameSeq: keyboard = true; keyboardFor = 0; text = s.seqName; break;
    case ERenameTrack: keyboard = true; keyboardFor = 1; text = s.trackName; break;
    case ECopySeq:
      if (dstSeq == s.sequence) say("CHOOSE ANOTHER SEQUENCE");
      else g->copySequence(dstSeq), say("COPIED TO SEQUENCE %02d", dstSeq + 1);
      break;
    case EClearSeq: g->clearSequence(); say("SEQUENCE CLEARED (UNDO BRINGS IT BACK)"); break;
    case EDouble: g->doubleSequence(); say("NOW %d BARS", g->bars()); break;
    case EBars: setPage(BarsPg); break;
    case ESig: setPage(BarsPg); focus = FNum; break;
    case BGoPrev: case BGoNext: focus = FBarAt; if (!g->goBar(k == BGoNext ? 1 : -1)) say("STOP TO GO TO ANOTHER BAR"); break;
    case BToEnd: cTo = s.bars - 1; after = s.bars; break;
    case BAll: cFrom = 0, cTo = s.bars - 1, after = s.bars; break;
    case SigMinus: focus = FNum; sigNow.num = std::max(sigNow.num - 1, 1); break;
    case SigPlus: focus = FNum; sigNow.num = std::min(sigNow.num + 1, 16); break;
    case SigDen: focus = FDen; sigNow.den = sigNow.den >= 16 ? 2 : sigNow.den * 2; break;
    case SigSet:
    {
      bool changed;
      const int lost = g->setSignature(cFrom, cTo, sigNow, &changed);
      if (!changed) say("IT IS ALREADY %d/%d", sigNow.num, sigNow.den);
      else if (lost) say(lost == 1 ? "%d NOTE REMOVED. UNDO BRINGS IT BACK" : "%d NOTES REMOVED. UNDO BRINGS THEM BACK", lost);
      else say("TIME SIGNATURE: %d/%d", sigNow.num, sigNow.den);
      break;
    }
    case BPrev: barPage = std::max(barPage - 1, 0); break;
    case BNext: barPage++; break;
    case BPlus: if (s.bars >= MaxBars) say("%d BARS IS THE LIMIT", MaxBars); else g->addBars(1); break;
    case BMinus: if (s.bars < 2) say("ONLY ONE BAR LEFT"); else g->addBars(-1); break;
    case GPrev: scroll(g, viewBar - span()); break;
    case GNext: if (viewBar + span() < s.bars) scroll(g, viewBar + span()); break;
    case BCopy:
    {
      int n = g->copyBars(cFrom, cTo, after, copies), w = cTo - cFrom + 1;
      if (!n) { say("TOO LONG: %d BARS IS THE LIMIT", MaxBars); break; }
      if (after <= cFrom) cFrom += n, cTo += n;         // l'evidenziato resta sull'originale
      else if (after <= cTo) cTo = cFrom + w - 1;
      after += n;
      say("%d BAR%s ADDED", n, n == 1 ? "" : "S");
      break;
    }
    case BInsert:
      if (!g->insertEmpty(after, empties)) { say("TOO LONG: %d BARS IS THE LIMIT", MaxBars); break; }
      if (after <= cFrom) cFrom += empties, cTo += empties;
      say("%d EMPTY BAR%s ADDED", empties, empties == 1 ? "" : "S");
      break;
    case BDelete:
    {
      int n = g->deleteRange(cFrom, cTo);
      if (!n) { say("AT LEAST ONE BAR MUST STAY"); break; }
      after = after > cTo ? after - n : std::min(after, cFrom);
      cTo = cFrom = std::min(cFrom, s.bars - n - 1);
      say("%d BAR%s DELETED  (OR UNDO)", n, n == 1 ? "" : "S");
      break;
    }
    case ECopyTrack:
      if (dstTrack == s.track) say("CHOOSE ANOTHER TRACK");
      else g->copyTrack(dstTrack), say("COPIED TO TRACK %02d", dstTrack + 1);
      break;
    case EClearTrack: g->clearTrack(); say("TRACK CLEARED (UNDO BRINGS IT BACK)"); break;
    case EUp: g->transpose(amount); break;
    case EDown: g->transpose(-amount); break;
    case EQuant: setPage(Tc); break;
    case EUndo: g->undo(); break;
    case ERedo: g->redo(); break;
    case ESwingGrid: g->toggleSwingGrid(); break;
    case ETempo: g->toggleTempoSource(); break;
    case EOctUp: g->addOctave(1); break;
    case EOctDown: g->addOctave(-1); break;
    }
  }

  void SeqScreen::typed(Groove *g, int c)
  {
    if (c == 1) // OK
    {
      keyboard = false;
      if (keyboardFor == 2)
      {
        std::string n = Projects::clean(text);
        if (n.empty()) say("TYPE A NAME");
        else if (canWrite(projects.at))
        {
          const std::string id = projects.idOf(projects.at + "/" + n);
          if (projects.exists(id) && id != projects.current()) confirmPath = id, ask(3, "REPLACE THIS PROJECT?", n);
          else projects.save(g, id);
        }
      }
      else if (keyboardFor == 3)
      {
        if (kit && hasProg())
        {
          const int n = kit->rename(drumOf(), Projects::clean(text));
          if (n) say("%d SAMPLES RENAMED TOO", n);
        }
      }
      else if (keyboardFor == 10)
      {
        const std::string n = Projects::clean(text);
        if (n.empty()) say("TYPE A NAME");
        else if (std::find(fxSaved.begin(), fxSaved.end(), n) != fxSaved.end()) ask(5, "REPLACE THIS PRESET?", n);
        else fxSave(n);
      }
      else if (keyboardFor == 9)
        exportName = Projects::clean(text);
      else if (keyboardFor == 8)
      {
        seq::Song q = g->song(s.song);
        q.name = text.substr(0, 16);
        songStore(g, q);
      }
      else if (keyboardFor == 7)
      {
        scaleFind(text);
        if (scaleShown.empty()) say("NOTHING WITH THIS NAME");
      }
      else if (keyboardFor == 6)
      {
        if (midi::Hub *h = midi::Hub::current())
          if (isMidi(s.program) && !text.empty())
          {
            midi::Slot q = h->slot(s.program - FirstMidi);
            q.name = text;
            h->set(s.program - FirstMidi, q);
          }
      }
      else if (keyboardFor == 5)
      {
        const std::string n = Projects::clean(text);
        bool there = false;
        for (const Saved &q : library) there |= q.name == n;
        if (n.empty()) say("TYPE A NAME");
        else if (there) ask(4, "REPLACE THIS SAVED PROGRAM?", n);
        else libSave(n);
      }
      else if (keyboardFor == 12)
      {
        const std::string n = Projects::clean(text);
        bool factory = false;
        for (int i = 0; i < bez::nPresets; i++) factory |= n == bez::presets[i].name;
        if (n.empty()) say("TYPE A NAME");
        else if (factory) say("THAT NAME IS TAKEN: CHOOSE ANOTHER");
        else if (std::find(bezMine.begin(), bezMine.end(), n) != bezMine.end()) ask(7, "REPLACE THIS SAVED SOUND?", n);
        else bezSave(n);
      }
      else if (keyboardFor == 14) asName = Projects::clean(text);
      else if (keyboardFor == 13)
      {
        const std::string n = Projects::clean(text);
        bool factory = false;
        for (int i = 0; i < fog::nPresets; i++) factory |= n == fog::presets[i].name;
        if (n.empty()) say("TYPE A NAME");
        else if (factory) say("THAT NAME IS TAKEN: CHOOSE ANOTHER");
        else if (std::find(fogMine.begin(), fogMine.end(), n) != fogMine.end()) ask(9, "REPLACE THIS SAVED SOUND?", n);
        else fogSave(n);
      }
      else if (keyboardFor == 15)
      {
        if (volts && isCv(s.program)) cvKeep(-1), volts->label[cvNow()] = text.substr(0, 24), volts->dirty = true;
      }
      else if (keyboardFor == 11)
      {
        if (reel && isAudio(s.program)) reel->rename(s.program - FirstAudio, text);
      }
      else if (keyboardFor == 4)
      {
        if (kit)
          kit->renameSample(renaming, text);
      }
      else
        keyboardFor ? g->setTrackName(text.c_str()) : g->setSeqName(text.c_str());
    }
    else if (c == 2)
      keyboard = false;
    else if (c == 3) { if (!text.empty()) text.erase(text.size() - 1); }
    else if (c == 4)
      lower = !lower;
    else if (text.size() < (keyboardFor == 9 ? 40 : 16))
      text += (char)(lower && c >= 'A' && c <= 'Z' ? c + 32 : c);
  }

  void SeqScreen::ask(int what, const char *t, const std::string &name)
  {
    confirm = what;
    confirmText = t;
    confirmName = name;
  }
  void SeqScreen::answer(Groove *g, bool yes)
  {
    int what = confirm;
    confirm = 0;
    if (!yes)
      return;
    if (what == 11) return;                          // era solo un avviso
    if (what == 7) { bezSave(confirmName); return; }
    if (what == 9) { fogSave(confirmName); return; }
    if (what == 10) { midi::Hub::current()->setLinks(std::vector<Link>()), mapAt = 0; say("ALL THE MAPPINGS REMOVED"); return; }
    if (what == 8)
    {
      if (!remove((fogDir + "/" + confirmName + ".fogg").c_str())) say("DELETED");
      fogList();
      return;
    }
    if (what == 6)
    {
      if (!remove((bezDir + "/" + confirmName + ".bez").c_str())) say("DELETED");
      bezList();
      return;
    }
    if (what == 5)
    {
      fxSave(confirmName);
      return;
    }
    if (what == 4)
    {
      libSave(confirmName);
      return;
    }
    if (what == 1)
    {
      if (projects.load(g, confirmPath))
        autoGather(g);
    }
    else if (what == 2)
      projects.create(g);
    else if (what == 3)
      projects.save(g, confirmPath);
    fxUndo.clear(), fxRedo.clear(), bezUndo.clear(), bezRedo.clear(), fogUndo.clear(), fogRedo.clear(), cvUndo.clear(), cvRedo.clear(), fogNew = 0;
    songUndo.clear(), songRedo.clear(), songPick = songFirst = 0;
    g->state(s);
    lowKey = 48;
    keyOf = -1;
    firstRow = 0;
    memset(lastProgram, 0, sizeof lastProgram);
  }
  uint32_t SeqScreen::menuColor(int pad)
  {
    for (auto &m : menus)
      if (m.pad == pad)
        return m.page < 0 ? 0x181818 : m.page == Er301 ? 0x7F3800 : 0x301400;
    return 0;
  }
  void SeqScreen::setTheme(int n)
  {
    look = n < 0 || n >= NThemes ? 0 : n;
    for (int i = 0; i < 26; i++)
      *slots[i] = themes[look][i];
  }
  // MENU apre il menu; ancora MENU: ER-301, o ritorno alla pagina di prima se si veniva da li'
  void SeqScreen::menu()
  {
    if (page() == Menu)
      setPage(menuFrom == Er301 ? last : (int)Er301);
    else
    {
      menuFrom = page();
      setPage(Menu);
    }
  }

  void SeqScreen::tile(Groove *g, int i)
  {
    int p = page() == Seqs ? Groove::NextSeq : 0;
    (void)p;
    g->tile(i);
  }

  void SeqScreen::service()
  {
    Groove *g = od::GrooveTask::current();
    int j = jog.exchange(0), e = push.exchange(0), pm = plus.exchange(0), c = copyKey.exchange(0);
    int q[4];
    for (int i = 0; i < 4; i++)
      q[i] = qlink[i].exchange(0);
    if (goMain.exchange(0))
      setPage(Main);
    if (goMenu.exchange(0))
      menu();
    if (const char *t = told.exchange(0)) say(t, (int)toldValue);
    if (int p = goPage.exchange(0))
      setPage(p - 1);
    if (int p = menuPad.exchange(0))
      for (auto &m : menus)
        if (m.pad == p - 1 && page() == Menu)
        {
          if (m.page >= 0)
            setPage(m.page);
          else
            setTheme((look + 1) % NThemes), themeChanged = true;
          break;
        }
    projects.poll();
    cvService();
    artService();
    fxWatch();
    if (!g)
      return;
    if (midiOff && SDL_GetTicks() > midiOff)
      midiOff = 0, g->audition(midiOffId, 0);
    if (picking || exporting)
      undoKey = 0;
    sampleService(g);
    if (overService(g, j, e))
      return;
    audioService(g);
    huntService();
    stemService();
    bezService(g);
    fogService();
    mapService(g);
    if (confirm || keyboard)
      return;                                        // prima si risponde
    if (audioKeys(g, j, e, pm, c, q)) return;
    if (bezKeys(g, j, e, pm, c, q)) return;
    if (fogKeys(g, j, e, pm, q)) return;
    if (cvpKeys(g, j, e, pm, q)) return;
    if (asKeys(g, j, e, pm, q)) return;
    if (page() == CvPg)
    {
      if (e) focus = focus >= FCvVolts && focus < FCvRate ? focus + 1 : (int)FCvVolts;
      if (j) cvChange(focus, j);
      if (pm) cvAt = (cvAt + pm + cv::Outs) % cv::Outs, focus = FCvVolts;
      for (int i = 0; i < 4; i++)
      {
        acc[i] += q[i] * (i ? 0.2f : 0.5f);
        if (const int n = (int)acc[i]) acc[i] -= n, focus = FCvVolts + i, cvChange(focus, n);
      }
      return;
    }
    if (page() == Maps)
    {
      if (e) focus = focus == FMapRow ? FMapLo : focus == FMapLo ? FMapHi : FMapRow;
      if (j) mapChange(focus, j);
      if (pm) mapChange(FMapRow, pm);
      for (int i = 0; i < 2; i++)
      {
        acc[i] += q[i] * 0.5f;
        if (const int n = (int)acc[i]) acc[i] -= n, focus = FMapLo + i, mapChange(focus, n);
      }
      return;
    }
    if (e && page() == Proj)
      action(g, KLoad);
    if (e && page() == Lib)
      action(g, SLibNew);
    if (e && page() == Mix)
      focus = FNone;
    if (e && page() == Files)
      filePush(g);
    if (e && page() == Rec)
      action(g, SRec);
    if (e && page() == Trim)
      action(g, SPlay);
    if (e && page() == Tc)
      action(g, KDoIt);
    if (page() != Grid || !s.selection) ratchet = false;
    if (e && page() == Grid && ratchet)
      ratchet = false;
    else if (e && page() == Grid && focus != FNone)
      focus = FNone;                                 // la jog torna al cursore
    else if (e && page() == Grid)
      drawMode = !drawMode;
    else if (e && page() == Look)
      focus = focus == FLookPoint ? FLookTarget : FLookPoint;
    else if (e && page() == Fx)
      focus = focus == FFxStrip ? FFx : focus >= FFx && focus - FFx + 1 < fx::info(fxType()).params ? focus + 1 : (int)FFxStrip;
    else if (e && page() == Arp)
      focus = focus >= FArpMode && focus < FArpOctaves ? focus + 1 : (int)FArpMode;
    else if (e && page() == List)
      focus = focus >= FStepRow && focus < FStepChance ? focus + 1 : (int)FStepRow;
    else if (e && page() == Song)
      focus = focus == FSongPick ? FSongSeq : focus == FSongSeq ? FSongReps : FSongPick;
    else if (e && page() == Scale)
    {
      if (focus == FScaleList) scaleEnter(g);
      focus = FScaleList;
    }
    else if (e && page() == Auto)
      focus = focus == FLaneOf ? FLaneWho : focus == FLaneWho ? FLaneWhat : FLaneOf;
    else if (e && page() == Main)
      focus = focus == FTrack ? FType : focus == FType ? FProgram : FTrack;
    if (deleteKey.exchange(0))
      page() == Grid ? action(g, KDelete) : page() == List ? action(g, StDelete) : (void)0;
    if (int d = trackStep.exchange(0))
      g->setTrack(std::min(std::max(s.track + d, 0), seq::MaxTracks - 1));
    if (c && page() == Auto)
      action(g, c > 1 ? APaste : ACopy);
    if (c && page() == List)
      action(g, c > 1 ? StPaste : StCopy);
    if (c && page() == Grid)
      action(g, c > 1 ? KPaste : KCopy);
    if (j)
    {
      if (page() == Grid && focus == FNone)
      {
        if (shift && s.selection)
          g->moveSelection(j, 0);
        else if (ratchet)
          g->ratchet(j);
        else if (shift || s.playing)
          scroll(g, viewBar + j);
        else
        {
          // Il cursore che esce dalla pagina porta su quella dopo, o su quella prima
          g->moveCursor(j);
          g->state(s);
          if (s.bar < viewBar || s.bar >= viewBar + span())
            viewBar = s.bar / span() * span();
        }
      }
      else if (page() == Mix && focus == FNone)
        mixTurn(mixSel, j * (shift ? 0.002f : 0.01f));
      else if (focus >= FPar && focus < FMidi)
        sampleChange(g, focus, j, shift ? 0.2f : 1);
      else
        change(g, focus, j);
    }
    if (pm && page() == Trim && (trimPool || focus == FTrimName))
      change(g, FTrimName, pm);
    else if (pm && page() == Rec)
      change(g, recToPad ? (int)FRecPad : (int)FRecSource, pm);
    else if (pm && (page() == Prog || page() == Trim) && isBanked(s.program))
      selectPad(g, s.padSelected + pm);
    else if (pm && page() == Trim && isZones())
      stepZone(pm);
    else if (pm && page() == Files)
      change(g, FSample, pm * 8);
    else if (pm && page() == Mix)
    {
      // + e -: canale accanto
      int first = mixView * 8, col = mixSel == mix::Master ? 8 : mixSel - first;
      // Oltre l'ultimo canale della vista si passa a quella accanto; il master viene dopo l'ultima
      if (col < 8 && col + pm > 7 && mixView < mix::Channels / 8) mixView++, first += 8, col = -1;
      else if (col < 8 && col + pm < 0 && mixView > 0) mixView--, first -= 8, col = 8;
      col = std::min(std::max(col + (pm > 0 ? 1 : -1), 0), 8);
      mixSel = col == 8 ? (int)mix::Master : first + col;
      focus = FNone;
    }
    else if (pm && page() == Look)
      lookChange(FLookPoint, pm);
    else if (pm && page() == Fx)
      fxChange(FFxStrip, pm);
    else if (pm && page() == Song)
      songSelect(g, songPick + pm);
    else if (pm && page() == List)
      shift ? stepBar(g, pm) : stepGo(g, stepPick + pm, false), stepHear(g);
    else if (pm && page() == Scale)
      scaleMove(pm * 13);
    else if (pm && page() == Auto)
      curLane = std::min(std::max(curLane + pm, 0), 3);
    else if (pm)
    {
      if (page() == Grid && s.selection)
        g->moveSelection(0, pm), revealSelection();
      else if (s.rec && !s.playing && !s.counting)
        for (; pm; pm += pm > 0 ? -1 : 1)
          pm > 0 ? g->rest() : g->back();
      else if (isKeys())
        g->addOctave(pm), lowKey = -1;
      else
        g->addBpm(shift ? pm * 0.1 : pm);
    }
    // Lo stesso in verticale, una nota alla volta
    static uint32_t rowAt = 0;
    for (Finger &f : fingers)
    {
      const int rh = GH / rows(), tall = rh * rows();
      if (!f.on || f.kind != NoteDrag || !isKeys() || (f.y > GY + rh && f.y < GY + tall - rh) || abs(f.y - f.y0) < rh || SDL_GetTicks() - rowAt < 130) continue;
      rowAt = SDL_GetTicks();
      const int was = lowKey;
      lookAt(lowKey + (f.y <= GY + rh ? 1 : -1));
      if (lowKey != was) drag(g, f);
    }
    // Nota tenuta sul bordo: la griglia scorre
    for (Finger &f : fingers)
    {
      if (!f.on || f.kind != NoteDrag || (f.x > GX + 24 && f.x < GX + GW - 24))
        continue;
      if (SDL_GetTicks() - edgeAt < 450)
        break;
      edgeAt = SDL_GetTicks();
      int to = std::min(std::max(viewBar + (f.x <= GX + 24 ? -1 : 1), 0), std::max(0, s.bars - span()));
      if (to != viewBar && abs(f.x - f.x0) > 8)
      {
        viewBar = to;
        follow = false;
        viewFrom = g->barStart(viewBar);
        viewTo = std::max(viewFrom + 1, g->barStart(viewBar + span()));
        drag(g, f);
      }
      break;
    }
    // Q-Link: nella griglia regolano le note scelte, altrove restano sorgenti dell'ER-301
    static const float per[4] = {0.6f, 1.5f, 1.2f, 0.5f};
    for (int i = 0; i < 4; i++)
    {
      if (!q[i])
        continue;
      if (page() == Fx)
      {
        if (!fxChoose) fxTurn((std::max(focus - FFx, 0) / 4) * 4 + i, q[i] / (shift ? 2000.0f : 200.0f), i);
        continue;
      }
      if (page() == Arp)
      {
        acc[i] += q[i] * (i == 2 ? 0.25f : 0.12f);
        if (int n = (int)acc[i]) acc[i] -= n, arpChange(g, FArpMode + i, n);
        continue;
      }
      if (page() == List)
      {
        static const float speed[] = {0.12f, 0.12f, 0.5f, 0.4f};
        acc[i] += q[i] * speed[i];
        if (int n = (int)acc[i]) acc[i] -= n, stepChange(g, FStepTime + i, n);
        continue;
      }
      if (page() == Song)
      {
        static const int what[] = {FSongPick, FSongSeq, FSongReps, FSongMutes};
        acc[i] += q[i] * 0.12f;
        if (int n = (int)acc[i]) acc[i] -= n, songChange(g, what[i], n);
        continue;
      }
      if (page() == Scale)
      {
        static const int what[] = {FScaleList, FScaleRoot, FScaleFine, FScaleKeys};
        acc[i] += q[i] * (i == 0 ? 0.25f : 0.12f);
        if (int n = (int)acc[i]) acc[i] -= n, scaleChange(g, what[i], n);
        continue;
      }
      if (page() == Prog || page() == Trim)
        if (page() == Prog && isMidi(s.program))
        {
          acc[i] += q[i] * 0.12f;
          if (int n = (int)acc[i])
            if (acc[i] -= n, midiRow()[i]) midiChange(g, midiRow()[i], n);
        }
        else
          sampleKnob(g, i, q[i] * (shift ? 0.1f : 1));
      else if (page() == Mix)
      {
        // I quattro Q-Link comandano i quattro canali accanto a quello scelto
        int first = mixView * 8, four = mixSel == mix::Master ? 4 : (mixSel - first) / 4 * 4;
        mixTurn(first + four + i, q[i] / (shift ? 2000.0f : 200.0f));
      }
      else if (page() == Auto || (s.knobsAuto && page() != Grid && page() != Files && page() != Rec))
        laneMove(g, i, q[i] / (shift ? 2000.0f : 200.0f));
      else if (page() != Grid && page() != Files && page() != Rec)
      {
        if (s.automation == Groove::AutoWrite && s.playing && autoHints < 3 && SDL_GetTicks() - messageAt > 4000)
          autoHints++, say("Q1-Q4 ARE NOT RECORDED: SEE AUTO");
        g->turn(i, q[i] / (shift ? 2000.0f : 200.0f));
      }
      else
      {
        acc[i] += q[i] * per[i] * (shift ? 0.2f : 1);
        int n = (int)acc[i];
        acc[i] -= n;
        if (n)
          g->nudge(i, n), lane = i;
        if (!s.selection)
          say("SELECT SOME NOTES FIRST");
      }
    }
  }

  // ------------------------------------------------------------ touch

  int SeqScreen::span() const { return std::max(1, std::min(isAudio(s.program) && (page() == Grid || page() == Prog) ? audioSpans[audioZoom] : zooms[zoom], s.bars)); }
  void SeqScreen::scroll(Groove *g, int bar)
  {
    viewBar = std::min(std::max(bar, 0), std::max(0, s.bars - span()));
    follow = false;
    g->locate(g->barStart(viewBar));                 // suonando non ha effetto
  }

  // Trascinamento delle note scelte: a passi di T.C. in orizzontale, di riga in verticale
  void SeqScreen::drag(Groove *g, Finger &f)
  {
    int dt = tickAt(f.x) - f.lastTick, step = std::max(s.step, 1);
    int want = dt >= 0 ? (dt + step / 2) / step : -((-dt + step / 2) / step);
    int up = f.b || abs(f.y - f.y0) > 14 ? idAt(f.y) - f.lastId : 0;
    if (want == f.a && up == f.b)
      return;
    if (g->moveSelection(want - f.a, up - f.b, true))
      f.a = want, f.b = up, f.add = true;
    else if (want != f.a && g->moveSelection(want - f.a, 0, true))
      f.a = want, f.add = true;
    else if (up != f.b && g->moveSelection(0, up - f.b, true))
      f.b = up, f.add = true;
  }

  int SeqScreen::tickAt(int x) const { return viewFrom + (int)((int64_t)std::min(std::max(x - GX, 0), GW - 1) * (viewTo - viewFrom) / GW); }
  int SeqScreen::xOf(int t) const { return GX + (int)((int64_t)(t - viewFrom) * GW / (viewTo - viewFrom)); }
  void SeqScreen::reveal(int low, int high)
  {
    if (low < lowKey) lookAt(low);
    else if (high >= lowKey + rows()) lookAt(high - rows() + 1);
  }
  void SeqScreen::revealSelection()
  {
    Groove *g = od::GrooveTask::current();
    if (!isKeys() || lowKey < 0 || !g) return;
    static NoteView v[4096];
    const int n = g->notes(v, 4096, 0, 1 << 30);
    int low = 128, high = -1;
    for (int i = 0; i < n; i++) if (v[i].selected) low = std::min(low, v[i].id), high = std::max(high, v[i].id);
    if (high >= 0 && high - low < rows()) reveal(low, high);
  }
  void SeqScreen::keyMap(int y) { const int tall = GH / rows() * rows(); lookAt((GY + tall - y) * 128 / tall - rows() / 2); }
  int SeqScreen::idAt(int y) const
  {
    int rh = GH / rows(), row = std::min(std::max((GY + rh * rows() - 1 - y) / rh, 0), rows() - 1);
    return lowId() + row;
  }
  const NoteView *SeqScreen::noteAt(int t, int id) const
  {
    const NoteView *best = 0;
    for (const NoteView &n : notes)
      if (n.id == id && n.tick <= t && t < n.tick + std::max(n.dur, s.step * 9 / 10))
        best = &n;
    return best;
  }

  void SeqScreen::laneTouch(Groove *g, int x, int y)
  {
    if (lane == Groove::Shift)
      return;
    const NoteView *best = 0;
    int dist = 40;
    for (const NoteView &n : notes)
    {
      if (s.selection ? !n.selected : n.id != s.padSelected)
        continue;
      int d = abs(xOf(n.tick) + 6 - x);
      if (d < dist)
        dist = d, best = &n;
    }
    if (best)
      g->setField(best->tick, best->id, lane, (LY + LH - 6 - y) / (float)(LH - 12));
  }

  void SeqScreen::down(Live *live, int k, int x, int y)
  {
    Groove *g = od::GrooveTask::current();
    Finger &f = fingers[k];
    f.on = false;
    const Hit *h = 0;
    for (size_t i = hits.size(); i-- > 0 && !h;)
      if (x >= hits[i].r.x && x < hits[i].r.x + hits[i].r.w && y >= hits[i].r.y && y < hits[i].r.y + hits[i].r.h)
        h = &hits[i];
    if (!h || !g)
      return;
    if (midi::Hub::current() && midi::Hub::current()->learning && mapPick(g, *h)) return;      // con LEARN acceso un comando si sceglie, non si muove
    Finger n = {true, h->kind, h->a, h->b, x, y, x, y, -1, -1, h->kind != MixFader && h->kind != MixPan, 0};
    f = n;
    switch (h->kind)
    {
    case Tab: if (h->a == Menu) menu(); else setPage(h->a); break;
    case MenuTile:
      if (h->a >= 0)
        setPage(h->a);
      else
        setTheme((look + 1) % NThemes), themeChanged = true;
      break;
    case Answer: answer(g, h->a != 0); break;
    case ProjRow:
    {
      // Una cartella si apre al secondo tocco, come in SAMPLES
      int &pick = page() == Lib ? libPick : projPick;
      const bool again = pick == h->a && !fresh;      // appena entrati niente e' stato toccato: due tocchi, un livello
      pick = h->a, focus = FProj, fresh = false;
      if (again && page() == Lib && pick < (int)library.size() && !library[pick].kind) goTo(library[pick].path);
      else if (again && page() == Proj && pick < (int)projects.items.size() && projects.items[pick].folder) goTo(projects.items[pick].path);
      break;
    }
    case Field:
      if (focus == h->a || h->a == FCount || h->a == FFrom)
        change(g, h->a, x < h->r.x + h->r.w / 2 ? -1 : 1);
      focus = h->a;
      break;
    case Key: case Action: action(g, h->a); break;
    case Row: g->setTrack(h->a); focus = FTrack; break;
    case MuteBox: g->toggleMute(h->a); break;
    case SoloBox: g->toggleSolo(h->a); break;
    case Tile: tile(g, h->a); break;
    case Bank: g->setBank(h->a); break;
    case MidiPad: selectPad(g, h->a); focus = FMidiNote; break;
    case Curve: g->nextCurve(h->a); break;
    case PadBox: case Wave: case WaveMap: case FileRow: case KeyArea: { const Hit hh = *h; sampleDown(g, hh, f, x, y); break; }
    case LaneField: lane = h->a; break;
    case LaneArea: laneTouch(g, x, y); break;
    case AutoArea: autoTouch(g, f, x, y, 0); break;
    case AutoCard: curLane = h->a; break;
    case SongRow: focus = FSongPick, songSelect(g, h->a); break;
    case SongTile: songAdd(g, h->a); break;
    case PickTile: pickTo = h->a; break;
    case StepRow: stepTouch(g, h->a, h->b); break;
    case StepHead: focus = h->a < 0 ? (int)FStepRow : FStepTime + h->a; break;
    case StepBar: stepScroll(f, y); break;
    case KeyMap: keyMap(y); break;
    case ClipArea: audioTouch(g, f, x, y, 0); break;
    case BezCell: f.b = 0, bezDrag(g, f, x, true); break;
    case FogWave: fogDrag(g, f, x, y, true); break;
    case FxSlotHit: fxPick(h->a), fxScan(); break;
    case FxCurveHit: f.b = 0, fxTouch(f, x, y, true); break;
    case ScaleRowHit:
    {
      const bool again = scalePick == h->a;
      focus = FScaleList, scalePick = h->a;
      if (scalePick < (int)scaleShown.size() && (scaleRows[scaleShown[scalePick]].kind || again)) scaleEnter(g);
      break;
    }
    case AutoRow: autoFind(g, h->a & 0xFFFFF, h->a >> 20 ? (h->a >> 20) - 1 : s.lane); break;
    case AutoChip:
      if (shift)
      {
        // Dagli effetti e dal mixer: si apre il parametro scelto, nella sua traccia
        if (page() == Fx && !fxChoose && fxType() && focus >= FFx && focus < FFx + fx::info(fxType()).params) autoAsk(fxTarget(fxStrip, fxSlot, focus - FFx));
        else if (page() == Fx) autoAsk(MixTarget + fxStrip * MixValues);
        else if (page() == Mix) autoAsk(MixTarget + mixSel * MixValues + mixWhat(mixSel));
        setPage(Auto), autoArrive(g);
      }
      else g->setAutomation(s.automation == Groove::AutoRead ? Groove::AutoWrite : Groove::AutoRead);
      break;
    case LoopBtn: g->loopHere(true); break;
    case KeyChar: typed(g, h->a); break;
    case LabelArea:
      if (isKeys()) { g->pickNote(-1, idAt(y), true); g->audition(idAt(y), 0.8f); f.b = idAt(y); }
      else { g->audition(idAt(y), 0.8f); g->pickNote(-1, idAt(y), true); f.b = idAt(y); }
      break;
    case ErButton: live->button(h->a, h->b, true); break;
    case ErToggle: live->button(h->a, h->b, true); break;
    case GridArea:
    {
      // Secondo dito: zoom. Quello che il primo aveva appena fatto si annulla
      Finger *o = 0;
      for (Finger &q : fingers)
        if (&q != &f && q.on && (q.kind == GridArea || q.kind == NoteDrag || q.kind == GridPinch))
          o = &q;
      if (o)
      {
        g->state(s);
        if (o->kind == GridArea && drawMode && s.undo > gridUndo && abs(o->x - o->x0) < 30)
          g->undo();
        g->pickNote(-1, gridPad, true);
        f.kind = o->kind = GridPinch;
        box = {0, 0, 0, 0};
        pinch0 = std::max(60.0f, hypotf(o->x - x, o->y - y));
        gridZoom = zoom;
        pinchLow = lowKey, pinchMid = (o->y + y) / 2.0f;
        gridBar = viewBar + (std::min(std::max((o->x + x) / 2 - GX, 0), GW - 1) * span()) / GW;
        break;
      }
      gridUndo = s.undo;
      gridPad = s.padSelected;
      int t = tickAt(x), id = idAt(y);
      f.lastTick = t / std::max(s.step, 1);
      f.lastId = id;
      focus = FNone;
      if (drawMode)
      {
        f.add = g->tapNote(t, id);
      }
      else if (const NoteView *q = noteAt(t, id))
      {
        // Se e' gia' scelta si decide al rilascio: trascinando si sposta tutto il gruppo, toccando si toglie
        bool was = q->selected;
        if (!was)
          g->pickNote(t, id, shift || s.selection > 1);
        g->beginDrag();
        f.kind = NoteDrag;
        f.a = f.b = 0;
        f.lastTick = t;
        f.add = !was;                                // vero: al rilascio non c'e' altro da fare
        edgeAt = SDL_GetTicks();
      }
      else
        box = {x, y, 0, 0};
      break;
    }
    case Strip: focus = FNone; scroll(g, std::min((x - h->r.x) * s.bars / h->r.w, s.bars - 1) - span() / 2); break;
    case BarMap: barMap(x, y, f, true); break;
    case SigPick: sigNow = TimeSig(usualSig[h->a][0], usualSig[h->a][1]); focus = FNum; break;
    case MixPick: mixSel = h->a; focus = FNone; break;
    case MixView:
      mixView = h->a;
      mixSel = mixSel == mix::Master ? mixSel : mixView * 8 + mixSel % 8;
      focus = FNone;
      break;
    case MixMute: { mix::Mixer *m = od::MixerTask::current(); const bool off = !m->strip[h->a].muted(); if (!mixAuto(h->a, seq::MixMute, off)) m->strip[h->a].mute = off, m->dirty = true; mixSel = h->a; } break;
    case MixSolo: { mix::Mixer *m = od::MixerTask::current(); m->strip[h->a].solo = !m->strip[h->a].solo; m->dirty = true; mixSel = h->a; } break;
    case MixPre: { mix::Mixer *m = od::MixerTask::current(); std::atomic<bool> &pre = m->strip[h->a].pre[std::max(mixParam - 2, 0)]; pre = !pre; m->dirty = true; mixSel = h->a; focus = FNone; } break;
    case MixField:
    {
      bool again = focus == h->b && mixSel == h->a;
      mixSel = h->a;
      focus = h->b;
      if (again)
        mixChange(focus, x < h->r.x + h->r.w / 2 ? -1 : 1);
      break;
    }
    case MixFader: case MixPan:
    {
      mix::Mixer *m = od::MixerTask::current();
      float lo, back;
      std::atomic<float> *v = h->kind == MixPan ? &m->strip[h->a].pan : mixValue(h->a, lo, back);
      int id = h->a + (h->kind == MixPan ? 100 : 0);
      mixSel = h->a;
      focus = FNone;
      if (!v)
      {
        f.on = false;
        break;
      }
      if (mixTap == id && SDL_GetTicks() - mixTapAt < 350)    // due tocchi: valore di partenza
      {
        if (!mixAuto(h->a, h->kind == MixPan ? 1 : mixWhat(h->a), h->kind == MixPan ? 0.0f : back))
          *v = h->kind == MixPan ? 0.0f : back, m->dirty = true;
        mixTap = -1;
        f.on = false;
        break;
      }
      mixTap = id;
      mixTapAt = SDL_GetTicks();
      f.v0 = m->strip[h->a].now(h->kind == MixPan ? 1 : mixWhat(h->a));
      break;
    }
    }
  }

  void SeqScreen::move(int k, int x, int y)
  {
    Finger &f = fingers[k];
    Groove *g = od::GrooveTask::current();
    if (!f.on || !g)
      return;
    f.x = x;
    f.y = y;
    if (f.kind == GridPinch)
    {
      for (Finger &o : fingers)
        if (&o != &f && o.on && o.kind == GridPinch)
        {
          if (isKeys()) lookAt(pinchLow + (int)lrintf(((o.y + y) / 2.0f - pinchMid) / (GH / rows())));      // due dita su e giu': si scorrono le note
          const int n = std::min(std::max(gridZoom - (int)lrintf(log2f(hypotf(o.x - x, o.y - y) / pinch0) * 1.3f), 0), 3);
          if (n == zoom)
            break;
          zoom = n;
          viewBar = std::min(gridBar / span() * span(), std::max(0, s.bars - span()));
          follow = false;
          break;
        }
    }
    else if (f.kind >= PadBox)
      sampleMove(g, f, x, y);
    else if (f.kind == LaneArea)
      laneTouch(g, x, y);
    else if (f.kind == AutoArea)
      autoTouch(g, f, x, y, 1);
    else if (f.kind == ClipArea)
      audioTouch(g, f, x, y, 1);
    else if (f.kind == BezCell)
      bezDrag(g, f, x, false);
    else if (f.kind == FogWave)
      fogDrag(g, f, x, y, false);
    else if (f.kind == KeyMap)
      keyMap(y);
    else if (f.kind == LabelArea && isKeys())
    {
      // Trascinando la tastiera si scorre; la nota che si stava ascoltando si ferma
      if (f.lastTick < 0 && abs(y - f.y0) < 14) return;
      if (f.lastTick < 0) f.lastTick = lowKey, g->audition(f.b, 0);
      lookAt(f.lastTick + (y - f.y0) / (GH / rows()));
    }
    else if (f.kind == StepRow || f.kind == StepBar)
      stepScroll(f, y);
    else if (f.kind == NoteDrag)
      drag(g, f);
    else if (f.kind == FxCurveHit)
      fxTouch(f, x, y, false);
    else if (f.kind == BarMap)
      barMap(x, y, f, false);
    else if (f.kind == MixFader || f.kind == MixPan)
    {
      // Il valore parte da dov'era: toccare non lo fa saltare
      mix::Mixer *m = od::MixerTask::current();
      float lo = -1, back, k = shift ? 0.2f : 1;
      std::atomic<float> *v = f.kind == MixPan ? &m->strip[f.a].pan : mixValue(f.a, lo, back);
      int d = f.kind == MixPan ? x - f.x0 : f.y0 - y;
      if (!v || (!f.add && abs(d) < 4))
        return;
      f.add = true;
      float n = f.v0 + d * k * (1 - lo) / (f.kind == MixPan ? 134.0f : mixParam > 1 ? 258.0f : 300.0f);
      n = std::min(std::max(n, lo), 1.0f);
      if (lo < 0 && fabsf(n) < 0.03f)
        n = 0;
      if (!mixAuto(f.a, f.kind == MixPan ? 1 : mixWhat(f.a), n))
        *v = n, m->dirty = true;
      mixTap = -1;
    }
    else if (f.kind == Strip)
    {
      int bar = std::min(std::max(x - StripX, 0) * s.bars / StripW, s.bars - 1) - span() / 2;
      if (std::min(std::max(bar, 0), s.bars - span()) != viewBar)
        scroll(g, bar);
    }
    else if (f.kind == GridArea && drawMode)
    {
      // Trascinando si dipinge sulla stessa riga (o si cancella, se si e' partiti da una nota)
      int t = tickAt(x), c = t / std::max(s.step, 1);
      if (c == f.lastTick)
        return;
      f.lastTick = c;
      g->state(s);
      NoteView v[1024];
      int n = g->notes(v, 1024, viewFrom, viewTo);
      notes.assign(v, v + n);
      if ((noteAt(t, f.lastId) != 0) != f.add)
        g->tapNote(t, f.lastId);
    }
    else if (f.kind == GridArea)
    {
      box = {std::min(x, f.x0), std::min(y, f.y0), abs(x - f.x0), abs(y - f.y0)};
      if (box.w > 6 || box.h > 6)
        g->selectRect(tickAt(box.x), tickAt(box.x + box.w) + 1, idAt(box.y + box.h), idAt(box.y), false);
    }
  }

  void SeqScreen::up(Live *live, int k, int x, int y)
  {
    Finger &f = fingers[k];
    Groove *g = od::GrooveTask::current();
    if (!f.on || !g)
      return;
    f.on = false;
    if (f.kind >= PadBox)
      sampleUp(g, f, x, y);
    else if (f.kind == ErButton || f.kind == ErToggle)
      live->button(f.a, f.b, false);
    else if (f.kind == LoopBtn)
      g->loopHere(false);
    else if (f.kind == ClipArea)
      audioTouch(g, f, x, y, 2);
    else if (f.kind == AutoArea)
      autoTouch(g, f, x, y, 2);
    else if (f.kind == NoteDrag)
    {
      if (f.a || f.b)
        g->dropSelection();
      else if (!f.add)
        g->pickNote(f.lastTick, f.lastId, shift || s.selection > 1);
    }
    else if (f.kind == LabelArea)
      g->audition(f.b, 0);
    else if (f.kind == GridArea && !drawMode)
    {
      if (box.w <= 6 && box.h <= 6)
        g->deselect();
      box = {0, 0, 0, 0};
    }
  }

  // ------------------------------------------------------------ disegno

  void SeqScreen::fill(int x, int y, int ww, int h, uint32_t c)
  {
    canvas.fill(x, y, ww, h, c);
  }
  void SeqScreen::frame(int x, int y, int ww, int h, uint32_t c)
  {
    fill(x, y, ww, 2, c);
    fill(x, y + h - 2, ww, 2, c);
    fill(x, y, 2, h, c);
    fill(x + ww - 2, y, 2, h, c);
  }
  void SeqScreen::label(int x, int y, int size, uint32_t c, const char *t, int align, int maxW)
  {
    canvas.text(x, y, size, c, t, align, maxW);
  }
  void SeqScreen::hot(int x, int y, int ww, int h, int kind, int a, int b) { hits.push_back({{x, y, ww, h}, kind, a, b}); }

  void SeqScreen::field(int x, int y, int ww, int f, const char *name, const char *value, int size)
  {
    bool on = focus == f;
    fill(x, y, ww, 60, on ? Panel2 : Panel);
    if (on)
      frame(x, y, ww, 60, Amber);
    label(x + 10, y + 6, 14, on ? Amber : Dim, name);
    label(x + 10, y + 25 + (26 - size) / 2, size, Text, value, 0, ww - 16);
    hot(x, y, ww, 60, Field, f);
  }
  void SeqScreen::keys(const char *const *names, const bool *lit, const int *codes, int n)
  {
    for (int i = 0; i < n; i++)
    {
      int step = 1256 / n, x = 16 + i * step, ww = step - 8;
      if (!names[i])
        continue;
      fill(x, FY, ww, FH, lit[i] ? Amber : Panel2);
      const bool tight = strlen(names[i]) > 9 && ww < 136;
      label(x + ww / 2, FY + (tight ? 16 : 14), tight ? 18 : 21, lit[i] ? Ink : Text, names[i], 1);
      hot(x, FY, ww, FH, Key, codes[i]);
    }
  }

  void SeqScreen::button(int x, int y, int ww, int h, const char *t, int key, uint32_t c, bool lit)
  {
    fill(x, y, ww, h, lit ? Amber : c);
    label(x + ww / 2, y + h / 2 - 13, 21, lit || c == Green ? Ink : Text, t, 1, ww - 8);
    hot(x, y, ww, h, Action, key);
  }

  void SeqScreen::drawBar()
  {
    for (int i = 0; i < 7; i++)
    {
      int x = 16 + i * 79;
      bool on = tabs[i].page == page();
      fill(x, 6, 75, 42, on ? Amber : Panel);
      label(x + 37, 16, 17, on ? Ink : Text, tabs[i].n, 1);
      hot(x, 0, 79, TopH, Tab, tabs[i].page);
    }
    char t[80];
    uint32_t c = s.rec ? Red : s.playing ? Green : s.waiting && SDL_GetTicks() / 200 & 1 ? Amber : Panel;
    const char *what = s.waiting ? "WAIT" : s.counting ? "COUNT" : s.erase ? "ERASE" : s.rec && s.playing ? (s.rec == 1 ? "REC" : "OVERDUB") : s.rec ? (s.rec == 1 ? "STEP REC" : "STEP DUB") : s.songOn ? 0 : s.playing ? "PLAY" : "STOP";
    char inSong[24];
    if (!what) snprintf(inSong, sizeof inSong, s.songPlays ? "SONG %d" : "SONG", s.songStep + 1), what = inSong;
    fill(571, 6, 112, 42, c);
    label(627, 16, 17, c == Panel ? Dim : c == Green || c == Amber ? Ink : OnRed, what, 1);
    if (s.songOn) hot(569, 0, 116, TopH, Tab, Song);
    if (s.counting)
      snprintf(t, sizeof t, "- %d", s.counting);
    else
      snprintf(t, sizeof t, "%03d.%02d.%03d", s.pos.bar, s.pos.beat, s.pos.tick);
    fill(687, 6, 150, 42, Panel);
    label(762, 14, 23, s.counting ? Red : Text, t, 1);
    {
      static const char *modes[] = {"OFF", "READ", "WRITE"};
      const uint32_t k = s.automation == Groove::AutoWrite ? Red : page() == Auto ? Amber : Panel, ink = k == Red ? OnRed : k == Amber ? Ink : Text;
      fill(841, 6, 91, 42, k);
      label(886, 9, 11, k == Panel ? Dim : ink, "AUTOMATION", 1);
      label(886, 23, 18, s.automation || k != Panel ? ink : Line, modes[s.automation], 1);
      hot(839, 0, 95, TopH, AutoChip);
    }
    if (tape && page() != Rec && (tape->state() == smp::Recorder::Recording || tape->state() == smp::Recorder::Waiting))
    {
      // Si registra anche dalle altre pagine: si vede sempre, e toccando si torna li'
      const int sec = tape->frames() / 48000;
      snprintf(t, sizeof t, tape->state() == smp::Recorder::Waiting ? "AUDIO REC: WAITING" : "AUDIO REC  %d:%02d", sec / 60, sec % 60);
      fill(936, 6, 250, 42, Red);
      label(1061, 17, 16, OnRed, t, 1);
      hot(936, 0, 250, TopH, Tab, Rec);
    }
    else if (midi::Hub::current() && midi::Hub::current()->learning)
    {
      // LEARN si vede da ogni pagina; toccandolo si spegne
      const bool news = messageAt && SDL_GetTicks() - messageAt < 2500;
      Link q = {"", 0, 0, mapProgram, mapTarget, 0, 1};
      fill(936, 6, 250, 42, SDL_GetTicks() / 400 & 1 || news ? Amber : mix(Amber, Panel, 200));
      label(944, 10, 12, Ink, news ? "LEARN" : mapTarget < 0 ? "LEARN: TOUCH A CONTROL" : "LEARN: NOW MOVE THE KNOB FOR");
      label(944, 26, 14, Ink, news ? message : mapTarget < 0 ? "TOUCH HERE WHEN DONE" : mapName(q).c_str(), 0, 236);
      hot(936, 0, 250, TopH, Action, MpLearn);
    }
    else if (messageAt && SDL_GetTicks() - messageAt < 2500)
    {
      fill(936, 6, 250, 42, Amber);
      label(944, 18, 13, Ink, message, 0, 236);
    }
    else
    {
      const bool own = ownUndo() && kit, song = page() == Song, eff = page() == Fx, bz = page() == Prog && isSynth(s.program), fo = page() == Prog && isFogg(s.program), vo = page() == Prog && isCv(s.program), un = vo ? !cvUndo.empty() : fo ? !fogUndo.empty() : bz ? !bezUndo.empty() : eff ? !fxUndo.empty() : song ? !songUndo.empty() : own ? kit->undos() > 0 : s.undo > 0, re = vo ? !cvRedo.empty() : fo ? !fogRedo.empty() : bz ? !bezRedo.empty() : eff ? !fxRedo.empty() : song ? !songRedo.empty() : own ? kit->redos() > 0 : s.redo > 0;
      // Con gli STEMS al lavoro, o pronti e non ancora visti, UNDO e REDO si stringono e accanto c'e' a che punto sono
      const bool chip = page() != Stems && (stem || stemNews);
      const int uw = chip ? 74 : 122, rx = chip ? 1014 : 1062;
      fill(936, 6, uw, 42, un ? Panel2 : Panel);
      label(936 + uw / 2, 16, 17, un ? Text : Line, "UNDO", 1);
      hot(936, 0, uw + 2, TopH, Action, EUndo);
      fill(rx, 6, uw, 42, re ? Panel2 : Panel);
      label(rx + uw / 2, 16, 17, re ? Text : Line, "REDO", 1);
      hot(rx - 2, 0, uw + 4, TopH, Action, ERedo);
      if (chip)
      {
        const bool hold = stem && stemHeldLong();
        fill(1092, 6, 92, 42, stem ? Panel2 : Amber);
        if (stem) fill(1092, 44, (int)(92 * stemShown()), 4, hold ? Red : Amber), snprintf(t, sizeof t, "%d%%", (int)(stemShown() * 100));
        label(1138, 9, 11, stem ? Dim : Ink, "STEMS", 1);
        label(1138, 23, 17, stem ? hold ? Red : Text : Ink, !stem ? "READY" : hold ? "WAITING" : t, 1);
        hot(1090, 0, 96, TopH, Action, SmOpen);
      }
    }
  }

  void SeqScreen::drawMain(Groove *g)
  {
    char a[64], b[64];
    snprintf(a, sizeof a, "%02d %s", s.sequence + 1, s.seqName);
    if (s.pending >= 0 && (SDL_GetTicks() / 250 & 1))
      snprintf(a, sizeof a, "> %02d %s", s.pending + 1, s.pendingName);
    field(16, 62, 250, FSeq, s.pending >= 0 ? "SEQUENCE  (NEXT WAITING)" : "SEQUENCE", a);
    snprintf(a, sizeof a, "%.1f", s.bpm);
    field(274, 62, 150, FBpm, midi::Hub::current() && midi::Hub::current()->linked() ? ("BPM  LINK: " + std::to_string((int)midi::Hub::current()->peers)).c_str() : midi::Hub::current() && midi::Hub::current()->synced() ? "BPM  MIDI CLOCK" : s.bpmFromSeq ? "BPM  SEQ" : "BPM  MASTER", a);
    // Quante battute, in quale siamo, e il suo tempo
    for (int w = 0; w < 2; w++)
    {
      const int x0 = w ? 588 : 432, f = w ? FBarAt : FBars;
      snprintf(a, sizeof a, "%d", w ? s.bar + 1 : s.bars);
      field(x0, 62, 150, f, "", "");
      label(x0 + 75, 68, 13, focus == f ? Amber : Dim, w ? "AT BAR" : "BARS", 1);
      label(x0 + 75, 87, 26, Text, a, 1);
      for (int i = 0; i < 2; i++)
      {
        const int bx = x0 + (i ? 104 : 4);
        fill(bx, 68, 42, 48, focus == f ? Panel : Panel2);
        label(bx + 21, 77, 26, Text, w ? (i ? ">" : "<") : (i ? "+" : "-"), 1);
        hot(x0 + (i ? 98 : 0), 62, 52, 60, Action, w ? (i ? BGoNext : BGoPrev) : (i ? BPlus : BMinus));
      }
    }
    snprintf(a, sizeof a, "%d/%d", s.sig.num, s.sig.den);
    fill(744, 62, 96, 60, Panel);
    label(754, 68, 14, Dim, "TIME SIG");
    label(754, 87, 26, Text, a);
    hot(744, 62, 96, 60, Action, ESig);
    snprintf(a, sizeof a, "%d", s.loopA + 1);
    field(844, 62, 112, FLoopA, "LOOP FROM", a);
    snprintf(a, sizeof a, "%d", s.loopB + 1);
    field(960, 62, 96, FLoopB, "LOOP TO", a);
    fill(1064, 62, 200, 60, s.loop ? Green : Panel2);
    label(1164, 72, 20, s.loop ? Ink : Text, s.loop ? "LOOP ON" : "LOOP OFF", 1);
    label(1164, 98, 12, s.loop ? Ink : Dim, s.loop ? (s.loopFrom >= 0 ? "REPEATS THE BARS CHOSEN" : "REPEATS THE SEQUENCE") : "PLAYS ONCE, THEN STOPS", 1);
    hot(1064, 62, 200, 60, LoopBtn);

    snprintf(a, sizeof a, s.tcOff ? "OFF (%s)" : "%s", steps[s.stepIndex]);
    field(16, 130, 150, FTc, "TIMING CORRECT", a);
    snprintf(a, sizeof a, "%d%%", s.swing);
    field(174, 130, 110, FSwing, "SWING", a);
    fill(288, 130, 96, 60, Panel2);
    label(336, 138, 13, Dim, "SWING ON", 1);
    label(336, 156, 22, Text, s.swingGrid == G1_16 ? "1/16" : "1/8", 1);
    hot(288, 130, 96, 60, Action, ESwingGrid);
    static const char *clicks[] = {"OFF", "REC", "REC+PLAY"};
    field(392, 130, 160, FClick, "CLICK", clicks[s.clickMode]);
    field(560, 130, 110, FCount, "COUNT IN", s.countIn ? "ON" : "OFF");
    snprintf(a, sizeof a, "%d", s.octave);
    field(678, 130, 110, FOctave, "OCTAVE", a);
    struct { const char *n; bool on; int k; } st[] = {{s.bpmFromSeq ? "TEMPO: SEQ" : "TEMPO: MAS", s.bpmFromSeq, ETempo}, {"FULL LEVEL", s.full, KFull}, {"16 LEVELS", s.levels, KLevels}};
    for (int i = 0; i < 3; i++)
    {
      int x = 940 + i * 109;
      fill(x, 130, 106, 60, st[i].on ? Amber : Panel2);
      label(x + 53, 151, 14, st[i].on ? Ink : Text, st[i].n, 1, 102);
      hot(x, 130, 109, 60, Action, st[i].k);
    }
    fill(796, 130, 138, 60, isTuned ? Panel : Panel2);
    const bool own = isKeys() && scales.own(s.program);
    label(806, 136, 14, own ? Amber : Dim, own ? "SCALE: ONLY THIS" : "SCALE");
    label(806, 157, 19, own ? Amber : isKeys() ? Text : Dim, scales.of(s.program).scale.name.c_str(), 0, 122);
    hot(794, 130, 142, 60, Action, ScOpen);

    // Tracce
    const int Y = 222, H = 56, N = 9;
    label(24, 200, 14, Dim, "TR");
    label(76, 200, 14, Dim, "NAME");
    label(258, 200, 14, Dim, "TYPE");
    label(362, 200, 14, Dim, "PROGRAM");
    label(528, 200, 14, Dim, "EVENTS");
    label(1159, 200, 14, Dim, "MUTE", 1);
    label(1228, 200, 14, Dim, "SOLO", 1);
    if (s.track < firstRow)
      firstRow = s.track;
    if (s.track >= firstRow + N)
      firstRow = s.track - N + 1;
    uint32_t now = SDL_GetTicks();
    bool arpLit = false;
    int head = (int)((int64_t)s.tick * 576 / std::max(1, g->barStart(s.bars)));
    for (int i = 0; i < N && firstRow + i < MaxTracks; i++)
    {
      int t = firstRow + i, y = Y + i * H;
      TrackView v;
      g->trackView(t, v);
      if (s.trackHits[t] != seen[t])
        seen[t] = s.trackHits[t], flash[t] = now;
      bool on = t == s.track, silent = s.soloing ? !v.solo : v.muted;
      uint32_t kind = programColor(v.program);
      fill(16, y, 1248, H - 4, on ? Panel2 : Panel);
      fill(16, y, 6, H - 4, now - flash[t] < 90 ? Text : silent ? Line : kind);
      snprintf(a, sizeof a, "%02d", t + 1);
      label(32, y + 14, 22, on ? Amber : Text, a);
      label(76, y + 14, 22, silent ? Dim : Text, v.name, 0, 172);
      hot(16, y, 1100, H - 4, Row, t);
      if (on)
      {
        frame(252, y + 4, 96, H - 12, focus == FType ? Amber : Line);
        frame(352, y + 4, 164, H - 12, focus == FProgram ? Amber : Line);
        hot(250, y, 100, H - 4, Field, FType);
        hot(350, y, 168, H - 4, Field, FProgram);
      }
      label(260, y + 17, 16, kind, typeNames[typeOf(v.program)], 0, 84);
      label(362, y + 16, 18, kind, isSampler(v.program) || isAudio(v.program) || isSynth(v.program) || isFogg(v.program) || isCv(v.program) ? programLabel(v.program).c_str() : programName(v.program).c_str(), 0, v.arp ? 112 : 150);
      if (v.arp) label(510, y + 19, 13, Amber, "ARP", 2);
      if (on) arpLit = v.arp;
      for (int k = 0; k < 64; k++)
        if (v.map[k])
          fill(528 + k * 9, y + 6 + (255 - v.map[k]) * 30 / 255, 6, H - 16 - (255 - v.map[k]) * 30 / 255, silent ? Line : kind);
      if (s.playing || on)
        fill(528 + head, y + 2, 2, H - 8, s.playing ? Text : Line);
      fill(1130, y + 6, 58, H - 16, v.muted ? Red : Bg);
      label(1159, y + 15, 20, v.muted ? OnRed : Dim, "M", 1);
      hot(1124, y, 68, H - 4, MuteBox, t);
      fill(1199, y + 6, 58, H - 16, v.solo ? Green : Bg);
      label(1228, y + 15, 20, v.solo ? Ink : Dim, "S", 1);
      hot(1194, y, 70, H - 4, SoloBox, t);
    }
    const std::string autos = autoKey(g);
    const char *names[] = {"T.C.", "CLICK", "TR -", "TR +", "ARP", "SOLO", "LIST", autos.c_str()};
    bool lit[] = {s.tcOff, s.clickMode > 0, false, false, arpLit, false, false, false};
    static const int codes[] = {KTc, KClick, KTrackMinus, KTrackPlus, ArOpen, KSolo, StOpen, AOpen};
    keys(names, lit, codes, 8);
    label(1264, 726, 14, Dim, "Fravarti Tools", 2);
  }

  void SeqScreen::viewUpdate(Groove *g)
  {
    const int span = this->span();
    if (!s.playing)
      follow = true;
    else if (follow)
      viewBar = s.bar / span * span;
    viewBar = std::min(std::max(viewBar, 0), std::max(0, s.bars - span));
    viewFrom = g->barStart(viewBar);
    viewTo = std::max(viewFrom + 1, g->barStart(viewBar + span));
  }
  void SeqScreen::trackBox(int y0)
  {
    char a[64];
    fill(16, y0, 330, 48, Panel);
    const int at = laneView() ? ghost() : -1;
    label(26, y0 + 6, 13, at >= 0 ? Teal : programColor(s.program), at >= 0 ? "MIXER" : programLabel(s.program).c_str(), 0, 200);
    if (at >= 0) snprintf(a, sizeof a, "%s", fx::pointName(at).c_str());
    else snprintf(a, sizeof a, "%02d %s", s.track + 1, s.trackName);
    label(26, y0 + 20, 22, Text, a, 0, 200);
    fill(236, y0 + 5, 50, 38, Panel2);
    label(261, y0 + 10, 24, Text, "-", 1);
    hot(230, y0, 58, 48, Action, KTrackMinus);
    fill(291, y0 + 5, 50, 38, Panel2);
    label(316, y0 + 10, 24, Text, "+", 1);
    hot(288, y0, 58, 48, Action, KTrackPlus);
  }
  void SeqScreen::drawTime(Groove *g)
  {
    char a[64];
    const int span = this->span();
    // Tutta la sequenza: si tocca o si trascina per spostarsi
    fill(16, SY, 63, 30, viewBar > 0 ? Panel2 : Panel);
    label(47, SY + 3, 20, viewBar > 0 ? Text : Line, "<", 1);
    hot(16, SY - 2, 65, 34, Action, GPrev);
    bool more = viewBar + span < s.bars;
    fill(83, SY, 63, 30, more ? Panel2 : Panel);
    label(114, SY + 3, 20, more ? Text : Line, ">", 1);
    hot(81, SY - 2, 67, 34, Action, GNext);
    fill(StripX, SY, StripW, 30, Well);
    int total = std::max(1, g->barStart(s.bars)), va = (int)((int64_t)viewFrom * StripW / total), vb = (int)((int64_t)viewTo * StripW / total);
    fill(StripX + va, SY, vb - va, 30, Panel2);
    TrackView whole;
    g->trackView(s.track, whole);
    for (int i = 0; i < 64; i++)
      if (whole.map[i] && (page() != Auto || ghost() < 0))
        fill(StripX + i * StripW / 64, SY + 8, StripW / 64 - 3, 14, mix(isDrums() ? Teal : programColor(s.program), Well, 170));
    for (int b = 0; b < s.bars; b++)
    {
      int bx = StripX + (int)((int64_t)g->barStart(b) * StripW / total);
      fill(bx, SY, 1, 30, Beat);
      if (b % (s.bars <= 32 ? 1 : s.bars <= 128 ? 4 : s.bars <= 400 ? 16 : 64) == 0)
      {
        snprintf(a, sizeof a, "%d", b + 1);
        label(bx + 3, SY - 1, 11, Dim, a);
      }
    }
    fill(StripX + va, SY + 27, vb - va, 3, Amber);
    fill(StripX + (int)((int64_t)s.tick * StripW / total), SY, 2, 30, s.playing ? Text : Amber);
    hot(StripX, SY - 2, StripW, 34, Strip);
    fill(1024, SY, 66, 30, Panel2);
    label(1057, SY + 2, 22, Text, "-", 1);
    hot(1020, SY - 2, 72, 34, Action, BMinus);
    snprintf(a, sizeof a, s.bars == 1 ? "%d BAR" : "%d BARS", s.bars);
    fill(1094, SY, 100, 30, Panel);
    label(1144, SY + 5, 17, Text, a, 1);
    hot(1094, SY - 2, 100, 34, Action, EBars);
    fill(1198, SY, 66, 30, Panel2);
    label(1231, SY + 2, 22, Text, "+", 1);
    hot(1196, SY - 2, 72, 34, Action, BPlus);
  }

  void SeqScreen::drawGrid(Groove *g)
  {
    char a[64];
    int span = this->span();
    viewUpdate(g);
    // Traccia nuova: si inquadra la nota piu' grave; poi comanda l'ottava (tasti + e -)
    int which = s.sequence * 1000 + s.track;
    if (which != keyOf || lowKey < 0)
    {
      int low = lowKey < 0 ? -1 : g->lowestNote();
      lookAt(low < 0 ? s.firstKey + 16 * s.bank : isTuned ? std::max(low - 2, 0) : low / 12 * 12);
      keyOf = which;
      padBase = s.firstKey + 16 * s.bank, padSeen = s.padSelected;
    }
    if (isKeys())
    {
      // Cambiando ottava o banco si vedono le note che i pad suonano adesso; da fermi, anche l'ultima suonata
      const int base = s.firstKey + 16 * s.bank;
      if (base != padBase) reveal(std::min(base, 127), std::min(base + 15, 127));
      else if (s.padSelected != padSeen && !s.playing) reveal(s.padSelected, s.padSelected);
      padBase = base, padSeen = s.padSelected;
    }
    static NoteView v[1024];
    int n = g->notes(v, 1024, viewFrom, viewTo);
    notes.assign(v, v + n);

    // Riga in alto
    int y0 = 60;
    trackBox(y0);
    struct { int f; const char *n; std::string t; int ww; } fs[] = {{FTc, s.tcOff ? "T.C. OFF" : "T.C.", steps[s.stepIndex], 110}, {FSwing, "SWING", std::to_string(s.swing) + "%", 100}, {FZoom, "ZOOM", std::to_string(span) + (span > 1 ? " BARS" : " BAR"), 120}};
    int x = 354;
    for (auto &q : fs)
    {
      bool on = focus == q.f;
      fill(x, y0, q.ww, 48, on ? Panel2 : Panel);
      if (on)
        frame(x, y0, q.ww, 48, Amber);
      label(x + 8, y0 + 5, 12, on ? Amber : Dim, q.n);
      label(x + 8, y0 + 19, 21, Text, q.t.c_str());
      hot(x, y0, q.ww, 48, Field, q.f);
      x += q.ww + 6;
    }
    // Note scelte: valori
    const NoteView *one = 0;
    for (const NoteView &q : notes)
      if (q.selected && !one)
        one = &q;
    static const char *names[] = {"VEL", "DUR", "SHIFT", "PROB"};
    std::string vals[4] = {"-", "-", "-", "-"};
    if (one)
    {
      int bar = 0;
      while (bar + 1 < s.bars && g->barStart(bar + 1) <= one->tick)
        bar++;
      int in = (one->tick - g->barStart(bar)) % s.step;
      if (in > s.step / 2)
        in -= s.step;
      vals[0] = std::to_string((int)(one->vel * 127 + 0.5f));
      vals[1] = std::to_string(one->dur);
      vals[2] = (in > 0 ? "+" : "") + std::to_string(in);
      vals[3] = chanceName(one->chance);
    }
    for (int i = 0; i < 4; i++)
    {
      int xx = 712 + i * 110;
      fill(xx, y0, 104, 48, lane == i ? Panel2 : Panel);
      fill(xx, y0 + 45, 104, 3, lane == i ? Amber : Line);
      snprintf(a, sizeof a, "Q%d %s", i + 1, names[i]);
      label(xx + 8, y0 + 5, 12, Dim, a);
      label(xx + 8, y0 + 18, 22, one ? Text : Line, vals[i].c_str());
      hot(xx, y0, 104, 48, LaneField, i);
    }
    snprintf(a, sizeof a, "%d", s.selection);
    if (ratchet && s.selection)
    {
      snprintf(a, sizeof a, "%d", g->ratchet(0));
      fill(1152, y0, 112, 48, Amber);
      label(1160, y0 + 5, 12, Ink, "RATCHET");
      label(1160, y0 + 18, 22, Ink, a);
    }
    else
    {
      label(1158, y0 + 5, 12, Dim, "SELECTED");
      label(1158, y0 + 18, 22, s.selection ? Amber : Line, a);
    }

    drawTime(g);

    // Righe
    const int R = rows(), rh = GH / R, KW = isKeys() ? 94 : GX - 20;
    fill(16, GY, 1248, rh * R, Panel);
    for (int i = 0; i < R; i++)
    {
      int y = GY + (R - 1 - i) * rh, id = lowId() + i;
      bool on = id == s.padSelected, muted = !isKeys() && (s.padMute >> i & 1);
      uint32_t base = isKeys() ? (keyDark(id) ? RowB : RowA) : (i / 4 & 1 ? RowA : RowB);
      fill(GX, y, GW, rh - 1, on ? mix(Amber, base, 34) : base);
      fill(16, y, KW, rh - 1, on ? Amber : isKeys() ? (keyDark(id) ? KeyBlack : KeyWhite) : Panel2);
      if (isKeys())
        snprintf(a, sizeof a, "%s", isTuned ? keyName(id).c_str() : (noteNames[id % 12] + std::to_string(id / 12 - 1)).c_str());
      else if (isDrums())
      {
        const smp::Sample *q = kit ? kit->any(drumOf(), id) : 0;
        snprintf(a, sizeof a, "%s %s", padName(id).c_str(), muted ? "MUTE" : q ? q->name.c_str() : "");
      }
      else if (isMidiDrum(s.program))
      {
        const int m = midi::Hub::current()->slot(s.program - FirstMidi).note[id & 63];
        snprintf(a, sizeof a, "%s %s%d%s", padName(id).c_str(), noteNames[m % 12], m / 12 - 1, muted ? "  MUTE" : "");
      }
      else
        snprintf(a, sizeof a, "PAD %d%s", i + 1, muted ? "  M" : "");
      if (!isKeys() || isTuned || !keyDark(id) || on)
        label(26, y + (rh - 18) / 2 - 1, isKeys() || isBanked(s.program) ? 14 : 17, on ? Ink : muted ? Red : Text, a, 0, KW - 14);
    }
    hot(16, GY, KW, rh * R, LabelArea);
    if (isKeys())
    {
      // Tutte le 128 note: dove ce ne sono, quali si vedono, quali suonano i pad
      const int mx = 114, mw = 32, tall = rh * R;
      auto at = [&](int id) { return GY + tall - id * tall / 128; };
      int used[128];
      g->keysUsed(used);
      fill(mx, GY, mw, tall, Well);
      fill(mx, at(lowKey + R), mw, at(lowKey) - at(lowKey + R), Panel2);
      for (int id = 0; id < 128 && !isTuned; id += 12) fill(mx, at(id) - 1, mw, 1, Line);
      for (int id = 0; id < 128; id++) if (used[id]) fill(mx + 7, at(id + 1), mw - 9, 3, Violet);
      const int base = std::min(s.firstKey + 16 * s.bank, 127), top = std::min(base + 16, 128);
      fill(mx, at(top), 4, at(base) - at(top), Amber);
      frame(mx, at(lowKey + R), mw, at(lowKey) - at(lowKey + R), Text);
      hot(mx - 4, GY, mw + 8, tall, KeyMap);
    }
    for (int b = viewBar; b < viewBar + span; b++)
    {
      int t0 = g->barStart(b), t1 = g->barStart(b + 1), beat = g->signature(b).beatTicks();
      if ((int64_t)s.step * GW / (viewTo - viewFrom) >= 6)
        for (int t = t0; t < t1; t += s.step)
          fill(xOf(t), GY, 1, rh * R, Fine);
      for (int t = t0; t < t1; t += beat)
        fill(xOf(t), GY, 1, rh * R, Beat);
      fill(xOf(t0), GY, 2, rh * R, BarLine);
      // Il tempo si legge sulla prima battuta e dove cambia
      const TimeSig sg = g->signature(b), before = b ? g->signature(b - 1) : TimeSig(0, 0);
      snprintf(a, sizeof a, "%d", b + 1);
      label(xOf(t0) + 5, GY - 1, 12, Dim, a);
      if (sg.num != before.num || sg.den != before.den)
      {
        const int nx = xOf(t0) + 12 + 8 * (int)strlen(a);
        snprintf(a, sizeof a, "%d/%d", sg.num, sg.den);
        label(nx, GY - 1, 12, Amber, a);
      }
    }
    if (s.loopFrom >= 0)
    {
      int p = std::max(g->barStart(s.loopFrom), viewFrom), q = std::min(g->barStart(s.loopTo + 1), viewTo);
      if (q > p)
        fill(xOf(p), GY - 4, xOf(q) - xOf(p), 3, Green);
    }
    // Note: piu' chiare se piu' forti, piu' spente se poco probabili
    uint32_t kind = isKeys() ? Violet : Teal;
    for (const NoteView &q : notes)
    {
      int row = q.id - lowId();
      if (row < 0 || row >= R)
      {
        fill(std::max(xOf(q.tick), GX), row < 0 ? GY + rh * R - 3 : GY, 8, 3, kind);
        continue;
      }
      int xa = std::max(xOf(q.tick), GX), xb = std::min(xOf(q.tick + q.dur), GX + GW), y = GY + (R - 1 - row) * rh;
      const bool part = q.parts > 1;                 // parti di un ratchet: strette quanto serve, con uno spazio fra l'una e l'altra
      int ww = std::max(part ? xb - xa - 1 : xb - xa, part ? 2 : 6);
      uint32_t c = mix(q.selected ? Amber : kind, Fade, 110 + (int)(q.vel * 146));
      if (q.chance > 100)
        c = mix(c, Blue, 70);
      else if (q.chance < 100)
        c = mix(c, RowB, 70 + q.chance * 150 / 100);
      fill(xa, y + 1, ww, rh - 3, c);
      if (q.selected && (!part || ww > 8))
        frame(xa, y + 1, ww, rh - 3, Text);
      else if (q.selected)
        fill(xa, y + 1, ww, 2, Text), fill(xa, y + rh - 4, ww, 2, Text);
      if (q.chance != 100 && ww > 26)
        label(xa + 4, y + (rh - 15) / 2 - 1, 12, q.chance > 100 ? OnRed : Text, chanceName(q.chance).c_str(), 0, ww - 4);
    }
    if (box.w > 6 || box.h > 6)
      frame(box.x, box.y, box.w, box.h, Text);
    hot(GX, GY, GW, rh * R, GridArea);
    if (s.tick >= viewFrom && s.tick < viewTo)
      fill(xOf(s.tick), GY - 4, 3, rh * R + 6, s.playing ? Text : s.rec ? Red : Amber);

    // Corsia dei valori
    for (int i = 0; i < 4; i++)
    {
      fill(16, LY + i * 23, GX - 20, 21, lane == i ? Amber : Panel2);
      label(26, LY + i * 23 + 2, 14, lane == i ? Ink : Text, names[i]);
      hot(16, LY + i * 23, GX - 20, 23, LaneField, i);
    }
    fill(GX, LY, GW, LH, Well);
    fill(GX, LY + LH / 2, GW, 1, Line);
    bool some = false;
    for (const NoteView &q : notes)
    {
      if (s.selection ? !q.selected : q.id != s.padSelected)
        continue;
      some = true;
      int xx = xOf(q.tick);
      if (xx < GX)
        continue;
      int full = LH - 12, h = 0, y = LY + LH - 6;
      if (lane == 0)
        h = (int)(q.vel * full);
      else if (lane == 1)
        h = std::min(full, q.dur * full / (2 * s.step));
      else if (lane == 3)
        h = std::min(q.chance, 100) * full / 100;
      else
      {
        int bar = 0;
        while (bar + 1 < s.bars && g->barStart(bar + 1) <= q.tick)
          bar++;
        int in = (q.tick - g->barStart(bar)) % s.step;
        if (in > s.step / 2)
          in -= s.step;
        h = abs(in) * full / s.step;
        y = in >= 0 ? LY + LH / 2 : LY + LH / 2 + h;
      }
      uint32_t c = lane == 3 && q.chance > 100 ? Blue : q.selected ? Amber : kind;
      fill(xx + 1, y - h, q.parts > 1 ? std::min(std::max(xOf(q.tick + q.dur) - xx - 1, 2), 11) : 11, std::max(h, 2), c);
      if (lane == 3 && q.chance != 100)
        label(xx + 15, y - 18, 12, Dim, chanceName(q.chance).c_str());
    }
    if (!some)
      label(GX + 14, LY + 34, 15, Dim, "NO NOTES ON THIS ROW");
    hot(GX, LY, GW, LH, LaneArea);

    static const int codes[] = {KDraw, KCopy, KPaste, KDelete, KAll, KRatchet, KTcPage, KFreeze, StOpen, AOpen};
    const std::string autos = autoKey(g);
    const char *kn[] = {drawMode ? "DRAW" : "SELECT", "COPY", "PASTE", "DELETE", s.selection ? "DESELECT" : "SEL. ALL", "RATCHET", "T.C.", "FREEZE", "LIST", autos.c_str()};
    bool lit[] = {drawMode, false, false, false, false, ratchet && s.selection, false, false, false, false};
    keys(kn, lit, codes, 10);
  }

  void SeqScreen::drawTiles(Groove *g)
  {
    bool seqs = page() == Seqs;
    char a[64];
    if (seqs)
    {
      field(16, 62, 220, FWhen, "NEXT SEQ: WHEN", whens[s.when]);
      field(244, 62, 220, FFrom, "NEXT SEQ: FROM", s.from ? "SAME POSITION" : "START");
      fill(472, 62, 792, 60, Panel);
      snprintf(a, sizeof a, "%02d %s", s.sequence + 1, s.seqName);
      label(484, 68, 14, Dim, s.playing ? "PLAYING" : "SELECTED");
      label(484, 87, 24, Text, a, 0, 360);
      label(870, 68, 14, Dim, "NEXT");
      snprintf(a, sizeof a, "%02d %s", s.pending + 1, s.pendingName);
      label(870, 87, 24, s.pending >= 0 ? Amber : Line, s.pending >= 0 ? a : "-", 0, 380);
    }
    else
    {
      fill(16, 62, 1248, 60, Panel);
      static const char *modes[] = {"TRACK MUTE", "PAD MUTE", "ACTIVE TRACK", "TRACK SOLO"};
      label(28, 68, 14, Dim, "PADS CHOOSE");
      label(28, 87, 24, Text, modes[mutePick]);
      snprintf(a, sizeof a, "%02d %s", s.track + 1, s.trackName);
      label(420, 68, 14, Dim, "ACTIVE TRACK");
      label(420, 87, 24, Amber, a, 0, 400);
    }
    // Come i pad: 1 in basso a sinistra, 16 in alto a destra
    const int X = 16, Y = 132, TW = 270, TH = 148;
    uint32_t now = SDL_GetTicks();
    bool pads = !seqs && mutePick == 1;
    for (int i = 0; i < 16; i++)
    {
      int x = X + i % 4 * (TW + 8), y = Y + (3 - i / 4) * (TH + 4), id = s.bank * 16 + i;
      uint32_t c = Panel, t = Text;
      std::string name, info;
      if (seqs)
      {
        SeqView v;
        g->seqView(id, v);
        name = v.name;
        info = std::to_string(v.bars) + (v.bars > 1 ? " BARS" : " BAR");
        c = id == s.sequence ? Green : id == s.pending ? (now / 200 & 1 ? Amber : Panel2) : v.used ? Panel2 : Panel;
        t = c == Green || c == Amber ? Ink : v.used ? Text : Dim;
      }
      else if (pads)
      {
        name = isBanked(s.program) ? padName(id) : "Pad " + std::to_string(i + 1);
        if (const smp::Sample *q = isDrums() && kit ? kit->any(drumOf(), id) : 0)
          name = q->name;
        bool m = s.padMute >> i & 1;
        info = m ? "MUTE" : "";
        c = m ? Red : s.hasNotes >> i & 1 ? Panel2 : Panel;
        t = m ? OnRed : Text;
      }
      else
      {
        TrackView v;
        g->trackView(id, v);
        name = v.name;
        info = programName(v.program) + (v.solo ? "   SOLO" : v.muted ? "   MUTE" : "");
        bool silent = s.soloing ? !v.solo : v.muted;
        c = silent ? Red : v.solo ? Green : v.notes ? Panel2 : Panel;
        t = c == Green ? Ink : silent ? OnRed : v.notes ? Text : Dim;
        if (s.trackHits[id] != seen[id])
          seen[id] = s.trackHits[id], flash[id] = now;
      }
      fill(x, y, TW, TH, c);
      if (!seqs && !pads && id == s.track)
        frame(x, y, TW, TH, Amber);
      if (!seqs && !pads && now - flash[id] < 90)
        fill(x, y, TW, 8, Text);
      snprintf(a, sizeof a, "%02d", (pads && !isBanked(s.program) ? 0 : s.bank * 16) + i + 1);
      label(x + 14, y + 14, 26, t, a);
      label(x + 14, y + 58, 22, t, name.c_str(), 0, TW - 24);
      label(x + 14, y + 108, 16, t == Ink ? Ink : c == Red ? OnRed : Dim, info.c_str());
      hot(x, y, TW, TH, Tile, i);
    }
    // Banchi
    for (int i = 0; i < 4 && (!pads || isBanked(s.program)); i++)
    {
      int y = Y + i * (TH + 4);
      fill(1136, y, 128, TH, i == s.bank ? Amber : Panel);
      snprintf(a, sizeof a, "%c", 'A' + i);
      label(1200, y + 38, 34, i == s.bank ? Ink : Text, a, 1);
      snprintf(a, sizeof a, "%d-%d", i * 16 + 1, i * 16 + 16);
      label(1200, y + 86, 17, i == s.bank ? Ink : Dim, a, 1);
      hot(1136, y, 128, TH, Bank, i);
    }
    if (seqs)
    {
      static const char *n[] = {"SUDDEN", "HOLD", "CANCEL NEXT", "SONG", 0, "FREEZE"};
      bool lit[] = {false, s.hold, false, s.songOn, false, false};
      static const int codes[] = {KSudden, KHold, KCancelNext, SgOpen, 0, KFreeze};
      keys(n, lit, codes);
    }
    else
    {
      static const char *n[] = {"ALL MUTE", "CLEAR", "PAD MUTE", "ACT. TRACK", "UNSOLO", "SOLO"};
      bool lit[] = {false, false, mutePick == 1, mutePick == 2, false, mutePick == 3};
      static const int codes[] = {KAllMute, KClear, KPadMute, KActTrack, KUnsolo, KSoloMode};
      keys(n, lit, codes);
    }
  }

  void SeqScreen::drawEdit(Groove *g)
  {
    char a[80];
    auto btn = [&](int x, int y, int ww, const char *t, int k, uint32_t c = Panel2) {
      fill(x, y, ww, 76, c);
      label(x + ww / 2, y + 26, 21, Text, t, 1);
      hot(x, y, ww, 76, Action, k);
    };
    snprintf(a, sizeof a, "SEQUENCE %02d  %s", s.sequence + 1, s.seqName);
    label(24, 70, 24, Green, a);
    snprintf(a, sizeof a, "TRACK %02d  %s", s.track + 1, s.trackName);
    label(664, 70, 24, programColor(s.program), a);
    const int L = 16, R = 656, W = 296, G = 8;
    SeqView v;
    TrackView tv;
    g->seqView(dstSeq, v);
    g->trackView(dstTrack, tv);
    btn(L, 112, W, "RENAME", ERenameSeq);
    btn(L + W + G, 112, W, "CLEAR", EClearSeq, Danger);
    btn(L, 196, W, "COPY TO", ECopySeq);
    snprintf(a, sizeof a, "%02d %s", dstSeq + 1, v.name);
    field(L + W + G, 196 + 8, W, FDstSeq, v.used ? "DESTINATION (IN USE)" : "DESTINATION", a);
    btn(L, 280, W, "DOUBLE LENGTH", EDouble);
    btn(L + W + G, 280, W, "FREEZE LAST PASS", EFreeze);
    btn(L, 364, W, "BARS:  COPY, INSERT...", EBars);
    btn(L + W + G, 364, W, "EXPORT WAV", ExSequence);

    btn(R, 112, W, "RENAME", ERenameTrack);
    btn(R + W + G, 112, W, "CLEAR", EClearTrack, Danger);
    btn(R, 196, W, "COPY TO", ECopyTrack);
    snprintf(a, sizeof a, "%02d %s", dstTrack + 1, tv.name);
    field(R + W + G, 196 + 8, W, FDstTrack, tv.notes ? "DESTINATION (IN USE)" : "DESTINATION", a);
    btn(R, 280, 144, isKeys() ? "NOTES -" : "PADS -", EDown);
    btn(R + 152, 280, 144, isKeys() ? "NOTES +" : "PADS +", EUp);
    snprintf(a, sizeof a, "%d", amount);
    field(R + W + G, 280 + 8, W, FAmount, isKeys() ? "TRANSPOSE BY SEMITONES" : "MOVE BY PADS", a);
    btn(R, 364, W * 2 + G, "TIMING CORRECT:  QUANTIZE, SWING, SHIFT", EQuant);
    label(24, 470, 16, Dim, "Every action can be undone.");
    label(24, 496, 16, Dim, "FREEZE keeps exactly the notes heard in the last pass and writes them to the sequence you choose.");
    label(24, 522, 16, Dim, "Tap a field to choose it, then turn the jog wheel. Tapping it again on the left or right half changes it by one.");
  }

  // ---- mixer
  static const char *mixIns[] = {"NONE", "ER OUT 1", "ER OUT 2", "ER OUT 3", "ER OUT 4", "ER 1+2", "ER 3+4", "IN L", "IN R", "IN L+R"};
  static const char *mixOuts[] = {"OFF", "MASTER", "SUB 1", "SUB 2", "SUB 3", "SUB 4", "OUT 1/2", "OUT 3/4", "OUT 5/6", "OUT 7/8"};

  std::atomic<float> *SeqScreen::mixValue(int i, float &lo, float &back) const
  {
    mix::Strip &p = od::MixerTask::current()->strip[i];
    lo = mixParam == 1 ? -1 : 0;
    // Ritorni, submix e master non hanno mandate: nelle viste SEND il loro fader resta il livello
    const bool level = mixParam == 0 || (mixParam > 1 && i >= mix::Channels);
    back = level ? mix::Mixer::Unity : 0;
    if (level)
      return &p.level;
    if (mixParam == 1)
      return &p.pan;
    return &p.send[mixParam - 2];
  }
  void SeqScreen::mixTurn(int i, float d)
  {
    float lo, back;
    std::atomic<float> *v = mixValue(i, lo, back);
    if (!v)
      return;
    const float was = mixNow(i);
    float n = was + d * (1 - lo);
    // Una tacca leggera sul valore di partenza: 0 dB e centro si ritrovano facilmente
    if ((mixParam < 2 || i >= mix::Channels) && (was - back) * (n - back) < 0)
      n = back;
    n = std::min(std::max(n, lo), 1.0f);
    if (!mixAuto(i, mixWhat(i), n))
      *v = n, od::MixerTask::current()->dirty = true;
  }
  void SeqScreen::mixChange(int f, int d)
  {
    mix::Mixer *m = od::MixerTask::current();
    mix::Strip &p = m->strip[mixSel];
    if (f == FMixIn && mixSel < mix::Channels)
      p.input = std::min(std::max(p.input + d, 0), mix::NInputs - 1);
    else if (f == FMixOut)
    {
      int o = p.output + d;
      while (o >= 0 && o < mix::NOutputs && !mix::Mixer::allowed(mixSel, o))
        o += d;
      if (mix::Mixer::allowed(mixSel, o) && (o < mix::Out12 || d < 0 || (o - mix::Out12) * 2 < LiveAudio_outs()))
        p.output = o;
    }
    m->dirty = true;
  }
  std::string SeqScreen::mixText(int i) const
  {
    char a[24];
    float lo, back;
    std::atomic<float> *v = mixValue(i, lo, back);
    if (!v)
      return "-";
    float x = mixNow(i);
    if (mixParam == 1)
    {
      int p = (int)lrintf(x * 100);
      snprintf(a, sizeof a, p < 0 ? "L %d" : p ? "R %d" : "C", abs(p));
    }
    else if (mix::Mixer::gain(x) == 0)
      snprintf(a, sizeof a, "OFF");
    else if (fabsf(mix::Mixer::dB(x)) < 0.05f)
      snprintf(a, sizeof a, "0 dB");
    else
      snprintf(a, sizeof a, "%+.1f", mix::Mixer::dB(x));
    return a;
  }
  // Posizione sul fader di un'ampiezza, per i livelli
  static float faderOf(float g)
  {
    if (g < 0.0001f)
      return 0;
    float d = 20 * log10f(g), a = 0, b = 1;
    for (int i = 0; i < 9; i++)
      (mix::Mixer::dB((a + b) / 2) < d ? a : b) = (a + b) / 2;
    return a;
  }

  void SeqScreen::drawMix()
  {
    mix::Mixer *m = od::MixerTask::current();
    if (!m)
      return;
    char a[96];
    static const int Views = mix::Channels / 8 + 1;
    bool soloing = false;
    for (int i = 0; i < mix::Channels; i++)
      soloing |= m->strip[i].solo;
    for (int i = 0; i < Views; i++)
    {
      // Un segno dove c'e' qualcosa: con 64 canali si trova subito cio' che si usa
      bool any = i == Views - 1, solo = false;
      for (int k = 0; k < 8 && i < Views - 1; k++)
        any |= m->strip[i * 8 + k].input != mix::NoInput || fed(i * 8 + k), solo |= m->strip[i * 8 + k].solo;
      const int x = 16 + i * 82, ww = i == Views - 1 ? 134 : 78;
      snprintf(a, sizeof a, i == Views - 1 ? "RET / SUB" : "%d-%d", i * 8 + 1, i * 8 + 8);
      fill(x, 60, ww, 38, i == mixView ? Amber : any ? Panel2 : Panel);
      label(x + ww / 2, 69, 17, i == mixView ? Ink : any ? Text : Dim, a, 1);
      if (any && i < Views - 1)
        fill(x, 95, ww, 3, solo ? Green : i == mixView ? Ink : Teal);
      hot(x - 2, 58, ww + 4, 42, MixView, i);
    }
    static const char *params[] = {"LEVEL", "PAN", "SEND A", "SEND B", "SEND C", "SEND D"};
    snprintf(a, sizeof a, soloing ? "SOLO IS ON: THE OTHERS ARE SILENT" : "FADERS AND Q-LINKS:  %s", params[mixView == Views - 1 && mixParam > 1 ? 0 : mixParam]);
    fill(812, 60, 452, 38, soloing ? Red : Panel);
    label(824, 69, 17, soloing ? OnRed : Dim, a);
    snprintf(a, sizeof a, "LOAD %d%%", Audio_loadNow());
    label(1254, 71, 14, soloing ? OnRed : Audio_loadNow() > 65 ? Red : Dim, a, 2);

    const int W = 134, FYT = 330, FH = mixParam > 1 ? 258 : 300, first = mixView * 8, four = mixSel == mix::Master ? 4 : (mixSel - first) / 4 * 4;
    for (int c = 0; c < 9; c++)
    {
      int i = c == 8 ? (int)mix::Master : first + c, x = c == 8 ? 1130 : 16 + c * 138;
      mix::Strip &p = m->strip[i];
      const bool sel = i == mixSel, ret = i >= mix::FirstReturn && i < mix::FirstSub, chan = i < mix::Channels, sub = i >= mix::FirstSub && i < mix::Master;
      const bool drum = chan && fed(i), unused = chan && p.input == mix::NoInput && !drum, silent = p.muted() || (soloing && chan && !p.solo);
      fill(x, 104, W, 630, sel ? Panel2 : Panel);
      hot(x, 104, W, 630, MixPick, i);
      if (c < 8 && c >= four && c < four + 4)
        fill(x, 104, W, 3, Amber);                        // comandato dai Q-Link
      if (chan)
        snprintf(a, sizeof a, "%d", i + 1);
      else if (ret)
        snprintf(a, sizeof a, "RETURN %c", 'A' + i - mix::FirstReturn);
      else if (sub)
        snprintf(a, sizeof a, "SUBMIX %d", i - mix::FirstSub + 1);
      else
        snprintf(a, sizeof a, "MASTER");
      label(x + W / 2, 110, 18, sel ? Amber : unused ? Dim : Text, a, 1);
      // Gli effetti di questo punto; il canale scelto, ritoccato in alto, apre la pagina
      for (int k = 0; k < fx::Slots; k++)
        if (m->rack[i].slot[k].type)
          fill(x + W / 2 - 19 + k * 10, 129, 8, 5, m->rack[i].slot[k].on ? Amber : Line);
      if (sel) hot(x, 104, W, 30, Action, FxOpen);

      auto pick = [&](int y, int f, const char *name, const char *value) {
        bool on = sel && focus == f;
        fill(x + 4, y, W - 8, 40, Well);
        if (on)
          frame(x + 4, y, W - 8, 40, Amber);
        label(x + 10, y + 3, 11, on ? Amber : Dim, name);
        label(x + 10, y + 16, 18, unused ? Dim : Text, value, 0, W - 20);
        hot(x, y - 1, W, 42, MixField, i, f);
      };
      if (chan)
      {
        // Il canale porta il nome del program che ci suona
        int more = 0;
        const int who = drum && kit ? kit->feeder(i) : -1;
        const std::string name = drum ? feederName(i, &more) + (more ? " +" + std::to_string(more) : "") : "";
        const std::string top = !drum ? "INPUT" : p.input != mix::NoInput ? std::string("+ ") + mixIns[p.input] : who < 0 ? (audioAt(i) >= 0 ? "AUDIO" : synthAt(i) >= 0 ? "BEZIER" : "FOGG") : who >= smp::Drums ? "KEYS" : "DRUM";
        pick(136, FMixIn, top.c_str(), !drum ? mixIns[p.input] : name.c_str());
      }
      else if (ret)
      {
        // Il ritorno e' il suo bus: niente da scegliere, si vede solo chi ci manda il segnale
        const int k = i - mix::FirstReturn;
        std::string who;
        for (int j = 0; j < mix::Channels; j++)
          if ((m->strip[j].input != mix::NoInput || fed(j)) && mix::Mixer::gain(m->strip[j].send[k]) > 0)
            who += (who.empty() ? "" : " ") + std::to_string(j + 1);
        snprintf(a, sizeof a, "SEND %c FROM", 'A' + k);
        label(x + 10, 139, 11, Dim, a);
        label(x + 10, 152, 18, who.empty() ? Dim : Text, who.empty() ? "NO CHANNEL" : ("CH " + who).c_str(), 0, W - 14);
      }
      pick(180, FMixOut, "OUTPUT", mixOuts[p.output]);

      // Pan
      float pan = p.now(1);
      int mid = x + W / 2, at = mid + (int)(pan * (W / 2 - 12));
      fill(x + 6, 234, W - 12, 8, Well);
      fill(std::min(mid, at), 234, abs(at - mid), 8, unused ? Line : Teal);
      fill(mid, 230, 1, 16, Line);
      fill(at - 3, 228, 6, 20, unused ? Line : Text);
      hot(x, 224, W, 30, MixPan, i);

      if (chan)
        for (int k = 0; k < 4; k++)
        {
          int y = 258 + k * 16;
          float v = p.now(2 + k);
          snprintf(a, sizeof a, "%c", 'A' + k);
          label(x + 8, y - 2, 12, mixParam == k + 2 ? Amber : Dim, a);
          fill(x + 24, y + 2, W - 32, 8, Well);
          fill(x + 24, y + 2, (int)((W - 32) * v), 8, mixParam == k + 2 ? Amber : Dim);
          hot(x, y, W, 16, Action, MParam + 2 + k);
        }

      // Fader: mostra il comando scelto in basso, i livelli sono sempre quelli veri
      float lo, back;
      std::atomic<float> *v = mixValue(i, lo, back);
      int fx = x + 40;
      fill(fx - 3, FYT, 6, FH, Well);
      if (v)
      {
        float q = (mixNow(i) - lo) / (1 - lo), zero = (back - lo) / (1 - lo);
        int y = FYT + FH - (int)(q * FH), yz = FYT + FH - (int)(zero * FH);
        fill(fx - 24, yz, 48, 1, Line);
        uint32_t col = unused || silent ? Line : mixParam > 1 && chan ? Amber : Dim;
        if (mixParam == 1)
          fill(fx - 3, std::min(y, yz), 6, abs(y - yz), col);
        else
          fill(fx - 3, y, 6, FYT + FH - y, col);
        fill(fx - 24, y - 10, 48, 20, unused ? Line : sel ? Amber : Green);
        fill(fx - 24, y - 1, 48, 2, p.over[mixWhat(i)] > mix::Strip::Free ? Red : Ink);
        if (p.over[mixWhat(i)] > mix::Strip::Free)
          fill(fx + 25, y - 5, 10, 10, Red);          // lo muove un'automazione
      }
      for (int s = 0; s < 2; s++)
      {
        float now = (s ? p.peakR : p.peakL).exchange(0);
        meter[i][s] = std::max(now, meter[i][s] * 0.86f);
        int mx = x + 84 + s * 16, h = (int)(faderOf(meter[i][s]) * FH), unity = (int)(mix::Mixer::Unity * FH);
        fill(mx, FYT, 12, FH, Well);
        fill(mx, FYT + FH - std::min(h, unity), 12, std::min(h, unity), Teal);
        if (h > unity)
          fill(mx, FYT + FH - h, 12, h - unity, Red);
      }
      hot(x, FYT - 6, W, FH + 12, MixFader, i);
      if (chan && mixParam > 1)
      {
        // Nelle viste SEND: da dove parte la mandata di questo canale
        const bool pre = p.pre[mixParam - 2];
        fill(x + 4, 620, W - 8, 38, pre ? Amber : Well);
        label(x + W / 2, 630, 17, pre ? Ink : unused ? Dim : Text, pre ? "PRE" : "POST", 1);
        hot(x, 616, W, 46, MixPre, i);
      }
      label(x + W / 2, FYT + FH + 11, 17, v && !unused ? Text : Dim, mixText(i).c_str(), 1);

      int bw = chan ? 61 : 126;
      fill(x + 4, 664, bw, 64, p.muted() ? Red : Well);
      label(x + 4 + bw / 2, 684, 22, p.muted() ? OnRed : Dim, chan ? "M" : "MUTE", 1);
      hot(x, 662, chan ? 66 : W, 70, MixMute, i);
      if (chan)
      {
        fill(x + 69, 664, 61, 64, p.solo ? Green : Well);
        label(x + 99, 684, 22, p.solo ? Ink : Dim, "S", 1);
        hot(x + 66, 662, 68, 70, MixSolo, i);
      }
    }
    bool lit[8] = {false};
    int codes[8];
    const char *names[8];
    for (int i = 0; i < 6; i++)
      lit[i] = i == mixParam, codes[i] = MParam + i, names[i] = params[i];
    names[6] = "EFFECTS", codes[6] = FxOpen, names[7] = "ANALYZE", codes[7] = LkOpen;
    keys(names, lit, codes, 8);
  }

  // ---- battute
  static const int BX = 16, BY = 104, BW = 1248, BH = 60;
  int SeqScreen::barAtPoint(int x, int y) const
  {
    int cols = s.bars <= 16 ? 16 : 32, row = std::min(std::max((y - BY) / BH, 0), 3);
    return std::min(barPage * 128 + row * cols + std::min(std::max((x - BX) * cols / BW, 0), cols - 1), s.bars - 1);
  }
  // Si tocca la prima battuta e si trascina fino all'ultima; con AFTER BAR scelto si tocca il punto
  void SeqScreen::barMap(int x, int y, Finger &f, bool first)
  {
    int b = barAtPoint(x, y);
    if (focus == FAfter)
    {
      int cols = s.bars <= 16 ? 16 : 32, w = BW / cols;
      after = b + ((x - BX) % w > w / 2 ? 1 : 0);
      return;
    }
    if (first)
      f.a = b;
    cFrom = std::min(f.a, b);
    cTo = std::max(f.a, b);
    after = cTo + 1;                                 // di partenza la copia va subito dopo
  }
  void SeqScreen::drawBars(Groove *g)
  {
    char a[96];
    cTo = std::min(cTo, s.bars - 1);
    cFrom = std::min(cFrom, cTo);
    after = std::min(after, s.bars);
    snprintf(a, sizeof a, "SEQUENCE %02d  %s     %d BAR%s, ALL TRACKS", s.sequence + 1, s.seqName, s.bars, s.bars == 1 ? "" : "S");
    label(24, 68, 20, Text, a);
    static int count[MaxBars];
    barPage = std::min(barPage, (s.bars - 1) / 128);
    const int lo = barPage * 128, hi = std::min(s.bars, lo + 128);
    if (s.bars > 128)
    {
      snprintf(a, sizeof a, "BARS %d-%d", lo + 1, hi);
      button(960, 58, 60, 40, "<", BPrev, Panel2), button(1204, 58, 60, 40, ">", BNext, Panel2);
      label(1112, 68, 20, Text, a, 1);
    }
    int top = 1, cols = s.bars <= 16 ? 16 : 32, w = BW / cols;
    g->barNotes(count, s.bars);
    for (int i = 0; i < s.bars; i++)
      top = std::max(top, count[i]);
    for (int i = lo; i < hi; i++)
    {
      int x = BX + i % cols * w, y = BY + (i - lo) / cols * BH;
      bool in = i >= cFrom && i <= cTo;
      fill(x + 1, y, w - 2, BH - 6, in ? mix(Amber, Panel, 90) : Panel);
      if (count[i])
        fill(x + 5, y + 46 - (4 + count[i] * 20 / top), w - 10, 4 + count[i] * 20 / top, in ? Amber : Dim);
      // Il tempo di ogni battuta; quando sono tante, dove cambia
      const TimeSig sg = g->signature(i), before = i ? g->signature(i - 1) : TimeSig(0, 0);
      const bool news = sg.num != before.num || sg.den != before.den;
      snprintf(a, sizeof a, "%d", i + 1);
      if (cols == 16) label(x + 6, y + 2, 13, in ? Text : Dim, a);
      else if (!news) label(x + w / 2, y + 2, 13, in ? Text : Dim, a, 1);
      if (cols == 16 || news)
      {
        snprintf(a, sizeof a, "%d/%d", sg.num, sg.den);
        if (cols == 16) label(x + w - 8 - 9 * (int)strlen(a), y + 2, 15, in ? Text : news ? Amber : Dim, a);
        else label(x + w / 2, y + 2, 13, in ? Text : Amber, a, 1);
      }
      if (i == s.bar)
        fill(x + 1, y + BH - 10, w - 2, 4, Text);
    }
    if ((after ? after - 1 : 0) / 128 == barPage)
    {
      int i = after ? after - 1 : 0, x = BX + (i % cols + (after ? 1 : 0)) * w, y = BY + (i - lo) / cols * BH;
      fill(x - 2, y - 4, 4, BH + 2, Red);
      fill(x - 8, y - 6, 16, 5, Red);
    }
    hot(BX, BY, BW, ((hi - lo - 1) / cols + 1) * BH, BarMap);

    const int Y = 358;
    snprintf(a, sizeof a, "%d", cFrom + 1);
    field(16, Y, 146, FCopyFrom, "FROM BAR", a);
    snprintf(a, sizeof a, "%d", cTo + 1);
    field(168, Y, 146, FCopyTo, "TO BAR", a);
    button(320, Y, 150, 60, "TO THE END", BToEnd, Panel2);
    button(476, Y, 150, 60, "ALL BARS", BAll, cFrom == 0 && cTo == s.bars - 1 ? Green : Panel2);
    if (after)
      snprintf(a, sizeof a, "AFTER BAR %d", after);
    else
      snprintf(a, sizeof a, "BEFORE BAR 1");
    field(646, Y, 303, FAfter, "WHERE TO COPY OR INSERT (RED)", a);

    const int P = 434, PH = 246, PW = 303, B = P + 176, BHi = 60;
    auto px = [&](int i) { return 16 + i * 315; };
    const char *titles[] = {"TIME SIGNATURE", "COPY", "INSERT EMPTY BARS", "DELETE"};
    for (int i = 0; i < 4; i++)
    {
      fill(px(i), P, PW, PH, Well);
      label(px(i) + 12, P + 10, 17, Dim, titles[i]);
    }
    const int n = cTo - cFrom + 1;
    // Si sceglie il tempo, poi SET: provando un valore dopo l'altro non si perde niente
    if (sigFor != cFrom) sigFor = cFrom, sigNow = g->signature(cFrom);
    for (int i = 0; i < 6; i++)
    {
      const bool on = usualSig[i][0] == sigNow.num && usualSig[i][1] == sigNow.den;
      const int x = px(0) + 12 + i % 3 * 94, y = P + 38 + i / 3 * 42;
      snprintf(a, sizeof a, "%d/%d", usualSig[i][0], usualSig[i][1]);
      fill(x, y, 90, 38, on ? Amber : Panel2);
      label(x + 45, y + 8, 20, on ? Ink : Text, a, 1);
      hot(x, y, 90, 41, SigPick, i);
    }
    {
      const int x = px(0) + 12, y = P + 124;
      fill(x, y, 54, 44, Panel2), label(x + 27, y + 7, 26, Text, "-", 1), hot(x, y, 56, 46, Action, SigMinus);
      snprintf(a, sizeof a, "%d", sigNow.num);
      fill(x + 58, y, 62, 44, Panel), label(x + 89, y + 6, 28, focus == FNum ? Amber : Text, a, 1), hot(x + 58, y, 62, 46, Field, FNum);
      fill(x + 124, y, 54, 44, Panel2), label(x + 151, y + 7, 26, Text, "+", 1), hot(x + 122, y, 58, 46, Action, SigPlus);
      snprintf(a, sizeof a, "/ %d", sigNow.den);
      fill(x + 190, y, 88, 44, Panel2), label(x + 234, y + 6, 28, focus == FDen ? Amber : Text, a, 1), hot(x + 188, y, 92, 46, Action, SigDen);
    }
    bool differs = false;
    for (int i = cFrom; i <= cTo && !differs; i++) { const TimeSig q = g->signature(i); differs = q.num != sigNow.num || q.den != sigNow.den; }
    if (n > 1) snprintf(a, sizeof a, "SET BARS %d-%d TO %d/%d", cFrom + 1, cTo + 1, sigNow.num, sigNow.den);
    else snprintf(a, sizeof a, "SET BAR %d TO %d/%d", cFrom + 1, sigNow.num, sigNow.den);
    fill(px(0) + 12, B, PW - 24, BHi, differs ? Green : Panel2);
    label(px(0) + PW / 2, B + 19, 19, differs ? Ink : Dim, a, 1, PW - 32);
    hot(px(0) + 12, B, PW - 24, BHi, Action, SigSet);

    snprintf(a, sizeof a, "%d", copies);
    field(px(1) + 12, P + 44, PW - 24, FCopies, "HOW MANY TIMES", a);
    snprintf(a, sizeof a, n > 1 ? "COPY BARS %d-%d" : "COPY BAR %d", cFrom + 1, cTo + 1);
    button(px(1) + 12, B, PW - 24, BHi, a, BCopy, Green);
    snprintf(a, sizeof a, "%d", empties);
    field(px(2) + 12, P + 44, PW - 24, FEmpty, "HOW MANY BARS", a);
    snprintf(a, sizeof a, "INSERT %d BAR%s", empties, empties == 1 ? "" : "S");
    button(px(2) + 12, B, PW - 24, BHi, a, BInsert, Panel2);
    label(px(3) + 12, P + 48, 15, Dim, "Removes the bars");
    label(px(3) + 12, P + 70, 15, Dim, "and the time they take.");
    snprintf(a, sizeof a, n > 1 ? "DELETE BARS %d-%d" : "DELETE BAR %d", cFrom + 1, cTo + 1);
    button(px(3) + 12, B, PW - 24, BHi, a, BDelete, Danger);
    label(24, 692, 15, Dim, "Touch a bar, or drag across several, to choose them: everything below works on those bars. The white line is the bar playing now.");
    label(24, 714, 15, Dim, "A shorter time signature removes the notes that no longer fit. For WHERE, touch it and then the map. Copies keep their time signature.");
  }

  void SeqScreen::drawKeyboard()
  {
    hits.clear();
    fill(120, 90, 1040, 560, Panel);
    frame(120, 90, 1040, 560, Amber);
    label(150, 108, 18, Dim, keyboardFor == 2 ? "PROJECT NAME" : keyboardFor == 3 || keyboardFor == 15 ? "PROGRAM NAME" : keyboardFor == 4 ? "SAMPLE NAME" : keyboardFor == 14 ? "NAME OF THE KEYGROUP" : keyboardFor == 12 || keyboardFor == 13 ? "NAME OF THE SOUND" : keyboardFor == 11 ? "NAME OF THE AUDIO TRACK, IN THE MIXER TOO" : keyboardFor == 10 ? "PRESET NAME" : keyboardFor == 9 ? "NAME OF THE FILE" : keyboardFor == 8 ? "SONG NAME" : keyboardFor == 7 ? "FIND A SCALE: PART OF ITS NAME" : keyboardFor == 6 ? "MIDI PROGRAM NAME" : keyboardFor ? "TRACK NAME" : "SEQUENCE NAME");
    fill(150, 136, 980, 60, Bg);
    label(166, 148, 32, Text, (text + "_").c_str());
    static const char *rows[] = {"1234567890", "QWERTYUIOP", "ASDFGHJKL-", "ZXCVBNM._+"};
    for (int y = 0; y < 4; y++)
      for (int x = 0; x < 10; x++)
      {
        char c = rows[y][x], t[2] = {(char)(lower && c >= 'A' && c <= 'Z' ? c + 32 : c), 0};
        int px = 150 + x * 98, py = 210 + y * 82;
        fill(px, py, 92, 76, Panel2);
        label(px + 46, py + 20, 30, Text, t, 1);
        hot(px, py, 98, 82, KeyChar, c);
      }
    struct { const char *t; int c, x, w; uint32_t k; } ks[] = {{"abc/ABC", 4, 150, 180, Panel2}, {"SPACE", ' ', 336, 280, Panel2}, {"DEL", 3, 622, 150, Panel2}, {"CANCEL", 2, 778, 170, Panel2}, {"OK", 1, 954, 176, Green}};
    for (auto &k : ks)
    {
      fill(k.x, 550, k.w, 76, k.k);
      label(k.x + k.w / 2, 574, 22, k.c == 1 ? Ink : Text, k.t, 1);
      hot(k.x, 550, k.w, 76, KeyChar, k.c);
    }
  }

  // L'ER-301 con gli schermi ingranditi 4 volte esatte; i tasti stanno sotto le colonne che comandano.
  void SeqScreen::drawEr()
  {
    static const char *names[] = {"M1", "M2", "M3", "M4", "M5", "M6", "", "CANCEL", "HOME", "S1", "S2", "S3", "ENTER", "UP", "SHIFT", "1", "2", "3", "4"};
    auto btn = [&](int i, int x, int y, int ww, int h) {
      Button &b = w->buttons[i];
      bool on = !Gpio_read(b.id);
      const char *n = names[i];
      fill(x, y, ww, h, on ? Amber : i >= 6 && i <= 14 && (i < 9 || i > 11) ? ErKey : Panel2);
      label(x + ww / 2, y + h / 2 - 13, 22, on ? Ink : Text, n, 1);
      hot(x, y, ww, h, ErButton, b.rect.x + b.rect.w / 2, b.rect.y + b.rect.h / 2);
    };
    SDL_Rect big = {20, 68, 1024, 256}, small = {532, 412, 512, 256};
    if (!erMain.empty())
    {
      canvas.image(erMain.data(), 256, 64, big.x, big.y, 4);
      canvas.image(erSub.data(), 128, 64, small.x, small.y, 4);
    }
    frame(18, 66, 1028, 260, Line);
    frame(530, 410, 516, 260, Line);
    for (int i = 0; i < 6; i++)
      btn(i, 20 + i * 1024 / 6 + 3, 332, 1024 / 6 - 6, 64);
    for (int i = 0; i < 3; i++)
      btn(9 + i, 532 + i * 512 / 3 + 3, 676, 512 / 3 - 6, 58);
    // Uscite
    for (int i = 0; i < 4; i++)
    {
      int y = 68 + i * 84;
      btn(15 + i, 1112, y, 152, 60);
      fill(1062, y + 16, 40, 28, Gpio_read(w->leds[4 + i].id) ? Amber : Panel);
      if (i < 3)
      {
        bool on = Gpio_read(w->leds[8 + i].id);
        fill(1112, y + 63, 152, 18, on ? Red : Bg);
        label(1188, y + 63, 14, on ? OnRed : Line, "LINKED", 1);
      }
    }
    btn(12, 1062, 412, 202, 104);
    btn(13, 1062, 522, 202, 104);
    btn(14, 1062, 632, 202, 102);
    // Colonna di sinistra
    btn(7, 20, 412, 160, 72);
    btn(8, 186, 412, 160, 72);
    btn(6, 352, 412, 160, 72);
    bool fine = Gpio_read(w->leds[0].id);
    label(432, 422, 17, Text, "FINE / COARSE", 1);
    label(432, 448, 20, look == 1 ? Text : Amber, fine ? "FINE" : "COARSE", 1);
    static const char *opts[2][3] = {{"user", "admin", "eject"}, {"hold", "edit", "scope"}};
    for (int t = 0; t < 2; t++)
    {
      Toggle &g = w->toggles[t];
      int cur = Gpio_read(g.idA) ? 0 : Gpio_read(g.idB) ? 2 : 1, y = 496 + t * 88;
      label(24, y, 14, Dim, t ? "MODE" : "STORAGE");
      for (int i = 0; i < 3; i++)
      {
        int x = 20 + i * 166;
        fill(x, y + 20, 160, 56, i == cur ? Amber : Panel2);
        label(x + 80, y + 36, 20, i == cur ? Ink : Text, opts[t][i], 1);
        hot(x, y + 18, 164, 62, ErToggle, g.x + 8, g.y + TOGGLE_H / 2 + (i - 1) * T_SPACING);
      }
    }
    // Q-Link
    static const char *curves[] = {"LIN", "EXP", "LOG", "+/-"};
    char a[64];
    for (int i = 0; i < 4; i++)
    {
      int x = 20 + i * 124;
      fill(x, 676, 120, 58, Panel);
      snprintf(a, sizeof a, "Q%d  %s", i + 1, curves[s.curve[i]]);
      label(x + 10, 682, 14, Dim, a);
      snprintf(a, sizeof a, "%.3f", s.knob[i]);
      label(x + 10, 702, 22, Text, a);
      hot(x, 676, 122, 58, Curve, i);
    }
    // Cosa suonano i pad
    fill(20, 744, 1244, 48, Panel);
    snprintf(a, sizeof a, "PADS PLAY  %02d %s  >  %s", s.track + 1, s.trackName, hasProg() || isMidi(s.program) || isSynth(s.program) || isFogg(s.program) || isCv(s.program) ? programLabel(s.program).c_str() : isKeys() ? ("key" + std::string(s.program > 1 ? std::to_string(s.program) : "") + ".oct / gate / vel").c_str() : "pad1-16 / vel1-16");
    label(34, 757, 19, programColor(s.program), a);
    fill(1032, 748, 112, 40, Panel2);
    label(1088, 757, 20, Text, "TR -", 1);
    hot(1026, 744, 120, 48, Action, KTrackMinus);
    fill(1150, 748, 112, 40, Panel2);
    label(1206, 757, 20, Text, "TR +", 1);
    hot(1146, 744, 120, 48, Action, KTrackPlus);
  }

  void SeqScreen::erFrames(const uint8_t *main, const uint8_t *sub)
  {
    // Stessa conversione delle finestre dell'emulatore: 4 bit di grigio e 1 bit, capovolti, in ambra
    uint32_t tone[16];
    for (int v = 0; v < 16; v++)
    {
      tone[v] = mix(Led, 0, v * 256 / 15);
    }
    erMain.resize(256 * 64);
    erSub.resize(128 * 64);
    const uint16_t *m = (const uint16_t *)main, *q = (const uint16_t *)sub;
    for (int y = 0; y < 64; y++)
    {
      int yy = 63 - y;
      for (int x = 0; x < 256; x++)
      {
        int xx = 255 - x;
        erMain[y * 256 + x] = tone[m[(yy << 7) + (xx >> 1)] >> ((~xx & 1) << 2) & 15];
      }
      for (int x = 0; x < 128; x++)
        erSub[y * 128 + x] = tone[(q[((yy >> 3) << 7) + 127 - x] >> (yy & 7) & 1) * 15];
    }
  }

  void SeqScreen::drawMenu()
  {
    const int TW = 306, TH = 164;
    char a[16];
    for (int i = 0; i < 16; i++)
    {
      int x = 16 + i % 4 * (TW + 8), y = 64 + (3 - i / 4) * (TH + 8);
      fill(x, y, TW, TH, Well);
      for (auto &m : menus)
        if (m.pad == i)
        {
          fill(x, y, TW, TH, Panel2);
          fill(x, y, TW, 4, m.page < 0 ? Line : m.page == menuFrom ? Amber : Dim);
          label(x + 16, y + 52, 28, Text, m.n, 0, TW - 24);
          label(x + 16, y + 94, 16, Dim, m.page < 0 ? themeNames[look] : m.sub, 0, TW - 24);
          hot(x, y, TW, TH, MenuTile, m.page);
        }
      snprintf(a, sizeof a, "PAD %d", i + 1);
      label(x + TW - 14, y + 16, 13, Dim, a, 2);
    }
    label(24, 762, 16, Dim, "Touch a page or hit its pad.  MENU again: ER-301 and back.");
    button(1104, 750, 160, 44, "ABOUT", AbOpen, Panel2);
  }

  void SeqScreen::drawTc(Groove *g)
  {
    char a[80];
    label(24, 70, 20, Green, "WHILE RECORDING");
    snprintf(a, sizeof a, s.tcOff ? "OFF (%s)" : "%s", steps[s.stepIndex]);
    field(16, 100, 296, FTc, "TIMING CORRECT", a);
    button(320, 100, 296, 60, s.tcOff ? "T.C. IS OFF" : "TURN T.C. OFF", KTcOff, Panel2, s.tcOff);
    snprintf(a, sizeof a, "%d%%", s.swing);
    field(664, 100, 296, FSwing, "SWING  (LIVE, NOTHING IS MOVED)", a);
    button(968, 100, 296, 60, s.swingGrid == G1_16 ? "SWING ON 1/16" : "SWING ON 1/8", ESwingGrid, Panel2);
    label(24, 172, 16, Dim, s.tcOff ? "Notes are recorded exactly as played, 960 steps per beat. The value in brackets is still used by the grid, step recording and note repeat."
                                    : "Notes are recorded on the nearest grid point. Turn it off to record exactly what you play.");

    label(24, 236, 20, Amber, "NOTES ALREADY RECORDED");
    static const char *scopes[] = {"SELECTED", "WHOLE TRACK", "BARS", "ALL TRACKS"};
    if (scope == Groove::Selected)
      snprintf(a, sizeof a, "SELECTED (%d)", s.selection);
    else
      snprintf(a, sizeof a, "%s", scopes[scope]);
    field(16, 266, 296, FScope, "WHICH NOTES", a);
    if (scope == Groove::Bars)
    {
      snprintf(a, sizeof a, "%d", barA + 1);
      field(320, 266, 144, FBarA, "FROM BAR", a);
      snprintf(a, sizeof a, "%d", barB + 1);
      field(472, 266, 144, FBarB, "TO BAR", a);
    }
    snprintf(a, sizeof a, "TRACK %02d  %s", s.track + 1, s.trackName);
    label(664, 286, 22, scope == Groove::AllTracks ? Line : programColor(s.program), a);

    field(16, 346, 296, FQGrid, "QUANTIZE TO", qGrid ? steps[qGrid - 1] : "OFF");
    snprintf(a, sizeof a, "%d%%", strength);
    field(320, 346, 296, FStrength, "STRENGTH", qGrid ? a : "-");
    snprintf(a, sizeof a, "%d%%", qSwing);
    field(16, 414, 296, FQSwing, "SWING  (WRITTEN IN THE NOTES)", qSwing > 50 ? a : "NONE");
    button(320, 414, 296, 60, qSwingGrid == G1_16 ? "SWING ON 1/16" : "SWING ON 1/8", KQSwingGrid, Panel2);
    snprintf(a, sizeof a, qShift ? "%+d TICKS  (%+.1f ms)" : "NONE", qShift, qShift * 60000.0 / (s.bpm * PPQ));
    field(16, 482, 600, FQShift, "SHIFT TIMING", a);
    fill(664, 346, 600, 196, Green);
    label(964, 414, 44, Ink, "DO IT", 1);
    hot(664, 346, 600, 196, Action, KDoIt);
    button(664, 550, 296, 60, "RESET VALUES", KQReset, Panel2);
    button(968, 550, 296, 60, "BACK TO GRID", 0, Panel2);
    hits.pop_back();
    hot(968, 550, 296, 60, Tab, Grid);
    label(24, 640, 16, Dim, "Swing written here stays in the notes: the live swing does not move them again.");
    label(24, 666, 16, Dim, "Notes shifted before the start of the sequence stop at its first tick.");
    label(24, 692, 16, Dim, "Pushing the jog wheel is DO IT. UNDO brings everything back.");
  }

  void SeqScreen::drawPads()
  {
    char a[80];
    snprintf(a, sizeof a, "%d%%", (int)feel.sense);
    field(16, 66, 300, FSense, "SENSITIVITY", a);
    int c = feel.curve;
    snprintf(a, sizeof a, c < 0 ? "LOG %d" : c ? "EXP %d" : "LINEAR", abs(c));
    field(16, 134, 300, FFeel, "VELOCITY CURVE", a);
    snprintf(a, sizeof a, feel.threshold ? "%d" : "NONE", (int)feel.threshold);
    field(16, 202, 300, FThreshold, "THRESHOLD", a);
    button(16, 270, 300, 60, "RESET", KFeelReset, Panel2);
    fill(16, 464, 300, 60, Panel2);
    label(26, 470, 14, Dim, "COLORS");
    label(26, 491, 22, Text, themeNames[look], 0, 280);
    hot(16, 464, 300, 60, MenuTile, -1);
    label(24, 352, 15, Dim, "LOG: soft hits come out louder.");
    label(24, 376, 15, Dim, "EXP: more room for soft hits.");
    label(24, 400, 15, Dim, "Hits under the threshold are ignored.");
    if (feel.panelPress >= 0)
    {
      snprintf(a, sizeof a, "PANEL (READ ONLY): %d / %d", (int)feel.panelPress, (int)feel.panelRelease);
      label(24, 440, 14, Dim, a);
    }

    // Curva: colpo in orizzontale, volume in verticale
    const int X = 340, Y = 66, S = 448;
    fill(X, Y, S, S, Panel);
    for (int i = 1; i < 4; i++)
    {
      fill(X + S * i / 4, Y, 1, S, Line);
      fill(X, Y + S * i / 4, S, 1, Line);
    }
    int last = feel.last;
    int raw = last >= 0 ? (int)feel.in[last] : 0;
    for (int v = 1; v < 128; v++)
    {
      int h = (int)(feel.shape(v) * (S - 8)), x = X + (v - 1) * S / 127;
      fill(x, Y + S - 2 - h, S / 127 + 1, h ? 4 : 2, v == raw ? Amber : Teal);
      if (v == raw)
        fill(x, Y + S - 2 - h, 4, h, Amber);
    }
    label(X + 8, Y + 6, 13, Dim, "OUT");
    label(X + S - 8, Y + S - 22, 13, Dim, "HIT", 2);

    const int PX = 812;
    fill(PX, 66, 452, 92, Panel);
    label(PX + 14, 74, 14, Dim, "LAST HIT");
    if (last >= 0)
    {
      snprintf(a, sizeof a, "PAD %d", last + 1);
      label(PX + 14, 102, 28, Text, a);
      snprintf(a, sizeof a, feel.out[last] ? "%d  >  %d" : "%d  >  IGNORED", (int)feel.in[last], (int)feel.out[last]);
      label(PX + 438, 98, 34, Amber, a, 2);
    }
    for (int i = 0; i < 16; i++)
    {
      int x = PX + i % 4 * 114, y = 168 + (3 - i / 4) * 88, h = feel.out[i] * 70 / 127;
      fill(x, y, 110, 82, Panel);
      fill(x, y + 80 - h, 110, h, i == last ? mix(Amber, Panel, 130) : Line);
      if (i == last)
        frame(x, y, 110, 82, Amber);
      snprintf(a, sizeof a, "%d", i + 1);
      label(x + 8, y + 4, 13, Dim, a);
      if (feel.hits[i])
      {
        snprintf(a, sizeof a, "%d", (int)feel.out[i]);
        label(x + 55, y + 28, 24, Text, a, 1);
      }
    }
    label(24, 560, 16, Dim, "Play the pads: the number before the arrow is what the panel sends (1-127), the one after is what the sound receives.");
    label(24, 586, 16, Dim, "If a soft hit does not move the number at all, the panel itself did not send it, and no setting here can bring it back.");
    label(24, 612, 16, Dim, "These settings belong to the machine, not to the project. FULL LEVEL and 16 LEVELS ignore them.");
  }

  void SeqScreen::drawProj()
  {
    const int N = 9, H = 58, n = (int)projects.items.size();
    projPick = std::min(projPick, std::max(0, n - 1));
    if (projPick < projFirst)
      projFirst = projPick;
    if (projPick >= projFirst + N)
      projFirst = projPick - N + 1;
    placeBar(projects.at, projects.home());
    fill(16, 124, 616, N * H + 8, focus == FProj ? Panel : Well);
    if (!n)
      label(324, 360, 20, Dim, projects.at == projects.home() ? "NO PROJECTS YET" : "NO PROJECTS OR FOLDERS HERE", 1);
    for (int i = 0; i < N && projFirst + i < n; i++)
    {
      int k = projFirst + i, y = 128 + i * H;
      const Projects::Item &q = projects.items[k];
      bool on = k == projPick, now = !q.folder && projects.idOf(q.path) == projects.current();
      fill(20, y, 608, H - 4, on ? Panel2 : Panel);
      if (on)
        frame(20, y, 608, H - 4, Amber);
      label(38, y + 14, 24, q.folder ? Violet : Text, q.name.c_str(), 0, 440);
      label(612, y + 19, 15, now ? Green : Dim, now ? "OPEN" : q.folder ? ">" : projects.at == projects.home() ? "" : "PROJECT", 2);
      hot(20, y, 608, H - 4, ProjRow, k);
    }
    fill(656, 66, 608, 92, Panel);
    label(672, 76, 14, Dim, "OPEN PROJECT");
    label(672, 102, 34, projects.current().empty() ? Dim : Text, projects.current().empty() ? "(NOT SAVED YET)" : Projects::shortName(projects.current()).c_str(), 0, 580);
    button(656, 170, 300, 90, "SAVE", KSave, Green);
    button(964, 170, 300, 90, "SAVE AS...", KSaveAs, Panel2);
    const bool dir = n && projects.items[projPick].folder;
    button(656, 268, 300, 90, dir ? "OPEN FOLDER" : "LOAD SELECTED", KLoad, n ? Panel2 : Panel);
    button(964, 268, 300, 90, "NEW", KNew, Danger);
    button(656, 366, 608, 60, projects.collect ? "COPY SAMPLES INTO THE PROJECT:  ON" : "COPY SAMPLES INTO THE PROJECT:  OFF", KCollect, Panel2, projects.collect);
    if (!projects.status.empty())
    {
      fill(656, 438, 608, 64, projects.failed ? Red : projects.waiting ? Panel2 : Panel);
      label(672, 457, 20, projects.failed ? OnRed : projects.waiting ? Amber : Green, projects.status.c_str(), 0, 576);
    }
    label(660, 520, 16, Dim, "A project keeps all the sequences, the ER-301 with every chain,");
    label(660, 544, 16, Dim, "the Q-Links and the recordings that were only in memory.");
    label(660, 568, 16, Dim, "Copy the samples to move it to another machine.");
    label(660, 604, 16, Dim, "It opens again by itself next time. ER-301 changes are kept");
    label(660, 628, 16, Dim, "only when you press SAVE; the sequencer saves itself.");
    label(24, 672, 16, Dim, "Jog wheel: choose.  Push: load, or open the folder.");
    label(24, 696, 16, Dim, projects.at == projects.home() ? "SAVE AS puts it with your projects. To save it elsewhere, open that folder first." : "SAVE AS puts it in this folder.");
  }

  void SeqScreen::drawConfirm()
  {
    hits.clear();
    fill(240, 200, 800, 320, Panel);
    frame(240, 200, 800, 320, Amber);
    label(640, 226, 26, Text, confirmText.c_str(), 1);
    label(640, 272, 34, Amber, confirmName.c_str(), 1, 760);
    label(640, 330, 17, Dim, confirm == 5 ? "The preset with this name will be replaced." : confirm == 4 ? "Projects that already use it keep their own copy of its settings," : confirm == 3 ? "The project with this name will be replaced." : "What is open now is replaced. Unsaved ER-301 changes are lost,", 1);
    if (confirm == 4)
      label(640, 354, 17, Dim, "and their sounds do not change.", 1);
    else if (confirm != 3 && confirm != 5)
      label(640, 354, 17, Dim, "a copy of the sequences goes to Projects/before-last-load.txt.", 1);
    if (confirm == 11)
    {
      fill(250, 262, 780, 130, Panel);
      label(640, 280, 21, Amber, confirmName.c_str(), 1, 760);
      label(640, 322, 17, Dim, "This time it starts with an empty project. Please send us that folder", 1);
      label(640, 346, 17, Dim, "and the file simurgh301-crash.log, next to the app.", 1);
      fill(456, 404, 368, 92, Panel2);
      label(640, 436, 24, Text, "OK", 1);
      hot(456, 404, 368, 92, Answer, 0);
      return;
    }
    fill(264, 404, 368, 92, Panel2);
    label(448, 436, 24, Text, "CANCEL", 1);
    hot(264, 404, 368, 92, Answer, 0);
    fill(648, 404, 368, 92, confirm == 1 ? Green : Red);
    label(832, 436, 24, confirm == 1 ? Ink : OnRed, confirm == 1 ? "LOAD" : confirm == 2 ? "NEW PROJECT" : "REPLACE", 1);
    hot(648, 404, 368, 92, Answer, 1);
  }

#include <emu/MidiScreen.inc>
#include <emu/SampleScreen.inc>
#include <emu/AutoScreen.inc>
#include <emu/ScaleScreen.inc>
#include <emu/FindScreen.inc>
#include <emu/StemsScreen.inc>
#include <emu/TempoScreen.inc>
#include <emu/SongScreen.inc>
#include <emu/StepScreen.inc>
#include <emu/ArpScreen.inc>
#include <emu/ClipScreen.inc>
#include <emu/BezierScreen.inc>
#include <emu/FoggScreen.inc>
#include <emu/AutoSampleScreen.inc>
#include <emu/MapScreen.inc>
#include <emu/CvScreen.inc>
#include <emu/CvProgScreen.inc>
#include <emu/AboutScreen.inc>
#include <emu/ExportScreen.inc>
#include <emu/FxScreen.inc>
#include <emu/MeterScreen.inc>

  const std::vector<SDL_Rect> &SeqScreen::draw(Window *window, SDL_Surface *target)
  {
    w = window;
    canvas.begin(target);
    fill(0, 0, 1280, 800, Bg);
    hits.clear();
    if (Groove *g = od::GrooveTask::current())
    {
      g->state(s);
      scaleRefresh();
      drawBar();
      switch (page())
      {
      case Main: drawMain(g); break;
      case Grid: isAudio(s.program) ? drawAudio(g) : drawGrid(g); break;
      case Mute: case Seqs: drawTiles(g); break;
      case Edit: drawEdit(g); break;
      case Menu: drawMenu(); break;
      case BarsPg: drawBars(g); break;
      case Mix: drawMix(); break;
      case Tc: drawTc(g); break;
      case Pads: drawPads(); break;
      case Proj: drawProj(); break;
      case Prog: isCv(s.program) ? drawCvProg(g) : isFogg(s.program) ? drawFogg(g) : isSynth(s.program) ? drawBezier(g) : isAudio(s.program) ? drawAudio(g) : isMidi(s.program) ? drawMidiProg(g) : drawProg(g); break;
      case Midi: drawMidi(); break;
      case Maps: drawMap(g); break;
      case CvPg: drawCv(); break;
      case About: drawAbout(); break;
      case Find: drawFind(g); break;
      case Stems: drawStems(g); break;
      case Auto: drawAuto(g); break;
      case Scale: drawScale(g); break;
      case List: drawList(g); break;
      case Arp: drawArp(g); break;
      case Song: drawSong(g); break;
      case Fx: drawFx(); break;
      case Look: drawLook(); break;
      case Trim: drawTrim(g); break;
      case Files: drawFiles(g); break;
      case Rec: drawRec(g); break;
      case Samp: drawAutoSample(g); break;
      case Lib: drawLib(g); break;
      default: drawEr();
      }
      if (picking)
        drawPick(g);
      if (exporting)
        drawExport(g);
      if (keyboard)
        drawKeyboard();
      if (tempoAsk)
        drawTempo(g);
      if (confirm)
        drawConfirm();
    }
    if (leaving)
    {
      hits.clear();
      fill(290, 330, 700, 130, Panel);
      frame(290, 330, 700, 130, Amber);
      label(640, 380, 26, Text, "SAVING THE PROJECT, THEN CLOSING...", 1);
    }
    // Uscita: si tiene premuta un secondo (vedi Live::touchChanged)
    fill(1196, 6, 68, 42, Red);
    label(1230, 11, 26, OnRed, "X", 1);
    return canvas.end();
  }
}
