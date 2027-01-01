# Android Auto+, trial fork with head-up display and FM

> [!WARNING]
> **This is an unofficial fork of [aaayd/SensusAndroidAutoPlus](https://github.com/aaayd/SensusAndroidAutoPlus), and a trial version.** It is not made or supported by the makers of Android Auto+.
> For normal use, take the original. Please do not report problems with this fork there.
>
> It is based on the beta 3.8.30 (commit [`0e81976`](https://github.com/aaayd/SensusAndroidAutoPlus/commit/0e81976)); what the original has changed since then is not in it. It was made with an LLM too. Builds up to hud15 were tried in one car, a Volvo V60 of 2020 with an IHU 3.2; the later ones, hud16 and the present hud17, have been tested on a PC only.
>
> **Privacy:** at a roundabout this trial build keeps a gray picture of the top of the live map, with the name of the street, beside its log and on a USB stick that is in the car. While the car's own radio plays, the log also gets the texts of the radio, so which stations you hear. Look at both before you share your logs.

What is different here:

- **Head-up display:** the next turn is sent to the car's own `DIMManager.exe` over its message queue, after the work of [Elliot Nash (icanflyit)](https://github.com/elliotnash/SensusAndroidAutoPlus/tree/feat/hud), instead of by a library that is loaded into that program. The turn comes ten seconds ahead unless set otherwise, with the lanes below the arrow, if the phone tells them. Waze does not tell the exit of a roundabout, so that is read from its card on the live map. **This is a trial and may be wrong:** follow the map and the road, not the arrow. Once one is in a roundabout, what was shown before it stays until the next turn.
- **FM with the map:** when the car closes the app because the radio is chosen, a small second program (`behind/main.c`) takes over the phone and keeps the live map on the driver display. Opening the app again makes the car stop the radio; with *Car audio: Stays on* the app asks the car to go on with it. In the one car FM then played on beside the open app. DAB has not been tried. While FM plays it is silent only as long as a direction is spoken. Choosing another station on the car's own page closes the app, and the buttons on the wheel do not reach it then.
- **Music on the live map** can be switched while the phone is connected; the phone is connected anew once if its map has no room for the song yet.
- **Finding the station:** while the car's own radio plays, what the unit's programs ask each other is read along and goes to the log, to find how the car names its station and changes it (`src/station.c`). Nothing is written there.
- **No phone over Bluetooth internet:** that way is too slow for pictures, so it is left out of the search.
- **Car audio** comes as *Stays on* here; the original's *Car's own* can be chosen.
- **Protocol 1.6** is asked of the phone unless `protocol_43 = 1`, so that it draws its own card with the next turn into the live map: the way out of a roundabout is read from that card.
- **Volvo's own bar** below the live map can be left empty, or show the arrival or the next turn.
- **The live map** gets 20 pictures a second unless set otherwise (`live_map_fps`).
- **Logs**, and the pictures of the map named above, are also copied to a USB stick that is in the car.

The rest of this page is that of the original.

---

> [!NOTE]
> Yes, this is almost entirely written by an LLM. Do with that what you will.

Android Auto on the full screen of Volvo Sensus head units with software 3.0, 3.1 or 3.2, by cable or Wi-Fi, with picture, touch, music and spoken directions,
and the song or the next turn on the driver display.
It is an app of its own and changes nothing in the car's system.

> [!CAUTION]
> **Installing unofficial software can permanently damage your car's head unit.** This software is provided as is, with no warranty. You use it entirely at your own risk, and the authors accept no responsibility for any damage.
>
> **It supports the IHU 3.0, 3.1 and 3.2.** [About the 3.0 and 3.1](docs/DETAILS.md#the-ihu-30-and-31)
>
> Apps have full access to the head unit. Only install apps from people you trust.

> [!IMPORTANT]
> **This project is not affiliated with Volvo or Google in any way**, and **no Volvo VBF files or firmware are included or will be provided.** "Android Auto" is a trademark of Google.

## How to connect

You need a Sensus **IHU 3.0, 3.1 or 3.2** that has the car's own Android Auto, and an Android phone with Android Auto set up.

1. Install Android Auto+ with [Homebrew](https://github.com/aaayd/SPAppstore).
2. Turn off auto-launch of the car's own Android Auto. On an IHU 3.0 there is [a build that does without this](docs/DETAILS.md#beside-the-cars-own-android-auto).

**By cable:** plug the phone in with a data cable, in the socket that the car's own Android Auto uses, unlock it, and open Android Auto+. If nothing happens, try the car's other USB socket. Accept what the phone asks the first time.

**By Wi-Fi:** let the car join the phone's hotspot, tap *Start head unit server* in the phone's Android Auto settings, and open Android Auto+. That menu item
has to be [unlocked once](docs/DETAILS.md#wi-fi-once-on-the-phone).

Settings, logs, the certificate and building it yourself: [docs/DETAILS.md](docs/DETAILS.md).

## Thank you

A big thank you to **Joker**, for his IHU 3.0 and 3.1 implementation and for bringing maps to the driver display (DIM).

## Credits

- [Android Auto+](https://github.com/aaayd/SensusAndroidAutoPlus) by aaayd and its contributors: the app itself, which this fork only changes in a few places
- [Elliot Nash (icanflyit)](https://github.com/elliotnash): the way to the head-up display, from [their fork](https://github.com/elliotnash/SensusAndroidAutoPlus/tree/feat/hud) and [sensus-hud-research](https://github.com/elliotnash/sensus-hud-research)
- cozalp, donaldchi and Michael Schlatter Tao, for what they found about the head-up display and offered to Android Auto+ (its pull requests 60, 50 and 61): how the car tells that an arrow is drawn, showing a turn only when it is near, how to know the car's program, and arrows drawn ahead
- hud11, a build of this fork made with OpenAI Codex: the ideas for the test in a parked car only, for a roundabout without an angle, and for a turn whose distance is not known yet. They were written anew for hud12
- [mib2q-carplay](https://github.com/kamgurgul/mib2q-carplay) by kamgurgul (GPL 3.0): the idea, and the proof in a car, that the phone can be told of other edges for its map while it runs (message 0x8009). No code of theirs
- [SensusCarPlay](https://github.com/klusekP/SensusCarPlay-Source) by klusekP: showed in a car that a second program goes on when the unit ends the app, how a car gives its sound, and how to ask it for the radio again
- [OpenAuto Prodigy](https://github.com/mrmees/openauto-prodigy) and [open-android-auto](https://github.com/mrmees/open-android-auto) by mrmees, which this app is made after, and whose head unit certificate it reuses
- [aasdk](https://github.com/opencardev/aasdk) and [openauto](https://github.com/opencardev/openauto) by opencardev
- [OpenIHU](https://github.com/x119/OpenIHU) by X119 and [sensus-sdk](https://github.com/sls13n/sensus-sdk) by sls13n
- [FFmpeg](https://ffmpeg.org) by its developers: the decoder of the map, and the tables for the music
- [BearSSL](https://bearssl.org) by Thomas Pornin, and Google's [Material Symbols](https://github.com/google/material-design-icons)

Everything in full, with licences: [THIRD-PARTY.md](THIRD-PARTY.md). Android Auto+ is under the [GPL 3.0](LICENSE).
