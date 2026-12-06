/*
  NEXUS Smart Relay - ESP32 firmware
  Hardware: classic ESP32 DevKit / ESP32-WROOM
  Relay input logic: ACTIVE HIGH (HIGH = relay ON, LOW = relay OFF)

  Required Arduino library:
    ArduinoJson 6.x (Library Manager: "ArduinoJson" by Benoit Blanchon)

  IMPORTANT:
    - Replace WiFi credentials, API_BASE and DEVICE_TOKEN below.
    - Use a relay module with 3.3V-compatible input logic.
    - Relay coils must use a suitable external supply, not the ESP32 3.3V pin.
    - This sketch uses HTTPS with certificate verification disabled for easier
      first deployment. For production, add the correct root CA certificate.
*/

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

// ========================== USER CONFIGURATION =============================
const char* WIFI_SSID     = "anindyaswari";
const char* WIFI_PASSWORD = "3jamkurang5menit";

// URL deployment Vercel, tanpa garis miring di bagian akhir.
const char* API_BASE = "https://NAMA-PROJECT.vercel.app";

// Harus sama persis dengan environment variable DEVICE_TOKEN di Vercel.
const char* DEVICE_TOKEN = "GANTI_DENGAN_DEVICE_TOKEN";

// Pin output relay: ACTIVE HIGH (HIGH menyalakan relay).
const uint8_t RELAY_PINS[4]  = {21, 22, 23, 25};

// Tombol menggunakan INPUT_PULLUP: satu kaki ke GPIO, satu kaki ke GND.
const uint8_t BUTTON_PINS[4] = {13, 26, 14, 27};

const unsigned long WIFI_RETRY_MS  = 10000;
const unsigned long POLL_INTERVAL_MS = 3000;
const unsigned long HEARTBEAT_MS = 15000;
const unsigned long DEBOUNCE_MS = 45;
const unsigned long HTTP_TIMEOUT_MS = 5000;

// ============================== STATE =======================================
bool relayState[4] = {false, false, false, false};
bool channelEnabled[4] = {true, true, true, true};
bool pendingPhysical[4] = {false, false, false, false};
bool pendingPhysicalValue[4] = {false, false, false, false};

int lastRawButton[4] = {HIGH, HIGH, HIGH, HIGH};
int stableButton[4]  = {HIGH, HIGH, HIGH, HIGH};
unsigned long lastDebounceAt[4] = {0, 0, 0, 0};

unsigned long lastWiFiAttempt = 0;
unsigned long lastPollAt = 0;
unsigned long lastHeartbeatAt = 0;
unsigned long lastPhysicalPostAttempt = 0;
unsigned long serverRevision = 0;
bool firstServerSyncDone = false;

// ============================== HELPERS =====================================
String apiUrl(const char* endpoint) {
  return String(API_BASE) + endpoint;
}

void setRelay(uint8_t index, bool on) {
  if (index >= 4) return;
  relayState[index] = on;
  digitalWrite(RELAY_PINS[index], on ? HIGH : LOW);
  Serial.printf("[RELAY] Channel %u -> %s (GPIO %u)\n",
                index + 1, on ? "ON" : "OFF", RELAY_PINS[index]);
}

bool hasPendingPhysicalChanges() {
  for (uint8_t i = 0; i < 4; i++) {
    if (pendingPhysical[i]) return true;
  }
  return false;
}

void clearPendingPhysicalChanges() {
  for (uint8_t i = 0; i < 4; i++) pendingPhysical[i] = false;
}

void processPhysicalButtons() {
  const unsigned long now = millis();

  for (uint8_t i = 0; i < 4; i++) {
    const int raw = digitalRead(BUTTON_PINS[i]);

    if (raw != lastRawButton[i]) {
      lastRawButton[i] = raw;
      lastDebounceAt[i] = now;
    }

    if ((now - lastDebounceAt[i]) >= DEBOUNCE_MS && raw != stableButton[i]) {
      stableButton[i] = raw;

      // Tombol ditekan: INPUT_PULLUP membuat level menjadi LOW.
      if (stableButton[i] == LOW) {
        if (!channelEnabled[i]) {
          Serial.printf("[BUTTON] Channel %u tidak aktif di konfigurasi website.\n", i + 1);
          continue;
        }

        const bool nextState = !relayState[i];
        setRelay(i, nextState);
        pendingPhysical[i] = true;
        pendingPhysicalValue[i] = nextState;
        Serial.printf("[BUTTON] Tombol channel %u ditekan.\n", i + 1);
      }
    }
  }
}

void applyServerState(JsonObject state) {
  if (state.isNull()) return;

  serverRevision = state["revision"] | serverRevision;
  bool enabledOnServer[4] = {false, false, false, false};
  bool desiredOnServer[4] = {false, false, false, false};

  JsonArray channels = state["channels"].as<JsonArray>();
  for (JsonObject channel : channels) {
    const int hw = channel["hw"] | -1;
    if (hw < 0 || hw >= 4) continue;

    enabledOnServer[hw] = true;
    desiredOnServer[hw] = channel["desired"] | false;
  }

  for (uint8_t i = 0; i < 4; i++) {
    channelEnabled[i] = enabledOnServer[i];

    // Channel yang dihapus dari website akan dibuat OFF pada hardware.
    if (!channelEnabled[i]) {
      if (relayState[i]) setRelay(i, false);
      continue;
    }

    // Jangan timpa perubahan tombol fisik yang belum berhasil dikirim.
    if (!pendingPhysical[i] && relayState[i] != desiredOnServer[i]) {
      setRelay(i, desiredOnServer[i]);
    }
  }

  firstServerSyncDone = true;
  Serial.printf("[CLOUD] Konfigurasi diterima. Revision: %lu\n", serverRevision);
}

bool parseAndApplyResponse(const String& responseBody) {
  DynamicJsonDocument doc(4096);
  const DeserializationError error = deserializeJson(doc, responseBody);
  if (error) {
    Serial.printf("[JSON] Gagal membaca respons: %s\n", error.c_str());
    return false;
  }
  if (!(doc["ok"] | false)) {
    Serial.printf("[API] Respons error: %s\n", (const char*)(doc["error"] | "unknown"));
    return false;
  }
  JsonObject state = doc["state"].as<JsonObject>();
  applyServerState(state);
  return true;
}

bool pollCloud() {
  if (WiFi.status() != WL_CONNECTED) return false;

  WiFiClientSecure client;
  client.setInsecure(); // Lihat catatan keamanan TLS di bagian atas file.

  HTTPClient http;
  const String url = apiUrl("/api/device");
  if (!http.begin(client, url)) {
    Serial.println("[HTTP] Tidak dapat memulai koneksi GET.");
    return false;
  }

  http.setTimeout(HTTP_TIMEOUT_MS);
  http.addHeader("x-device-token", DEVICE_TOKEN);
  const int statusCode = http.GET();
  const String responseBody = statusCode > 0 ? http.getString() : "";
  http.end();

  if (statusCode != HTTP_CODE_OK) {
    Serial.printf("[HTTP] GET gagal. Kode: %d, %s\n", statusCode, responseBody.c_str());
    return false;
  }

  return parseAndApplyResponse(responseBody);
}

bool postDeviceReport() {
  if (WiFi.status() != WL_CONNECTED) return false;

  DynamicJsonDocument requestDoc(1024);
  JsonArray actual = requestDoc.createNestedArray("actual");
  for (uint8_t i = 0; i < 4; i++) actual.add(relayState[i]);

  JsonArray physicalChanges = requestDoc.createNestedArray("physicalChanges");
  for (uint8_t i = 0; i < 4; i++) {
    if (pendingPhysical[i]) {
      JsonObject change = physicalChanges.createNestedObject();
      change["hw"] = i;
      change["on"] = pendingPhysicalValue[i];
    }
  }

  String requestBody;
  serializeJson(requestDoc, requestBody);

  WiFiClientSecure client;
  client.setInsecure(); // Lihat catatan keamanan TLS di bagian atas file.

  HTTPClient http;
  const String url = apiUrl("/api/device");
  if (!http.begin(client, url)) {
    Serial.println("[HTTP] Tidak dapat memulai koneksi POST.");
    return false;
  }

  http.setTimeout(HTTP_TIMEOUT_MS);
  http.addHeader("Content-Type", "application/json");
  http.addHeader("x-device-token", DEVICE_TOKEN);
  const int statusCode = http.POST(requestBody);
  const String responseBody = statusCode > 0 ? http.getString() : "";
  http.end();

  if (statusCode != HTTP_CODE_OK) {
    Serial.printf("[HTTP] POST gagal. Kode: %d, %s\n", statusCode, responseBody.c_str());
    return false;
  }

  if (!parseAndApplyResponse(responseBody)) return false;

  clearPendingPhysicalChanges();
  lastHeartbeatAt = millis();
  Serial.println("[CLOUD] Status aktual / heartbeat berhasil dikirim.");
  return true;
}

void maintainWiFi() {
  if (WiFi.status() == WL_CONNECTED) return;

  const unsigned long now = millis();
  if (now - lastWiFiAttempt < WIFI_RETRY_MS) return;

  lastWiFiAttempt = now;
  Serial.printf("[WIFI] Mencoba menyambung ke %s ...\n", WIFI_SSID);
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
}

// ================================ SETUP =====================================
void setup() {
  Serial.begin(115200);
  delay(250);
  Serial.println();
  Serial.println("========================================");
  Serial.println("       NEXUS SMART RELAY - ESP32");
  Serial.println("       Relay logic: ACTIVE HIGH");
  Serial.println("========================================");

  // Set output OFF sedini mungkin supaya relay tidak aktif saat boot.
  for (uint8_t i = 0; i < 4; i++) {
    pinMode(RELAY_PINS[i], OUTPUT);
    digitalWrite(RELAY_PINS[i], LOW);
    relayState[i] = false;
  }

  for (uint8_t i = 0; i < 4; i++) {
    pinMode(BUTTON_PINS[i], INPUT_PULLUP);
    const int initial = digitalRead(BUTTON_PINS[i]);
    lastRawButton[i] = initial;
    stableButton[i] = initial;
    lastDebounceAt[i] = millis();
  }

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  lastWiFiAttempt = millis();

  Serial.println("[BOOT] Output relay OFF. Menunggu WiFi dan konfigurasi cloud...");
}

// ================================= LOOP =====================================
void loop() {
  processPhysicalButtons();
  maintainWiFi();

  if (WiFi.status() == WL_CONNECTED) {
    const unsigned long now = millis();

    // Perubahan tombol fisik diprioritaskan agar website segera ikut berubah.
    if (hasPendingPhysicalChanges()) {
      if (now - lastPhysicalPostAttempt >= 800) {
        lastPhysicalPostAttempt = now;
        postDeviceReport();
      }
    } else {
      if (!firstServerSyncDone || now - lastPollAt >= POLL_INTERVAL_MS) {
        lastPollAt = now;
        pollCloud();
      }

      if (now - lastHeartbeatAt >= HEARTBEAT_MS) {
        postDeviceReport();
      }
    }
  }

  delay(5);
}
