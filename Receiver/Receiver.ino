#include <Arduino.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "WiFiManagerTask.h"   // file WiFiManagerTask.h/.cpp milikmu

// -------------------- Konfigurasi --------------------
#define RELAY_PIN 32   // relay aktif low
String serverURLBtn    = "http://smartsuntracker.my.id/api/get_button.php";
String serverURLStatus = "http://smartsuntracker.my.id/api/update_status.php";

// -------------------- Variabel --------------------
int relayState = 0;               // 0=OFF, 1=ON
unsigned long lastCheck = 0;
const unsigned long intervalCheck = 1000; // cek server tiap 2 detik

// -------------------- Kirim status relay --------------------
void sendRelayStatus() {
  if (WiFi.status() != WL_CONNECTED) return;

  HTTPClient http;
  http.begin(serverURLStatus);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  String postData = "status=" + String(relayState);
  int httpResponseCode = http.POST(postData);

  if (httpResponseCode == 200) {
    String response = http.getString();
    Serial.println("[Server] Status update: " + response);
  } else {
    Serial.printf("[HTTP] Error kirim status: %d\n", httpResponseCode);
  }
  http.end();
}

// -------------------- Ambil data tombol dari server --------------------
void fetchButton() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WiFi] Disconnected, skip fetch");
    return;
  }

  HTTPClient http;
  http.begin(serverURLBtn);
  int httpResponseCode = http.GET();

  if (httpResponseCode == 200) {
    String payload = http.getString();
    Serial.println("[Server] Button data: " + payload);

    // --- Cek apakah JSON atau plain text ---
    int buttonValue = -1;
    DynamicJsonDocument doc(256);
    DeserializationError error = deserializeJson(doc, payload);
    if (!error && doc.containsKey("button")) {
      buttonValue = doc["button"].as<int>();
    } else {
      buttonValue = payload.toInt(); // fallback: plain "1" atau "0"
    }

    // kontrol relay
    if (buttonValue == 1) {
      digitalWrite(RELAY_PIN, LOW);   // aktif (aktif-low)
      relayState = 1;
    } else if (buttonValue == 0) {
      digitalWrite(RELAY_PIN, HIGH);  // mati
      relayState = 0;
    }

    // kirim balik status relay ke server
    sendRelayStatus();
  } else {
    Serial.printf("[HTTP] Error fetch button: %d\n", httpResponseCode);
  }
  http.end();
}

void initWiFi() {
  // ambil SSID dan PASS dari EEPROM
  String savedSSID = getSavedSSID();
  String savedPASS = getSavedPASS();

  if (savedSSID.length() > 0) {
    Serial.printf("Connecting to saved WiFi: %s\n", savedSSID.c_str());
    WiFi.begin(savedSSID.c_str(), savedPASS.c_str());
  }

  // loop sampai benar-benar terkoneksi
  Serial.print("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(1000);
    Serial.print(".");
  }
}

void checkWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("WiFi terputus! Reconnecting...");
    WiFi.disconnect();
    initWiFi();  // coba connect ulang
  }
}

// -------------------- Setup --------------------
void setup() {
  Serial.begin(115200);

  pinMode(RELAY_PIN, OUTPUT);
  digitalWrite(RELAY_PIN, HIGH); // relay mati default (aktif low)

  // Inisialisasi WiFi Manager
  initWiFiManager();

  // Jalankan task WiFi Manager di core 0
  xTaskCreatePinnedToCore(
    TaskWiFiManager, "TaskWiFiManager",
    4096, NULL, 1, NULL, 0
  );

  initWiFi();
}

// -------------------- Loop --------------------
void loop() {
  checkWiFi(); 

  unsigned long now = millis();
  if (now - lastCheck >= intervalCheck) {
    lastCheck = now;
    fetchButton();
  }
}
