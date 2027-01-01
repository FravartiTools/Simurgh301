# Changelog

## 1.0 beta 8 - 1 January 2027

Three sources of clicks and glitches removed. Thanks to Valley B, who kept looking for them with us.

- Fixed: while the music played, changing the TYPE or the PROGRAM of a track, COPY TRACK, UNDO and REDO stopped the notes of all the other tracks, and the arpeggios and audio tracks with them. Now only the track you change is touched.
- Fixed: on some machines every write to the drive is a click in the sound, and the app saved by itself after moving a fader or opening a folder. Nothing is saved by itself while the music plays any more. It happens a few seconds after STOP, or when you leave the app: **before you switch the MPC off, press STOP and wait five seconds.**
- Changed: volume, pan and sends moved by hand are smoother on long, low notes.
- The log says which faders moved and what kind of drive the MPC has.

## 1.0 beta 7 - 1 January 2027

- New: **STEMS**, in TRIM. It splits a sample of up to one minute into drums, bass, vocals and everything else, on the MPC itself. On the MPC Live a loop of up to 9 seconds takes about 50 seconds. You can keep playing: if the music needs the processor, it slows down. The parts can become new samples, a new drum program, or one sample without the parts you leave out.
- New: **TEMPO LOCK**, for samples and for the sections of the audio tracks. Say how many beats a loop is, and it follows the tempo, speed and pitch together.
- New: **FIND SCALE**, in TRIM. It listens to a recorded melody and finds its tuning, which you can play at once or save as a Scala file.
- New: **MPC Key 37**, tried by one tester. The touch strip does nothing yet.
- New: TO SAMPLES, in the audio tracks: a section becomes a sample of the project.
- New: the pitch wheel bends BEZIER and FOGG too, with their own BEND RANGE.
- New: a button to change the time signature on the MAIN page, and a clear panel for it in BARS. It warns you before notes are lost.
- Changed: with LOOP off a sequence plays from the beginning to the end and stops.
- The log of the time before is kept, as `simurgh301-previous.log`.

## 1.0 beta 6 - 31 December 2026

- New: the internal Akai drives are read only for the whole app, the ER-301 and its packages included. You can load sounds from there, never save, rename or delete. All your other drives work as before. If Simurgh301 itself is installed on an internal drive, its own folder can still be written, because your projects are there.
- New: the app sees the folder with the network settings of the machine as empty.
- New: the log leaves out the names of your drives and of the computers connected by network. See Privacy in the README.
- Fixed: at the start the lights of some buttons could stay off until they were used. They are now sent a few at a time, and repeated: a light that gets lost comes back by itself.

## 1.0 beta 5 - 30 December 2026

- New: the Simurgh301 mecha at the start, for two seconds in all, loading included. A touch takes it away. You can use your own picture: `splash.png` in the `home` folder.
- New: MENU > ABOUT, with the version, the credits and the mecha.
- Fixed: fast changes of volume, pan and sends, in the mixer and on the pads, could click on bass and held notes. They are now smoothed.
- The first line of the log says the version.

(Beta 4 was only for the testers.)

## 1.0 beta 3 - 29 December 2026

First public version.

- Fixed: the app closed when a knob, fader or wheel of a MIDI controller moved while a FOGG, BEZIER, AUDIO or CV track was selected.
- If a project makes the app crash while it opens, the next start puts it aside, as "After a crash", and begins with an empty one.
- EQ with a real-time spectrum, SCOPE effect, CV tracks and CV TEST page, MIDI learn.
