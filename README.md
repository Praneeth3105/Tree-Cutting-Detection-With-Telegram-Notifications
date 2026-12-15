# IoT-Based Forest Tree Cutting Detection Using ESP32 and TinyML

## Overview
An ESP32 and INMP441 digital microphone classify environmental audio using an Edge Impulse model. A buzzer alerts when chainsaw sounds are detected. This prototype operates locally without LoRa, Raspberry Pi, cloud inference or Python on the device. It detects chainsaw-like audio, not proof of illegal logging.

## Hardware and wiring
| Component pin | ESP32 pin |
|---|---|
| INMP441 VDD | 3V3 |
| INMP441 GND | GND |
| INMP441 SCK | GPIO26 |
| INMP441 WS | GPIO25 |
| INMP441 SD | GPIO33 |
| INMP441 L/R | GND (left channel) |
| Buzzer module IN | GPIO27 |
| Buzzer module VCC | 3V3 if rated for it |
| Buzzer module GND | GND |

Use a compatible driven buzzer module; a bare high-current buzzer needs a driver. Never power the microphone at 5V. These are proposed pin assignments; match them in firmware.

## Dataset preparation
- Labels: `Chainsaw` and `No Noise` (normal environmental audio, not just silence).
- Collect diverse recordings of chainsaws and negative examples such as wind, birds, voices, vehicles and other motors. Aim for at least 5–10 minutes per class initially, with multiple independent recordings; more is preferable.
- Prefer mono WAV, 16 kHz, 16-bit PCM. Keep original recordings separate by session.
- Split independent recordings approximately 80% training / 20% testing before windowing. Never put windows from the same recording in both sets.
- The previously collected small set of audio clips is suitable for an initial experiment, not reliable field validation.

## Edge Impulse workflow
1. Visit https://studio.edgeimpulse.com/ and create an audio classification project.
2. Open Data acquisition > Upload data. Upload audio files by class, specify label manually and select training or testing category. Verify labels and playback.
3. Open Create impulse. Start with a 1000 ms window, 500 ms window increase and 16000 Hz sampling frequency. Add MFE processing and Classification learning blocks. Save impulse.
4. Open MFE, save parameters and generate features. Inspect the feature explorer.
5. Open Classifier. Start with 100 training cycles and learning rate 0.001 if available. Train and inspect validation results. Adjust based on results, not assumed accuracy.
6. Open Model testing and classify all held-out recordings/windows. Inspect confusion matrix and per-class performance; test false alarms on unfamiliar motors and environmental noise.
7. Open Deployment, select Arduino library and build a quantized int8 model if available. Download ZIP.
8. In Arduino IDE, install ESP32 board support and use Sketch > Include Library > Add .ZIP Library. Select ESP32 Dev Module and the correct COM port.
9. Adapt the exported microphone inference example to ESP32 I2S: SCK=26, WS=25, SD=33, left channel, 16 kHz (or exact model rate). Use the I2S API compatible with your installed ESP32 core. Convert microphone samples to the format expected by the example; do not treat raw 32-bit I2S words as 16-bit PCM without conversion.
10. Run inference and print both probabilities to Serial Monitor. Start with a Chainsaw confidence threshold of 0.80 and two consecutive positive windows before activating GPIO27. Turn the buzzer off after two negative windows. Adjust thresholds using held-out data. Confirm buzzer active polarity and avoid microphone feedback from the alarm.

## Testing checklist
- [ ] Microphone captures usable audio without clipping.
- [ ] Chainsaw recordings trigger the buzzer.
- [ ] Normal sounds do not trigger the buzzer.
- [ ] Test on recordings not used for training.
- [ ] Test at multiple distances and noise levels.
- [ ] Verify stable standalone power and operation.

## Suggested repository structure
```text
Forest_Tree_Cutting_Detection/
  README.md
  dataset/
    Chainsaw/
    No Noise/
  firmware/
    Forest_Tree_Cutting_Detection.ino
  model/
    edge_impulse_library.zip
  results/
```
The firmware and model ZIP are planned files, not included in this README. The final sketch depends on the exported model header, label names and ESP32 Arduino core version. No accuracy or field performance has been verified here. Edge Impulse interface labels may vary by version.
