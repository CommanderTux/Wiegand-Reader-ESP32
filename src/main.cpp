#include <Arduino.h>
#include <Wiegand.h>

#include "wifi_secrets.h"

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#include <ESP8266WebServer.h>
using WebServerType = ESP8266WebServer;
constexpr uint8_t PIN_D0 = 14;  // D5 on NodeMCU, safer than boot-strap pins.
constexpr uint8_t PIN_D1 = 12;  // D6 on NodeMCU.
constexpr char DEVICE_NAME[] = "ESP8266";
#elif defined(ESP32)
#include <WiFi.h>
#include <WebServer.h>
using WebServerType = WebServer;
constexpr uint8_t PIN_D0 = 18;
constexpr uint8_t PIN_D1 = 19;
constexpr char DEVICE_NAME[] = "ESP32";
#else
#error Unsupported target platform
#endif

Wiegand wiegand;
WebServerType server(80);

struct ReadSnapshot {
  uint8_t bits = 0;
  uint8_t bytes = 0;
  uint8_t data[16] = {0};
  String decimalValue;
  String binaryValue;
  String hexValue;
  String lastEvent;
  String lastError;
  unsigned long readCount = 0;
  bool readerConnected = false;
  bool pin0High = false;
  bool pin1High = false;
  bool hasData = false;
};

ReadSnapshot lastRead;

void IRAM_ATTR pinStateChanged();

constexpr char WEB_PAGE[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>Wiegand Reader</title>
  <style>
    :root {
      color-scheme: light;
      --bg: #f3efe7;
      --panel: #fffdf9;
      --text: #1f2524;
      --muted: #5f6967;
      --accent: #136f63;
      --accent-soft: #d9efe8;
      --border: #d7d0c4;
    }

    * { box-sizing: border-box; }

    body {
      margin: 0;
      min-height: 100vh;
      font-family: "Segoe UI", sans-serif;
      background:
        radial-gradient(circle at top left, #fff8e8 0, transparent 28rem),
        linear-gradient(135deg, #e6f1ef, var(--bg));
      color: var(--text);
    }

    .wrap {
      max-width: 56rem;
      margin: 0 auto;
      padding: 2rem 1rem 3rem;
    }

    .hero {
      margin-bottom: 1.5rem;
    }

    h1 {
      margin: 0 0 0.5rem;
      font-size: clamp(2rem, 6vw, 3.5rem);
      line-height: 1;
    }

    .subtitle {
      margin: 0;
      color: var(--muted);
      font-size: 1rem;
    }

    .grid {
      display: grid;
      gap: 1rem;
      grid-template-columns: repeat(auto-fit, minmax(15rem, 1fr));
      margin-bottom: 1rem;
    }

    .card {
      background: rgba(255, 253, 249, 0.9);
      border: 1px solid var(--border);
      border-radius: 1.25rem;
      padding: 1.2rem;
      box-shadow: 0 0.7rem 2rem rgba(31, 37, 36, 0.08);
      backdrop-filter: blur(6px);
    }

    .label {
      font-size: 0.85rem;
      text-transform: uppercase;
      letter-spacing: 0.08em;
      color: var(--muted);
      margin-bottom: 0.35rem;
    }

    .value {
      font-size: clamp(1.5rem, 4vw, 2.4rem);
      font-weight: 700;
      word-break: break-word;
    }

    .mono {
      font-family: Consolas, "Courier New", monospace;
      font-size: clamp(1rem, 2.8vw, 1.3rem);
      line-height: 1.5;
    }

    .status {
      display: inline-flex;
      align-items: center;
      gap: 0.5rem;
      padding: 0.55rem 0.8rem;
      border-radius: 999px;
      background: var(--accent-soft);
      color: var(--accent);
      font-weight: 600;
    }

    .dot {
      width: 0.75rem;
      height: 0.75rem;
      border-radius: 999px;
      background: currentColor;
    }
  </style>
</head>
<body>
  <main class="wrap">
    <section class="hero">
      <div class="status"><span class="dot"></span><span id="connection">Waiting for data</span></div>
      <h1>Wiegand Reader</h1>
      <p class="subtitle">Live view of the most recent badge read on the controller.</p>
    </section>

    <section class="grid">
      <article class="card">
        <div class="label">Bits Read</div>
        <div class="value" id="bits">-</div>
      </article>
      <article class="card">
        <div class="label">Reads Captured</div>
        <div class="value" id="count">0</div>
      </article>
    </section>

    <section class="grid">
      <article class="card">
        <div class="label">Reader State</div>
        <div class="value mono" id="reader">Unknown</div>
      </article>
      <article class="card">
        <div class="label">Line Levels</div>
        <div class="value mono" id="pins">D0:- D1:-</div>
      </article>
    </section>

    <section class="card">
      <div class="label">Binary</div>
      <div class="value mono" id="binary">Waiting for first scan...</div>
    </section>

    <section class="grid" style="margin-top: 1rem;">
      <article class="card">
        <div class="label">Hex</div>
        <div class="value mono" id="hex">-</div>
      </article>
      <article class="card">
        <div class="label">Decimal</div>
        <div class="value mono" id="decimal">-</div>
      </article>
    </section>

    <section class="card" style="margin-top: 1rem;">
      <div class="label">Last Event</div>
      <div class="value mono" id="event">Booting...</div>
    </section>
  </main>

  <script>
    async function refreshStatus() {
      try {
        const response = await fetch('/api/status', { cache: 'no-store' });
        const data = await response.json();

        document.getElementById('connection').textContent = data.hasData ? 'Reader online' : 'Waiting for data';
        document.getElementById('bits').textContent = data.hasData ? data.bits : '-';
        document.getElementById('count').textContent = data.readCount;
        document.getElementById('reader').textContent = data.readerConnected ? 'Connected' : 'Not detected';
        document.getElementById('pins').textContent = `D0:${data.pin0High ? 'HIGH' : 'LOW'} D1:${data.pin1High ? 'HIGH' : 'LOW'}`;
        document.getElementById('binary').textContent = data.hasData ? data.binary : 'Waiting for first scan...';
        document.getElementById('hex').textContent = data.hasData ? data.hex : '-';
        document.getElementById('decimal').textContent = data.hasData ? data.decimal : '-';
        document.getElementById('event').textContent = data.lastEvent;
      } catch (error) {
        document.getElementById('connection').textContent = 'Web UI disconnected';
      }
    }

    refreshStatus();
    setInterval(refreshStatus, 1000);
  </script>
</body>
</html>
)HTML";

String toBinaryString(const uint8_t* data, uint8_t bits) {
  String binary;
  binary.reserve(bits);

  for (uint8_t bitIndex = 0; bitIndex < bits; ++bitIndex) {
    const uint8_t byteIndex = bitIndex / 8;
    const uint8_t shift = 7 - (bitIndex % 8);
    binary += ((data[byteIndex] >> shift) & 0x01) ? '1' : '0';
  }

  return binary;
}

String toHexString(const uint8_t* data, uint8_t bits) {
  const uint8_t bytes = (bits + 7) / 8;
  String hex;
  hex.reserve(bytes * 2);

  for (uint8_t i = 0; i < bytes; ++i) {
    if (data[i] < 0x10) {
      hex += '0';
    }
    hex += String(data[i], HEX);
  }

  hex.toUpperCase();
  return hex;
}

String doubleDecimalString(const String& value) {
  String result;
  result.reserve(value.length() + 1);
  int carry = 0;

  for (size_t i = 0; i < value.length(); ++i) {
    const int digit = (value[i] - '0') * 2 + carry;
    result += char('0' + (digit % 10));
    carry = digit / 10;
  }

  if (carry > 0) {
    result += char('0' + carry);
  }

  return result;
}

String addOneDecimalString(const String& value) {
  String result = value;
  int carry = 1;

  for (size_t i = 0; i < result.length() && carry > 0; ++i) {
    const int digit = (result[i] - '0') + carry;
    result.setCharAt(i, char('0' + (digit % 10)));
    carry = digit / 10;
  }

  if (carry > 0) {
    result += char('0' + carry);
  }

  return result;
}

String reverseString(const String& value) {
  String result;
  result.reserve(value.length());

  for (int i = static_cast<int>(value.length()) - 1; i >= 0; --i) {
    result += value[i];
  }

  return result;
}

String toDecimalString(const uint8_t* data, uint8_t bits) {
  const uint8_t bytes = (bits + 7) / 8;
  String decimal = "0";

  for (uint8_t byteIndex = 0; byteIndex < bytes; ++byteIndex) {
    const uint8_t currentByte = data[byteIndex];

    for (int shift = 7; shift >= 0; --shift) {
      const uint16_t absoluteBit = byteIndex * 8 + (7 - shift);
      if (absoluteBit >= bits) {
        break;
      }

      decimal = doubleDecimalString(decimal);
      if ((currentByte >> shift) & 0x01) {
        decimal = addOneDecimalString(decimal);
      }
    }
  }

  return reverseString(decimal);
}

void updateSnapshot(uint8_t* data, uint8_t bits) {
  lastRead.bits = bits;
  lastRead.bytes = (bits + 7) / 8;
  memset(lastRead.data, 0, sizeof(lastRead.data));
  const size_t bytesToCopy = (lastRead.bytes < sizeof(lastRead.data)) ? lastRead.bytes : sizeof(lastRead.data);
  memcpy(lastRead.data, data, bytesToCopy);
  lastRead.binaryValue = toBinaryString(lastRead.data, bits);
  lastRead.hexValue = toHexString(lastRead.data, bits);
  lastRead.decimalValue = toDecimalString(lastRead.data, bits);
  lastRead.readCount++;
  lastRead.hasData = true;
  lastRead.lastError = "";
}

void handleRoot() {
  server.send_P(200, "text/html", WEB_PAGE);
}

void handleStatus() {
  String json = "{";
  json += "\"hasData\":";
  json += lastRead.hasData ? "true" : "false";
  json += ",\"bits\":";
  json += lastRead.bits;
  json += ",\"readCount\":";
  json += lastRead.readCount;
  json += ",\"readerConnected\":";
  json += lastRead.readerConnected ? "true" : "false";
  json += ",\"pin0High\":";
  json += lastRead.pin0High ? "true" : "false";
  json += ",\"pin1High\":";
  json += lastRead.pin1High ? "true" : "false";
  json += ",\"binary\":\"";
  json += lastRead.binaryValue;
  json += "\",\"hex\":\"";
  json += lastRead.hexValue;
  json += "\",\"decimal\":\"";
  json += lastRead.decimalValue;
  json += "\",\"lastEvent\":\"";
  json += lastRead.lastEvent;
  json += "\"}";

  server.send(200, "application/json", json);
}

void connectToWiFi() {
  WiFi.mode(WIFI_AP);
  WiFi.softAP("Wiegand", "");

  Serial.println("WiFi Access Point started");
  Serial.print("SSID: Wiegand");
  Serial.println();
  Serial.print("IP address: ");
  Serial.println(WiFi.softAPIP());
}

void setupWebServer() {
  server.on("/", handleRoot);
  server.on("/api/status", handleStatus);
  server.begin();
  Serial.println("Web server started.");
}



void stateChanged(bool plugged, const char* message) {
  lastRead.readerConnected = plugged;
  lastRead.lastEvent = String(message) + (plugged ? "CONNECTED" : "DISCONNECTED");
  Serial.print(message);
  Serial.println(plugged ? "CONNECTED" : "DISCONNECTED");
}

void receivedData(uint8_t* data, uint8_t bits, const char* message) {
  updateSnapshot(data, bits);
  lastRead.lastEvent = String(message) + String(bits) + " bits";

  Serial.print(message);
  Serial.print(lastRead.bits);
  Serial.print(" bits / ");
  Serial.print(lastRead.hexValue);
  Serial.print(" / ");
  Serial.println(lastRead.decimalValue);
}

void receivedDataError(Wiegand::DataError error, uint8_t* rawData, uint8_t rawBits, const char* message) {
  updateSnapshot(rawData, rawBits);
  lastRead.lastError = Wiegand::DataErrorStr(error);
  lastRead.lastEvent = String(message) + lastRead.lastError + " / " + String(rawBits) + " bits";

  Serial.print(message);
  Serial.print(Wiegand::DataErrorStr(error));
  Serial.print(" - Raw data: ");
  Serial.print(rawBits);
  Serial.print(" bits / ");
  Serial.print(toHexString(rawData, rawBits));
  Serial.print(" / ");
  Serial.println(toDecimalString(rawData, rawBits));
}

void setup() {
  Serial.begin(9600);
  delay(1000);

  connectToWiFi();
  setupWebServer();

  wiegand.onReceive(receivedData, "Card readed: ");
  wiegand.onReceiveError(receivedDataError, "Card read error: ");
  wiegand.onStateChange(stateChanged, "State changed: ");
  wiegand.begin(Wiegand::LENGTH_ANY, false);

  pinMode(PIN_D0, INPUT_PULLUP);
  pinMode(PIN_D1, INPUT_PULLUP);
  attachInterrupt(digitalPinToInterrupt(PIN_D0), pinStateChanged, CHANGE);
  attachInterrupt(digitalPinToInterrupt(PIN_D1), pinStateChanged, CHANGE);

  lastRead.lastEvent = "Waiting for Wiegand reader activity";
  lastRead.pin0High = digitalRead(PIN_D0);
  lastRead.pin1High = digitalRead(PIN_D1);
  pinStateChanged();

  Serial.print("Running on ");
  Serial.println(DEVICE_NAME);
  Serial.print("Using Wiegand pins D0=");
  Serial.print(PIN_D0);
  Serial.print(", D1=");
  Serial.println(PIN_D1);
}

void IRAM_ATTR pinStateChanged() {
  wiegand.setPin0State(digitalRead(PIN_D0));
  wiegand.setPin1State(digitalRead(PIN_D1));
}

void loop() {
  server.handleClient();
  noInterrupts();
  wiegand.flush();
  interrupts();
  lastRead.pin0High = digitalRead(PIN_D0);
  lastRead.pin1High = digitalRead(PIN_D1);
}
