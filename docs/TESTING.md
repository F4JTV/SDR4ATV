# Testing SDR4ATV

SDR4ATV was developed with two radios on the desk. Everything else has been checked
with files and with simulated radios, which finds mistakes in the program but not
those of real hardware. This is where you can help, also by saying that something
works.

**[Send a test report](../../../issues/new?template=test_report.yml)** or
**[report a problem](../../../issues/new?template=bug_report.yml)**.

## What has run on real hardware

| Radio | Reception | Transmission |
|---|---|---|
| HackRF One | not yet | DVB-S2 333 kS/s, DVB-T 150 kHz to 1 MHz, DVB-T2 |
| RTL-SDR V3 | the same, on 70 cm | - |
| ADALM-Pluto, Pluto+ | not yet | not yet |
| LimeSDR-USB, LimeSDR Mini | not yet | not yet |
| bladeRF 2.0 micro, x40, x115 | not yet | not yet |
| Airspy R2, Airspy Mini | not yet | - |
| HydraSDR RFOne | not yet | - |
| SDRplay RSP, all models | not yet | - |
| Fobos SDR | not yet | - |

Also untried: ATV reception on the air, the modes above 1 MS/s, 23 and 13 cm,
QO-100, a transverter, and the USB driver page of the Windows installer.

## Before you transmit

- Join transmitter and receiver with a **cable and at least 40 dB of fixed
  attenuators**, never directly: these transmitters deliver up to +15 dBm, and a
  receiver is damaged by much less.
- On an antenna you need a licence for the band. SDRs also radiate harmonics and
  images: put a band-pass filter behind them, before any amplifier.
- Begin with the lowest gain.

## What to try

Without any radio, to see that the program itself runs: in the settings, choose
*IQ file* for the transmitter and *IQ recording* for the receiver, with the same
file. Transmit for a few seconds, then receive the file.

With your radio, in this order:

1. Is it found, and does the spectrum move?
2. A preset of 70 cm at 333 kS/s, on the cable or from another station.
3. The widest mode that your radio and your computer can do.
4. With a Pluto, a LimeSDR or a bladeRF: reception and transmission at once.
5. Ten minutes without touching anything: are the picture and the sound still
   steady, and do the counters *Samples lost* and *Output underruns* stay at zero?

A short recording of the **IQ samples** (*Record > IQ samples*, five seconds are
enough) says more than any description when a signal is not received.
