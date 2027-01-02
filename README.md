# AA+ HUD&Radio

Android Auto on the full screen of a Volvo Sensus head unit, with the next turn on the head-up display and the car's own FM and DAB radio beside the map.

**An unofficial fork of [Android Auto+ by aaayd](https://github.com/aaayd/SensusAndroidAutoPlus)**, which does almost all of the work.

> [!WARNING]
> It is not made or supported by the makers of Android Auto+. Please do not report problems with this fork there.
>
> **On 2 January 2027 the center screen of the test car went black with an earlier version, hud23, and came back only after some minutes.** The cause is not known, and this app is not ruled out. It was not seen again in the few starts of the car with hud24 to hud27 that day. Do not install this if you cannot do without your center screen.
>
> **Version 1.0 itself has not been started in a car yet.** A build shortly before it, hud27, ran in the test car on 2 January 2027: fetching the logos worked there, and so did winding with the next button. What changed after that was only tried on a PC: how the logo of a station is found, logos outside the Netherlands, the choices for the driver display, and CarLife.
>
> Earlier versions have been driven with in **one car only**: a Volvo V60 of 2020 with an IHU 3.2, a 12.3-inch driver display and a head-up display. It has not been tried in a car without a head-up display, nor on an IHU 3.0 or 3.1.

> [!CAUTION]
> **Installing unofficial software can permanently damage your car's head unit.** This software is provided as is, with no warranty. You use it entirely at your own risk, and the authors accept no responsibility for any damage. Apps have full access to the head unit.

**Download:** [AAplus-HUD-Radio-1.0.vbf](https://github.com/Dennisd80/SensusAndroidAutoPlus/raw/main/packages/0x000000DA-1.0.vbf) ([release notes](https://github.com/Dennisd80/SensusAndroidAutoPlus/releases/tag/v1.0)), or with [Homebrew](#with-homebrew). Versions have numbers of their own from 1.0 on; the one before it was 3.8.30-hud29. It is based on the original's beta 3.8.30, with some of what came after that.

## What it adds

### FM and DAB beside Android Auto
- The car's own radio plays on while Android Auto is on the screen. It is silent only while a direction is spoken.
- A bar above the map shows the station, with buttons for the previous and the next one. *Settings → Advanced → Station bar*: always there, for a while after a change, only the buttons on the wheel, or off.
- A radio page with FM, DAB and the favourites saved in the car. Tap the name of the station in the bar to open it, and *Map* to go back.
- The buttons on the steering wheel change the station in full screen. **Open Volvo's own FM or DAB page once after each start of the car, then open this app again:** the buttons work only after that.
- The logos of the stations, if you want them: tap *Logos* on the radio page. Off as it comes. The car then fetches them once over the phone's internet, from the broadcasters' own servers for radios (RadioDNS), also outside the Netherlands, and keeps them. Not every station has one there; the others keep their first letter. [What goes out](#privacy).
- The name of the station can stand below the map on the driver display.
- If you open Volvo's own radio, a small second program keeps the live map on the driver display.

The radio page and the bar are light by day and dark at night, as the phone's map.

| | The bar above the map | The radio page with DAB | The radio page with FM |
|---|---|---|---|
| **Day** | <img src="docs/fork/station-bar-day.png" width="220" alt="The map in full screen with a bar above it: the station, and buttons for the previous and the next one"> | <img src="docs/fork/radio-dab-day.png" width="220" alt="The radio page: what plays, the previous and next buttons, and the list of DAB stations"> | <img src="docs/fork/radio-fm-day.png" width="220" alt="The radio page with FM: the list of stations with their frequencies"> |
| **Night** | <img src="docs/fork/station-bar-night.png" width="220" alt="The map in full screen with a bar above it: the station, and buttons for the previous and the next one"> | <img src="docs/fork/radio-dab-night.png" width="220" alt="The radio page: what plays, the previous and next buttons, and the list of DAB stations"> | <img src="docs/fork/radio-fm-night.png" width="220" alt="The radio page with FM: the list of stations with their frequencies"> |

| The small view | A tap on the name there |
|---|---|
| <img src="docs/fork/small-view-day.png" width="300" alt="The small view with the bar of the station above the map"> | <img src="docs/fork/small-view-choice-day.png" width="300" alt="The bar now has the choices FM, DAB, Favourites and List"> |
| <img src="docs/fork/small-view-night.png" width="300" alt="The small view with the bar of the station above the map"> | <img src="docs/fork/small-view-choice-night.png" width="300" alt="The bar now has the choices FM, DAB, Favourites and List"> |

*Made on a PC from the screens of the app itself. The map is a drawn example, and the stations are examples.*

### The head-up display
- The next turn of Google Maps or Waze on the windscreen: the arrow, the distance, the road and the lanes, drawn by the car itself. Nothing is loaded into the car's own program.
- *Turn appears*: always, 30, 20 or 10 seconds ahead, or *Auto*, which goes by the speed of the car.
- Roundabouts in Waze have an arrow too, read from Waze's card on the live map.
- *Volvo's bar*, the car's own line below the map, can be empty, or show the arrival or the next turn.

**This may be wrong:** follow the road and the map, not the arrow.

### And
- Hold the next or previous button to wind within a song, if the music app on the phone can do that (made by samazak). With the radio a press stays a step to the next station.
- The card with the next turn on the live map can be the phone's, ours or none: *Settings → Driver display → Turn by turn*. Map switched off there gives the driver display back to the car (by aaayd).
- CarLife over Wi-Fi, which Xiaomi CarWith, OPPO Car+ and vivo Jovi InCar speak too: *How to connect → CarLife*. Made by don2ccc for Android Auto+. With it there is no map on the driver display and there are no turns on the head-up display. Not tried with a phone in this fork.
- Music on the live map can be switched while the phone is connected.
- Logs are copied to a USB stick that is in the car. [Look at them before you share them.](#privacy)

Everything else is as in the original.

## Known problems

- **Black center screen:** seen once with hud23, see above. The cause is not known.
- **Buttons on the wheel:** after each start of the car they change the station only once Volvo's own radio page has been open. In the small view they never do; use the buttons in the bar there. Before that the car does not tell which way was pressed in any place that was found.
- **Head-up display:** it was last seen to work on the road with hud17. From hud24 on it has not been tried while driving yet.
- **Opening Volvo's own radio closes the app.** The map on the driver display comes back after some seconds; spoken directions and the head-up display wait until you open the app again.
- **With the head-up display on, use one navigation at a time:** the phone's or the car's own. Both write to the same place.
- **The new name and installing this over an older version** have not been tried in a car.
- **CarLife** has not been tried with a phone in this fork. Its author tried it in a car with Android Auto+.
- **With *Turn by turn* on *Off* or *Ours***, a roundabout of Waze has only the word on the head-up display: the arrow is read from the phone's own card.
- **Logos of stations** are missing for stations that do not offer one by RadioDNS, such as those of the BBC and of Radioplayer. Outside the Netherlands a DAB station gets one only if its broadcaster is on FM too. The new texts are in English only. Winding was tried with the next button only.

## Privacy

Nothing of the log is sent anywhere. Logs are copied to a USB stick that is in the car. While the car's radio plays, the log gets the texts of the radio, so which stations you hear. Pictures of the map at a roundabout, with the name of the street, are kept only if you ask for that (`map_tops = 1` in `settings.txt`).

**With the logos on**, and only then, the app goes to the internet:
- It asks Google's public address book (`dns.google`) who the broadcaster of each FM station is that the radio knows. Google can tell roughly from that where the car is.
- It fetches the list and the logos from the broadcasters' servers. Outside the Netherlands these can tell which stations the radio knows.
- All of them see the internet address. None of them is told what you listen to.

More in [docs/DETAILS.md](docs/DETAILS.md), *What goes out*.

## Install

You need a Sensus **IHU 3.2** that has the car's own Android Auto, and an Android phone with Android Auto set up.

1. Keep a way back: read [A unit that keeps restarting](https://github.com/aaayd/SPAppstore/blob/main/docs/car-install.md#a-unit-that-keeps-restarting) first, and have Homebrew and its rescue stick ready.
2. Unplug the phone. If the original Android Auto+ is installed, this takes its place, as it has the same number for the unit.
3. Download the `.vbf` [here](https://github.com/Dennisd80/SensusAndroidAutoPlus/raw/main/packages/0x000000DA-1.0.vbf). It is a package of the same kind as [Homebrew's first install](https://github.com/aaayd/SPAppstore#install): put it alone in the root of a FAT32 stick and follow the steps there. The car calls it a Gracenote update. Do it parked, and wait until nothing is installing any more.
4. Turn off auto-launch of the car's own Android Auto.

### With Homebrew
If [Homebrew](https://github.com/aaayd/SPAppstore) is on the unit already, no stick is needed: **Repositories**, **Discover**, and choose *AA+ HUD&Radio*. If it is not there, **Add repository** and type `Dennisd80/sensus-hudradio`. Then install it on the **Apps** tab. The packages for that are in [a repository of their own](https://github.com/Dennisd80/sensus-hudradio), as Discover leaves forks out. This repository's own address, `Dennisd80/SensusAndroidAutoPlus`, keeps working and gets the same versions.

Homebrew sees this as another app with the same number as *Android Auto+*. If the original, or hud24 of this fork, is installed, it warns, and **replaces that app and deletes its settings**. After that the original is not offered as an update of this one.

**Back to the original:** remove this app and install the original with [Homebrew](https://github.com/aaayd/SPAppstore). Its version number is lower, so it is not offered as an update.

No Volvo VBF files or firmware are included; the VBF has only this app.

## How to connect

**By cable:** plug the phone in with a data cable, in the socket that the car's own Android Auto uses, unlock it, and open AA+ HUD&Radio. If nothing happens, try the car's other USB socket. Accept what the phone asks the first time.

**By Wi-Fi:** let the car join the phone's hotspot, tap *Start head unit server* in the phone's Android Auto settings, and open AA+ HUD&Radio. That menu item has to be [unlocked once](docs/DETAILS.md#wi-fi-once-on-the-phone).

**The head-up display:** it is off as it comes. Turn it on at *Settings → Driver display → Head-up display*.

Settings, logs, the certificate and building it yourself: [docs/DETAILS.md](docs/DETAILS.md).

## About

Almost all of this, the original and this fork, is written by an LLM. Do with that what you will. This project is not affiliated with Volvo or Google in any way. "Android Auto" is a trademark of Google.

A big thank you to **Joker**, for the IHU 3.0 and 3.1 implementation and for bringing maps to the driver display in the original.

## Credits

- [Android Auto+](https://github.com/aaayd/SensusAndroidAutoPlus) by aaayd and its contributors: the app itself, which this fork builds on
- [Elliot Nash (icanflyit)](https://github.com/elliotnash): the way to the head-up display, from [their fork](https://github.com/elliotnash/SensusAndroidAutoPlus/tree/feat/hud) and [sensus-hud-research](https://github.com/elliotnash/sensus-hud-research)
- don2ccc: CarLife over Wi-Fi, offered to Android Auto+ (its pull request 65)
- cozalp, donaldchi and Michael Schlatter Tao, for what they found about the head-up display and offered to Android Auto+ (its pull requests 60, 50 and 61): how the car tells that an arrow is drawn, showing a turn only when it is near, how to know the car's program, and arrows drawn ahead
- hud11, a build of this fork made with OpenAI Codex: the ideas for the test in a parked car only, for a roundabout without an angle, and for a turn whose distance is not known yet. They were written anew for hud12
- [mib2q-carplay](https://github.com/kamgurgul/mib2q-carplay) by kamgurgul (GPL 3.0): the idea, and the proof in a car, that the phone can be told of other edges for its map while it runs (message 0x8009). No code of theirs
- [SensusCarPlay](https://github.com/klusekP/SensusCarPlay-Source) by klusekP: showed in a car that a second program goes on when the unit ends the app, how a car gives its sound, and how to ask it for the radio again
- samazak: winding by holding the next or previous button (its pull request 90), and the voice button that is looked at less often while no phone is there, both offered to Android Auto+
- [OpenAuto Prodigy](https://github.com/mrmees/openauto-prodigy) and [open-android-auto](https://github.com/mrmees/open-android-auto) by mrmees, which this app is made after, and whose head unit certificate it reuses
- [aasdk](https://github.com/opencardev/aasdk) and [openauto](https://github.com/opencardev/openauto) by opencardev
- [OpenIHU](https://github.com/x119/OpenIHU) by X119 and [sensus-sdk](https://github.com/sls13n/sensus-sdk) by sls13n
- [FFmpeg](https://ffmpeg.org) by its developers: the decoder of the map, and the tables for the music
- [BearSSL](https://bearssl.org) by Thomas Pornin, and Google's [Material Symbols](https://github.com/google/material-design-icons)

Everything in full, with licences: [THIRD-PARTY.md](THIRD-PARTY.md). Android Auto+ is under the [GPL 3.0](LICENSE).
