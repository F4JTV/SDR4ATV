# Changelog

## 0.9.0 (2026-12-30)

First public version, a **beta**: digital and analogue amateur television,
received and transmitted with software-defined radios.

- **Receives** DVB-S and DVB-S2 from 66 kS/s, DVB-T from 125 kHz wide, DVB-T2 at
  1.7 MHz, FM-ATV and AM-ATV in PAL, with spectrum, waterfall, MER, teletext,
  recording and an output for VLC.
- **Transmits** the same modes from a camera, a video file, a transport stream,
  a test pattern or a network stream. Presets for QO-100 and the 70, 23 and
  13 cm bands.
- **Radios**: HackRF, ADALM-Pluto, Pluto+, LimeSDR and bladeRF in both
  directions; RTL-SDR, Airspy R2 and Mini, HydraSDR RFOne, SDRplay RSP and Fobos
  SDR in reception.

**Tried on real radios so far: the HackRF One in transmission and the RTL-SDR V3
in reception, on 70 cm.** Everything else has only run with files and simulated
radios. Reports are very welcome, also when it works: `docs/TESTING.md` tells
what to try and how to do it safely.

New since 0.8.0:

- Reception of analogue ATV, FM and AM: colour, sound, 16:9, teletext. A narrow
  radio such as the RTL-SDR gives a black-and-white picture without sound.
- Analogue transmissions can be recorded (.ts) and sent to VLC as well.
- The analogue teletext carries the callsign as the name of the station.
- New name: the program was called HAMTV during its development. SDR4ATV takes
  over its settings and teletext pages at the first start, on Linux and Windows.

## 0.8.0 (2026-12-30)

- Transmission with the bladeRF, also while the same one receives.

## 0.7.0 (2026-12-30)

- Reception with the Fobos SDR and the bladeRF.
- `LimeSuite.dll` comes with the Windows package.
- Faster lock when the signal comes after the start of the reception.
- A frequency that the radio does not reach is refused with a message.

## 0.6.2 (2026-12-30)

- The *Technical information* page of the teletext follows the mode on air.

## 0.6.1 (2026-12-29)

- A .ts file that needs more than the channel carries is encoded again to fit,
  instead of stuttering.
- The player follows the clock of the programme.

## 0.6.0 (2026-12-29)

- Reception with the SDRplay RSP receivers.
- The Windows installer installs the USB drivers of the radios.

## 0.5.0 (2026-12-29)

- Reception with the Airspy R2 and Mini and with the HydraSDR RFOne.

## 0.4.2 (2026-12-29)

- Reception survives samples lost on the USB link.
- Texts that were too wide for narrow phones; clock of the teletext as hh:mm:ss.

## 0.4.1 (2026-12-29)

- Windows: installer and portable version.

## 0.4.0 (2026-12-28)

- Reception on Android, with two radios on one phone.

## 0.3.0 (2026-12-28)

- Reception of DVB-T, from 125 kHz wide, and of DVB-T2.

## 0.2.0 (2026-12-28)

- Teletext in reception; steady picture and sound from a camera and a microphone.

## 0.1.0 (2026-12-28)

- First version: reception of DVB-S and DVB-S2, transmission of DVB-S, DVB-S2,
  DVB-T, DVB-T2 and analogue ATV, one or two radios.
