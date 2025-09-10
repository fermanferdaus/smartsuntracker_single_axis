#include <BTS7960.h>
#include "INA226.h"
#include <Wire.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include "WiFiManagerTask.h"
#include <Adafruit_ADS1X15.h>

// === Pin Mapping LDR & Motor ===
#define PIN_RPWM 26
#define PIN_LPWM 27
#define PIN_R_EN 12
#define PIN_L_EN 14

// === Objek ===
BTS7960 motor(PIN_L_EN, PIN_R_EN, PIN_LPWM, PIN_RPWM);
INA226 INA(0x40);
Adafruit_ADS1115 ads;

// --- Flag deteksi sensor ---
bool hasADS = false;
bool hasINA = false;

// === Handle Task ===
TaskHandle_t TaskSendDataHandle;

// ---- Kalibrasi ----
int OFFSET_LDR2 = 230;         // (dari -60 → +190) sesuaikan di lapangan ±10
const int DEADBAND_BASE = 45;  // deadband siang/cerah
const int DEADBAND_DIM = 110;  // deadband saat mendung/senja
int dynamicDeadband = DEADBAND_BASE;
const int HYST = 35;  // selisih untuk keluar dari deadzone

// === Konstanta Tracker ===
const float Kp = 0.15;
const int MAX_PWM = 255;
const int N_SAMPLES = 8;
unsigned long stuckStart = 0;
float lastPower = 0;

// === Fail-safe ===
const unsigned long MAX_RUN_MS = 8000;
unsigned long runStartMs = 0;
int lastDir = 0;  // -1 kiri, +1 kanan, 0 stop

// === Data Global ===
int LDR1_val, LDR2_val;
float tegangan, arus, daya;

// ===Server ===
String serverURLData = "http://smartsuntracker.my.id/api/post_data.php";

// ----------------- FREERTOS TASK -----------------
void TaskSendData(void *pvParameters) {
  (void)pvParameters;

  for (;;) {
    checkWiFi();               // pastikan WiFi connect
    sendSensorDataToServer();  // kirim data sensor
    vTaskDelay(1000 / portTICK_PERIOD_MS);
  }
}

// ----------------- LDR & MOTOR -----------------
int readLDR(int channel) {
  if (!hasADS) return 500;  // nilai dummy aman kalau ADS1115 tidak ada
  long acc = 0;
  for (int i = 0; i < N_SAMPLES; i++) {
    acc += ads.readADC_SingleEnded(channel);
    delayMicroseconds(500);
  }
  return acc / N_SAMPLES;
}

void driveStop() {
  motor.stop();
  lastDir = 0;
}

void driveRight(int pwm) {
  pwm = constrain(pwm, 0, MAX_PWM);
  motor.pwm = pwm;
  motor.front();
  if (lastDir != 1) {
    lastDir = 1;
    runStartMs = millis();
  }
}

void driveLeft(int pwm) {
  pwm = constrain(pwm, 0, MAX_PWM);
  motor.pwm = pwm;
  motor.back();
  if (lastDir != -1) {
    lastDir = -1;
    runStartMs = millis();
  }
}

void readLDRs() {
  LDR1_val = readLDR(1);
  LDR2_val = readLDR(0) + OFFSET_LDR2;
  if (LDR2_val < 0) LDR2_val = 0;
}

void controlTracker() {
  int luxProxy = (LDR1_val + LDR2_val) / 2;
  dynamicDeadband = (luxProxy < 450) ? DEADBAND_DIM : DEADBAND_BASE;

  static bool inDead = false;
  int deadStop = dynamicDeadband;           // syarat berhenti
  int deadResume = dynamicDeadband + HYST;  // syarat mulai gerak lagi

  // hitung selisih SETELAH offset
  int diff = LDR1_val - LDR2_val;  // >0: barat lebih gelap, <0: timur lebih gelap

  // logika deadzone + hysteresis
  if (inDead) {
    if (abs(diff) < deadResume) {  // masih di dalam zona tenang
      driveStop();
      return;
    } else {
      inDead = false;  // keluar zona, boleh gerak
    }
  } else {
    if (abs(diff) <= deadStop) {  // masuk zona tenang → stop & tahan
      driveStop();
      inDead = true;
      return;
    }
  }

  // kontrol arah (ingat: nilai lebih kecil = lebih terang)
  int pwm = (int)(Kp * abs(diff));
  pwm = constrain(pwm, 50, MAX_PWM);

  if (diff > 0) {
    // LDR1 lebih besar (lebih gelap) → matahari condong TIMUR → geser ke TIMUR
    Serial.println("Gerak ke TIMUR");
    driveLeft(pwm);
  } else {
    // LDR2 lebih besar (lebih gelap) → matahari condong BARAT → geser ke BARAT
    Serial.println("Gerak ke BARAT");
    driveRight(pwm);
  }

  if (lastDir != 0 && (millis() - runStartMs) > MAX_RUN_MS) driveStop();
}

// ----------------- INA226 -----------------
void updateINA226() {
  if (!hasINA) {
    tegangan = 0;
    arus = 0;
    daya = 0;
    return;
  }
  tegangan = INA.getBusVoltage() - 0.03;
  arus = INA.getCurrent_mA() / 1000.0;
  if (arus < 0) arus = 0;
  daya = INA.getPower_mW() / 1000.0;
  if (arus == 0) daya = 0;
}

// ----------------- TELEMETRY -----------------
void printTelemetry() {
  static unsigned long t0 = 0;
  if (millis() - t0 > 1000) {
    t0 = millis();
    int diff = LDR1_val - LDR2_val;
    Serial.printf("LDR1=%d LDR2=%d diff=%d dir=%d V=%.2fV I=%.3fA P=%.3fW\n",
                  LDR1_val, LDR2_val, diff, lastDir, tegangan, arus, daya);
  }
}

// ----------------- SERVER -----------------
void sendSensorDataToServer() {
  if (WiFi.status() == WL_CONNECTED) {
    HTTPClient http;
    http.begin(serverURLData);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");

    String postData =
      "ldr1=" + String(LDR1_val) + "&ldr2=" + String(LDR2_val) + "&tegangan=" + String(tegangan, 2) +  // 2 digit desimal
      "&arus=" + String(arus, 2) +                                                                     // 2 digit desimal
      "&daya=" + String(daya, 2);

    int code = http.POST(postData);
    if (code > 0) {
      String resp = http.getString();
      Serial.println("Kirim data sensor response: " + resp);
    } else {
      Serial.println("Gagal kirim data sensor ke server");
    }
    http.end();
  }
}

// ----------------- INIT -----------------
void initMotor() {
  motor.begin();
  motor.enable();
  driveStop();
}

void initINA() {
  if (!INA.begin()) {
    Serial.println("INA226 not found, skip!");
    hasINA = false;
  } else {
    INA.setMaxCurrentShunt(5.0, 0.010);
    hasINA = true;
  }
}

void initADS1115() {
  if (!ads.begin()) {
    Serial.println("ADS1115 not found, skip!");
    hasADS = false;
  } else {
    ads.setGain(GAIN_ONE);
    hasADS = true;
  }
}

// ----------------- WIFI -----------------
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

// ----------------- SETUP & LOOP -----------------
void setup() {
  Serial.begin(115200);
  Wire.begin();
  initMotor();
  initINA();
  initADS1115();

  // === Start WiFi Manager AP + Webserver ===
  initWiFiManager();
  xTaskCreatePinnedToCore(TaskWiFiManager, "TaskWiFiManager", 8192, NULL, 1, NULL, 0);
  // WiFi.mode(WIFI_STA);
  // WiFi.setSleep(false);
  initWiFi();
  Serial.println("Sistem siap...");

  // === Buat Task untuk kirim data sensor ===
  xTaskCreatePinnedToCore(TaskSendData, "TaskSendData", 8192, NULL, 1, &TaskSendDataHandle, 1);
}

void loop() {
  if (hasADS) {
    readLDRs();
    controlTracker();
  } else {
    // kalau tidak ada ADS, kasih nilai dummy & stop motor
    LDR1_val = 500;
    LDR2_val = 500;
    driveStop();
  }

  if (hasINA) {
    updateINA226();
  } else {
    tegangan = 0;
    arus = 0;
    daya = 0;
  }

  printTelemetry();

  // hanya jalankan deteksi stuck kalau sensor ada
  if (hasADS && hasINA) {
    int diff = abs(LDR1_val - LDR2_val);
    bool inDead = (diff <= dynamicDeadband);
    if (inDead) {
      if (stuckStart == 0) stuckStart = millis();
      if (millis() - stuckStart > 20000 && daya < lastPower - 5.0) {
        driveRight(70);
        delay(600);
        driveStop();
        stuckStart = 0;
      }
    } else {
      stuckStart = 0;
    }
  }

  lastPower = daya;

  // tambahkan jeda cukup supaya loop tidak “ngebut”
  delay(200);  // 200ms = 5x per detik
}
