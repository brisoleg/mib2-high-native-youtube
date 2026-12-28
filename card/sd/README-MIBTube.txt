MIBTube 1.0.0 for MHI2_ER_VWG13_P4521 (MU1367), screen 1280x640

NOTE: version 0.5 has run in a car. Everything newer, including 1.0.0, has only
run in an emulator. You install at your own risk. Keep this card: the
uninstaller and a copy of lsd.sh are on it.

UPDATING FROM AN OLDER VERSION
No need to remove the old one: Check only, Install, then hold the power button
for 10 s. The page in the green menu stays the same.

PREPARATION
1. FAT32 SD card. Unpack the archive to its root (folders mibtube, Custom, mod).
2. Card in slot SD1. Park, engine on or charger connected. Do not switch off the
   ignition or take out the card until the script has written OK.

ADDING THE PAGE TO THE GREEN MENU (once)
- With MIB2 Toolbox (mqbcoding): copy our folders to the Toolbox card, then
  GEM > mqbcoding > Customization > GreenMenu >
  "Install GreenMenu screens and scripts from Custom/GreenMenu".
- With M.I.B.: copy our folders to the M.I.B. card (mod/custom.sh is replaced;
  keep your own if you had one) and start the custom script entry in GEM M.I.B.
- With neither: the plain green menu cannot run scripts from a card. Install
  Toolbox or M.I.B. first.
- With SSH no page is needed: sh /fs/sda0/mibtube/check.sh, then install.sh.
Leave the green menu and open it again: the MIBTube page is there.

STEPS
1. Check only           changes nothing. Has to end with "CHECK: OK".
                        If it says FAILED, stop here.
2. Try for a minute     runs from the card without installing: the interface,
                        and after 8 s the first video. No sound and no touch,
                        that is normal. No picture, or stripes: do not install.
3. Install              has to say "INSTALL: OK". Then hold the power button for
                        10 s. The MIBTube tile is on page 2 of the main menu.
4. Save logs            logs go to mibtube/logs on the card. They contain
                        addresses of videos and the name of the firmware.
5. Uninstall            removes everything, then restart again.

IF THE MENU DOES NOT START
After three failed starts in a row the unit should start without MIBTube.
Restart it with the power button (10 s), up to four times. This safeguard has
not been proven on a real unit.

USING IT
- Tap the video for the controls. Drag the bar or swipe sideways to seek, tap
  twice at the left or right for 10 s back or forward, swipe down for the mini
  player.
- Tap a channel's picture or name to open its page.
- The language follows the unit; choose your own in Options > App language.
- Your own MP4 files (H.264 + AAC) go to mibtube/videos. The search finds them.

YOUTUBE ACCOUNT (optional)
- Options > Sign in shows a code and a QR code. Open google.com/device on your
  phone, enter the code and allow access. The unit never sees your password.
- "For you" and "Subscriptions" appear on the home page. What you watch in the
  car is not written to the account's history.
- The key is stored only on the unit, unencrypted, and never in the logs. Sign
  out before selling the car or handing it in for service (needs the internet).
- Google calls the connection "YouTube TV". It can also be removed at
  myaccount.google.com.

YouTube is used in an unofficial way, against its terms, and can stop working at
any time. Watch videos only while parked.

Licenses: mibtube/licenses, source code: mibtube/source.
