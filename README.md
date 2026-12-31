# MIBTube: native YouTube app for MIB2 High

MIBTube is a native YouTube player for the Volkswagen Discover Pro (MIB2 High, 9.2", 1280x640). It is a QNX program with its own touch interface and it is opened from a tile in the unit's main menu. No phone mirroring is involved: the unit only needs Wi-Fi, for example a phone hotspot.

[![Support me on Ko-fi](https://ko-fi.com/img/githubbutton_sm.svg)](https://ko-fi.com/yumiko58185)

| Main menu | Search |
|---|---|
| ![MIBTube tile in the main menu](docs/screenshots/menu.png) | ![Search results](docs/screenshots/search.png) |
| **Channel** | **Player** |
| ![Channel page](docs/screenshots/channel.png) | ![Player](docs/screenshots/player.png) |
| **Settings** | |
| ![Settings](docs/screenshots/settings.png) | |

Screenshots: version 1.0.0 in the [qemu-mhi2](https://github.com/iscle/qemu-mhi2) emulator. The videos are by [Blender Studio](https://studio.blender.org); the player shows *Spring* (CC BY 4.0, Blender Foundation).

## Features

- Search with an on-screen keyboard, topic lists, and lists that keep loading as you scroll
- Channel pages: tap a channel's picture or name
- Player with seeking previews, double tap for 10 seconds back or forward, and a mini player
- Choice of quality, and of the audio track for videos that have several
- Favourites, history and resume, stored on the unit
- Optional sign-in with a code on your phone: recommendations, subscriptions and account history. The account is only read; what you watch in the car is not reported to it
- MP4 files (H.264 + AAC) from the SD card, found through the search
- English and Ukrainian, following the unit's language or chosen by hand
- Sound goes through the unit's own audio source switching

## Compatibility

| | |
|---|---|
| Firmware | Only the ones listed below. The installer checks the HMI version (`H29.319.75`) and stops on anything else. [Tell me yours](#your-firmware-is-not-supported-yet) |
| Screen | 1280x640 |
| Tested in a car | 1.0.0 with the touch relay: touch, sound, sign-in, 720p playback (about 8 % of the frames were left out; 480p, tried with 0.5, lost almost none) |
| Not confirmed in a car yet | The lighter 720p decoding, 720p60, channel pages, the mini player, a phone call during a video |

### Tested firmware

| Firmware | MU | In a car | In the emulator |
|---|---|---|---|
| `MHI2_ER_VWG13_P4521` | 1367 | Yes | Yes |
| `MHI2_ER_VWG13_K4525_1` | 1367 | Not yet | Yes: installation, menu tile, touch, video list, playback with sound |

The main unit software of the tested K4525_1 package (AIO, 2023-03-18) is identical to that of P4521, so the same MIBTube package fits both.

Never tested on a real unit: the uninstaller, and the safeguard that leaves the tile out after three failed starts.

## Your firmware is not supported yet?

MIBTube runs on [two firmware versions](#tested-firmware) so far, and I would like to adapt it to others. **[Open an issue with your firmware](https://github.com/brisoleg/mib2-high-native-youtube/issues/new?title=Firmware%3A%20MHI2_...%20/%20MU...&body=%2A%2AFirmware%20%28train%29%3A%2A%2A%20MHI2_%0A%2A%2AMU%20version%3A%2A%2A%0A%2A%2ACar%2C%20model%20year%3A%2A%2A%0A%2A%2AScreen%20size%20or%20resolution%3A%2A%2A%0A%2A%2AUnit%20part%20number%3A%2A%2A%0A%2A%2AToolbox%2C%20M.I.B.%20or%20SSH%20on%20the%20unit%3A%2A%2A%20yes%20/%20no%0A%2A%2ACan%20you%20test%20builds%3A%2A%2A%20yes%20/%20no%0A)**, the questions are already filled in:

- Firmware train, for example `MHI2_ER_VWG13_P4521`, and MU version, for example `1367`
- Car and model year
- Screen size or resolution
- Part number of the unit
- Whether you have MIB2 Toolbox, M.I.B. or SSH on it, and whether you could test builds

If your firmware already has an issue, add a comment there, so that I can see which ones are wanted most. Other brands with MIB2 High (Harman, `MHI2_...`) are welcome too. MIB2 Standard is a different system and cannot run MIBTube.

## Before you install

- This changes files on your unit, at your own risk. A mistake can leave the unit without a working menu.
- Watch videos only while parked.
- YouTube is accessed through unofficial interfaces, against its terms of service. It can stop working at any time.
- The sign-in key is stored unencrypted on the unit. Sign out before selling the car or handing it in for service.

## Getting a package

There is no ready-made download. The menu tile needs one patched factory class, and Volkswagen's code cannot be redistributed here, so the package is built from the firmware you own. See [docs/BUILDING.md](docs/BUILDING.md).

Installing from the SD card is described in [card/sd/README-MIBTube.txt](card/sd/README-MIBTube.txt). You need a green engineering menu that can run scripts from a card (MIB2 Toolbox or M.I.B.), or SSH.

## How it works

| Folder | Content |
|---|---|
| `src/` | The program in C: interface (LVGL), player (FFmpeg, software decoding), network, YouTube, account |
| `hmi/` | The Java side: menu tile, screen switching, audio source, unit language |
| `unit/` | Scripts that run on the unit: check, try, install, logs, uninstall |
| `card/` | What else goes on the SD card |
| `tools/` | Build scripts, tests, and a preview that draws the interface on a PC |

Technical notes: [docs/NOTES.md](docs/NOTES.md).

## Credits

- [mib2h-settings](https://github.com/mib2h/mib2h-settings) (GPL-3.0): the way the menu is extended and the installation scheme
- [qemu-mhi2](https://github.com/iscle/qemu-mhi2): the emulator that made development possible
- [LVGL](https://github.com/lvgl/lvgl), [FFmpeg](https://ffmpeg.org), Montserrat, Material Icons, QR Code generator
- [SmartTube](https://github.com/yuliskov/SmartTube), ThirdTube and switch-newpipe as references for behaviour and design

## License

**Commercial distribution of MIBTube is strictly prohibited.** Do not sell it, do not include it in paid packages, firmware or services, and do not charge for installing it. Personal, noncommercial use, changes and free sharing are welcome.

| Part | License |
|---|---|
| The program and everything not listed below | [PolyForm Noncommercial 1.0.0](LICENSE), noncommercial use only |
| `hmi/` and `unit/` (menu tile and installer) | [GPL-3.0](hmi/LICENSE), because they build on other GPL-3.0 projects |
| Libraries, fonts, icons | Their own licenses, see [licenses/](licenses) |

If someone sold you MIBTube, ask for your money back. For a commercial license, [open an issue](https://github.com/brisoleg/mib2-high-native-youtube/issues).

MIBTube is an independent project. It is not affiliated with, or endorsed by, Volkswagen, Google or YouTube. All trademarks belong to their owners.
