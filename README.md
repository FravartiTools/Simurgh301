[![Simurgh301: the ER-301, a 64-track sequencer and a sampler, running on your Akai MPC](docs/images/banner.jpg)](https://fravartitools.github.io/Simurgh301/)

# Simurgh301

**The ER-301, a 64-track sequencer and a sampler, running on your Akai MPC.** By **Giona Vinti** (Fravarti Tools) and **Srosh** (Claude).

[<img src="docs/images/download.png" alt="Download Simurgh301" width="360">](https://github.com/FravartiTools/Simurgh301/releases/download/v1.0-beta.8/Simurgh301-1.0-beta-8.zip) [<img src="docs/images/donate-small.png" alt="Donate with PayPal" width="170">](https://paypal.me/fravartitools)

**Version 1.0 beta 8**, 31 MB, for MPC OS 3.11 &nbsp;·&nbsp; [**Web page**](https://fravartitools.github.io/Simurgh301/) &nbsp;·&nbsp; [How to install it](#installing) &nbsp;·&nbsp; [What is new](CHANGELOG.md) &nbsp;·&nbsp; [All the versions](https://github.com/FravartiTools/Simurgh301/releases)

![The MAIN page](docs/images/main.png)

Simurgh301 is a free, standalone app for the Akai MPC. It starts from the **Launchers** page of MPC OS and brings together the modular architecture of the
[ER-301](https://github.com/odevices/er-301), in the [Stolmine fork](https://github.com/stolmine/er-301-stolmine), with a pad-based sequencer, a sampler,
two synthesizers, a full mixer, MIDI and Ableton Link.

It installs nothing in the machine and does not write to the internal Akai drives: they are read only for the whole app, ER-301 included. While it runs, the MPC app is closed; when you exit, it comes back.

> **This is a beta.** Save your MPC project and turn your speakers down before the first start.

## What is inside

- **ER-301**: chains, units, presets and scopes, played by the sequencer and the pads.
- **Sequencer**: 64 tracks, songs, swing, probability, ratchets, arpeggiators, scales, step recording, automation.
- **Sampler**: 32 drum programs of 64 pads and 16 keygroups, 4 layers per pad, chop and lazy chop, resampling, autosampling of your synths.
- **STEMS**: split a sample into drums, bass, vocals and everything else, on the MPC itself, while you keep playing.
- **TEMPO LOCK**: loops and audio tracks that follow the tempo, speed and pitch together, as on the old samplers.
- **Tunings**: scales from many traditions, Scala files, and FIND SCALE, which finds the tuning of a recorded melody.
- **BEZIER**: a four-operator synthesizer built on Bezier waves, 16 voices.
- **FOGG**: a granular synthesizer, 8 notes and 128 grains.
- **Audio tracks**, recorded and played from the drive.
- **Mixer**: 64 channels, 4 sends, 4 submixes and four effects at every point: EQ with spectrum, compressor with sidechain, reverb, tape echo, granulator, scope and more.
- **MIDI**: DIN, USB and network, clock in and out, MIDI learn, MPE. **CV** tracks on the models with CV outputs. **Ableton Link**.

| | |
|---|---|
| ![GRID](docs/images/grid.png) | ![Mixer](docs/images/mixer.png) |
| ![EQ with spectrum](docs/images/eq.png) | ![FOGG](docs/images/fogg.png) |
| ![BEZIER](docs/images/bezier.png) | ![TRIM](docs/images/trim.png) |
| ![ER-301](docs/images/er301.png) | ![STEMS](docs/images/stems.png) |

## Which MPC

You need **MPC OS 3.11** with the Launchers page.

| Model | State |
|---|---|
| MPC Live (mk1) | Tested: it is developed on this one |
| MPC Live II | Runs, tried by one tester; CV outputs 1-4 checked, 5-8 not yet |
| MPC X | Runs, tried by one tester; CV outputs not checked yet |
| MPC Key 37 | Runs, tried by one tester: sound, keyboard, octave buttons and volume checked; the touch strip does nothing yet |
| MPC X SE, One, One+ | Supported in the code, **never tried on the real machine** |
| Key 61, Force, Live III, XL, Gen 2 models | Not supported: it does not start |

Do you have a One, or an X SE? Your report is worth a lot: see [BETA-TESTERS.txt](BETA-TESTERS.txt).

## Installing

1. Download [**Simurgh301-1.0-beta-8.zip**](https://github.com/FravartiTools/Simurgh301/releases/download/v1.0-beta.8/Simurgh301-1.0-beta-8.zip) (not the green *Code* button: that is the source). The older ones are in [Releases](https://github.com/FravartiTools/Simurgh301/releases).
2. Unzip it and copy the whole `Simurgh301` folder into `Launchers`, on the USB stick, SD card or drive you use for your Launchers.
3. Save your MPC project. Open the Launchers page on the MPC and tap **Simurgh301** once.

To exit, hold the red **X** at the top right for one second.

**Updating:** replace everything in the folder **except `home`**, which holds your projects, sounds and settings.

**Your own start picture:** put a `splash.png`, up to 1280 x 800, in the `home` folder. Your version of the Simurgh is welcome there!

**The manual**, with pictures: [English](https://fravartitools.github.io/Simurgh301/manual.html), [Italiano](https://fravartitools.github.io/Simurgh301/manuale.html), or as a [PDF](https://fravartitools.github.io/Simurgh301/Simurgh301-manual.pdf) in both languages. The text version, [README.txt](README.txt), is also in the download.

## Support the project

Simurgh301 is free, and always will be. If you like my work, you can support me with a donation. It is never required, and nothing is locked without it.

[<img src="docs/images/donate.png" alt="Donate with PayPal" width="230">](https://paypal.me/fravartitools)

## Something went wrong?

Open an [issue](../../issues) and attach `simurgh301.log` (or `simurgh301-crash.log`) from the `Simurgh301` folder. The log lists the names of
your projects, samples and MIDI devices, and issues are public: read it first, and remove what you prefer to keep private.

## Privacy

Simurgh301 does not look for passwords, accounts or Wi-Fi settings, and sends nothing over the internet: no statistics, no update check. Only Ableton Link, when it is on, talks to the devices of your local network, about tempo, bar and start / stop.

- The log stays on your drive until you send it. It contains no passwords, and from beta 6 it leaves out the names of your drives and of the computers connected by network. It still lists projects, samples and MIDI devices: read it before you attach it to an issue, because issues are public.
- The app sees the folder with the network settings of the machine as empty.
- Launchers run with full rights on the machine, all of them, and so do the packages you install in the ER-301: use only those you trust. The whole source code is here for everyone to check.

## Building

See [BUILDING.md](BUILDING.md). The comments in the Simurgh301 code are in Italian.

## Authors

- **Giona Vinti** (Fravarti Tools): the idea, the design, the choices and the tests on the real machine.
- **Srosh**: the code. Srosh is the name Giona gave to [Claude](https://claude.ai), the AI model made by Anthropic, while working on this together.

## Thank you

**The beta testers**, who put a very young program on their own MPCs and wrote back with patience:

- [**Valley B**](https://www.instagram.com/beatsonvan)
- [**Richard Devine**](https://www.instagram.com/richarddevine/)
- [**Pete Cannon**](https://www.instagram.com/petecannon/)
- [**Opser**](https://rexistenz.bandcamp.com/)
- [**Bank Side Leopards**](https://www.instagram.com/banksideleopards/), who began the version for the Akai Force
- **DustFace**, who opened the way to the MPC Key 37

**The people whose work this is built on, or inspired by:**

- **Brian Clarkson** ([Orthogonal Devices](https://github.com/odevices/er-301)), who designed the ER-301 and gave its firmware to everyone as open source. Nothing here would exist without that gift.
- [**stolmine**](https://github.com/stolmine), for the [firmware fork](https://github.com/stolmine/er-301-stolmine) Simurgh301 is built on, and all the authors of ER-301 units and patches who keep the module alive.
- **Ableton**, for making [Link](https://github.com/Ableton/link) open source.
- [**TheKikGen**](https://github.com/TheKikGen/MPC-LiveXplore), for years of patient, public documentation of how the MPC works inside.
- [**smashdownbabylon**](https://github.com/smashdownbabylon/mpc-cv-calibration), for sharing how the CV outputs of the MPC are driven.
- **Manuel Op de Coul** and the [**Huygens-Fokker Foundation**](https://www.huygens-fokker.org/scala/), for Scala: its file format, and its archive, are how the tunings of the whole world travel from one instrument to another.
- **Weinan Tong** and the other authors of [**SCNet**](https://github.com/starrytong/SCNet), the network behind STEMS.
- **Émilie Gillet** (Mutable Instruments): the controls of our granulator are inspired by Clouds.
- **JJOS** and the classic MPCs, for showing how fast and direct a sequencer can be. Inspiration only: no code of theirs is in here.
- The authors of Lua, SDL, FreeType, FFTW, ALSA, miniz, LodePNG and the other free libraries listed in [LICENSE.md](LICENSE.md).

And thank you, for playing it.

## The Simurgh

In Persian myth the Simurgh is the great bird that has seen everything and heals with its feathers. Ours carries a 16-pad grid on its shoulder, a mixer channel on
every blade of its wings, and a jack for a lance.

![The Simurgh301 mecha, piece by piece](docs/images/mecha.jpg)

Make your own version of it! The artwork is by Giona Vinti (Fravarti Tools), under [CC BY-NC-SA 4.0](https://creativecommons.org/licenses/by-nc-sa/4.0/): share it and
change it as you like, say where it comes from, keep the same license, and do not sell it.


## License

Simurgh301 is free software under the **GNU GPL, version 2 or later**, with **no warranty of any kind**: you use it at your own risk.

All the parts it is made of, with their licenses, are in [LICENSE.md](LICENSE.md). The Simurgh301 artwork is not under the GPL: it has its own license, written above.

Simurgh301 is not made, approved or endorsed by Akai Professional, inMusic, Ableton, Orthogonal Devices or Anthropic, and contains no Akai software. Their names are
trademarks of their owners, used here only to say what the app works with.
