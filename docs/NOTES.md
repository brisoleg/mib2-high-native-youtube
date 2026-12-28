# Technical notes

What was learned about the unit (`MHI2_ER_VWG13_P4521`, MU1367) and why things are the way they are.

## Screen and touch

- The program opens its own window on displayable 43, the number of the factory video player. The display manager only shows numbers it knows.
- LVGL draws with the CPU (NEON) into memory and the frame is shown as one texture. `glDrawTextureNV` is used where the driver has it, otherwise a small shader. The emulator only has the second way.
- While a video plays the interface is transparent and laid over the picture. Whether the driver can blend is checked at the start (`blending:` in the log); if it cannot, the controls stand on black bars.
- Touches: the HMI listens to the factory service `DSIKeyPanel` and hands them to the program on 127.0.0.1:21402 (`hmi/src/TouchRelay.java`, `src/touch.c`). The program cannot ask the service itself: on a real unit its RCC port is closed.

## Player

- The sound is the clock and the picture follows it.
- FFmpeg decodes in software. The unit's kernel does not allow unaligned NEON reads (SIGBUS), hence `tools/ffmpeg-align.patch`.
- The unit's `memalign` damages memory for alignments up to 4 bytes, see `src/memalign.c`.
- 720p takes about 2.2 of the four cores and leaves no reserve: in the car about 8 % of the frames were left out. Above 540 lines the smoothing of blocks (loop filter) is therefore left out in B frames. Without it in all frames only 0.1 % were lost, but the errors added up and were visible.
- Decoder threads run at priority 10. At 13 they starved services of the unit (`src/priority.h`).
- Sound: the program asks the HMI (`hmi/src/Sound.java`), which switches the audio source, then `src/sound.c` writes to `libnvaudio.so`. When the program closes, the previous source gets the sound back.

## Network

- The unit's own `libcurl.so.2` (7.46.0) and OpenSSL 1.0.2h are used, with TLS 1.2. Certificates are always checked, against a current list next to the program because the unit's list is old.
- If the unit's clock is older than the build, the day of the build is used for the check.
- The unit's firewall only lets traffic out after a connection made in the WLAN menu. The program does not touch it.
- Requests that carry the account's key never follow redirects.

## YouTube

- Search and channels use the WEB client, streams the VISIONOS client (HLS), account lists the TVHTML5 client. All of this is unofficial. Refusals are shown to the user and not worked around.
- A channel page is a `browse` request for the "Videos" tab, 30 videos at a time. The account's lists do not contain channel pictures, so those are requested by channel number with a field mask (a few hundred bytes).
- In dubbed videos often no track is marked as default. The original is recognised by its name.

## Account

- Sign-in works as on a television: a code is confirmed on the phone. Google lists the connection as "YouTube TV".
- The key is in `/mnt/ota/mibtube/data/account.txt`, mode 0600, not encrypted. It is not written to logs. Signing out deletes and revokes it.
- History is only shown. Views from the car are not sent.

## Installation

- The program goes to `/mnt/app/eso/mibtube`. One line is added to `lsd.sh`, the only factory file that is changed; the original is kept beside it.
- `unit/guard.sh` counts starts of the HMI and leaves the tile out after three that failed. Not yet proven on a real unit.
- Data and logs are in `/mnt/ota/mibtube`. "Save logs" does not copy the data folder.

## Known problems

- Right after the unit starts, its sound service may not be ready. The program says so and asks again every second.
- A touch in the first moment after returning to the menu can be lost.
- A phone call during a video has not been tested.
