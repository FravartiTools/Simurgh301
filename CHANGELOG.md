# Changelog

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
