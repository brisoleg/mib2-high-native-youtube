# Building MIBTube

The build runs on Linux or WSL. Downloads and intermediate files are expected under `$HOME/mhi2`; `LVGL` and `FFMPEG` can point elsewhere.

## 1. The program

Needed: `gcc-arm-none-eabi` with binutils, `gcc`, `make`, `patch`, `git`, `python3`, `ffmpeg` (for test videos).

| Source | Place |
|---|---|
| [LVGL](https://github.com/lvgl/lvgl) 9.6.1, a git checkout | `$HOME/mhi2/lvgl/lvgl` |
| [FFmpeg](https://ffmpeg.org/releases/) 9.1, unpacked | `$HOME/mhi2/ffmpeg/ffmpeg-9.1` |

```sh
bash tools/build.sh
```

The result is `build/mibtube`. No QNX SDK is needed: the program is linked against stand-ins that hold only the names of the functions the unit's `libc` and `libm` export. The build applies `tools/ffmpeg-align.patch` to the FFmpeg folder.

## 2. The menu tile

`MIBTubeMenu.jar` contains one patched factory class, so it has to be built from your own firmware and must not be published.

1. Take `/ifs/lsd.jxe` from your `MHI2_ER_VWG13_P4521` unit or firmware and convert it to a JAR with jxe2jar.
2. Put `asm-9.7.jar`, `asm-tree-9.7.jar` and `asm-analysis-9.7.jar` into one folder.
3. With a JDK 8 (`JAVA_HOME`):

```sh
bash hmi/build.sh LSD_JAR ASM_DIR NEW_WORK_DIR
cp NEW_WORK_DIR/MIBTubeMenu.jar build/
```

The patcher compares hashes and refuses any other firmware.

## 3. The SD card package

`build/` also needs two more files:

- `ca.crt`: Mozilla's list of certificate authorities in PEM form, for example <https://curl.se/ca/cacert.pem>
- `test-clip.mp4`: any short H.264 + AAC clip, for example `test360.mp4` from `tools/sample-video.sh`

```sh
mkdir -p release
ZIP=release/MIBTube-1.0.0-sd.zip bash tools/make-release.sh NEW_DIR
```

Unpack the ZIP to the root of a FAT32 card and follow `README-MIBTube.txt`. The ZIP contains the patched factory class: keep it to yourself.

## Preview and tests on a PC

```sh
echo "wait 600
shot home" | UNIT=en_GB REAL=1 bash tools/preview.sh OUT_DIR   # draws the interface, REAL=1 asks YouTube
bash tools/yt-test.sh "nature" OUT_DIR      # search, channels, streams: needs the internet
bash tools/account-test.sh                  # sign-in, against a stand-in server
bash tools/net-test.sh FILE.mp4             # HTTPS, broken connections, seeking
bash tools/media-test.sh FILE.mp4           # picture and sound
```
