# SDR4ATV

Digital and analogue amateur television (DATV and ATV) with software-defined
radios (SDR): receives and transmits, on Linux, Windows and Android. The interface
is in English and in French.

![Reception](docs/screenshot-receive.png)

**This is a beta.** It has been used on the air with two radios only, a HackRF One
and an RTL-SDR V3. If you have another one, [your report](docs/TESTING.md) helps
more than anything else, also when everything works.

Packages for Windows, Ubuntu, other Linux distributions and Android are on the
[Releases](../../releases) page; what is new is in [CHANGELOG.md](CHANGELOG.md).

SDR4ATV works with one or two radios: one that receives, one that transmits, or a
Pluto, Pluto+, LimeSDR or bladeRF that does both at once.

| Radio | Receives | Transmits | Both at once |
|---|---|---|---|
| HackRF One | yes | yes | no: use a second radio |
| ADALM-Pluto, Pluto+ | yes | yes | yes |
| LimeSDR-USB, LimeSDR Mini | yes | yes | yes |
| bladeRF 2.0 micro, x40, x115 (not on Android) | yes | yes | yes |
| RTL-SDR | yes | - | - |
| Airspy R2, Airspy Mini | yes | - | - |
| HydraSDR RFOne | yes | - | - |
| SDRplay RSP1, RSP1A, RSP1B, RSP2, RSPduo, RSPdx, RSPdx-R2 (not on Android) | yes | - | - |
| Fobos SDR (RigExpert) | yes | - | - |
| IQ recordings | yes | yes (writes a file) | - |

## State of this version (0.9)

| | Transmission | Reception |
|---|---|---|
| DVB-S2 (QPSK to 32APSK), DVB-S | 25 kS/s to 10 MS/s | 66 kS/s and up |
| DVB-T, 125 kHz to 4 MHz | yes | yes; up to 2 MHz with an RTL-SDR |
| DVB-T2, 1.7 MHz | yes | yes |
| ATV, FM and AM (PAL) | yes | yes; in black and white without sound with an RTL-SDR |
| Teletext | yes | yes |

Tried on real radios, from a HackRF One to an RTL-SDR V3 on 70 cm: DVB-S2 at
333 kS/s with a camera, a microphone and teletext, DVB-T from 150 kHz to 1 MHz,
and DVB-T2. The rest is checked with files and with simulated radios (see
*Technical notes*): [docs/TESTING.md](docs/TESTING.md) says what has been tried
with which radio, and how to help.

## First steps

1. **Settings** tab: choose the radio of the receiver and that of the
   transmitter, each on its own card, and enter your callsign on the *Station*
   card of the **Transmit** tab.
2. **Receive** tab: load a preset or enter a frequency, then press **Receive**.
   Click any signal in the spectrum to receive that one.
3. **Transmit** tab: load a preset, choose the source, then press **Transmit**
   and raise the gain from the bottom.

To try both on the bench, join them with a cable and **at least 40 dB of fixed
attenuators** (the transmitter delivers up to +15 dBm, a receiver is damaged by
much less), and load the preset *70 cm DATV 437 MHz: DVB-S2 QPSK 2/3, 333 kS/s*
on both sides. Without any radio, set the transmitter to *IQ file* and the
receiver to *IQ recording* with the same file.

## Reception

- **Tuning.** *Frequency* is the one on the air. Behind an LNB or a converter,
  enter its local oscillator (9750 MHz for QO-100 with a usual LNB): the radio
  is then tuned to the difference.
- **Symbol rate.** *Auto* finds it from the spectrum, together with the
  standard, the modulation, the code rate and the roll-off. Entering it makes
  the reception of very weak signals start sooner.
- **DVB-T / T2.** Choose this mode, and *Auto* finds the width of the channel
  from the spectrum: 125, 150, 250, 333 or 500 kHz, 1, 1.7 (DVB-T2), 2, 3 or
  4 MHz, and the 5 to 8 MHz of broadcasting. The signal itself tells everything
  else. Choose the width when the signal is too weak to stand out. An RTL-SDR
  takes in 2.4 MHz: the 2 MHz channel just fits, wider ones need another radio.
  The narrow channels take a few seconds to lock, up to nine in 8K.

  ![DVB-T2 at 1.7 MHz on an RTL-SDR](docs/screenshot-receive-dvbt2.png)
- **ATV.** Analogue television, PAL with 625 lines, in FM (23 and 13 cm) or in AM
  with a vestigial sideband (70 cm, as cable television). In FM the frequency is
  the middle of the signal, in AM the vision carrier. Picture, colour, sound (at
  5.5, 6.0 or 6.5 MHz, found by itself), 16:9 and teletext come out as with DVB.
  How much of it depends on the span that the radio can take in:

  | Span | FM-ATV | AM-ATV |
  |---|---|---|
  | 16 MHz and more: HackRF, bladeRF, LimeSDR, Fobos SDR, Pluto+ on Ethernet | everything | everything |
  | 8 to 10 MHz: Airspy R2, HydraSDR, SDRplay | no sound; colours incomplete or missing | everything |
  | 6 MHz: Airspy Mini, Pluto on USB | black and white, no sound | colour, no sound |
  | 2.4 MHz: RTL-SDR | black and white without details, if the station transmits with 4 MHz/V | black and white, fewer details, no sound |

  Receiving 16 or 20 MHz keeps about one processor core busy.

  ![AM-ATV](docs/screenshot-receive-atv.png)
- **Span.** *Automatic* is just enough for the signal. A wider one shows the
  neighbours: 10 MHz for the whole QO-100 wideband transponder (HackRF, Airspy
  R2, HydraSDR, SDRplay, Fobos SDR, bladeRF, Pluto+ on Ethernet, LimeSDR). An
  Airspy R2 has 2.5 and 10 MHz, a Mini 3 and 6 MHz: SDR4ATV takes the nearest one
  that is enough. A Fobos SDR starts at 8 MHz, even for a narrow signal: it needs
  a USB 3 port and a fast computer. An RTL-SDR shows 2.4 MHz, which also limits
  it to about 1.4 MS/s.
- **Signal.** The six lamps are the stages of the lock, from the carrier to the
  transport stream. *MER* is the quality of the constellation, *D* the margin
  above the threshold of the modulation, as on other DATV receivers: below 1 dB
  the picture breaks up. With ATV, the lamps show what is there (lines, colour,
  picture, sound, teletext), *S/N* is the noise of the picture, and one line of
  it is drawn in the place of the constellation.
- **Teletext.** The *Teletext* button is there when the programme carries some:
  see *Teletext* below.
- **Gain.** Raise it until the noise floor of the spectrum rises, no further.
  The level bar turns red when the input is too strong. An Airspy or a HydraSDR
  has 21 steps instead of decibels, and two ways to share them between its
  stages: *Linearity* withstands strong signals nearby, *Sensitivity* brings out
  the weakest ones. An SDRplay has a gain for its preamplifier, 0 to 9, and one
  behind it, which *Auto* adjusts. A Fobos SDR has two as well, in steps: 0 to 3
  and 0 to 31.
- **Transport stream.** *Record* writes the programme (.ts) or the raw samples
  (.wav, readable by SDR4ATV and SDR++) into the folder given in the settings.
  *Send to VLC* sends the stream to a program on this computer or on the network
  (`127.0.0.1:1234`, or a multicast address). For both, an ATV picture is
  encoded in H.264 as it comes.
- **Antenna power** (bias tee) feeds a preamplifier through the cable, with a
  HackRF, an Airspy, a HydraSDR (input ANT), an RTL-SDR, a bladeRF 2.0 micro or
  an SDRplay that has it. It is off at each new installation.

Receive presets: QO-100 (beacon, narrow stations, whole transponder), HamTV from
the International Space Station (2395 MHz, too wide for an RTL-SDR), 70, 23 and
13 cm in DATV and in ATV.

## Transmission

![Transmission](docs/screenshot-transmit.png)

- **Source**: camera, video file, transport stream (.ts), test pattern with
  the callsign, or a network stream (UDP, SRT, RTMP). A .ts file is sent
  unchanged when the channel is fast enough for it; otherwise its programme is
  encoded again to fit, with the settings of *Encoding*, and the source panel
  says so (DVB-S2 QPSK 2/3 at 333 kS/s carries 0.44 Mbit/s, a recording of
  broadcast television needs 3 to 10). While a camera is on air, the status
  shows how many pictures per second it really gives: many webcams halve them
  in dim light.
- **Encoding**: H.265, H.264 or MPEG-2. *Auto* gives the picture what the
  channel leaves. For the narrowest channels there are pictures of 640x360 and
  480x270.
- **Band plan.** A line under the frequency tells whether the signal lies in a
  television segment of the IARU Region 1 band plan. It only informs: your
  licence and your national rules decide.
- **Transverter.** With a local oscillator in the settings, *Frequency* stays
  the one on the air.
- **One radio for both.** Receiver and transmitter of a Pluto, a LimeSDR or a
  bladeRF 2.0 micro share the sample rate, which belongs to the transmitter: the
  reception stops for a moment when the transmission starts, then goes on. The
  bladeRF x40 and x115 have a sample rate for each.

| Preset | Mode |
|---|---|
| QO-100 uplink 2405.25 to 2409.75 MHz | DVB-S2, 125 kS/s to 1 MS/s |
| 70 cm, 437 MHz | DVB-S2 333 kS/s and 1 MS/s, DVB-S 1 MS/s, DVB-T 1 MHz, 500, 333 and 150 kHz, DVB-T2 1.7 MHz |
| 23 cm, 1255 and 1280 MHz | DVB-S2 1 MS/s, DVB-S 2 MS/s, DVB-T 2 MHz, FM-ATV |
| 13 cm, 2380 MHz | DVB-S2 2 MS/s, FM-ATV |
| 70 cm AM-ATV (cable) | PAL, FM sound 5.5 MHz |
| Cable, QO-100 | the downlink as it leaves an LNB, to test receivers |

**Before an antenna.** The output of an SDR contains harmonics, mirrors and
carrier leakage: always put a band-pass filter before an amplifier and an
antenna. The LimeSDR calibrates itself at each start and may emit short signals
while it does: switch the amplifier on afterwards. A bladeRF gives about 0 dBm at
a gain of 60 dB.

**Narrow DVB-T** (125 to 500 kHz) is DVB-T clocked more slowly, as other amateur
programs do it. Television sets do not receive it.

## Teletext

### Received

![Teletext in reception](docs/screenshot-teletext-receive.png)

*Teletext*, under the picture, opens the first page of the service. The pages
are kept as they come, so most of them show at once after a while.

- **Pages**: type a number (on the keyboard or in the field), click a page
  number in the page itself, use *-* and *+* for the pages received, or the four
  coloured keys when the page has links.
- **Subpages** follow each other as they are sent. *‹* and *›* choose one and
  keep it; the key between them lets them run again.
- **Subtitles** have their own key when the service announces them. They, and
  newsflashes, show over the picture.
- *Over the picture* removes the background of the pages; *Reveal* shows the
  hidden answers of a quiz.
- **Keyboard**: digits, up and down arrows for the pages, left and right for the
  subpages, Escape to close. In full screen, T opens and closes the teletext;
  the keys at the bottom come with the mouse.

Level 1 with the seven Latin national character sets, as in transmission.

### Transmitted

The *Teletext* card switches the teletext on or off for the current mode and
opens the page editor.

![Teletext page editor](docs/screenshot-teletext.png)

- **Automatic pages.** SDR4ATV writes four pages from the settings: 100 (index
  of all the pages), 101 (colours, block graphics, double height, flashing),
  102 (system, channel, frequencies, bitrates) and 888 (subtitles in a box).
  Changing one makes it yours. Its lines about the transmission (System,
  Frequency, Mode... on 102, mode and frequency on 100) still follow the mode
  that is transmitted; your own lines stay, a line that you remove does not
  come back, and one that you rename is yours. *Back to the automatic page*
  undoes the changes; *Remove page* stops sending it.
- **Text.** Click on the page and type. A character that is missing from the
  character set of the page (*Characters*: English, French, German...) changes
  the set if another one has everything the page uses; otherwise the accent is
  dropped.
- **Colours and effects** are codes that take one position in the row, as in
  all level 1 teletext. They act up to the end of the row and show as a small
  mark in the editor, as a space on the television. F1 to F7 write the text
  colours, Shift+F1 to F7 the graphics colours.
- **Draw** sets the blocks one by one (80 x 72 on the page). The colour code is
  placed on the left of the drawing; the right button of the mouse erases.
- **Subpages** follow each other on the screen of the receiver, every 8 seconds
  unless changed.
- **Subtitles** appear over the picture, only inside the boxes. In DVB, the
  subtitle pages present when the transmission starts are announced in the PMT,
  so that receivers list them.
- **On air** each change is sent at once. In DVB the teletext takes 150 kbit/s
  of the multiplex, less on narrow DATV multiplexes (down to 19 kbit/s under
  700 kbit/s), and it is left out when the picture would no longer fit. The
  presets leave it as it is. A TS file sent unchanged keeps its
  own teletext; encoded again, it has none.
- The header row shows the first 8 characters of the callsign, or the text
  of *Header*, with the page number, the date and the time.
- The pages are saved in `teletext.tti`: in `~/.local/share/SDR4ATV/SDR4ATV` on
  Linux, `%APPDATA%\SDR4ATV\SDR4ATV` on Windows, the `data` folder of the
  portable version. .tti files from other teletext programs can be imported.

## Settings

![Settings](docs/screenshot-settings.png)

Settings are saved in `~/.config/SDR4ATV/SDR4ATV.conf` (Linux), in the registry
(Windows), in `SDR4ATV.ini` beside the program (portable version for Windows) or
with the application (Android). The language changes at once, without a restart.

*Oscillator error* corrects the frequency of the receiver, in parts per million.
While a signal whose frequency is known is being received, *Correct the
oscillator* fills it in. Behind an LNB, most of the offset comes from the LNB:
correct *Converter LO* instead.

## Access to the radios

**Linux.** The .deb package installs the udev rules. Otherwise:

```bash
sudo cp packaging/60-sdr4atv.rules /etc/udev/rules.d/
sudo udevadm control --reload      # then unplug the radio and plug it in again
```

The LimeSDR needs the LimeSuite library, which SDR4ATV looks for when it starts:
`sudo apt install liblimesuite23.11-1` (Ubuntu 24.04). With an RTL-SDR, SDR4ATV
takes the device from the television driver of the kernel by itself.

**Windows.** The installer offers the drivers on its page *Additional tasks*:

- *RTL-SDR, Fobos SDR*: sets up WinUSB, the driver of Windows, for both, also for
  one that is plugged in later. It does what [Zadig](https://zadig.akeo.ie/) does, in
  the same way: the package is signed with a certificate that is made on this
  computer for it alone, is added to the trusted ones, and whose private key is
  deleted at once. A radio that works already is left as it is.
- *Pluto*: downloads the
  [drivers of Analog Devices](https://github.com/analogdevicesinc/plutosdr-m2k-drivers-win/releases),
  checks them and installs them. Not needed over the network.
- *SDRplay*: opens the page of its API (below), which may only be downloaded
  there.
- *bladeRF*: opens the page of the software of Nuand (below).

*Settings*, *Receiver*, *USB driver* does the first one later, or with the
portable version; it also takes a HackRF, an Airspy or a HydraSDR for which
Windows has found no driver, which it normally does by itself. It is the program
`sdr4atv-drivers.exe`; what it did is in `C:\ProgramData\SDR4ATV\drivers.log`.

**LimeSDR on Windows.** `LimeSuite.dll` comes with SDR4ATV. The one that
`build_windows.bat` makes drives the LimeSDR Mini and Mini 2.0, for which Windows
usually finds the driver (FTDI D3XX) by itself. The LimeSDR-USB needs its own
driver, and a `LimeSuite.dll` that knows it: that of
[PothosSDR](https://github.com/pothosware/PothosSDR) or of SDR++,
copied over the one in the folder of `sdr4atv.exe`. That one does not know the
Mini 2.0.

**bladeRF.** It needs the library of Nuand, version 2.1 or later, and the FPGA
image of its model. On Windows, the
[installer of Nuand](https://www.nuand.com/win_installers/) brings both, and the
driver: free of charge, and SDR4ATV finds it by itself. It is not part of SDR4ATV
because a piece of the library, from Analog Devices, has a licence that does not
go with that of SDR4ATV. On Linux: `sudo apt install libbladerf2
bladerf-fpga-hostedxa4` (or `hostedxa5`, `hostedxa9`, `hostedx40`,
`hostedx115`, after the model). It transmits on TX (x40, x115) or TX1 (2.0 micro)
and receives on RX or RX1. The modes above 8 MS/s, FM-ATV for example, need a USB
3 port. The bladeRF x40 and x115 have no automatic gain; their carrier leakage is
weaker once `bladeRF-cli` has made a table for your device (`calibrate table dc
tx`), which its library reads by itself: see the documentation of Nuand.

**Fobos SDR.** Its library is part of SDR4ATV. The receiver must have the standard
firmware of RigExpert, not the one named *agile*; the HF inputs are not used.

**SDRplay.** The RSP receivers need the hardware API of SDRplay, version 3.07 or
later (3.15 for the RSPdx-R2), on Windows and on Linux: download it from
[sdrplay.com](https://sdrplay.com/hardware-api/) and install it. It is free of
charge but not free software, so it cannot come with SDR4ATV, and there is none
for Android. The nRSP-ST is not supported.

**Pluto and Pluto+** are reached over USB or at a network address
(`192.168.2.1`, `pluto.local`). *Check* shows the model, the firmware and the
frequencies of the device. USB carries about 6 to 7 million samples per second
in all, both directions together; Gigabit Ethernet on a Pluto+ about 16. As
delivered, a Pluto works from 325 to 3800 MHz; SDR4ATV uses the range that the
device announces.

**Android.** Plug the radio in with a USB OTG adapter, press *Receive* or
*Transmit*, and accept the question of Android. Two radios work on one phone,
for instance an RTL-SDR that receives while a HackRF transmits: use a hub with
its own power supply; Android asks once for each. *Full screen* turns the
picture to landscape; the Back key, or a double tap, leaves it. From Android 10
on, the recordings are in the folders *Movies/SDR4ATV* (.ts), *Pictures/SDR4ATV* and
*Download/SDR4ATV* (IQ samples).

## Build

GitHub builds and tries all the packages with the same scripts:
[docs/RELEASING.md](docs/RELEASING.md).

| Platform | Script | Result |
|---|---|---|
| Linux (Ubuntu 24.04+, Debian 12+) | `./build.sh` | `build/sdr4atv` |
| Debian package | `./make_deb.sh` | `sdr4atv_0.9.0~ubuntu24.04_amd64.deb` |
| AppImage (Ubuntu 22.04+) | `./make_appimage.sh` | `SDR4ATV-0.9.0-x86_64.AppImage` |
| Windows (Visual Studio 2022 or 2026) | `build_windows.bat` | installer and portable zip in `dist\` |
| Android | `./build_android.sh` | `SDR4ATV-0.9.0-arm64-v8a.apk` |

### Linux

```bash
./build.sh --install-deps            # installs what is needed with apt, then builds
./make_deb.sh                        # package for this distribution
sudo apt install ./sdr4atv_0.9.0~ubuntu24.04_amd64.deb
```

Ubuntu 22.04 has versions of Qt and FFmpeg that are too old: use
`./make_appimage.sh --install-deps`, or `--docker` on any other Linux. The
AppImage carries its own Qt and FFmpeg.

### Windows

Visual Studio 2022 or 2026, or its Build Tools, with the workload "Desktop
development with C++" **and the individual component "C++ Clang Compiler for
Windows"** (the digital receivers do not compile with Microsoft's own compiler;
`winget install LLVM.LLVM` works too), Qt 6.5 or later for MSVC 2022 64-bit and,
for the installer, Inno Setup 6.3 or later. In the **x64 Native Tools Command
Prompt for VS**:

```bat
build_windows.bat C:\Qt\6.8.3\msvc2022_64
```

vcpkg builds the libraries the first time, which takes long. LimeSuite is
downloaded and built as well; to put another `LimeSuite.dll` into the package, for
the LimeSDR-USB, give its place first: `set LIMESUITE_DLL=C:\...\LimeSuite.dll`.
Without it, everything but the LimeSDR works. If a file does not
compile, every error is written to `build-win\errors.log`.

### Android

![Phone](docs/screenshot-mobile.png)

Needs Qt 6.8 or later for Android with the Qt Multimedia library and the
desktop Linux kit of the same version, the Android SDK and NDK, and a JDK. For
Qt 6.11: JDK 21, NDK 27.2.12479018, SDK platform android-36 and build-tools
36.0.0 (`sdkmanager "platforms;android-36" "build-tools;36.0.0" "ndk;27.2.12479018"`).
Qt Creator's Android setup (Preferences > Devices > Android) installs all of
them. On Linux:

```bash
./build_android.sh --detect      # shows the Qt, SDK, NDK and JDK it found
./build_android.sh               # arm64-v8a (phones); --abi x86_64 for the emulator
adb install -r SDR4ATV-0.9.0-arm64-v8a.apk
```

The script finds everything by itself: the newest Qt with an Android kit
(registered in Qt Creator, or in `~/Qt`, `/opt/Qt`...), the SDK and JDK set in
Qt Creator or in the usual places (`~/Android/Sdk`, `/usr/lib/jvm`, Android
Studio's JBR), the NDK that this Qt version was built with, and the CMake and
Ninja of the Qt installer when none are installed. `QT_ROOT`,
`ANDROID_SDK_ROOT`, `ANDROID_NDK_ROOT` and `JAVA_HOME` force a choice. When
something is missing it prints the `sdkmanager` command that installs it.

The first run builds libusb, x264, x265, FFmpeg 7.1, FFTW and LimeSuite with the
same NDK (`packaging/android/build_deps.sh`, into `packaging/android/deps/`; they
are rebuilt automatically if the NDK changes). If LimeSuite cannot be built, the
app is made without the LimeSDR. Without
signing variables the APK is signed with the Android debug key, which is fine
for your own devices; set `QT_ANDROID_KEYSTORE_PATH`,
`QT_ANDROID_KEYSTORE_ALIAS`, `QT_ANDROID_KEYSTORE_STORE_PASS` (and
`QT_ANDROID_KEYSTORE_KEY_PASS`) to sign with your own key.

### Translation

French texts are in `i18n/sdr4atv_fr.ts`. After a change in the source,
`cmake --build build --target sdr4atv_lupdate` updates the file; edit it with Qt
Linguist.

## Files and network

### Streaming from OBS

In OBS: *Settings > Output > Output Mode: Advanced > Recording > Type: Custom
Output (FFmpeg)*, *FFmpeg Output Type: Output to URL*, container `mpegts`, and
for example:

- UDP: `udp://<SDR4ATV PC>:1234?pkt_size=1316`, with `udp://@:1234` in SDR4ATV
- SRT: `srt://<SDR4ATV PC>:9000`, with `srt://:9000?mode=listener` in SDR4ATV

SDR4ATV decodes the stream and re-encodes it for the channel, so any bitrate
and codec accepted by FFmpeg can be used. Use a short keyframe interval
(1 to 2 s) in OBS so that SDR4ATV starts quickly.

### Offline modulator

`sdr4atv-tsmod` turns a .ts file into IQ samples without a radio:

```bash
sdr4atv-tsmod --in mux.ts --out mux.cf32 --std s2 --sr 333000 --cons 0 --rate 5
```

Run it without arguments to list the options.

## Technical notes

- **Transmitter**: the modulators of GNU Radio (gr-dtv) and the analogue engine
  of hacktv, FFmpeg for the encoding. Each transmission starts with full
  buffers and is clocked by the radio. A narrow channel takes the pictures in
  bursts, a camera and a microphone deliver them evenly: `src/media/LiveBuffer`
  puts them back at the time they were captured, 0.3 s later or more, and
  follows the clock of the microphone.
- **Receivers**: those of OnAir for DVB-S/S2, DVB-T and DVB-T2
  (`src/third_party/onair`). `src/demod/ChannelFinder` finds the channels of
  DVB-T and T2 by the edges of their spectrum, and brings the one to receive to
  the centre, at the sample rate of its width. The error correction of OnAir,
  written in Rust in OnAir, was translated to C++ and gives the same result as
  the original on 403,000 comparisons (`tests/fec_golden.cpp`).
- **Analogue receiver** (`src/demod/Analogue*`, `PalDecoder`), written for SDR4ATV:
  FM discriminator with the de-emphasis of ITU-R F.405, or a synchronous AM
  detector with a Nyquist flank; line synchronisation that holds in noise, colour
  decoder with an adaptive comb filter, deinterlacing where nothing moves.
- **Radios**: libhackrf; librtlsdr of the RTL-SDR Blog, libairspy and
  libhydrasdr and libfobos, built in; the API of SDRplay, libbladeRF and LimeSuite,
  loaded when they are there; an own client for the IIO server of the Pluto.
- **What was checked.** Every digital preset of the transmitter, written to a
  file and received by SDR4ATV: no wrong block. The modulators and the receivers
  come from different projects. DVB-T from 125 kHz to 4 MHz, 2K and 8K, QPSK to
  64-QAM, and DVB-T2 from 1K to 32K, QPSK to 256-QAM, the same way. With noise
  added, both are received without errors down to the threshold of the standard
  (*D* = 0 dB), to within 1 dB. HackRF to RTL-SDR, two HackRF, one LimeSDR,
  one Pluto+ and one bladeRF in both directions at once: with simulated radios that add noise, a
  frequency error and separate clocks. The receivers also run correctly as
  64-bit ARM code, under emulation. Teletext: the pages sent are the pages
  received, also with bit errors (`tests/teletext_loop.cpp`).
- **Airspy R2, Mini and HydraSDR RFOne** have only been simulated so far, at the
  level of their USB exchanges. Through the libraries of their makers, SDR4ATV
  receives DVB-S2 at each of their sample rates, and DVB-T of 1 and 2 MHz: no
  wrong block. Reports from the real ones are welcome.
- **SDRplay RSP**: simulated as well, behind the functions of the API 3.15: every
  model and every sample rate, with the limits that the specification gives.
- **Fobos SDR and bladeRF**: simulated too, the first one at the level of its USB
  exchanges, the second one behind the functions of libbladeRF 2.5 and 2.6: every
  sample rate, DVB-S and DVB-S2, no wrong block. Transmission with the bladeRF,
  2.0 micro and x40: the DVB-S, DVB-S2, DVB-T and DVB-T2 presets of 70 cm,
  received without errors; AM and FM-ATV without gaps.
- **Analogue reception** has not been tried on the air yet. What the transmitter
  makes was received through files and simulated radios: FM from 2.4 to 25 MS/s, 4
  to 12 MHz/V, AM from 2 to 20 MS/s, with noise, a frequency error of 100 ppm,
  missing samples and an inverted spectrum. The picture stays synchronised, in
  colour, down to a signal-to-noise ratio of 6 dB in FM and 10 dB in AM; sound
  and picture are within 5 ms of each other in the recordings.
- **Drivers for Windows**: the installer was run under Wine, the choice of the
  radios with simulated ones. Wine cannot sign a driver package: that part, from
  libwdi, has not run on a real Windows yet.
- **On real radios**, HackRF One to RTL-SDR V3: DVB-S2 QPSK 2/3 at 333 kS/s with
  a video file, the test pattern, a camera with its microphone, and teletext;
  the DVB-T presets of 150, 333, 500 kHz and 1 MHz; DVB-T2 at 1.7 MHz.
- **Android**: the C and C++ files compile against the headers of Android 9, for
  64-bit ARM, with the compiler versions of NDK 26 and 27. The exchange with the
  RTL-SDR is the same, byte for byte, through the file descriptor of Android as
  on a computer (simulated receiver); LimeSuite finds the LimeSDR the same way.
  The app has been built with the Android SDK.
- **Windows**: every file that is new since TVForge, the program SDR4ATV comes
  from, compiles with Clang 18 and 22 for Visual Studio, against Microsoft's
  standard library, Qt 6.11 and FFmpeg 9.0 for Windows. The receivers, built as a
  Windows program and run under Wine, decode the same recordings as on Linux:
  same transport stream, byte for byte, in DVB-T and DVB-T2, same result in
  DVB-S2. The complete program has been built with Visual Studio, and has
  received and transmitted on Windows, up to version 0.6. Not yet through Visual
  Studio: `LimeSuite.dll` in the package (0.7) and what came after.
- **What was not**: the other radios and modes on the air.

## Troubleshooting

| Symptom | What to do |
|---|---|
| No radio found | Look at *Access to the radios*, then press *Refresh* in the settings. Close the other programs that use it. |
| Carrier lit, nothing else | The signal is too weak, too wide for the span, or of another kind: try the other mode, *DVB-S / S2* or *DVB-T / T2*. Else enter the symbol rate or the width. |
| *Samples lost* | Reduce the span; use a USB port of the computer itself, not a hub. |
| *Signal cut N times* (DVB-S2) | Pieces of the signal are missing although it is strong: try another USB port for the receiver, without a hub; look at *Output underruns* on the transmitter. |
| The lock comes and goes | Reduce the gain if the level bar is red, raise it if it is short. |
| The camera is jerky | Look at its number of pictures per second in the status: more light, a smaller size, or MJPEG for a webcam that offers it. |
| The *Teletext* button stays grey | The transmission carries none. In SDR4ATV, switch it on in the **Transmit** tab, *Teletext* card. |
| *Skipped frames* increases | The encoder is too slow: H.264 instead of H.265, a faster encoder speed or a smaller picture. |
| *Output underruns* increases | The USB port, the network or the processor is too slow for this mode. |
| *Not enough bitrate left for the video* | Lower the audio bitrate, or raise the symbol rate or the code rate. |
| The LimeSDR needs the LimeSuite library | See *Access to the radios*. |
| Android does not ask for the radio | Unplug it and plug it in again; try another OTG adapter, or a hub with its own power supply. |

## Licence

SDR4ATV is free software under the GNU General Public License, version 3 or later
(see `LICENSE`).

Based on OnAir by Kristijonas Adomaitis - https://on-air.dev
OnAir contributors: https://github.com/adswill/OnAir-SDR/blob/main/CONTRIBUTORS.md

It also includes code of GNU Radio's gr-dtv (Free Software Foundation, Ron
Economos; GPL-3.0-or-later), hacktv (Philip Heron; GPL-3.0-or-later), librtlsdr
(Steve Markgraf, RTL-SDR Blog; GPL-2.0-or-later), libairspy (Airspy; BSD
3-clause and MIT), libhydrasdr (Benjamin Vernoux; MIT and BSD 3-clause),
libfobos (RigExpert Ukraine; LGPL-2.1) and miniaudio (David Reid; public domain or MIT-0). `sdr4atv-drivers.exe` contains a
part of libwdi (Pete Batard; LGPL-3.0-or-later). The Windows and Android builds include libhackrf (Great
Scott Gadgets; BSD 3-clause), libusb (LGPL-2.1), FFmpeg built with x264 and x265
(GPL), FFTW (GPL) and LimeSuite (Lime Microsystems; Apache-2.0).

Author: SDR4ATV Contributors.
