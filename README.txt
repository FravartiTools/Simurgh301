Simurgh301 (Fravarti Tools) - ER-301, sequencer and sampler on the Akai MPC - version 1.0 beta 8
========================================================================================

WHAT IT IS
A standalone app for the Akai MPC Live, Live II, X, One and Key 37. It brings together the modular architecture of the ER-301 (Stolmine fork), a 64-track
sequencer and a sampler in the MPC style, a mixer with effects, MIDI and Ableton Link. While it runs, the MPC app is closed; when you
exit, the MPC app comes back. It installs nothing in the machine and never writes to the internal Akai drives.

WHAT YOU NEED
  An MPC with MPC OS 3.11 and the Launchers page. Tested: MPC Live mk1, and by testers MPC Live II, MPC X and MPC Key 37. Never tried on the real machine
  yet: MPC X SE, MPC One, MPC One+. On any other model (Key 61, Force, Live III, XL, Gen 2) it does not start, and nothing happens.
  A USB stick, an SD card or an internal drive with a Launchers folder.

INSTALLING IT FOR THE FIRST TIME
  1. Copy the whole Simurgh301 folder into "Launchers", on the drive you use for your Launchers.
  2. Save your MPC project: when Simurgh301 starts, the MPC app is closed.
  3. On the MPC open the Launchers page and tap Simurgh301, once. The screen changes almost at once and shows a loading bar.
  The first time you find an empty project. The "home" folder, with your projects, settings and recordings, is created by itself inside
  Simurgh301. Take a backup of that folder now and then.

PRIVACY
  Simurgh301 does not look for passwords, accounts or Wi-Fi settings, and sends nothing over the internet: no statistics, no update check.
  Only Ableton Link, when it is on, talks to the devices of your local network, about tempo, bar and start / stop.
  The app sees the folder with the network settings of the machine as empty.
  The log stays on your drive until you send it. The names of your drives and of the computers connected by network are left out; the names
  of samples, folders and USB MIDI devices are in it: read it before you post it.
  Launchers run with full rights on the machine, like any other Launcher, and so do the packages you install in the ER-301: use only
  those you trust. The source code is there for everyone to check.

UPDATING
  Replace every file in Simurgh301 except the "home" folder: everything of yours is in there.

COMING FROM MPC301 (the ER301 folder)
  Simurgh301 is the new name of MPC301. 1. Make a copy of the ER301 folder on a computer. 2. Copy the Simurgh301 folder into the same Launchers
  folder, next to ER301. 3. Start Simurgh301: it takes the "home" folder with everything of yours from ER301, and finds the recordings of your
  projects in the new place. 4. If all is well, delete ER301. The new version opens the old projects; the old one may not open the new ones.

THE PAGES (at the top of the screen)
  MAIN     sequence, tempo and the 64 tracks.   GRID   the notes of the track: pads or piano roll.
  MUTE     mute and solo with the pads.         SEQ    choose the next sequence with the pads.
  ER-301   the ER-301 panel, full screen.
  MENU     all the pages, to tap or to choose with the pads. Besides those above:
             EDIT             copy, erase, double, transpose, names
             SONG             sequences one after the other
             TIMING CORRECT   quantize, swing and shift, also on notes already recorded
             PADS             threshold, sensitivity and curve of the pads
             PROJECT          save, load, new
  MAIN button = MAIN page. MENU button = menu; pressed twice it goes to the ER-301, and from there back again.
  Tap a field to select it and change it with the jog wheel; tap its left or right half again to change it by one.

MPC BUTTONS
  PLAY START / PLAY / STOP     from the start (or from the loop) / from where you are / twice = back to zero
  REC, OVERDUB     when stopped: step recording. With PLAY: records, after one bar of count-in (COUNT IN).
                   REC replaces on the first pass and then overdubs; OVERDUB always adds.
  NOTE REPEAT      held + pad: repeats at the T.C. value, with swing. SHIFT + pad: it stays on, same pad again = stop.
  ERASE + pad      while playing it erases only where you pass; when stopped it erases that pad from the whole track.
  UNDO             undo (24 steps). SHIFT + UNDO = redo.               COPY / SHIFT + COPY   copy / paste in GRID
  GRID, keyboard tracks: you see 24 notes at a time out of 128. The narrow column next to the keys shows them all: tap it or drag it to go
                   where you want. You can also scroll by dragging the keys, or with two fingers on the grid. The frame is what you see, the
                   orange bar the 16 notes of the pads, the small marks the notes written. + and - (octave) and BANK bring the view to the
                   notes of the pads; a note dragged to the edge scrolls the grid.
  LIVE II, X, ONE  the buttons these models have in addition open the pages: PROGRAM EDIT, SAMPLE EDIT (TRIM), SEQ EDIT and STEP SEQ (GRID),
                   MIXER, SONG, NEXT SEQ, TRACK MUTE, BROWSE (SAMPLES), SAMPLER (RECORD), TC. READ/WRITE switches the automation.
  MPC X            every row of four Q-Links controls Q1-Q4, as the small displays show. Cursor keys = jog wheel.
  FULL LEVEL, 16 LEVELS, TAP TEMPO, BANK A-D (banks of tracks, sequences and notes)
  + and -          in step recording rest / back; on a KEY track octave; otherwise BPM.

GRID
  DRAW: tap to add or remove a note, drag to repeat it. SELECT: tap the notes or draw a box around them.
  With notes selected:  Q1 velocity   Q2 length   Q3 shift   Q4 probability.   + and - move them by one row,
  SHIFT + jog moves them in time. Values can also be drawn with a finger in the lane at the bottom.
  PROBABILITY: from 0 to 100%. Turn further to find the conditions: 1:2 plays on the first pass of every two,
  2:2 on the second, 1:4 on the first of every four, up to 8:8. Notes with a condition are light blue.
  RATCHET: select one or more notes, touch RATCHET and turn the jog: each note is divided into 1 to 16 equal parts, in time. Turn back to put
  it together again, even later: selecting one part is enough. The parts are notes: you can change the velocity of each. They keep together
  when you move, quantize or copy them, and a PROBABILITY decides for all of them at once. Touch RATCHET again, or push the jog, when done.
  FREEZE: copies the exact notes heard in the last pass into the sequence you choose.
  While you are in GRID the Q-Links do not control q1-q4 of the ER-301; in the other pages they do.

LOOP (in MAIN)
  LOOP ON: the sequence repeats. LOOP OFF: it plays once, from where you start to the end, then it stops and goes back to bar 1. If another
  sequence is waiting, that one follows anyway. In a SONG the order of the song decides, not this button. New sequences start with LOOP ON.
  LOOP FROM and LOOP TO choose the bars to repeat: from the first to the last = the whole sequence. Changing them turns LOOP on.
  While it plays, with LOOP OFF: hold the button from the first bar you want to the last one, then let go.

TIME SIGNATURE
  TIME SIG, in MAIN, is that of the bar written in AT BAR, next to it. < and >, or the jog, go to another bar when stopped.
  Tap TIME SIG: the BARS page opens on that bar. Every bar shows its own. Choose a common one, or make your own with - and + and
  the number on the right, then press SET. To change several bars together: drag over them, or TO THE END, or ALL BARS.
  Nothing changes until you press SET. If the new bar is shorter, the notes that no longer fit are removed: a message says how many, and
  UNDO brings them back. In GRID you read it on the first bar and wherever it changes.

BARS (BARS page, from TIME SIG in MAIN, from EDIT or from the number of bars in GRID)
  Tap a bar, or drag over several bars, to select them. WHERE tells the place: AFTER BAR x, or
  BEFORE BAR 1. With WHERE selected you can tap the place directly on the map (red mark).
    COPY     the selected bars, as many times as you like: they are added, nothing is overwritten
    INSERT   empty bars, as many as you like     DELETE   removes the selected bars and their time
  It applies to all tracks. UNDO takes it back. The - and + buttons next to BARS (MAIN and GRID) add
  or remove the last bar: this can be undone too.

GRID: MOVING AND DRAGGING
  The strip above the grid is the whole sequence: tap it or drag to go to a point; < and > change
  page. When stopped the jog moves the cursor and, at the edge, goes to the next or previous page. SHIFT + jog scrolls
  by one bar (with notes selected it moves them instead). If the jog is changing a value at the top, tap the grid or
  press the jog. During PLAY the grid follows the sound until you move it; it follows again at the next PLAY.
  In SELECT you can drag a note: in T.C. steps horizontally, by rows vertically. If several are
  selected they move together. At the edge the grid scrolls. A note dropped on another one replaces it.

SONG (MENU: SONG, or the SONG button in the SEQ page)
  16 songs, up to 500 steps. One step = one sequence, how many times it repeats and, if you like, its own mutes.
  COMPOSING    when stopped hit the pads, or tap the sequences on the right: they are added one after the other, after the selected step. BANK
               changes bank. The jog chooses the step; press it to go to SEQUENCE and to REPEATS. Q1 step, Q2 sequence, Q3 repeats, Q4 mutes.
               DUPLICATE, DELETE, MOVE UP and MOVE DOWN work on the selected step. UNDO and REDO here apply to the song.
  MUTES        tap a track in the grid of numbers: that step gets its own mutes and the sequence does not change. This way one sequence
               becomes intro, verse and ending. While it plays, the MUTE page changes the mutes of that step.
  PLAYING      turn SONG MODE on. PLAY START begins from the first step, PLAY from the selected step or from where you stopped; STOP twice
               goes back to the start. AT THE END: it stops, or goes back to a step. HOLD repeats the sequence until you turn it off.
               The bar loop of the sequences does not count here. With MIDI clock as master, the position counts from the start of the song.
  TO SEQUENCE  writes the whole song into the sequence you choose (suggested: the first empty one): repeats, mutes, swing, conditions and
               automation included, up to 999 bars. If a track changes program during the song, its notes are split over free tracks, one
               per program. The song stays as it was. If the destination is in use you see it first, and UNDO brings it back.

MPC KEY 37
  The keyboard plays the selected track. OCT - and OCT + move it by one octave, SHIFT with either one goes back to zero. The pitch wheel bends pad
  kits, keygroups, BEZIER, FOGG and MIDI tracks; the mod wheel goes to MIDI tracks, or to any parameter with MIDI LEARN.
  The main volume knob is read by the app, which cannot know where it is until you move it: it starts at half at most, and from the first
  movement it follows the knob. It can jump to the real position, so keep your headphones off for that first movement.
  ARP and LATCH open the ARP page, KEYBOARD CONTROL opens SCALE, SAVE opens PROJECT, BROWSE loads samples.

MULTICORE
  The sound uses three of the four cores, always: the ER-301 on one, the sampler, the audio tracks and the effects of the mixer on the others, with
  no added delay. A single very heavy ER-301 patch still has to fit in one core. LOAD in the MIX page tells how much of the time is used.

EXPORTING TO WAV
  SONG > EXPORT WAV: the whole song, from the first step to the last (if it loops back, the last loop does not count).
  EDIT > EXPORT WAV: the current sequence, whole, as many times as you like.
  Export runs in real time: the music plays while the file is written to the drive. Everything that leaves the MASTER goes in, without the
  metronome: ER-301, sampler, external synths on the inputs, and also the pads and Q-Links you play while it records.
  KEEP RECORDING AFTER THE END: how many seconds of tail. NONE = exact length, for loops.
  STOP ends it there and keeps the file; CANCEL throws it away. At the end you read the highest peak: above 0 dB it tells how much to lower
  the MASTER. Files are stereo, 24 bit, 48 kHz, in the folder home/front/EXPORT. A name already in use is never overwritten.

MIXER (MIX tab)
  64 channels, 4 sends with returns, 4 stereo submixes and the master, to the outputs of the MPC: 6 on the Live models, 8 on the X, 2 on the One.
  At the start: channels 1-4 = OUT1-4 of the ER-301 in stereo on 1/2; channel 5 = inputs L+R, muted.
  Tap INPUT and OUTPUT and change them with the jog, or by tapping the left or right half of the field.
  At the top you choose the group of 8 channels; those with a line below have something playing. + and - also go from one group
  to the next.
  PROGRAMS IN THE MIXER: a drum program or a keygroup takes the first free channel (from 6 on) when it receives its first sample. The
  channel shows its name; "+1" means there is another one too. You change it in the program: OUT > THE PROGRAM GOES TO.
  The buttons at the bottom (LEVEL, PAN, SEND A-D) choose what faders, Q-Links and jog control. The Q-Links move the
  four channels with the orange line. SHIFT = fine adjustment. Two taps on the fader = default value.
  In this page the Q-Links do not reach the ER-301.
  SENDS AND RETURNS: SEND A-D and RETURN A-D are four buses available to all channels. What a
  channel sends to A arrives at RETURN A, which has level, pan, mute and output (master, submix or OUT 1/2, 3/4, 5/6).
  In the SEND A-D views each channel has the POST / PRE button: after the fader (default) or before it.
  The return shows which channels feed it. Returns start at 0 dB into the master.
  EFFECTS FROM THE ER-301: each send is also a source (sndA.L sndA.R ..., groups sendAB and sendCD). To
  use a reverb of the ER-301: a chain with sndA as input; the sound comes back from the channel of that output, and
  RETURN A should be muted or lowered, otherwise you also hear the signal without the effect. Do not open
  send A on the channel where the effect comes back: that makes an endless feedback.
  SUBMIX: choose SUB 1-4 as the OUTPUT of the channels. They are also sources of the ER-301 (sub1.L ...).
  INPUTS: L and R of the MPC are always IN1 and IN2 of the ER-301, even when channel 5 is muted.
  The metronome leaves from the master output and does not go through the faders. The mixer is saved with the project.

MIDI (MENU: MIDI)
  TRACKS       in MAIN choose TYPE. MIDI = the pads are a keyboard; MIDI DR = a note of your choice for each of the 64 pads.
               In PROGRAM: port, channel, transpose, bank (MSB and LSB), program change, name; for MIDI DR the notes of the pads
               (hit the pad and turn the jog). Several tracks can use the same MIDI program.
  WHERE IT GOES  in MAIN turn the PROGRAM field of a MIDI track: it goes through all the ports present, USB included, 16 channels
               each. A track never moves the others; programs you have named stay as they are.
  PORTS        DIN A and DIN B, plus USB keyboards and instruments, which you can plug and unplug while the program is running.
               If a port is missing, the tracks that use it are silent and start again when it comes back.
  KEYBOARDS    they play and record into the selected track, of any type; in pad programs, from note 36 (C2) upwards.
               NOTES IN turns them off port by port, and you can choose a channel. On a MIDI track wheels, knobs and
               pedals also go through to the instrument, and with automation in WRITE they are recorded. On drums and keygroups the
               pitch wheel bends it by 2 semitones; on BEZIER and FOGG by BEND RANGE, in their PROGRAM page (0 to 48).
  CLOCK OUT    SEND CLOCK, port by port: clock also when stopped, START, STOP, CONTINUE and position.
               STRAIGHT = even. SWING = the pulses move with the swing of the sequence (SWING and 1/8 or 1/16 in MAIN): external drum
               machines, sequencers and arpeggiators swing with the MPC. There are always 24 per quarter note, so no time is lost.
               Leave the swing of the external machine at 50 %. If it follows badly, or has tempo-synced echo and LFO, use STRAIGHT.
  CLOCK IN     TEMPO COMES FROM: choose the port in command, or ANY PORT. The MPC follows tempo, START, STOP, CONTINUE and
               position. If the clock disappears, it goes on with the last tempo.
  ABLETON LINK TEMPO COMES FROM: ABLETON LINK. The MPC and the computer (or phone) must be on the same Wi-Fi; then turn
               Link on in Ableton too. OTHER DEVICES tells how many others were found. The tempo belongs to everyone: whoever changes it
               changes it for all. PLAY waits for the next common point (WAIT) and stays in phase: IN STEP EVERY tells every how many
               quarter notes, 4 = one bar. START AND STOP on SHARED: everyone starts and stops together; in Ableton turn on
               "Start Stop Sync" in the Link preferences. With nobody else around it starts at once, as always.
               If the MPC sounds slightly before or after the computer: LINK OFFSET. SEND CLOCK keeps working: DIN
               instruments follow Link through the MPC. For now Link and incoming MIDI clock cannot be used together.
  OVER WI-FI   the WIFI REMOTE port is the one called Remote in the MPC app, and that the computer sees as Akai_Force_MPC. In and out.
               It needs the Akai Network Driver on the computer, connected as usual. For MIDI, clock, keyboards and MIDI tracks it works like
               any other port. Wi-Fi wobbles by a few milliseconds though: for tempo with Ableton use Link, for precision a network cable.
  DELAYS       MIDI OUT DELAY and CLOCK IN OFFSET, in milliseconds, if something plays early or late.
  PANIC        turns all notes off. STOP pressed twice does it too.

ARPEGGIATOR (ARP button in MAIN)
  One for each track where the pads are a keyboard: KEY, KEYS, BEZIER, FOGG and MIDI. Many can run together. MAIN shows ARP on the tracks that use it.
  It plays the notes of the track one at a time, both those you hold and those written in the sequence. Recording captures only the chord
  you hold, so you can change pattern, rate or chord afterwards, and the arpeggio follows.
  PATTERN (Q1)  UP, DOWN, UP / DOWN, AS PLAYED (the order of your fingers), RANDOM, CHORD (all together).
               PINKY UP / DOWN: the highest note answers after each of the others. THUMB UP / DOWN: the lowest one comes before each.
  RATE (Q2)    from 1/2 to 1/32, triplets too, on the grid of the sequence and with its swing. GATE (Q3): length of the notes; at 100% they
               touch, so LEGATO and SLIDE glide. OCTAVES (Q4): 1 to 4; with a scale, they are octaves of the scale.
  LATCH        goes on after you let go, until the next chord, STOP or another sequence.
  While stopped it runs by itself at the current tempo. In step recording it is silent and you hear the notes you enter.

EFFECTS (MIX: select a channel, then EFFECTS, or tap its name at the top again)
  Four slots at every point: 64 channels, 4 returns, 4 submixes and master. The signal goes through them from left to right, then to the fader.
  In the mixer the small squares next to the name tell how many effects there are (orange = on).
  CHOOSING     tap an empty slot and choose. CHANGE swaps the effect, REMOVE takes it out, MOVE LEFT/RIGHT changes the order, ON/OFF turns
               it off. COPY ALL and PASTE ALL carry all four slots to another channel. + and - go to the next channel.
  ADJUSTING    the Q-Links control the selected row (Q1-Q4), the jog the selected value; finer with SHIFT. UNDO and REDO work here.
  PRESETS      the factory ones and yours: SAVE puts them in home/front/Effects. A preset does not change where the sidechain comes from.
  AUTOMATION   WRITE, PLAY and turn, as in the mixer; then AUTO (in GRID) to see and correct it.
  EQ           five bands: LOW and HIGH are shelves or 12/24 dB cuts, the three in the middle are bells. Drag them on the graph.
               SPECTRUM: ON shows the sound behind the curve while it plays: the full shape is what comes out of the EQ, the thin line what goes in.
  BUS COMP     bus compressor: drag the threshold on the graph, MIX gives parallel compression, RELEASE AUTO adapts by itself.
               SIDECHAIN FROM: any channel, return or submix, taken after its effects and before the fader, even when muted.
               SIDECHAIN HIGH PASS applies both to its own sidechain and to an external one. LISTEN lets you hear it.
  CLIPPER      SOFT, HARD, TANH. With OVERSAMPLING the sound is cleaner, but a peak may go over the threshold by about 1 dB; OFF
               cuts exactly there.
  LIMITER      only on the MASTER, best as the last effect and with the master fader at 0 dB. It looks 1.6 ms ahead: the sound never goes
               over the CEILING. TRUE PEAK also checks the peaks between one sample and the next. The export stays in time.
  DISTORTION   OVERDRIVE, DISTORTION, FUZZ. LOW CUT keeps the bass out, MIX leaves the clean sound underneath.
  DEGRADER     fewer bits and a lower sample rate, with a filter before, after or both; COMPANDED is finer on quiet sounds.
  CHORUS       chorus, vibrato or flanger (MODE). PHASER: 4, 6, 8 or 12 stages. SYNC puts them in time with the sequencer.
  TAPE ECHO    TIME free or in tempo (SYNC, triplets and dotted values too); changing it pulls the tape. HEADS: up to three heads.
               FEEDBACK above 100 % feeds itself. DUCKING lowers it while you play, HOLD keeps what is there going round.
  REVERB       ROOM, PLATE or HALL. SHIMMER sends the tail back in transposed (SHIMMER PITCH). FREEZE holds it forever.
  GRAINS       granulator: it records the last few seconds and plays them back in small pieces. POSITION = how far back, SIZE and DENSITY =
               how long and how many, SPRAY scatters them, TEXTURE goes from square to cloudy, PITCH SCATTER picks octaves, fifths or
               chords at random, REVERSE turns some of them round. FREEZE stops the recording. SYNC starts them on the sequencer grid.
               WANDER moves POSITION by itself: with WANDER EVERY in seconds it glides, in bars it jumps in time, by whole
               sixteenths. The box shows the last 5 seconds of recorded sound, scrolling, and the grains that read it;
               the lit part is where they start from. In FREEZE the sound stands still.
  SCOPE        an oscilloscope, left above and right below; the sound goes through untouched. It shows the sound at that point of the four slots:
               put it before or after another effect. TIME and AMPLITUDE are the two zooms (or drag on the screen). TRIGGER keeps the wave still.
               SYNC makes the screen as long as a note or a bar and locks it to the sequencer. FREEZE stops the picture: you can still zoom.
  ON RETURNS   echo, reverb and granulator placed on a RETURN start with MIX at 100 % and presets do not change it: the clean sound already
               comes from the channel. Raise SEND A-D on the channels. It is also the lightest way: one reverb for everyone.
  Drag on the graph with a finger: for each effect, the line below tells what you are moving.
  The sends to the ER-301 (sndA-D, sub1-4) leave before the effects of the return and submix. LOAD, in the mixer, is the audio load.

ANALYSIS (MIX: select a point, then ANALYZE)
  Listens to a channel, a return, a submix or the master, after the fader. + and - go to the next point.
  INTEGRATED is the loudness of the whole piece (LUFS, ITU BS.1770 / EBU R128): play the song from start to end and read it.
  TARGET colors the bars: green = right, red = above. TRUE PEAK: keep it below -1. RANGE = difference between soft and loud.
  AUTO RESET restarts the measurement at every PLAY. The measurement goes on even if you change page.
  SPECTRUM: TILT slopes it by 4.5 dB per octave, so a balanced mix looks flat. PEAK HOLD keeps the maximums.
  STEREO: PHASE CORRELATION towards +1 = mono compatible, below 0 = something cancels out in mono. A sound in the center is a vertical
  line, a wide one a cloud. The export too, at the end, tells the LUFS and true peak of the file.

EVENT LIST (LIST button in MAIN, GRID and AUTO)
  Notes and automation of the track, one per row, in order of time: position (bar . quarter . tick, 960 per quarter note), event, value,
  length in ticks and probability.
  SHOW         everything, only notes, all automation, or one parameter only. From AUTO it opens on the lane you were looking at.
  EDITING      tap a cell and turn the jog; press the jog to go to the next column. Q1 position, Q2 note or pad, Q3 value, Q4
               length. The position moves in T.C. steps; with SHIFT, or with T.C. off, one tick at a time. SHIFT makes the others fine too.
  MOVING       jog on the ROW column, + and - row by row, SHIFT + and - bar by bar; drag the list or the bar with a finger.
               When stopped the selected row takes the sequencer there (PLAY starts from it) and you hear the note. FOLLOW follows what plays.
  MORE ROWS    the boxes on the left, SHIFT + tap (from one row to another) or SEL. ALL: then every change applies to all of them.
  NEW          adds where the sequencer is: a note with the selected pad, or a point of the automation you are looking at.
  COPY PASTE   also to another track or sequence; PASTE puts the first event where the sequencer is. CURVE and GRID open the same
               point in the other pages. UNDO applies to everything.

AUTOMATION (AUTO button in MAIN and GRID; AUTOMATION box at the top, SHIFT + tap = AUTO page)
  It covers the values while the sequencer plays and never changes the program or the mixer: at STOP, or in OFF, everything is as before.
  Automation of programs and CC belongs to the selected track. That of a mixer channel (fader, pan, sends, effects) stays in the
  track of the instrument that plays in that channel, whichever track is selected.
  MIXER TRACKS: RETURN, SUB, MASTER and the channels where no track plays have one of their own, with their name. It does not take up
  any of the 64 tracks, has no notes, does not show in MAIN and MUTE and is there in every sequence. You reach it in the AUTO page with
  TRACK - from 01 (or + from 64; when you leave you return to the track you were on), from IN OTHER TRACKS, or from MIXER and EFFECTS with
  SHIFT + tap on AUTOMATION. If an instrument later starts playing in that channel, the automation moves to its track, without losing a point.
  In MAIN and GRID the AUTO button tells how many there are (this track, plus mixer and effects of the others): "AUTO (2)". The AUTOMATION
  box goes from READ to WRITE with a tap; OFF is in the AUTO page. "WRITTEN IN ..." warns you if it is not the track you are looking at.
  WRITING      WRITE, PLAY and turn: the Q-Links in the AUTO, PROGRAM and MIXER pages (also fader, pan and mute by finger, and the jog in
               PROGRAM). Only the stretch where you turn is replaced; the Q-Link feels your finger: as long as you hold it, even
               still, it keeps writing; when you let go, what was there comes back. UNDO removes one gesture.
               With a MIDI keyboard, wheels, knobs, pedals and aftertouch are recorded too, on MIDI tracks.
  ERASING      ERASE held + Q-Link: during PLAY it removes where you pass, when stopped the whole lane. Or ERASE and CLEAR in the page.
  AUTO PAGE    four lanes, one per Q-Link, chosen track by track. MOVES: this program, the mixer, the ER-301 or the effects; then the pad
               (or ALL PADS, the channel) and the parameter. On the right the lanes already used by the track. + and - change lane.
               IN OTHER TRACKS: mixer and effects automated in the other tracks; one tap takes you there. AUTO opens on the last thing
               recorded. From EFFECTS and MIXER, SHIFT + tap on AUTOMATION opens the selected parameter.
               With a finger: DRAW freehand, LINE a straight line, STEPS one value for each T.C. step. COPY and PASTE also to
               another lane, track or sequence.
  BY HAND      in the AUTO page, without WRITE, the Q-Links move the sound on top of everything (orange square) until STOP. Useful live.
               Red square = right now an automation is moving it.
  ALL PADS     LEVEL, PAN, TUNE and FINE are added to those of the single pads: the differences stay. The others apply equally to all.
  ER-301       sources auto1 ... auto16 (groups "auto1+" ...), from 0 to 1. q1-q4 remain the live knobs, not recorded.
               Q-LINKS IN THE OTHER PAGES: THESE FOUR LANES = the lanes can also be played from MAIN, MUTE, SEQ and ER-301.
  Muting a track removes the notes, not the automation. With PLAY from the middle each parameter takes the value of that point at once.

SCALES AND TUNINGS (in MAIN tap SCALE)
  The scale belongs to the PROJECT: all melodic tracks follow it (KEY 1-8 of the ER-301, KEYS of the sampler, MIDI), also those you
  add later. If an instrument needs a different one, ONLY THIS changes it just for its program; PROJECT puts it back with the others and
  ALL FOLLOW removes all exceptions. Only THE KEYS PLAY always belongs to each program. Drums and pads have no scale: there each note is a sound.
  YOUR FILES   copy .scl (scales) and .kbm (keyboard maps) into home/front/SCALA, the folder is already there. Folders inside folders and
               thousands of files are fine: only the names are read. DISKS opens any other drive.
  CHOOSING     the jog scrolls and the scale plays at once; SHIFT + jog jumps to the next initial, + and - by a page, SEARCH looks for part of
               a name in the open folder. AS BEFORE puts everything back as it was when you opened the page. BUILT-IN has 36 ready scales.
  ROOT, FINE   the key where the scale begins, and the cents up or down.
  THE KEYS PLAY  EVERY NOTE: each pad and each key is the next note, so you only play notes of the scale; notes already written change
               pitch. NEAREST NOTE: the keys stay in place and play the nearest note, for melodies already written.
               KEY MAP: the .kbm file decides (choose it from the list like a scale); the keys it leaves empty are silent.
  ORDER, REPEATS AT  for files that are not a scale in order, such as notes measured from an instrument: AS WRITTEN or LOW TO HIGH, and whether
               it starts again after the last note (as the Scala format wants) or at the octave. If the last note is not the highest,
               it begins with LOW TO HIGH.
  GRID         the rows show the number of the note in the scale and its real pitch, with the cents. + and - move by one turn of the scale.
  MIDI SYNTHS  notes between two keys go out with pitch bend. BENDS WITH: 1 CHAN = one note at a time, and RANGE must match the
               pitch bend range of the synth; MPE = chords in tune, for synths that support it (it uses all 16 channels of the port).
  The scale is saved in the project with its notes: the .scl file is no longer needed.
  The ER-301 also has its own quantizers, which read the folder home/front/scales: put only the files you need there, it opens them all.

TEMPO LOCK (in TRIM: TEMPO LOCK)
  A loop that always stays in time. Set START and END on the loop, press TEMPO LOCK and say how many beats it is: 4 beats = one bar of 4/4.
  Under every number you read the BPM of the loop, so a wrong choice is easy to see. From then on, when the tempo of the sequence changes,
  the loop changes speed, and its pitch with it, as on the old samplers: nothing is stretched or cut into grains. It follows at once, also in
  the middle of a note, with MIDI clock and Link too. It belongs to the sample: all the pads, layers and slices that use it follow together.
  In a keygroup only the original note is in time, the others are faster or slower. TUNE still works, and moves the loop away from the tempo.
  If you change START or END later, open it again and press LOCK. TURN OFF gives the sample back its own speed.
  AUDIO TRACKS have it too: touch a section, then TEMPO LOCK. AS IT IS NOW keeps it exactly as it sounds at the tempo of this moment, and from
  then on it follows: the right choice for what you recorded with the sequence. For a loop from the drive, say how many beats it is. A locked
  section always takes the same number of bars; CUT, COPY and TO SAMPLES keep the lock, and a locked sample arrives on the track locked.

STEMS (in TRIM / CHOP: STEMS)
  Splits a sample into DRUMS, BASS, VOCALS and OTHER (everything else), on the MPC itself. It works from START to END, half a second to one
  minute, and treats the sound as a loop. On the MPC Live a loop of up to 9 seconds takes about 50 seconds, one of 20 seconds about a minute
  and a half: the page says how long before you START. You can keep playing and go to other pages; if the music needs the processor, it slows
  down or waits, and the page says so. The top bar shows how far it is: touch it to go back to the page. STOP gives up at once.
  Under a heavy ER-301 patch, above about 90% of load, it waits until you make the patch lighter.
  THE PARTS    touch the wave or HEAR to listen, again to stop. Touch the name to KEEP a part or LEAVE it OUT. HEAR THEM plays those you keep.
  TO SAMPLES   the parts you keep become new samples of the project. NEW PROGRAM also puts them on the first pads of a free drum program.
  MAKE ONE SAMPLE: ON mixes the parts you keep into one: for example, everything but the vocals.
  The original sample never changes, and the four parts added together give it back. Loop and TEMPO LOCK pass to the new samples.
  How clean the parts are depends a lot on the recording. The network is SCNet by W. Tong and others (MIT licence), in the "stems" folder.

FIND SCALE (in TRIM / CHOP: FIND SCALE)
  Listens to a recorded melody between START and END, and finds its scale: the first note, all the others in cents, and the ratios they are
  close to. It needs one note at a time: a voice, an oud, a flute, a bass. Chords, drones and whole mixes do not work. From 2 seconds to 5
  minutes; the longer it is, the surer. You can keep playing while it listens.
  THE LIST     touch a note to hear it, HEAR THE SCALE plays them all. HOW SURE says how often it was played, and how steadily.
               START HERE makes the note you chose the first one of the scale; LEAVE OUT removes a note played by mistake.
  USE IT       the instruments play in the tuning of the recording, from the same first note. It opens SCALE: AS BEFORE undoes it.
  READY MADE   if the scale is very close to a built-in one it says which, from which note, and how many cents away: USE takes that one.
               When the melody has only some of the notes, it lists the scales it fits in: you choose. The scale found is always there too.
  SAVE .SCL    writes a scale (.scl) and a keyboard map (.kbm) in home/front/SCALA, with the name of the sample. It never overwrites.

SAMPLER (MENU: PROGRAM, TRIM / CHOP, SAMPLES)
  32 drum programs of 64 pads (banks A-D), shared by the whole project. A track plays the sampler when its
  PROGRAM field has a drum program: in MAIN choose TYPE = DRUM.
  SAMPLES: reads WAV and AIFF from all connected drives. The jog chooses, press it to open the folder or load.
  Two lists: DISKS and PROJECT (all samples in memory). From PROJECT, DISKS goes back to the folder you were in; again, to the list of drives. EDIT opens TRIM / CHOP on the selected sample at once, even
  without putting it on a pad.
  LOAD THIS FOLDER fills the pads from the selected one on, one file per pad.
  PROGRAM: six subpages for the selected pad. The Q-Links follow the row in use (Q1-Q4 on the fields), + and - change pad.
  EDIT: ALL PADS applies the changes to all pads.
    SAMPLE   the pads, the sample, slice, mode, mute group, voices, level, pan, tuning, reverse, loop.
    LAYERS   up to 4 samples on the same pad, each with level, pan, tune, fine, slice and loop. LAYERS PLAY:
               BY VELOCITY    velocity chooses them. FROM VEL tells where each layer begins; all on AUTO = equal parts
               RANDOM         a random one at each hit             ROUND ROBIN    one after the other
               ALL TOGETHER   all together, each with its own level
               MORPH          the layers are in a row 1-2-3-4 and the MORPH knob fades from one to the next, also while
                              they play. Velocity (VEL > MORPH) and the LFO (LFO > MORPH) move it too.
             Tap a layer to select it; LOAD LAYER, TRIM LAYER and CLEAR LAYER work on that one.
    AMP      volume envelope, with a separate curve for attack, decay and release.
    FILTER   filter with its own separate envelope. ENV AMOUNT from -100% to +100%; VEL > CUTOFF ties the cutoff to velocity.
    LFO      one LFO per pad on level, pitch, filter, pan and morph. SYNC ties it to the tempo; START: EVERY HIT restarts it at
             each hit, FREE does not. FADE IN brings it in slowly.
    OUT      THE PROGRAM GOES TO is the output of the program (mixer channel, master, submix or physical output); OUT of the pad
             stays on TRACK to follow it, or takes a way of its own.
  LOOP: OFF, ON or PING PONG (forwards and backwards). LOOP FROM, in TRIM, is the point where the repeat begins: drag the LOOP
  tag on the wave or use the jog. It repeats from there to END. A pad with a loop plays as long as you hold it.
  LOOP XFADE, next to LOOP FROM, fades the end of the loop into what comes before LOOP FROM (the two ramps at the bottom of the wave):
  it is set as a percentage of the loop. If it says LIMITED, there is not enough sound before the loop: move LOOP FROM forward.
  PING PONG does not need it. THE LOOP, ON RELEASE (AMP page, or KEYS in keygroups): KEEP LOOPING keeps going round
  while the sound fades, PLAY ON leaves the loop and goes on in the sample past END. It needs a long enough RELEASE.
  TRIM opens on the selected pad. Tap the name at the top and the jog, Q1, + and - go through all samples of the project: START and
  END stay with the sample, and a pad takes them when it receives it. BACK TO returns to the pad.
  TRIM: drag START and END, or use the jog and Q1/Q2. Q3 scrolls, Q4 and two fingers zoom. SHIFT = one sample
  at a time. ZERO SNAP looks for click-free points.
  Audio edits (CROP, NORMALIZE, REVERSE, MONO) work on a copy that is saved in the project: the original
  file never changes. All pads with that sample follow, except for CROP: if
  other pads use the sample, only the selected one receives the cut. DUPLICATE gives the pad a version of its own.
  THE PADS in this page play the open sample, not the program. In TRIM: 1 from START to END, 2 looped, as set in LOOP (another hit
  stops it; START and END move while it goes round), 3 the 2 seconds before START, 4 what comes after END, 5
  backwards, 6 the last half second up to END, 7 the whole sample; the others like 1. In CHOP each pad plays its
  slice and selects it for fine tuning. To go to another pad of the program: + and -.
  CHOP: in equal parts, on the hits (HITS, with sensitivity) or by hand: tap the wave and then CUT HERE.
  LAZY CHOP: the first hit on a pad starts the sample, each further hit places a cut. STOP or the same
  button ends it. Then fine-tune each slice with START and END. SLICES LINKED moves two neighboring slices together.
  Slices are only start and end points: no new files. PUT THE SLICES ON places them on the pads.
  In these three pages UNDO and REDO apply to the sampler. STOP while the sequencer is stopped = silence.
  Programs are saved by themselves and with the project. Samples stay where they are, unless COPY SAMPLES INTO THE PROJECT is on.

KEYGROUPS (MENU: PROGRAM, on a track with a program Keys01-16)
  16 polyphonic programs: in MAIN choose TYPE = KEYS. The pads are a keyboard: + and - change octave, BANK goes up by 16 notes.
  Notes are recorded and edited in GRID as on KEY tracks. How to play them:
    PUT THIS FOLDER ON THE KEYS (in SAMPLES) puts each file on a zone and splits the keyboard by itself.
    The original note comes from the file name ("Strings C#3", with C4 = 60) or from the one written in the WAV or AIFF; if the file
    contains a loop, it turns on by itself. If the octaves are off: ROOTS -12 / +12, for all zones.
  KEYS shows the zones above the keyboard: tap a zone, or play a key, to select it. Each zone has LOW KEY, HIGH KEY
  and ROOT KEY. LEARN KEY: choose one of the three and play the key. AUTO KEYS splits the keys half way between one original note and
  the next; it turns itself off if you move LOW or HIGH. Zones can overlap: they play together.
  VOICES is the polyphony of the program: MONO, 2-32 notes, or FREE. The total goes up to 72 voices; each layer playing uses one.
  LAYERS, AMP, FILTER, LFO and OUT are the same as for the pads. FILTER also has KEYS > CUTOFF: the filter follows the keyboard.
  EDIT: ALL ZONES (on by default): every parameter goes to all zones. LEVEL, PAN, TUNE and FINE move them all by the same amount, so
    they stay balanced with each other; with ONE ZONE you only touch the selected one. The four layers always belong to a single zone.
  PITCH (also in DRUM programs): an envelope that bends the pitch. ENV AMOUNT goes from -48 to +48 semitones, VEL > AMOUNT
    reduces it on soft hits. For a kick: +24, short DECAY, SUSTAIN 0%.
  Envelope CURVES: from 0 (exponential) to 100 (logarithmic); 50 is a straight line.
  PORTAMENTO (PITCH page of keygroups): applies to the whole program.
    PORTAMENTO ON  EVERY NOTE = each note glides from the one before; LEGATO ONLY = only if the note before is still held;
                   SLIDE = like LEGATO but without a new attack: the sound already playing moves, like an 808. It needs VOICES
                   on MONO and notes that overlap in the sequencer.
    IT KEEPS       THE TIME = every jump takes the same time; THE SPEED = long jumps take longer (the time is per octave).
    IT MOVES       SMOOTHLY = smooth; IN SEMITONES = in steps.

SAVING A PROGRAM (PROGRAM > SAVE / LOAD)
  A drum program or a keygroup can also be saved on its own, to use it in other projects: folder home/front/Programs.
  COPY THE SAMPLES WITH IT on: the folder also contains the samples and can be taken to another machine. Off: the samples
  stay where they are; those edited here are saved anyway. LOAD AS NEW uses an empty program and puts it on the track;
  REPLACE changes the one on the track. Mixer channels are assigned again among the free ones of the open project.
  If you save again with the same name, the projects that already use it do not change. Mixer levels, pans and sends are not
  part of it. To delete one, remove its folder from the computer, if no project uses its samples.

BROWSING THE DRIVES (SAVE / LOAD and PROJECT)
  At the top left: PROGRAMS (or PROJECTS) goes back to the starting folder, DISKS shows all drives, UP goes up. Open a
  folder by tapping it twice, with OPEN FOLDER or by pressing the jog. SAVE and SAVE AS save into the folder you see.
  The internal Akai drives (acvs-content, az01-internal, az01-internal-sd) are read only for the whole app, ER-301 and its packages included:
  you can load sounds from there, never save, rename or delete. All your other drives can be read and written. If you installed Simurgh301
  on an internal drive, its own folder can still be written, because your projects are there.

PROGRAMS FROM OTHER MACHINES (SAVE / LOAD > DISKS)
  They load like ours, with LOAD AS NEW or REPLACE. The samples must be in the same folder as the program.
    .xpm  MPC (Drum and Keygroup)    .pgm  MPC1000 / 2500 / 500 and JJOS (DRUM and INST of JJOS2XL)    .akp  S5000 / S6000
  What comes in: samples and layers, velocity ranges, notes, tuning, levels, pans, loops, envelopes, filter, LFO, mute groups.
  Non-destructive slices: the cut points of MPC OS and the Chops of JJOS are inside the WAV. They come onto the pads with the program, and
  also when you load just the WAV: you find them in CHOP, ready to adjust or to put on the pads.
  Each time you load, what is missing is shown at the top. Not imported: effects, sliders, second filter; portamento and pitch envelope
  only come in from .xpm. The envelope times of .pgm and .akp are an estimate: adjust by ear. The original file is never changed; to keep
  the result, SAVE stores it as a program of ours. The .PAC programs of JJOS must first be opened with UNPACK on the machine.

RECORDER (MENU: RECORD)
  Records from the inputs or resamples from any point: outputs of the ER-301, mixer channels (after the fader),
  returns A-D, submixes, master, outputs 1/2 3/4 5/6. INPUT GAIN applies only to the inputs.
  START: RIGHT AWAY at once; ABOVE THRESHOLD when the sound goes above the threshold (it also keeps the tenth of a second
  before); NEXT BAR exactly at the start of the next bar: if the sequencer is stopped it waits for PLAY.
  LENGTH: free or a number of bars, it stops by itself: with NEXT BAR the loop is already in time.
  SAVE TO: the take goes among the samples of the project (SAMPLES > PROJECT); with PROJECT + A PAD also on the pad chosen in the
  PROGRAM and PAD fields. PLAY, EDIT, RENAME and DISCARD apply to the last one. Recording goes on even if you change page: the red text
  stays at the top and brings you back here.
  When you resample, the pad at 0 dB plays as loud as the original. The outputs also carry the click, the MASTER does not.
  MONITOR (off by default) sends the inputs straight to the master; it works in this page and, while
  recording, from the others too. Internal sources do not need it: you already hear them in the mix.

COLORS
  MENU > PADS / COLORS, COLORS field: goes from GRAPHITE to SILVER to LED. The choice is kept (home/front/theme.txt).

TIMING CORRECT
  OFF (below 1/4, or with the button in the T.C. page): it records exactly what you play, 960 ticks per
  quarter note. The value in brackets stays the one of grid, step recording and note repeat.
  NOTES ALREADY RECORDED: choose which notes (SELECTED, WHOLE TRACK, BARS, ALL TRACKS), the values, then DO IT.
    QUANTIZE TO and STRENGTH   towards the grid, fully or in part       SWING   written into the notes
    SHIFT TIMING               in ticks, forwards or backwards (the number in ms is next to it)
  UNDO takes it back. Real-time swing (MAIN and GRID) does not move the notes recorded with T.C. OFF
  nor those whose swing you have written: it is never added twice.
  To remove a written swing: quantize with SWING NONE and STRENGTH 100%.

PADS
  The number to the left of the arrow is what the panel sends, the one to the right is what reaches the sound.
  These settings belong to the machine, not to the project (home/front/pads.txt).

MIDI LEARN (MIDI page: MAPPING)
  The knobs and faders of a MIDI controller can move the mixer, the effects, the sampler, BEZIER, FOGG and the ER-301.
  1. In MAPPING touch LEARN. It stays on in every page, and you see it in orange at the top.
  2. Go to any page and touch a value: it is only chosen, it does not change.   3. Move the knob. Go on with the next one.
  4. Touch the orange LEARN at the top when you are done.
  ER-301       with LEARN on touch one of auto1 - auto16 in MAPPING, then in your patch choose the source with that name.
  THE LIST     what each knob moves, its value now, FROM and TO (the two ends of the knob; Q1 and Q2). REVERSE turns it the other way round.
               One knob can move several values; each value follows one knob. A mapping always moves the same program, whatever track is selected.
  KNOBS        CATCH: a knob takes hold only when it passes the value of now, so nothing jumps, and the top line says which way to turn.
               JUMP: the value goes at once where the knob is.
  In WRITE the movements are recorded as automation. Mapped knobs no longer reach the instruments of the MIDI tracks, the others do as before.
  Knobs that send 0 to 127 are supported, not endless ones that send + and -. The mappings are saved in the project, 256 at most.

CV TRACKS (MAIN: TYPE CV; only on the MPCs with CV outputs: Live II, X, One)
  A CV program plays one voice of an analog synth or a modular: one note at a time, the last one. There are eight, CV A to CV H.
  Pads, a MIDI keyboard, GRID, ARP, ratchets and scales work as on the other keys, microtonal scales too: the outputs are that precise.
  WHERE IT GOES   choose the output of PITCH, GATE, VELOCITY and MOD. CV A starts with pitch on CV 1 and gate on CV 2, CV B with 3 and 4...
  0 V IS THE NOTE the lowest note. From there the outputs reach five octaves (0 to 5 V, one volt per octave).
  GATE            EVERY NOTE: a gap of 3 ms before each note. LEGATO: overlapping notes keep the gate up, and only they glide.
                  TRIGGER: always 10 ms.
  GLIDE TUNE MOD  can be automated in AUTO and moved by the knobs of a controller (MAPPING). MOD is a free voltage: a filter, for example.
  OFFSET, OCTAVES tune the pitch output to your synth: OFFSET first, on a low note, then OCTAVES on a high one. They stay on this MPC, not in the project.
  CLOCK, RESET    a clock for the modular, straight or with the swing, and a pulse when you press PLAY. 5 ms, 5 V.
  THE OUTPUTS NOW shows the voltages and who uses each output; in red when there are two.
  The CV programs are saved in the project. On an MPC without CV outputs the tracks stay, silent.

CV TEST (MIDI page, only on the MPCs with CV outputs: Live II, X, One)
  A page to try the eight CV/gate outputs. They go from 0 to 5 V, one volt per octave, in 16384 steps.
  Touch an output, then a voltage; the jog wheel moves by semitones, with SHIFT by the smallest step. COUNT THE OUTPUTS gives one pulse on CV 1, two
  on CV 2 and so on; OCTAVES, SEMITONES and GLIDE play a pitch and a gate; LFO ON ALL 8 with UPDATES tells how fast the panel can go.
  On the Live II each jack carries two outputs, 1/5, 2/6, 3/7 and 4/8: a mono cable gives the first, a stereo to two mono cable gives both.
  Every test sets by itself the outputs it does not use to 0 V. Leaving the page or the app puts all the outputs to 0 V. The results are in simurgh301.log.

AUTOSAMPLE (RECORD: AUTOSAMPLE)
  Plays an instrument one note at a time, records it and makes a keygroup, already mapped and polyphonic: an old mono synth becomes a poly.
  WHAT PLAYS   MIDI OUT: an instrument outside; choose port and channel, and record from the INPUTS.
               INSIDE: a program of this sequence, or KEY 1-8 of the ER-301. It is recorded from its mixer channel, with its effects; for the
               ER-301 choose the outputs you use. A heavy patch becomes a keygroup, and you can switch the patch off.
               BY HAND: the screen says which note to play and waits until it hears it. PREVIOUS AGAIN and SKIP THIS NOTE while it runs.
  THE NOTES    FROM, TO and EVERY how many keys (64 notes at most). HOLD: how long each key stays down. TAIL: how long to wait after that, at
               most: when the sound is over it goes on by itself. VELOCITIES: 1 to 4, they become the layers. LOUDEST: the strongest one.
  LOOP         ON looks for a smooth loop in the part where the key is down, so notes last as long as you hold them. It works best with 2 or
               3 seconds of HOLD. Turn it OFF for plucked and percussive sounds. You can correct every loop in TRIM.
  VOLUME       AS PLAYED keeps the differences between the notes, ALL THE SAME makes them equal.
  NAME         touch it to choose the name before you start: keygroup and samples take it. A name already in use gets a number by itself.
               Renaming the keygroup later, or saving it with another name, renames its samples too.
  TEST plays one note, to set the level. START, and the sequencer must be stopped. Stopping halfway keeps the notes already done.
  At the end touch a note to see it. Dark red: nothing was heard. Orange: the input was too loud. RECORD IT AGAIN does only that one, and the
  rest of the keygroup stays as you left it. PUT ON TRACK gives the new keygroup to the track you are on. The samples are saved with the project.

BEZIER (MAIN: TYPE = BEZIER)
  A synthesizer with four operators in phase modulation, built on the Bezier oscillator of Fravarti Tools. 16 programs, each with its own mixer channel.
  Scales, arpeggiator, automation and effects work as on the other tracks. All its settings are in PROGRAM.
  OPERATORS    touch one to choose it, or use + and -. RATIO multiplies the pitch of the note (by halves; SHIFT by hundredths), FINE in cents.
               One cycle is two humps, one up and one down. BP is where one ends and the other begins. X1 and X2 lean their tips. W pulls the
               curve: low is round and full, 1.6 is almost a sine, high is straight lines. FEEDBACK: the operator moves itself.
               OUT LEFT and OUT RIGHT: how much you hear it. At zero it only moves the others. COPY and PASTE copy a whole operator.
  MATRIX       who moves whom, at audio speed: four grids, for PHASE, BP, X1 and X2. Rows are the operators being moved, columns those that
               move them. Drag a cell sideways, or choose a row and use Q1-Q4. An operator can move itself too. CLEAR empties the grid you see.
               What arrives is the operator with its envelope and its GAIN. With RATIO near zero an operator becomes an LFO.
  ENVELOPES    one per operator, the same as in the sampler. VEL > LEVEL: how much playing harder raises it. On an operator that moves
               others, harder means brighter.
  OUTPUT       levels, VOLUME, POLY (1 to 16, or MONO), GLIDE as in the keygroups, BEND RANGE for the pitch wheel and the PITCH BEND lane in AUTO, tuning, and where
               it goes in the mixer. All the BEZIER tracks together share 16 voices: when they run out, a released note gives way first, then
               the quietest.
  PRESETS      touch a sound to load it, or turn the jog to try them one after the other; UNDO goes back. 32 a page, + and - change page. SAVE THIS SOUND keeps yours in home/front/Bezier, for any project.

FOGG (MAIN: TYPE = FOGG)
  A granular synthesizer you play from the pads: every note is a cloud of small pieces (grains) of one sample. 16 programs, each with its own
  sample and mixer channel. Scales, arpeggiator, automation and effects work as on the other tracks. All its settings are in PROGRAM.
  THE SAMPLE   touch SAMPLE, choose a file or a sample of the PROJECT, then PUT IN FOGG. It is only read, never changed. EDIT THE SAMPLE opens
               TRIM / CHOP. ROOT, the key at which it sounds as recorded, comes from the file or its name when it is written there.
  CLOUD        POSITION: where the grains come from; touch the wave to move it. SCAN: how fast that point travels. 100% is the speed of the
               sample, 0 freezes it, below 0 goes backwards; the pitch does not change. START and END limit the zone, AT THE END says what
               happens there. SIZE and DENSITY: how long the grains are and how many; SYNC puts them in time. SHAPE: from soft to percussive.
               KEYS PLAY: PITCH is a normal keyboard. With POSITION every key starts from its own slice, at the original pitch; KEYS TO CROSS
               is how many keys cover the zone, starting from ROOT.
               NOTES START: AT POSITION, each on its own, or TOGETHER, where the notes of a chord follow the same moving point.
  CHANCE       how much each grain differs: position, time, size, level, pitch (free, semitones, octaves, octaves and fifths), REVERSE, WIDTH.
  ENVELOPES    level and filter of the whole note, as in the sampler.
  MOTION       an LFO for each note, what playing harder moves, VOLUME, POLY, and where it goes in the mixer.
  PRESETS      as in BEZIER. They work on any sample: your sample, POSITION, START, END and ROOT stay. Yours are in home/front/Fogg.
  All the FOGG tracks together share 8 notes and 128 grains. When there are not enough, the grains come a little less often.

AUDIO TRACKS (MAIN: TYPE = AUDIO)
  8 tracks that record and play sound from the drive, inside the sequence, next to the other tracks. The page is GRID (or PROGRAM).
  To record over a whole song, turn it into one long sequence first (SONG: TO SEQUENCE). A sequence can be 999 bars long.
  RECORDING    RECORD FROM: the inputs, the outputs of the ER-301, any mixer channel, return or submix, the MASTER. TRACK: mono or stereo.
               REC, then PLAY: after the count-in it records, and you see the waveform. It stops by itself at the end of the sequence or of
               the loop, then plays back at once. REC again stops recording and the music goes on; STOP stops everything.
               REC while the sequence is already playing starts right there (punch in). What was underneath is replaced, UNDO brings it back.
  IMPORTING    IMPORT (or SAMPLES, on an audio track): choose a file and touch PUT ON THE TRACK, or push the jog. It lands at the cursor, or at the
               start of the bar while playing. PROJECT lists the samples in memory, and they can go on the track too. WAV and AIFF of any length.
               A 48 kHz WAV is played from where it is, so do not move it: COPY SAMPLES ON puts a copy in the project. Any other file is
               converted into a new 48 kHz WAV next to the recordings, and you can already use it meanwhile. Your files never change.
               MAKE ROOM ON adds empty bars at the end when the file is longer than the sequence.
  HEAR THE INPUT  OFF at first, because with a microphone near the speakers it would whistle. WITH REC: only when REC is on. ON: always.
               It works for the inputs only, and you hear it through the channel of the track, with its effects.
  REC OFFSET   recordings from the inputs are already moved back by the delay of the audio card. If yours still sounds late against the
               drums turn it up, if early turn it down. It applies to the next recordings; with SHIFT it moves in tiny steps.
  EDITING      touch a section to choose it, or use + and -. Drag it to move it, drag its edges to shorten it or open it again.
               Q1 start, Q2 length, Q3 fade in, Q4 fade out; LEVEL with the jog. Everything lands on the T.C. grid: with SHIFT held, or
               T.C. OFF, it moves freely. CUT divides at the cursor; DELETE, COPY and PASTE (at the cursor) work on the section.
               Two fingers, or ZOOM, zoom in and out. Editing never changes the files: UNDO always brings everything back.
  TO SAMPLES   copies the section you chose into the samples of the project, as you hear it: trimmed, with its level and fades. From there it
               works like any other sample: TRIM / CHOP, pads, keygroups, FOGG. It is a copy: the audio track does not change.
               It stays in memory, so up to 20 minutes, and you can go on playing while it copies.
  MIXER        each track takes a free channel of its own the first time you open it, with its name: fader, pan, sends, effects and automation as for the other
               channels. RENAME gives it a name. GOES TO chooses another channel, a submix, the MASTER or an output pair.
  THE FILES    24 bit WAV, in the folder audio of the project, or in home/front/Audio until you save it. They are not kept in memory: they
               are written and read while playing, so use a good SSD or SD card. If the drive cannot keep up you read THE DRIVE IS TOO SLOW.
               Stereo takes 17 MB a minute, mono half. Recordings you no longer use are not deleted: you can remove them from the computer.
  TEMPO        the sound keeps its own speed: if you change tempo later, each section still starts in the right place but does not stretch.

PROJECTS
  A project is a folder in home/front/Projects: sequences, ER-301 with all its chains, Q-Links and the
  recordings that were only in memory. With COPY SAMPLES ON the samples in use go in too, and the
  folder can be copied to another machine. Without it, the samples stay where they are.
  At startup the last project opens again. Sequences are saved by themselves; the ER-301 only when you press SAVE.
  Nothing is saved by itself while the music plays: on some machines every write to the drive is a click in the sound.
  It happens a few seconds after STOP, or when you leave the app. Before you switch the MPC off, press STOP and wait five seconds.
  LOAD and NEW ask for confirmation and leave a copy of the previous sequences in Projects/before-last-load.txt.
  If a patch freezes the program, it is skipped at the next start: it still stays in the project.
  A project can be on any drive: if the drive is not there at startup, it begins from the last sequences saved.
  Projects with AUDIO tracks do not open correctly in versions before 40, those with BEZIER in versions before 44, those with FOGG in versions before 46.
  To delete a project, remove its folder from the computer.

TRACKS AND ER-301
  In MAIN each track has TYPE (ER-301, DRUM, KEYS, MIDI, MIDI DR) and PROGRAM, which scrolls only within that type. Going back to a type you
  find the last program chosen. Press the jog to go from TRACK to TYPE to PROGRAM.
  With TYPE ER-301:  PADS = pad1-16 and vel1-16;  KEY 1-8 = eight monophonic voices.
  KEY 1 is the sources key.oct, key.gate, key.vel; KEY 2 is key2.oct, key2.gate, key2.vel and so on.
  Each sequence has its own tracks and its own programs.
  The pads play the active track, also in the ER-301 page (the line at the bottom tells which one).

PRECISE VALUES
  Encoder              one click = one step; turn fast to accelerate
  SHIFT + encoder      fine steps (ten times smaller in most parameters)
  FINE / COARSE        switches between coarse and fine; in fine, SHIFT + encoder is extremely fine
  S3 (or SHIFT + S3)   with the parameter selected opens the numeric keypad to type the value
  Lists and menus      one click = one row
  SHIFT + Q-Link       fine adjustment. SHIFT with + and - or with the jog on the BPM field: 0.1 BPM

STEREO
  Tap buttons 1 and 2 (or 3 and 4) together: "linked" lights up and the two chains become one in stereo.

CONNECTING THE PADS TO ER-301 PATCHES
  Where you choose a source (for example the input of a chain or a modulation) you find these first:
    pad1+ pad5+ pad9+ pad13+   gates of the 16 pads
    clock    clk.4 clk.8 clk.16 clk.32       pulses from 1/4 to 1/32
    clock3   clk.8T clk.16T clk.24           triplets and 24 pulses per quarter note
    start    clk.bar clk.seq clk.start clk.run   each bar, each pass, at PLAY, high while playing
    clkSwing clk.8sw clk.16sw clk.32sw clk.24sw   the same, moved by the swing of the sequence like the notes
             The other clocks are straight whatever the swing. They all run only during PLAY.
    key1 ... key8              the eight voices: oct (V/oct), gate, vel
    Qlink                      q1-q4, the four knobs (0-1)
    vel1+ ...                  velocity of the pads
  Q-Link curve: tap Q1-Q4 in the ER-301 page.
    LIN  linear 0-1       EXP  fine at the bottom, fast at the top
    LOG  fast at the bottom, fine at the top      +/-  from -1 to +1, with zero half way
  How much it acts depends on the gain and bias of the modulation. For the Q of a filter: bias 0, gain 1, LOG curve.
  Example: an ADSR with gate = pad1, opening the level of an oscillator.

EXITING
  Red X at the top right, held for one second. The MPC app starts again.
  If the screen does not respond: hold SHIFT, then hold STOP for two seconds.

SAVING
  The sequencer saves itself, when stopped and on exit, in home/front/sequencer.txt.
  ER-301 patches are saved with the project (PROJECT page) or with the usual Quick Save.

ER-301 RECORDINGS
  They go to home/front/ER-301/recorded. When you confirm, the file is already written to the drive.
  If "NOT saved!" appears the recording is not lost: choose another name or another folder.

OTHER DRIVES
  Where you choose or save a file in the ER-301, the S1 "Drives" button shows all drives connected to the MPC (sticks, SD, SSD).
  M5 goes up one folder, M6 opens it; "Home" goes back to home/front.
  If a drive changes name the samples are found again by themselves, as long as the folder inside the drive is the same.
  This also works for chains saved on a real ER-301: connect its SD card, or copy its folders into home/front.

EXTERNAL UNIT PACKAGES
  1. Copy the .pkg files of the ER-301 as they are into home/front/ER-301/packages.
  2. In the ER-301 go to ADMIN mode, Package Manager, choose the package and press install.
  Those for the hardware ER-301 work. Those for the PC or Mac emulator do not ("not built for the MPC").
  If "needs functions..." appears, the package uses parts of the firmware that are missing here: send me the log.
  Updating a package: first uninstall the old version. Do not use "uninstall all": it removes core too.

LIMITS OF THIS VERSION
  CV outputs 5 to 8 and the CV outputs of the MPC X and One have not been tried yet. On the MPC One the sound is converted from 48 to 44.1 kHz, the only rate its card accepts. The KEY voices of the ER-301 are monophonic. AUDIO tracks
  follow tempo changes only where TEMPO LOCK is on. MP3 files cannot be loaded. The touch strip of the MPC Key 37 does nothing yet.

IF SOMETHING GOES WRONG
  Crash while opening a project: at the next start the app puts that project aside in PROJECT, as "After a crash", and starts with an empty one.
  Please report it on the GitHub page of Simurgh301, with the file simurgh301-crash.log and, without the samples, that folder.
  Frozen program: after about 20 seconds the MPC app comes back. Last resort: turn the machine off and on again.
  Upside-down picture: write 90 (or 270, the opposite of what the log says) in a file named rotation.txt next to simurgh301.sh; if only the
  touch is mirrored, do the same in touch.txt. The log is simurgh301.log (updated every 30 seconds; the one of the time before is simurgh301-previous.log): please
  add it to any problem report. It lists the names of your projects, samples and MIDI devices: read it first if you prefer to keep them private.

START PICTURE AND ABOUT
  The picture at the start stays for two seconds in all, loading included: a touch takes it away. You can use your own: a .png file named
  splash.png, up to 1280 x 800, in the home folder of Simurgh301. The bar passes at the bottom, from 732 to 744. Delete the file to go back.
  MENU > ABOUT: version, authors, thank yous and the mecha. The drawings are in the art folder, with their own license.

SUPPORT THE PROJECT
  Simurgh301 is free, and always will be. If you like my work, you can support me with a donation: paypal.me/fravartitools
  It is never required, and nothing is locked without it.

AUTHORS
  Giona Vinti (Fravarti Tools): the idea, the design, the choices and the tests on the real machine.
  Srosh: the code. Srosh is the name Giona gave to Claude, the AI model made by Anthropic, while working on this together.

THANK YOU
  Brian Clarkson (Orthogonal Devices), who designed the ER-301 and gave its firmware to everyone as open source: nothing here would exist
  without that gift. stolmine, for the fork Simurgh301 is built on, and all the authors of ER-301 units and patches. Ableton, for making Link
  open source. TheKikGen, for years of public documentation of how the MPC works inside. smashdownbabylon, for sharing how its CV outputs are
  driven. Emilie Gillet (Mutable Instruments): the controls of our granulator are inspired by Clouds. JJOS and the classic MPCs, for showing
  how fast and direct a sequencer can be. Manuel Op de Coul and the Huygens-Fokker Foundation, for Scala: its file format, and its
  archive, are how the tunings of the whole world travel from one instrument to another. The authors of all the free libraries listed in LICENSE.md. And you, for playing it.
  The beta testers, who put a very young program on their own MPCs and wrote back with patience:
    Valley B         instagram.com/beatsonvan            Richard Devine   instagram.com/richarddevine
    Pete Cannon      instagram.com/petecannon            Opser            rexistenz.bandcamp.com
  Bank Side Leopards (instagram.com/banksideleopards), who began the version for the Akai Force: his button map and his tests are in it.
  DustFace, who opened the way to the MPC Key 37: his reports and his video are behind that version.

LICENSES: Simurgh301 is free software, GNU GPL version 2 or later, with no warranty of any kind. It is built on the ER-301 by Brian Clarkson
(Orthogonal Devices) in the Stolmine fork, MIT license, and contains Ableton Link. Full list in LICENSE.md, texts in the licenses folder,
complete source code in the source folder. It is not a product of Akai, Ableton, Orthogonal Devices or Anthropic.
