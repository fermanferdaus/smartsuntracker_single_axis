#pragma once
#include <WiFi.h>
#include <WebServer.h>
#include <EEPROM.h>

// Konfigurasi EEPROM
#define EEPROM_SIZE 128
#define WIFI_SSID_ADDR 0
#define WIFI_PASS_ADDR 32
#define MAX_CRED_LEN 31

// WebServer di port 80
extern WebServer server;

// Fungsi untuk mulai AP + Webserver
void initWiFiManager();

// FreeRTOS Task
void TaskWiFiManager(void *pvParameters);

// Fungsi ambil SSID/PASS dari EEPROM
String getSavedSSID();
String getSavedPASS();
