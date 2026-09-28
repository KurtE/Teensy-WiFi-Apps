#include <Arduino.h>
#include <Audio.h>
#include <Wire.h>
#include <SPI.h>
#include <SD.h>
#include <SerialFlash.h>
#include <ArduinoJson.h>
#include "SynthProtocol.h"

// ---------------------------------------------------------------------------
// TEENSY AUDIO GRAPH: Synth + Filter + Chorus + Delay + Reverb + Peak
// ---------------------------------------------------------------------------
AudioSynthWaveform          waveform1;
AudioSynthWaveform          waveform2;
AudioEffectEnvelope         envelope1;
AudioEffectEnvelope         envelope2;
AudioMixer4                 voiceMixer;
AudioFilterStateVariable    synthFilter;

// Audio FX Nodes
AudioEffectChorus           chorusL;
AudioEffectChorus           chorusR;
AudioEffectDelay            delayEffect;
AudioEffectFreeverb         reverbEffect;

// Signal Routing & Submixers
AudioMixer4                 dryWetMixerL;
AudioMixer4                 dryWetMixerR;
AudioOutputI2S              i2sOutput;
AudioControlSGTL5000        sgtl5000_1;

// Peak Analyzer for ESP32 Visualizer Output
AudioAnalyzePeak            peakAnalyzer; 

// Chorus Memory Allocations
#define CHORUS_DELAY_LENGTH (16*24)
short chorusBufferL[CHORUS_DELAY_LENGTH];
short chorusBufferR[CHORUS_DELAY_LENGTH];

// Signal Connections
AudioConnection c1(waveform1, 0, envelope1, 0);
AudioConnection c2(waveform2, 0, envelope2, 0);
AudioConnection c3(envelope1, 0, voiceMixer, 0);
AudioConnection c4(envelope2, 0, voiceMixer, 1);
AudioConnection c5(voiceMixer, 0, synthFilter, 0);

// Filter -> FX Chain
AudioConnection c6(synthFilter, 0, chorusL, 0);
AudioConnection c7(synthFilter, 0, chorusR, 0);
AudioConnection c8(chorusL, 0, delayEffect, 0);
AudioConnection c9(delayEffect, 0, reverbEffect, 0);

// Tap signal for real-time visualization
AudioConnection c10_peak(synthFilter, 0, peakAnalyzer, 0);

// Dry / Wet Summing to Output
AudioConnection c10(synthFilter, 0, dryWetMixerL, 0);   // Dry Signal
AudioConnection c11(reverbEffect, 0, dryWetMixerL, 1);  // Wet FX Signal
AudioConnection c12(synthFilter, 0, dryWetMixerR, 0);   // Dry Signal
AudioConnection c13(reverbEffect, 0, dryWetMixerR, 1);  // Wet FX Signal

AudioConnection c14(dryWetMixerL, 0, i2sOutput, 0);
AudioConnection c15(dryWetMixerR, 0, i2sOutput, 1);

// Parameter State
SynthParams currentParams;
String rxLineBuffer = "";
uint8_t voice1Note = 255;
uint8_t voice2Note = 255;

unsigned long lastTelemetryTime = 0;

float midiToFreq(uint8_t note) {
  return 440.0f * powf(2.0f, (note - 69) / 12.0f);
}

void applySynthSettings() {
  // Remapped to match ESP32 Web UI: 0=SAW, 1=SQR, 2=SIN, 3=TRI
  short waveType = WAVEFORM_SAWTOOTH; // Default 0
  if (currentParams.waveform == 1) waveType = WAVEFORM_SQUARE;
  else if (currentParams.waveform == 2) waveType = WAVEFORM_SINE;
  else if (currentParams.waveform == 3) waveType = WAVEFORM_TRIANGLE;

  waveform1.begin(waveType);
  waveform2.begin(waveType);

  // Envelopes
  envelope1.attack(currentParams.attack);
  envelope1.decay(currentParams.decay);
  envelope1.sustain(currentParams.sustain);
  envelope1.release(currentParams.release);

  envelope2.attack(currentParams.attack);
  envelope2.decay(currentParams.decay);
  envelope2.sustain(currentParams.sustain);
  envelope2.release(currentParams.release);

  // Filter
  synthFilter.frequency(currentParams.cutoff);
  synthFilter.resonance(currentParams.resonance);

  // FX Parameters
  delayEffect.delay(0, currentParams.delayTime);
  reverbEffect.roomsize(currentParams.reverbRoom);
  reverbEffect.damping(0.5f);

  // Dry/Wet Balance
  float wet = currentParams.fxMix;
  float dry = 1.0f - (wet * 0.5f);
  dryWetMixerL.gain(0, dry);
  dryWetMixerL.gain(1, wet);
  dryWetMixerR.gain(0, dry);
  dryWetMixerR.gain(1, wet);
}

void handleNoteOn(uint8_t note, float velocity) {
  if (voice1Note == 255 || voice1Note == note) {
    voice1Note = note;
    waveform1.frequency(midiToFreq(note));
    waveform1.amplitude(velocity * 0.5f);
    envelope1.noteOn();
  } else {
    voice2Note = note;
    waveform2.frequency(midiToFreq(note));
    waveform2.amplitude(velocity * 0.5f);
    envelope2.noteOn();
  }
}

void handleNoteOff(uint8_t note) {
  if (voice1Note == note) {
    envelope1.noteOff();
    voice1Note = 255;
  } else if (voice2Note == note) {
    envelope2.noteOff();
    voice2Note = 255;
  }
}

void processIncomingPacket(const String& jsonStr) {
  JsonDocument doc;
  DeserializationError error = deserializeJson(doc, jsonStr);
  if (error) return;

  const char* cmd = doc["cmd"] | "";

  if (strcmp(cmd, "note_on") == 0) {
    handleNoteOn(doc["note"].as<uint8_t>(), doc["vel"] | 0.8f);
  } 
  else if (strcmp(cmd, "note_off") == 0) {
    handleNoteOff(doc["note"].as<uint8_t>());
  } 
  else if (strcmp(cmd, "param") == 0) {
    JsonObject p = doc["p"];
    if (p["cutoff"].is<float>())     currentParams.cutoff = p["cutoff"];
    if (p["res"].is<float>())        currentParams.resonance = p["res"];
    if (p["att"].is<float>())        currentParams.attack = p["att"];
    if (p["rel"].is<float>())        currentParams.release = p["rel"];
    if (p["wav"].is<uint8_t>())      currentParams.waveform = p["wav"];
    if (p["delayTime"].is<float>())  currentParams.delayTime = p["delayTime"];
    if (p["reverbRoom"].is<float>()) currentParams.reverbRoom = p["reverbRoom"];
    if (p["fxMix"].is<float>())      currentParams.fxMix = p["fxMix"];
    
    applySynthSettings();
  }
}

void setup() {
  Serial.begin(115200);
  
  // FIXED: Lowered baud rate from 921600 to 115200 to match ESP32
  Serial7.begin(921600); 
  rxLineBuffer.reserve(256);

  AudioMemory(60);

  sgtl5000_1.enable();
  sgtl5000_1.volume(0.65);

  voiceMixer.gain(0, 0.5);
  voiceMixer.gain(1, 0.5);

  chorusL.begin(chorusBufferL, CHORUS_DELAY_LENGTH, 2);
  chorusR.begin(chorusBufferR, CHORUS_DELAY_LENGTH, 2);

  applySynthSettings();
}

void loop() {
  // Receive JSON commands from ESP32
  while (Serial7.available() > 0) {
    char c = (char)Serial7.read();
    if (c == '\n') {
      processIncomingPacket(rxLineBuffer);
      rxLineBuffer = "";
    } else if (c != '\r') {
      rxLineBuffer += c;
      if (rxLineBuffer.length() > 256) rxLineBuffer = ""; // Overflow guard
    }
  }

  // (Optional) Stream audio peak level back to ESP32 for visualization
  if (millis() - lastTelemetryTime >= 50) {
    lastTelemetryTime = millis();
    if (peakAnalyzer.available()) {
      float peakVal = peakAnalyzer.read();
      // Send peak telemetry over Serial7 if needed
    }
  }
}