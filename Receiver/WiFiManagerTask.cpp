#include "WiFiManagerTask.h"

WebServer server(80);

// baca string dari EEPROM
String readStringFromEEPROM(int addr, int maxLen) {
  char data[maxLen + 1];
  for (int i = 0; i < maxLen; i++) {
    data[i] = EEPROM.read(addr + i);
  }
  data[maxLen] = '\0';
  return String(data);
}

// tulis string ke EEPROM
void writeStringToEEPROM(int addr, String str, int maxLen) {
  for (int i = 0; i < maxLen; i++) {
    if (i < str.length()) EEPROM.write(addr + i, str[i]);
    else EEPROM.write(addr + i, 0);
  }
  EEPROM.commit();
}

String getSavedSSID() { return readStringFromEEPROM(WIFI_SSID_ADDR, MAX_CRED_LEN); }
String getSavedPASS() { return readStringFromEEPROM(WIFI_PASS_ADDR, MAX_CRED_LEN); }

void handleRoot() {
  String html = R"rawliteral(
  <!DOCTYPE html>
  <html>
  <head>
    <meta name="viewport" content="width=device-width, initial-scale=1">
    <title>WiFi Setup</title>
    <style>
      body { font-family: Arial, sans-serif; background: #f5f5f5; padding: 20px; margin: 0; }
      .container { background: white; padding: 20px; max-width: 400px; margin: auto; border-radius: 10px; 
                  box-shadow: 0 0 10px rgba(0,0,0,0.1); }
      h2 { text-align: center; color: #333; }
      input[type="text"], input[type="password"] {
        width: 100%; padding: 10px; margin: 8px 0; border: 1px solid #ccc;
        border-radius: 5px; box-sizing: border-box;
      }
      .password-wrapper { position: relative; }
      .toggle-password { position: absolute; right: 10px; top: 50%; transform: translateY(-50%);
        cursor: pointer; width: 24px; height: 24px; }
      input[type="submit"] {
        width: 100%; padding: 10px; margin-top: 12px; background-color: #007bff;
        color: white; border: none; border-radius: 5px; font-weight: bold; cursor: pointer;
      }
      input[type="submit"]:hover { background-color: #0056b3; }
    </style>
  </head>
  <body>
    <div class="container">
      <h2>WiFi Konfigurasi</h2>
      <form action="/save" method="POST">
        SSID:<br>
        <input type="text" name="ssid" value=")rawliteral" + String(getSavedSSID()) + R"rawliteral(" required><br>

        Password:<br>
        <div class="password-wrapper">
          <input type="password" name="password" id="password" value=")rawliteral" + String(getSavedPASS()) + R"rawliteral(" required>
          <svg id="eyeIcon" class="toggle-password" xmlns="http://www.w3.org/2000/svg" fill="#007bff" viewBox="0 0 24 24" onclick="togglePassword()">
            <path d="M12 4.5C7 4.5 2.73 8.11 1 12c1.73 3.89 6 7.5 11 7.5s9.27-3.61 11-7.5C21.27 8.11 17 4.5 12 4.5zm0 12a4.5 4.5 0 1 1 0-9 4.5 4.5 0 0 1 0 9z"/>
            <circle cx="12" cy="12" r="2.5"/>
          </svg>
        </div>

        <input type="submit" value="Simpan">
      </form>
    </div>

    <script>
      var showIcon = '<path d="M12 4.5C7 4.5 2.73 8.11 1 12c1.73 3.89 6 7.5 11 7.5s9.27-3.61 11-7.5C21.27 8.11 17 4.5 12 4.5zm0 12a4.5 4.5 0 1 1 0-9 4.5 4.5 0 0 1 0 9z"/><circle cx="12" cy="12" r="2.5"/>';
      var hideIcon = '<path d="M12 4.5C7 4.5 2.73 8.11 1 12c1.73 3.89 6 7.5 11 7.5 1.43 0 2.8-.31 4.04-.87l2.61 2.61 1.41-1.41L3.1 2.1 1.69 3.51 4.3 6.13A11.04 11.04 0 0 0 1 12c1.73 3.89 6 7.5 11 7.5 2.03 0 3.96-.56 5.64-1.54l2.85 2.85 1.41-1.41L3.1 2.1z"/>';
      
      function togglePassword() {
        var pw = document.getElementById("password");
        var icon = document.getElementById("eyeIcon");
        if (pw.type === "password") {
          pw.type = "text";
          icon.innerHTML = hideIcon;
        } else {
          pw.type = "password";
          icon.innerHTML = showIcon;
        }
      }
    </script>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleSave() {
  String ssid = server.arg("ssid");
  String pass = server.arg("password");  // ✅ harus sama dengan "name" di form HTML

  writeStringToEEPROM(WIFI_SSID_ADDR, ssid, MAX_CRED_LEN);
  writeStringToEEPROM(WIFI_PASS_ADDR, pass, MAX_CRED_LEN);

  server.send(200, "text/html", "<html><body><h3>Tersimpan. Restarting...</h3></body></html>");
  delay(2000);
  ESP.restart();
}


void initWiFiManager() {
  EEPROM.begin(EEPROM_SIZE);

  // mode AP+STA
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAP("SmartTrackerKontrol_AP", "12345678");   // hotspot default

  // setup webserver
  server.on("/", handleRoot);
  server.on("/save", HTTP_POST, handleSave);
  server.begin();
  Serial.println("WebServer started at 192.168.4.1");
}

void TaskWiFiManager(void *pvParameters) {
  (void) pvParameters;
  for (;;) {
    server.handleClient();
    vTaskDelay(10 / portTICK_PERIOD_MS);
  }
}
