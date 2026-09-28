#ifndef SYNTH_PROTOCOL_H
#define SYNTH_PROTOCOL_H

#include <ArduinoJson.h>

struct SynthParams {
  float cutoff = 2500.0f;     // 20 - 18000 Hz
  float resonance = 1.5f;     // 0.707 - 5.0
  float attack = 15.0f;       // ms
  float decay = 120.0f;       // ms
  float sustain = 0.7f;       // 0.0 - 1.0
  float release = 350.0f;     // ms
  uint8_t waveform = 1;       // 0=Sine, 1=Saw, 2=Square, 3=Triangle
  
  // Audio FX Parameters
  float delayTime = 250.0f;   // Delay time (0 - 500 ms)
  float reverbRoom = 0.6f;    // Reverb size (0.0 - 1.0)
  float fxMix = 0.35f;        // Dry/Wet ratio (0.0 - 1.0)
};

#endif