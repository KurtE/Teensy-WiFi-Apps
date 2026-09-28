#include <Arduino.h>
#include <WiFi.h>
#include <ESPmDNS.h>
#include <ESPAsyncWebServer.h>  //https://github.com/ESP32Async/ESPAsyncWebServer
#include <ArduinoJson.h>
#include "SynthProtocol.h"

#define TX_PIN 21
#define RX_PIN 20
#define UART_BAUD 921600

const char* ssid = "ssid";
const char* password = "password";

AsyncWebServer server(80);
//HardwareSerial SynthBus(1);
#define SynthBus Serial1

// HTML + JavaScript Embedded Control Interface
const char index_html[] PROGMEM = R"rawliteral(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
  <title>ESP32-C6 Hosted Control Interface</title>
  <style>
    * { box-sizing: border-box; font-family: -apple-system, BlinkMacSystemFont, "Segoe UI", Roboto, monospace, sans-serif; user-select: none; }
    body { background: #0e0e10; color: #d0d0d0; margin: 0; padding: 15px; display: flex; flex-direction: column; gap: 12px; }
    
    .panel { background: #161618; border: 1px solid #242428; border-radius: 10px; padding: 14px 18px; }
    .panel-header { display: flex; justify-content: space-between; align-items: center; margin-bottom: 12px; font-size: 0.75rem; font-weight: 700; letter-spacing: 0.08em; color: #8a8a93; text-transform: uppercase; }
    
    /* Top Status Bar */
    .status-title { display: flex; align-items: center; gap: 8px; font-size: 0.95rem; color: #f0f0f0; text-transform: none; font-weight: 600; }
    .status-dot { width: 8px; height: 8px; background: #00e676; border-radius: 50%; box-shadow: 0 0 8px #00e676; }
    .chip-badge { background: #202025; border: 1px solid #303038; border-radius: 12px; padding: 3px 10px; font-size: 0.7rem; color: #a0a0ab; }
    .status-grid { display: grid; grid-template-columns: repeat(4, 1fr); gap: 10px; margin-top: 10px; border-top: 1px solid #202024; padding-top: 10px; }
    .status-item span { display: block; font-size: 0.65rem; color: #6a6a75; text-transform: uppercase; margin-bottom: 3px; }
    .status-item strong { font-size: 0.85rem; color: #e0e0e0; font-family: monospace; }
    
    /* Dual Column Layout */
    .grid-2col { display: grid; grid-template-columns: 1fr 1fr; gap: 12px; }
    @media (max-width: 650px) { .grid-2col { grid-template-columns: 1fr; } }

    /* Controls */
    .control-row { display: flex; justify-content: space-between; align-items: center; margin-top: 12px; font-size: 0.85rem; color: #c0c0c8; }
    .val-display { color: #64b5f6; font-family: monospace; font-weight: 600; }
    
    /* Waveform Select Buttons */
    .wave-selector { display: flex; background: #101012; border: 1px solid #24242a; border-radius: 20px; padding: 3px; width: 100%; margin-top: 6px; }
    .wave-btn { flex: 1; border: none; background: transparent; color: #80808a; padding: 6px 0; font-size: 0.75rem; font-weight: 700; border-radius: 16px; cursor: pointer; transition: 0.2s; }
    .wave-btn.active { background: #1e3a8a; color: #60a5fa; }
    
    /* Custom Range Sliders */
    input[type=range] { -webkit-appearance: none; width: 100%; background: #222226; height: 4px; border-radius: 2px; outline: none; margin-top: 8px; }
    input[type=range]::-webkit-slider-thumb { -webkit-appearance: none; width: 16px; height: 16px; border-radius: 50%; background: #ffffff; cursor: pointer; box-shadow: 0 0 6px rgba(0,0,0,0.5); }
    
    /* Virtual Keyboard - Flexbox Base */
    .keybed-wrapper { position: relative; width: 100%; height: 110px; background: #0c0c0e; border-radius: 6px; border: 1px solid #202024; overflow: hidden; }
    .white-keys-layer { display: flex; width: 100%; height: 100%; position: absolute; top: 0; left: 0; z-index: 1; }
    .white-key { flex: 1; background: #ffffff; border-right: 1px solid #1a1a1e; border-radius: 0 0 4px 4px; position: relative; height: 100%; cursor: pointer; }
    .white-key:last-child { border-right: none; }
    .white-key.active { background: #d0d0d0; }
    .key-label { position: absolute; bottom: 8px; left: 0; right: 0; text-align: center; font-size: 0.7rem; color: #333; font-weight: 600; pointer-events: none; }
    
    .black-keys-layer { position: absolute; top: 0; left: 0; width: 100%; height: 100%; pointer-events: none; z-index: 2; }
    .black-key { position: absolute; width: 8.5%; height: 60%; background: #1a1a1e; border-radius: 0 0 3px 3px; cursor: pointer; pointer-events: auto; box-shadow: 0 3px 6px rgba(0,0,0,0.6); }
    .black-key.active { background: #3b82f6; }
  </style>
</head>
<body>

  <!-- System Header -->
  <div class="panel">
    <div style="display: flex; justify-content: space-between; align-items: center;">
      <div class="status-title">
        <div class="status-dot"></div>
        <span>ESP32-C6 Hosted Control Interface</span>
      </div>
      <div class="chip-badge">ESP32-CX </div>
    </div>
    <div class="status-grid">
      <div class="status-item"><span>Bus Protocol</span><strong>UART 921600</strong></div>
      <div class="status-item"><span>Wireless</span><strong>Wi-Fi 6 / 802.15.4</strong></div>
      <div class="status-item"><span>Free Heap</span><strong id="heapDisplay">382.0 KB</strong></div>
      <div class="status-item"><span>CPU Temp</span><strong id="tempDisplay">41.6 °C</strong></div>
    </div>
  </div>

  <!-- Dual Column Controls -->
  <div class="grid-2col">
    <!-- Synthesizer Engine -->
    <div class="panel">
      <div class="panel-header">
        <span>Synthesizer Engine</span>
        <span style="color:#64b5f6;">Mono Synth</span>
      </div>
      <div style="margin-bottom: 12px;">
        <span style="font-size:0.8rem; color:#aaa;">Oscillator Waveform</span>
        <div class="wave-selector">
          <button class="wave-btn" onclick="setWave(0, this)">SAW</button>
          <button class="wave-btn active" onclick="setWave(1, this)">SQR</button>
          <button class="wave-btn" onclick="setWave(2, this)">SIN</button>
          <button class="wave-btn" onclick="setWave(3, this)">TRI</button>
        </div>
      </div>
      <div class="control-row">
        <span>Filter Cutoff</span>
        <span class="val-display"><span id="cutoffVal">2500</span> Hz</span>
      </div>
      <input type="range" min="100" max="12000" value="2500" oninput="sendParam('cutoff', this.value); document.getElementById('cutoffVal').innerText=this.value;">
      
      <div class="control-row" style="margin-top:14px;">
        <span>Filter Resonance (Q)</span>
        <span class="val-display" id="resVal">1.50</span>
      </div>
      <input type="range" min="0.7" max="5.0" step="0.1" value="1.5" oninput="sendParam('res', this.value); document.getElementById('resVal').innerText=parseFloat(this.value).toFixed(2);">
    </div>

    <!-- DSP Effects Processor -->
    <div class="panel">
      <div class="panel-header">
        <span>DSP Effects Processor</span>
        <span style="color:#00e676;">Active</span>
      </div>
      <div class="control-row">
        <span>Delay Time</span>
        <span class="val-display"><span id="delayVal">250</span> ms</span>
      </div>
      <input type="range" min="0" max="500" value="250" oninput="sendParam('delayTime', this.value); document.getElementById('delayVal').innerText=this.value;">
      
      <div class="control-row" style="margin-top:14px;">
        <span>Reverb Decay / Room</span>
        <span class="val-display" id="revVal">0.60</span>
      </div>
      <input type="range" min="0.0" max="1.0" step="0.05" value="0.6" oninput="sendParam('reverbRoom', this.value); document.getElementById('revVal').innerText=parseFloat(this.value).toFixed(2);">
      
      <div class="control-row" style="margin-top:14px;">
        <span>FX Wet/Dry Mix</span>
        <span class="val-display"><span id="mixVal">35</span> %</span>
      </div>
      <input type="range" min="0.0" max="1.0" step="0.05" value="0.35" oninput="sendParam('fxMix', this.value); document.getElementById('mixVal').innerText=Math.round(this.value*100);">
    </div>
  </div>

  <!-- Virtual Musical Keyboard -->
  <div class="panel">
    <div class="panel-header">
      <span>Virtual Musical Keybed</span>
      <span>Click / Press Keys</span>
    </div>
    <div class="keybed-wrapper">
      <!-- White Keys -->
      <div class="white-keys-layer">
        <div class="white-key" data-note="60"><div class="key-label">C4</div></div>
        <div class="white-key" data-note="62"><div class="key-label">D4</div></div>
        <div class="white-key" data-note="64"><div class="key-label">E4</div></div>
        <div class="white-key" data-note="65"><div class="key-label">F4</div></div>
        <div class="white-key" data-note="67"><div class="key-label">G4</div></div>
        <div class="white-key" data-note="69"><div class="key-label">A4</div></div>
        <div class="white-key" data-note="71"><div class="key-label">B4</div></div>
        <div class="white-key" data-note="72"><div class="key-label">C5</div></div>
      </div>

      <!-- Black Keys -->
      <div class="black-keys-layer">
        <div class="black-key" data-note="61" style="left: 8.25%;"></div>
        <div class="black-key" data-note="63" style="left: 20.75%;"></div>
        <div class="black-key" data-note="66" style="left: 45.75%;"></div>
        <div class="black-key" data-note="68" style="left: 58.25%;"></div>
        <div class="black-key" data-note="70" style="left: 70.75%;"></div>
      </div>
    </div>
  </div>

  <script>
    function sendParam(key, value) {
      fetch(`/set?key=${key}&val=${value}`);
    }

    function setWave(val, btn) {
      document.querySelectorAll('.wave-btn').forEach(b => b.classList.remove('active'));
      btn.classList.add('active');
      sendParam('wav', val);
    }

    function playNote(note) { fetch(`/noteon?note=${note}`); }
    function stopNote(note) { fetch(`/noteoff?note=${note}`); }

    // Touch and Mouse handlers
    document.querySelectorAll('[data-note]').forEach(key => {
      const note = key.getAttribute('data-note');
      
      const press = (e) => {
        e.preventDefault();
        key.classList.add('active');
        playNote(note);
      };
      
      const release = (e) => {
        e.preventDefault();
        key.classList.remove('active');
        stopNote(note);
      };

      key.addEventListener('touchstart', press);
      key.addEventListener('touchend', release);
      key.addEventListener('mousedown', press);
      key.addEventListener('mouseup', release);
      key.addEventListener('mouseleave', release);
    });

    // Dynamic system status polling
    setInterval(() => {
      fetch('/status').then(r => r.json()).then(data => {
        if(data.heap) document.getElementById('heapDisplay').innerText = data.heap + ' KB';
        if(data.temp) document.getElementById('tempDisplay').innerText = data.temp + ' °C';
      }).catch(()=>{});
    }, 3000);
  </script>
</body>
</html>
)rawliteral";

void sendJsonToTeensy(const JsonDocument& doc) {
  serializeJson(doc, SynthBus);
  SynthBus.print('\n');
}

void setup() {
  Serial.begin(115200);
  SynthBus.begin(UART_BAUD, SERIAL_8N1, RX_PIN, TX_PIN);

  // Connect to Local Wi-Fi Network
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);
  Serial.print("Connecting to local Wi-Fi");

  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }

  Serial.println("\n[Wi-Fi Connected!]");
  Serial.print("Local IP Address: ");
  Serial.println(WiFi.localIP());

  // Setup mDNS (teensy-synth.local)
  if (MDNS.begin("teensy-synth")) {
    Serial.println("mDNS responder started: http://teensy-synth.local");
  }

  // Web Server Routes
  server.on("/", HTTP_GET, [](AsyncWebServerRequest *request){
      request->send(200, "text/html", index_html);
    });

  server.on("/status", HTTP_GET, [](AsyncWebServerRequest *request){
    String json = "{\"heap\":" + String(ESP.getFreeHeap() / 1024.0, 1) + ",\"temp\":41.6}";
    request->send(200, "application/json", json);
  });

  server.on("/set", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("key") && request->hasParam("val")) {
      String key = request->getParam("key")->value();
      float val = request->getParam("val")->value().toFloat();

      JsonDocument doc;
      doc["cmd"] = "param";
      doc["p"][key] = val;
      serializeJson(doc, SynthBus);
      SynthBus.print('\n');
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/noteon", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("note")) {
      uint8_t note = request->getParam("note")->value().toInt();
      JsonDocument doc;
      doc["cmd"] = "note_on";
      doc["note"] = note;
      doc["vel"] = 0.8f;
      serializeJson(doc, SynthBus);
      SynthBus.print('\n');
    }
    request->send(200, "text/plain", "OK");
  });

  server.on("/noteoff", HTTP_GET, [](AsyncWebServerRequest *request){
    if (request->hasParam("note")) {
      uint8_t note = request->getParam("note")->value().toInt();
      JsonDocument doc;
      doc["cmd"] = "note_off";
      doc["note"] = note;
      serializeJson(doc, SynthBus);
      SynthBus.print('\n');
    }
    request->send(200, "text/plain", "OK");
  });


  server.begin();
}

void loop() {
  // AsyncWebServer handles HTTP requests asynchronously in the background
}