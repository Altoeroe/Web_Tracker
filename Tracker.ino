#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <HTTPClient.h> 
#include <SPIFFS.h>
#include <HardwareSerial.h>
#include <ModbusMaster.h>
#include <SoftwareSerial.h>
#include "config.h"
#include "web_ui.h"
#include <time.h>
#include <FS.h>
#include "log.h"

#define GNSS_RX 9
#define GNSS_TX 10
#define GSM_RX 16
#define GSM_TX 17
#define GSM_PWR 18

#define LED 33

void appendLog(const String &msg) {
    if (!loggingEnabled) return;

    const size_t MAX_SIZE = 200 * 1024; // 200 KB limit

    File f = SPIFFS.open("/logs.txt", "a");
    if (!f) {
        File nf = SPIFFS.open("/logs.txt", "w");
        if (nf) nf.close();
        return;
    }

    if (f.size() > MAX_SIZE) {
        f.close();
        SPIFFS.remove("/logs.txt");   // reset log file
        f = SPIFFS.open("/logs.txt", "w");
    }

    f.println(String(millis()) + " | " + msg);
    f.close();
}

HardwareSerial gnssSerial(1);// GNSS on UART1 on ESP32
HardwareSerial gsmSerial(2); // GSM on UART2 on ESP32

//Boolean Globals
bool mqttConnected = false;
bool nvramAutoSaveEnabled = false;
TaskHandle_t autoNavSaveHandle = NULL;
bool loggingEnabled = false;
bool gnssHasFix = false;
bool isAuthenticated = false;

#define RESET_PIN "8122266766"

Preferences prefs;
WebServer server(80);

//Tamper Globals
RunMode currentMode = MODE_DEBUG;
bool tamperLatched = false;

// Button variables
volatile uint8_t bootPressCount = 0;
volatile unsigned long lastBootPress = 0;
const unsigned long DOUBLE_PRESS_MAX = 500; // 0.5 sec
bool lastButtonState = HIGH;
bool stableState     = HIGH;
unsigned long lastBounce = 0;
unsigned long lastPress  = 0;
uint8_t pressCount        = 0;

const unsigned long DB_DELAY = 50;
const unsigned long DOUBLE_WINDOW = 500;

// ---- REPLACE current sendPairCommand(...) with this ----
String pairResponseBuffer = "";          // holds last single-line response (optional)
String pairLog = "";                     // rolling log of pair replies
portMUX_TYPE pairLogMux = portMUX_INITIALIZER_UNLOCKED;


// Global Variables
const char* PRODUCT_NAME = "Ethicstech GNSS Tracker";
const char* PRODUCT_VERSION = "v1.0.0";
const char* SOFTWARE_VERSION = "v1.1.0";
bool auto_update_enabled = false;   
unsigned long lastTestSave = 0;
String DEVICE_ID = "";

// --- GLOBAL GNSS LAST KNOWN FIX VALUES ---
float lastLat = 0.0;
float lastLon = 0.0;
float lastSpeed = 0.0;
float lastAlt = 0.0;
float lastAcc = 0.0;
int   lastSat = 0;
String lastTimestamp = "";

// SliceIoT/ThingsBoard settings
const char* SLICEIOT =  "139.59.73.240";//"106.51.61.7";
String pub_topic = "v1/devices/me/telemetry"; //"gps";
const char* sub_topic = "v1/devices/me/rpc/request/+";
const char* ACCESS_TOKEN = "N5f6fPePVamk52VmxgpX";
const int Port = 1883;

// Settings Configuration
SettingsConfig settings;
LoginCredentials login; 

// Function declarations (forward declarations)
String developerUnlockScript();
void handleRoot();
void handleSettingsGet();
void handleSettingsPost();
void handleLoginGet();
void handleLoginPost();
void handleOTAGet();
void handleOTAUpdate();
void handleResetGet();
void handleResetPost();
void handleRebootGet();
void handleRebootPost();
void handleProfileGet();
void handleProfilePost();
void handleConfirmLogout();
void handleNotFound();
void startAutoOTAUpdateTask(void *pvParameters);
void initWebServer();

void IRAM_ATTR bootISR() {
    unsigned long now = millis();

    if (now - lastBootPress < DOUBLE_PRESS_MAX) {
        bootPressCount++;
    } else {
        bootPressCount = 1;
    }

    lastBootPress = now;
}

// === WebServer task (handles server.handleClient on its own FreeRTOS task) ===
TaskHandle_t webServerTaskHandle = NULL;

void webServerTask(void *pvParameters) {
  (void) pvParameters;
  for (;;) {
    // handle a single iteration of client processing
    server.handleClient();
    // give other tasks time (1 ms)
    vTaskDelay(pdMS_TO_TICKS(1));
  }
}

void appendPairLog(const String &s) {
  portENTER_CRITICAL(&pairLogMux);
  pairLog += s + "\n";
  portEXIT_CRITICAL(&pairLogMux);
}

// ---- PAIR Auto Navigation Save Task ----
void autoNavSaveTask(void *param) {
  for (;;) {

    // 🔒 Only save NVRAM if enabled from developer page
    if (!nvramAutoSaveEnabled) {
      vTaskDelay(pdMS_TO_TICKS(2000));   // sleep 2 seconds and re-check
      continue;
    }

    // GNSS Fix required to store NVRAM
    if (gnssHasFix) {

      Serial.println("[NVRAM] GNSS FIX OK → Updating navigation data");

      // 1️⃣ Clear old navigation data
      sendPAIR("PAIR512");
      vTaskDelay(pdMS_TO_TICKS(300));  // required gap

      // 2️⃣ Save fresh navigation data
      sendPAIR("PAIR511");
      vTaskDelay(pdMS_TO_TICKS(300));

    } else {
      Serial.println("[NVRAM] No fix → skipping save");
    }

    // Run once every 60 seconds
    vTaskDelay(pdMS_TO_TICKS(60000));
  }
}

void startAutoNavSaveTask() {
  if (autoNavSaveHandle != NULL) return; // Already running

  xTaskCreatePinnedToCore(
    autoNavSaveTask,
    "AutoNavSave",
    4096,
    NULL,
    1,
    &autoNavSaveHandle,
    1
  );

  Serial.println("Auto NVRAM Save Task STARTED");
}

void stopAutoNavSaveTask() {
  if (autoNavSaveHandle == NULL) return;

  vTaskDelete(autoNavSaveHandle);
  autoNavSaveHandle = NULL;

  Serial.println("Auto NVRAM Save Task STOPPED");
}

void processNMEALine(String line) {
  if (line.startsWith("$GNGGA") || line.startsWith("$GPGGA")) {

    String fixField = getValue(line, ',', 6);
    int fix = fixField.toInt();

    if (fix >= 1) {
      gnssHasFix = true;
    } else {
      gnssHasFix = false;
    }
  }
}

// thread-safe accessors (optional)
String getPairLog() {
  return pairLog;
}

void clearPairLog() {
  pairLog = "";
}

String sendATCommand(String cmd, unsigned long timeout = 1500) {
  String response = "";

  // Clear input buffer BEFORE sending new CMD
  while (gsmSerial.available()) gsmSerial.read();

  gsmSerial.println(cmd);
  unsigned long start = millis();

  while (millis() - start < timeout) {
    while (gsmSerial.available()) {
      char c = gsmSerial.read();
      response += c;

      if (response.indexOf("OK") != -1 || response.indexOf("ERROR") != -1 || response.indexOf(">") != -1) 
      {
        delay(30); // flush remaining
        while (gsmSerial.available())
          response += (char)gsmSerial.read();

        Serial.print("Command: "); Serial.println(cmd);
        Serial.print("Response: "); Serial.println(response);

        // ONLY log to file when enabled
        LOG("Command: " + cmd);
        LOG("Response: " + response);
        return response;
      }
    }
  }

  Serial.print("Command: "); Serial.println(cmd);
  Serial.print("Response: "); Serial.println(response);

  return response;
}

String sendPairCommand(const String &payload, unsigned long timeoutMs = 5000) {
  // 🔥 FIX #1: Flush GNSS buffer before sending
  while (gnssSerial.available()) gnssSerial.read();
  // Build full sentence: $<payload>*<CS>
  String full = "$" + payload + "*";
  uint8_t checksum = 0;
  for (size_t i = 0; i < payload.length(); ++i) checksum ^= (uint8_t)payload[i];
  char csbuf[3]; snprintf(csbuf, sizeof(csbuf), "%02X", checksum);
  full += csbuf;
  full.toUpperCase();

  // Send to GNSS
  Serial.println("[PAIR CMD] " + full);
  gnssSerial.println(full);
  delay(20);  // prevent command flooding

  // Read response lines until a $PAIR... or timeout
  String buffer = "";
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    while (gnssSerial.available()) {
      char c = (char)gnssSerial.read();
      if (c == '\n' || c == '\r') {
        if (buffer.length()) {
          buffer.trim();
          if (buffer.startsWith("$PAIR")) {
            // Log it (thread-safe)
            portENTER_CRITICAL(&pairLogMux);
            pairLog += buffer;
            pairLog += "\n";
            if (pairLog.length() > 16384) pairLog = pairLog.substring(pairLog.length()-8192); // cap
            portEXIT_CRITICAL(&pairLogMux);

            pairResponseBuffer = buffer; // last single response
            Serial.println("[PAIR RSP] " + buffer);
            return buffer;
          }
        }
        buffer = "";
      } else {
        buffer += c;
        if (buffer.length() > 300) buffer = buffer.substring(buffer.length()-200);
      }
    }
  }

  // timed out: log timeout
  portENTER_CRITICAL(&pairLogMux);
  pairLog += String("[PAIR RSP] TIMEOUT for: ") + payload + "\n";
  if (pairLog.length() > 16384) pairLog = pairLog.substring(pairLog.length()-8192);
  portEXIT_CRITICAL(&pairLogMux);

  Serial.println("[PAIR RSP] TIMEOUT");
  return "";
}

String sendPAIR(const String &cmd) {
  String rsp = sendPairCommand(cmd);   // uses your existing function
  appendPairLog("[CMD] " + cmd);
  appendPairLog("[RSP] " + rsp);
  return rsp;
}

// POST /dev/send_pair  -- body JSON: {"cmd":"PAIR066,1,1,1,1,1,1"}
void handleDevSendPair() {
  if (!isAuthenticated) {
    server.send(403);
    return;
  }

  String body = server.arg(0);
  DynamicJsonDocument doc(256);

  if (deserializeJson(doc, body)) {
    server.send(400, "application/json", "{\"ok\":false}");
    return;
  }

  String cmd = doc["cmd"].as<String>();

  if (!cmd.startsWith("PAIR")) {
    server.send(400, "application/json", "{\"ok\":false}");
    return;
  }

  // ---- CALL GNSS FUNCTION ----
  String rsp = sendPairCommand(cmd);    // This returns only response (without JSON)

  // ---- BUILD CLEAN LOG ENTRY ----
  String line = "[CMD] " + cmd + "\n";
  line += "[RSP] " + rsp + "\n\n";

  pairLog += line;   // Append formatted entry

  // ---- RETURN JSON TO BROWSER ----
  DynamicJsonDocument ret(256);
  ret["ok"] = true;
  ret["cmd"] = cmd;
  ret["rsp"] = rsp;

  String out;
  serializeJson(ret, out);
  server.send(200, "application/json", out);
}

// GET /dev/pair_log  -- returns plain text of pairLog
void handleDevPairLog() {
  if (!isAuthenticated) {
    server.send(403);
    return;
  }

  server.send(200, "text/plain", pairLog);
}

bool waitForGNSSReady(uint32_t timeout) {
    uint32_t start = millis();
    String line;

    while (millis() - start < timeout) {
        while (gnssSerial.available()) {
            char c = gnssSerial.read();
            if (c == '\n') {
                // Look for actual NMEA sentences
                if (line.startsWith("$G") || line.startsWith("$N") || line.startsWith("$P")) {
                    Serial.println("GNSS NMEA detected → GNSS ready");
                    return true;
                }
                line = "";
            } else {
                line += c;
            }
        }
        delay(10);
    }

    Serial.println("NMEA not detected → GNSS not ready!");
    return false;
}

void flushGNSSNoise(unsigned long quietTime = 250) {
    unsigned long lastData = millis();

    // Wait until the GNSS stops spamming for quietTime ms
    while (millis() - lastData < quietTime) {
        while (gnssSerial.available()) {
            gnssSerial.read();  // discard noise
            lastData = millis();
        }
        delay(5);
    }

    Serial.println("GNSS UART is quiet → safe to send PAIR commands.");
}

void updateBootButton() {
  int reading = digitalRead(BOOT_BUTTON_PIN);

  if (reading != lastButtonState) {
      lastBounce = millis();
  }

  if ((millis() - lastBounce) > DB_DELAY) {
      if (reading != stableState) {
          stableState = reading;

          if (stableState == LOW) {  // button pressed
              unsigned long now = millis();

              if (now - lastPress < DOUBLE_WINDOW)
                  pressCount++;
              else
                  pressCount = 1;

              lastPress = now;

              if (pressCount >= 2) {
                  pressCount = 0;

                  if (currentMode == MODE_DEBUG) {
                      Serial.println("Switching to TAMPER MODE...");
                      prefs.putUChar("mode", MODE_TAMPER);
                      delay(300);
                      ESP.restart();
                  } else {
                      Serial.println("Switching to DEBUG MODE...");
                      prefs.putUChar("mode", MODE_DEBUG);
                      delay(300);
                      ESP.restart();
                  }
              }
          }
      }
  }
  lastButtonState = reading;
}

void checkTamper() {
    if (currentMode != MODE_TAMPER) return;
    if (tamperLatched) return;

    int val = digitalRead(UART_RX_PIN);

    // RX0 HIGH means external 3.3V touched → tamper!
    if (val == LOW) {

        tamperLatched = true;
        prefs.begin("system", false);
        prefs.putBool("tampered", true);
        prefs.end();

        Serial.println("[TAMPER] Triggered! (Latched)");
    }
}

void setup() {
   // ---------------- SYSTEM PREFS (MODE + TAMPER) ----------------
  prefs.begin("system", false);
  currentMode = (RunMode)prefs.getUChar("mode", MODE_DEBUG);
  tamperLatched = prefs.getBool("tampered", false);
  prefs.end();
  // --------------------------------------------------------------

  // --- Configure BOOT button AFTER knowing the mode ---
  pinMode(BOOT_BUTTON_PIN, INPUT_PULLUP);

  // MODE decides how UART behaves
  if (currentMode == MODE_DEBUG) {

      Serial.begin(115200);
      delay(200);
      Serial.println("DEBUG MODE STARTUP");
  } 
  else {
      // TAMPER MODE → free UART and configure RX0 as input
      Serial.end();
      delay(50);
      pinMode(UART_RX_PIN, INPUT);
  }

  // NOW attach interrupt (correct place)
  attachInterrupt(digitalPinToInterrupt(BOOT_BUTTON_PIN), bootISR, FALLING);

  if (!SPIFFS.begin(true)) {
      Serial.println("Failed to mount SPIFFS");
  }

  pinMode(LED, OUTPUT);
  initLogging();
  LOGI("Initializing logger ...");

  //loadConfig();
  loadSettings();
  loadLoginSettings();
  // loadAllModbusDevices();
  loadLogininSettings();
  // Load other independent preferences
  loadAutoUpdateState();   // Uses prefs.begin("settings")

  if (nvramAutoSaveEnabled) startAutoNavSaveTask();
  
  WiFi.mode(WIFI_AP_STA);

  WiFi.softAP(settings.ap_user, settings.ap_pass);

  if (strlen(settings.std_ssid) > 0) {
      connectToSTA();
  }

  Serial.print("AP IP address: ");
  Serial.println(WiFi.softAPIP());

  initWebServer();
  server.begin();

  // NOW read MACs
  String rawMac = WiFi.macAddress();
  rawMac.replace(":", "");
  DEVICE_ID = rawMac;

  if (DEVICE_ID == "000000000000") {
      String apMac = WiFi.softAPmacAddress();
      apMac.replace(":", "");
      DEVICE_ID = apMac;
  }

  Serial.println("DEVICE_ID: " + DEVICE_ID);

  // Start web server task on core 0 to keep web handling off the main loop
  if (webServerTaskHandle == NULL) {
    xTaskCreatePinnedToCore(
      webServerTask,
      "WebServerTask",
      4096,
      NULL,
      2,      // priority (higher than OTA task which uses 1)
      &webServerTaskHandle,
      0       // run on PRO_CPU (core 0)
    );
  }

  // ✅ Start Auto OTA Task
  xTaskCreatePinnedToCore(
    &startAutoOTAUpdateTask,
    "AutoOTACheck",
    8192,
    NULL,
    1,
    NULL,
    0
  );

  //readfile("config.json");
  readfile("settings.json");
  readfile("login.json");

  gnssSerial.begin(9600, SERIAL_8N1, GNSS_RX, GNSS_TX);
  gsmSerial.begin(115200, SERIAL_8N1, GSM_RX, GSM_TX);

  delay(2000); // Allow GNSS module to boot

  pinMode(GSM_PWR, OUTPUT);
  digitalWrite(GSM_PWR, LOW);
  delay(500);
  digitalWrite(GSM_PWR, HIGH);

  Serial.println("\nWaiting for GNSS to become ready...");
  waitForGNSSReady(8000);   // 8 sec max
  Serial.println("GNSS Ready.");
  delay(500);

  Serial.print("\nSending Position Fix Rate\n");
  sendPairCommand("PAIR050,1000");delay(1000);

  Serial.print("\nSending GNSS Constellation\n");
  sendPairCommand("PAIR066,1,1,1,1,1,1");delay(1000);

  Serial.print("\nSending SBAS Enable\n");
  sendPairCommand("PAIR410,1");delay(1000);

  Serial.print("\nSending EASY Enable\n");
  sendPairCommand("PAIR490,1");delay(1000);

  Serial.print("\nSending Antenna Operation\n");
  sendPairCommand("PQTMCFGANTENNA,1,0");delay(1000);
  //sendPairCommand("$PQTMCFGANTENNA,1,2*06");delay(1000);

  Serial.print("\nSending Save Parameters\n");
  sendPairCommand("PAIR513");

  // Start auto NVRAM navigation data save every 1 minute
  xTaskCreatePinnedToCore(
    autoNavSaveTask,
    "AutoNavSave",
    4096,
    NULL,
    1,
    NULL,
    1   // run on APP CPU (core 1)
  );

  delay(10000);

  if (strlen(settings.mqtt_uplink) == 0) {
    strncpy(settings.mqtt_uplink, pub_topic.c_str(), sizeof(settings.mqtt_uplink));
  }

  // sendATCommand("AT+IPREX=115200"); //Choose the correct baud rate in setup and change what you need here
  // Initialize GSM module
  connectGSM();

  // Send test SMS
  sendSMS("8610073734", "hello");

  // Connect to MQTT
  if (settings.use_mqtt) {
    connectMQTT();
  }
}

bool wifi_connected =  false;

String buildTraccarGET() {
    String url = String(settings.http_url);   // must end with "/" in settings
    char tampering[10] = "tampering";

    url += "?id=" + DEVICE_ID;
    url += "&lat=" + String(lastLat, 6);
    url += "&lon=" + String(lastLon, 6);
    url += "&accuracy=" + String(lastAcc);
    url += "&altitude=" + String(lastAlt);
    url += "&speed=" + String(lastSpeed);
    url += "&sat=" + String(lastSat);
    // 🔥 Add tamper alarm only when triggered
    if (tamperLatched) {
        url += "&alarm=" + String(tampering);
    }
    return url;
}

bool sendHTTP_Traccar_GET(const String& fullUrl) {
    Serial.println("Sending Traccar GET request:");
    Serial.println(fullUrl);

    sendATCommand("AT+HTTPTERM", 500);

    String resp = sendATCommand("AT+HTTPINIT", 2000);
    if (resp.indexOf("OK") == -1) return false;

    resp = sendATCommand("AT+HTTPPARA=\"URL\",\"" + fullUrl + "\"", 2000);
    if (resp.indexOf("OK") == -1) return false;

    // Perform GET
    resp = sendATCommand("AT+HTTPACTION=0", 10000);

    // Accept ANY successful response: 200, 202, or with extra numbers
    if (resp.indexOf("+HTTPACTION: 0,200") == -1 &&
        resp.indexOf("+HTTPACTION:0,200") == -1) {

        Serial.println("GET failed: " + resp);
        return false;
    }

    Serial.println("GET successful.");
    return true;
}

// Recommended safe HTTP interval (Traccar-friendly)
unsigned long lastHttpSend = 0;
const unsigned long HTTP_INTERVAL = 3000;   // 3 seconds
unsigned long lastMqttSend = 0;

void loop() {
  updateBootButton();
  checkTamper();
    // ===== HANDLE DOUBLE-PRESS MODE SWITCH =====
    if (bootPressCount >= 2) {
      bootPressCount = 0;  // reset counter

      prefs.begin("system", false);

      if (currentMode == MODE_DEBUG) {
          prefs.putUChar("mode", MODE_TAMPER);
          prefs.end();
          delay(200);
          ESP.restart();
      } 
      else {
          prefs.putUChar("mode", MODE_DEBUG);
          prefs.end();
          delay(200);
          ESP.restart();
      }
    }
    String data = parseGNSSData();
    bool hasFix = (data != "");

    if (!hasFix) {
        Serial.println("Skipping send: No GNSS fix.");
    }

    // ---- 2) WiFi status ----
    wifi_connected = (WiFi.status() == WL_CONNECTED);

    // ---- 3) MQTT Send ----
    if (settings.use_mqtt && hasFix) {

        unsigned long now = millis();
        unsigned long interval = settings.mqtt_delay;
        if (interval < 1000) interval = 1000;       // safety: minimum 1s

        if (now - lastMqttSend >= interval) {

            if (!mqttConnected) {
                Serial.println("MQTT not connected → reconnecting...");
                connectMQTT();
            }

            if (mqttConnected) {
                Serial.println("Sending MQTT...");
                gsmMQTT_send(pub_topic, data);
                digitalWrite(LED, HIGH);
                delay(50);
                digitalWrite(LED, LOW);
            }

            lastMqttSend = now;
        }
    }

    // ---- 4) HTTP Send ----
    if (settings.use_http && hasFix) {

        unsigned long now = millis();

        if (now - lastHttpSend >= HTTP_INTERVAL) {
            String url = buildTraccarGET();
            Serial.println("HTTP GET →");
            Serial.println(url);

            sendHTTP_Traccar_GET(url);
            lastHttpSend = now;

            digitalWrite(LED, HIGH);
            delay(50);
            digitalWrite(LED, LOW);
        }
    }

    delay(10);
}

time_t convertISOToUnix(String iso) {
    struct tm t;
    memset(&t, 0, sizeof(t));

    if (iso.length() < 20) return 0;

    t.tm_year = iso.substring(0,4).toInt() - 1900;
    t.tm_mon  = iso.substring(5,7).toInt() - 1;
    t.tm_mday = iso.substring(8,10).toInt();
    t.tm_hour = iso.substring(11,13).toInt();
    t.tm_min  = iso.substring(14,16).toInt();
    t.tm_sec  = iso.substring(17,19).toInt();

    return mktime(&t);
}

bool isValidLatLon(float lat, float lon) {
  if (!isfinite(lat) || !isfinite(lon)) return false;
  if (lat < -90 || lat > 90) return false;
  if (lon < -180 || lon > 180) return false;

  // OPTIONAL – restrict to India region to block garbage values
  if (lat < 5.0 || lat > 40.0) return false;
  if (lon < 60.0 || lon > 100.0) return false;

  return true;
}

bool isJumpTooLarge(float newLat, float newLon, const String& newTimestamp) {

    // If no previous fix: accept
    if (!isfinite(lastLat) || !isfinite(lastLon) || lastLat == 0 || lastLon == 0)
        return false;

    // Convert timestamps
    time_t tNew  = convertISOToUnix(newTimestamp);
    time_t tLast = convertISOToUnix(lastTimestamp);

    if (tNew == 0 || tLast == 0)
        return false;

    long deltaTime = tNew - tLast;

    // If time gap > 20 seconds, accept ANY distance
    if (deltaTime > 20)
        return false;

    // Compute approximate distance
    float dLat = fabs(newLat - lastLat);
    float dLon = fabs(newLon - lastLon);

    // threshold: ~0.05° ≈ 5 km
    return (dLat > 0.05 || dLon > 0.05);
}

String parseGNSSData() {
  StaticJsonDocument<256> doc;

  String line;
  String timestamp;
  float latitude = 0, longitude = 0, speed = 0, altitude = 0, accuracy = 0;
  int satellites = 0;

  bool hasFix = false;
  bool receivedData = false;

  unsigned long start = millis();
  while (millis() - start < 1500) { // wait up to 1.5 seconds
    if (gnssSerial.available()) {
      receivedData = true;
      line = gnssSerial.readStringUntil('\n');
      processNMEALine(line);
      line.trim();

      // RMC sentence: Recommended Minimum data
      if (line.startsWith("$GNRMC") || line.startsWith("$GPRMC")) {
        String parts[13];
        for (int i = 0; i < 13; i++) parts[i] = getValue(line, ',', i);
        if (parts[2] == "A") {  // Fix valid
          String timestampCandidate = convertToISO(parts[1], parts[9]);
          float latCand = convertToDecimal(parts[3], parts[4]);
          float lonCand = convertToDecimal(parts[5], parts[6]);
          float speedCand = parts[7].toFloat() * 1.852;

          if (!isValidLatLon(latCand, lonCand)) {
              Serial.println("[GNSS] Rejecting invalid RMC lat/lon.");
              continue;  // ignore this RMC
          }

          if (isfinite(latCand) && isfinite(lonCand)) {
            if (isJumpTooLarge(latCand, lonCand, timestampCandidate)) {
              Serial.println("⚠ Ignoring impossible GNSS jump.");
              continue;  // skip this bad fix
            }
          }

          hasFix = true;
          timestamp = timestampCandidate;
          latitude = latCand;
          longitude = lonCand;
          speed = speedCand;

          lastLat = latitude;
          lastLon = longitude;
          lastSpeed = speed;
          lastTimestamp = timestamp;
        }
      }

      // GGA sentence: Fix data (altitude)
      if (line.startsWith("$GNGGA") || line.startsWith("$GPGGA")) {
        String parts[15];
        for (int i = 0; i < 15; i++) parts[i] = getValue(line, ',', i);
        if (parts[6].toInt() > 0) {
          altitude = parts[9].toFloat();
          lastAlt = altitude;
        }
      }

      // GSA sentence: DOP and active satellites (accuracy)
      if (line.startsWith("$GNGSA") || line.startsWith("$GPGSA")) {
        String parts[18];
        for (int i = 0; i < 18; i++) parts[i] = getValue(line, ',', i);
        accuracy = parts[16].toFloat();
        lastAcc = accuracy;
      }

      // GSV sentence: Satellites in view
      if (line.startsWith("$GNGSV") || line.startsWith("$GPGSV")) {
        String parts[6];
        for (int i = 0; i < 6; i++) parts[i] = getValue(line, ',', i);
        satellites = parts[3].toInt();
        lastSat = satellites;
      }
    }
  }

  if (!receivedData) {
    Serial.println("No GNSS data received.");
    return "";  // No GNSS output at all
  }

  // If no new fix, use last known values
  if (!hasFix) {
    if (lastLat == 0 || lastLon == 0) {
        Serial.println("No valid last fix — skip sending.");
        return "";
    }
    latitude = lastLat;
    longitude = lastLon;
    speed = lastSpeed;
    altitude = lastAlt;
    accuracy = lastAcc;
    satellites = lastSat;
    timestamp = lastTimestamp;
  }

  doc["Device_ID"] = WiFi.macAddress();
  doc["Timestamp"] = timestamp;
  doc["Latitude"] = latitude;
  doc["Longitude"] = longitude;
  doc["Accuracy"] = accuracy;
  doc["Altitude"] = altitude;
  doc["Speed"] = speed;
  doc["Satellites"] = satellites;
  doc["Tamper"] = tamperLatched ? 1 : 0;

  // --- FINAL VALIDATION: Never send invalid coordinates ---
  if (!isValidLatLon(latitude, longitude)) {
    Serial.println("[GNSS] Final validation failed — skip sending.");
    return "";
  }

  String json;
  serializeJson(doc, json);
  return json;
}

String getValue(String data, char separator, int index) {
  int found = 0;
  int start = 0;
  int end = -1;

  for (int i = 0; i <= index; i++) {
    start = end + 1;
    end = data.indexOf(separator, start);
    if (end == -1) end = data.length();
  }
  return data.substring(start, end);
}

float convertToDecimal(String raw, String dir) {
  raw.trim();
  if (raw.length() < 4) return NAN;       // too short to be valid

  int dot = raw.indexOf('.');
  if (dot < 0) return NAN;                // no decimal point

  int degLen = dot - 2;                   // last 2 digits before dot are minutes
  if (degLen <= 0) return NAN;

  float deg = raw.substring(0, degLen).toFloat();
  float min = raw.substring(degLen).toFloat();

  if (!isfinite(deg) || !isfinite(min)) return NAN;
  if (min < 0 || min >= 60) return NAN;   // minutes must be 0–59.999…

  float decimal = deg + (min / 60.0);

  if (dir == "S" || dir == "W") decimal = -decimal;
  return decimal;
}

String convertToISO(String timeRaw, String dateRaw) {
  if (timeRaw.length() < 6 || dateRaw.length() < 6) return "";

  String hour = timeRaw.substring(0, 2);
  String minute = timeRaw.substring(2, 4);
  String second = timeRaw.substring(4, 6);

  String day = dateRaw.substring(0, 2);
  String month = dateRaw.substring(2, 4);
  String year = "20" + dateRaw.substring(4, 6); // "25" => "2025"

  return year + "-" + month + "-" + day + "T" + hour + ":" + minute + ":" + second + "Z";
}

bool waitForModemReady(unsigned long timeoutMs = 15000) {
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    String resp = sendATCommand("AT", 1000);
    if (resp.indexOf("OK") != -1) {
      Serial.println("[GSM] Modem is ready.");
      return true;
    }
    Serial.println("[GSM] Waiting for modem...");
    delay(1000);
  }
  Serial.println("[GSM] Modem did not respond with OK in time.");
  return false;
}

void connectGSM() {
  if (!waitForModemReady()) {
    Serial.println("[GSM] Skipping GSM setup, modem not ready.");
    return;
  }
  sendATCommand("AT");
  sendATCommand("AT+CFUN=1", 5000);
  sendATCommand("AT+CREG=1");
  sendATCommand("AT+CGREG=1");
  sendATCommand("AT+CGDCONT=1,\"IP\",\"www\"");
  sendATCommand("AT+CGATT=1");
  sendATCommand("AT+CGACT=1,1", 5000);
  sendATCommand("AT+CMGF=1");

  // ✅ Check and update SIM status
  settings.use_sim_home = checkSIMInserted();
  settings.sim_connected_home = checkSIMConnected();

  if (settings.sim_connected_home) {
    // If connected, get IP from module
    String ipResp = sendATCommand("AT+CGPADDR=1");
    int idx = ipResp.indexOf(",");
    if (idx != -1) {
      String ip = ipResp.substring(idx + 1);
      ip.trim();
      ip.replace("\"", "");
      ip.replace("\r", "");
      ip.replace("\n", "");
      ip.replace("\r\n", "");
      strncpy(settings.sim_ip_home, ip.c_str(), sizeof(settings.sim_ip_home));
    }
  } else {
    strncpy(settings.sim_ip_home, "--", sizeof(settings.sim_ip_home));
  }
}

bool checkSIMInserted() {
  String resp = sendATCommand("AT+CPIN?");

  if (resp.indexOf("READY") != -1) return true;
  if (resp.indexOf("OK") != -1) return true;     // some modules return OK even if READY hidden

  return false;
}

bool checkSIMConnected() {
  String resp = sendATCommand("AT+CGATT?", 2000);

  if (resp.indexOf("+CGATT: 1") != -1) {
    return true; // connected
  }

  if (resp.indexOf("+CGATT: 0") != -1) {
    return false; // not attached
  }

  // If modem is busy or gave empty / incomplete response
  if (resp.length() < 3) {
    Serial.println("[SIM] Incomplete AT+CGATT? response → modem busy → assume connected");
    return true;
  }

  // unexpected weird response — assume connected
  return true;
}

// --- Auto-recovery helpers ---
unsigned long _lastModemRebootMs = 0;
const unsigned long REBOOT_COOLDOWN_MS = 120000; // 2 minutes

bool waitForNetwork(unsigned long timeoutMs = 30000) {
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    String resp = sendATCommand("AT+CGATT?", 1000);
    if (resp.indexOf("+CGATT: 1") != -1) {
      Serial.println("Network attached.");
      return true;
    }
    Serial.println("Waiting for network...");
    delay(2000);
  }
  return false;
}

bool restartPDP() {
  Serial.println("Restarting PDP context...");
  // Deactivate CID=1 (adjust if you use another CID)
  sendATCommand("AT+CGACT=0,1", 7000);
  delay(1000);
  // Reactivate CID=1
  String resp = sendATCommand("AT+CGACT=1,1", 15000);
  bool ok = (resp.indexOf("OK") != -1);
  Serial.println(ok ? "PDP restart OK" : "PDP restart FAILED");
  return ok;
}

bool rebootModem() {
  // Cooldown to avoid boot loops
  if (millis() - _lastModemRebootMs < REBOOT_COOLDOWN_MS) {
    Serial.println("Reboot skipped (cooldown).");
    return false;
  }
  _lastModemRebootMs = millis();

  Serial.println("Rebooting modem (CFUN=1,1)...");
  sendATCommand("AT+CFUN=1,1", 2000); // command itself returns quickly
  // Give the module time to come back
  delay(8000);

  // Probe until ready
  unsigned long start = millis();
  while (millis() - start < 30000) {          // up to 30s
    String at = sendATCommand("AT", 1000);
    if (at.indexOf("OK") != -1) {
      String sim = sendATCommand("AT+CPIN?", 2000);
      if (sim.indexOf("READY") != -1) {
        Serial.println("Modem is back up.");
        return true;
      }
    }
    delay(1000);
  }
  Serial.println("Modem reboot did not respond in time.");
  return false;
}

void connectMQTT() {
  mqttConnected = false;

  // 0) Ensure network is attached first
  if (!waitForNetwork(30000)) {
    Serial.println("No network attach, aborting MQTT start.");
    return;
  }

  // 1) Best-effort cleanup (ignore errors)
  sendATCommand("AT+CMQTTREL=0", 1500);
  delay(300);
  sendATCommand("AT+CMQTTSTOP", 2500);
  delay(300);

  // 2) Try to start MQTT engine (two attempts)
  String resp = sendATCommand("AT+CMQTTSTART", 8000);
  if (resp.indexOf("ERROR") != -1) {
    delay(2000);
    resp = sendATCommand("AT+CMQTTSTART", 8000);
  }

  // 3) If still failing, restart PDP and try once more
  if (resp.indexOf("ERROR") != -1) {
    if (restartPDP()) {
      if (!waitForNetwork(30000)) {
        Serial.println("Network did not re-attach after PDP restart.");
        return;
      }
      delay(1500);
      resp = sendATCommand("AT+CMQTTSTART", 8000);
    }
  }

  // 4) If STILL failing, hard reboot the modem (with cooldown) and try once
  if (resp.indexOf("ERROR") != -1) {
    if (rebootModem()) {
      if (!waitForNetwork(45000)) {
        Serial.println("No network after modem reboot.");
        return;
      }
      delay(2000);
      resp = sendATCommand("AT+CMQTTSTART", 8000);
    }
  }

  if (resp.indexOf("ERROR") != -1) {
    Serial.println("MQTT start failed.");
    return;
  }

  // 5) Acquire client
  resp = sendATCommand("AT+CMQTTACCQ=0,\"client test0\"", 4000);
  if (resp.indexOf("ERROR") != -1) {
    Serial.println("MQTT ACCQ failed.");
    return;
  }

  // 6) CONNECT (keep-alive 60; add auth if configured)
  String connectCmd = "AT+CMQTTCONNECT=0,\"tcp://";
  connectCmd += settings.mqtt_broker;
  connectCmd += ":";
  connectCmd += settings.mqtt_port;
  connectCmd += "\",60,1";

  if (strcmp(settings.mqtt_auth_type, "UserPass") == 0) {
    connectCmd += ",\""; connectCmd += settings.mqtt_username;
    connectCmd += "\",\""; connectCmd += settings.mqtt_password; connectCmd += "\"";
  } else if (strcmp(settings.mqtt_auth_type, "Token") == 0) {
    connectCmd += ",\""; connectCmd += settings.mqtt_token;
    connectCmd += "\",\""; connectCmd += settings.mqtt_token; connectCmd += "\"";
  }

  String connectResp = sendATCommand(connectCmd, 15000);
  if (connectResp.indexOf("OK") != -1) {
    mqttConnected = true;
    Serial.println("MQTT connected.");
  } else {
    Serial.println("MQTT connect failed.");
    return;
  }

  // 7) Subscribe (optional)
  delay(200);
  if (strlen(settings.mqtt_downlink) > 0) {
    sendATCommand("AT+CMQTTSUB=0," + String(strlen(settings.mqtt_downlink)) + ",0", 4000);
    sendATCommand(settings.mqtt_downlink, 4000);
  }
}

void sendSMS(String number, String msg) {
  // Set text mode
  sendATCommand("AT+CSCS=\"GSM\"");
  
  // Wait for > prompt
  sendATCommand("AT+CMGS=\"+91" + number + "\"", 3000);

  // Send message text (do NOT use sendATCommand here)
  gsmSerial.print(msg);
  gsmSerial.write(26);  // CTRL+Z ends the SMS

  Serial.println("SMS Sent");
  delay(2000); // allow modem to process SMS asynchronously
}


void received_data(String data) {
  // Handle received RPC calls here
  Serial.print("Received data: ");
  Serial.println(data);
}

void gsmMQTT_send(String topic, String data) {
  if (!mqttConnected) {
    connectMQTT();
    if (!mqttConnected) return; // still not up
  }

  String finalTopic = String(settings.mqtt_uplink);
  if (finalTopic.length() == 0) finalTopic = topic;

  // Allow enough time for '>' prompts internally
  process(sendATCommand("AT+CMQTTTOPIC=0," + String(finalTopic.length()), 1500));
  process(sendATCommand(finalTopic, 1500));
  process(sendATCommand("AT+CMQTTPAYLOAD=0," + String(data.length()), 2000));
  process(sendATCommand(data, 2000));
  process(sendATCommand("AT+CMQTTPUB=0,1,60", 4000));
}

void process(const String &data) {
  static unsigned long lastReconnect = 0;

  // 1) Only treat explicit MQTT connection loss as fatal,
  //    NOT every generic "ERROR"
  if (data.indexOf("CMQTTCONNLOST") != -1 ||
      data.indexOf("+CMQTTDISC:") != -1) {
    if (millis() - lastReconnect > 5000) {   // 5s cooldown
      lastReconnect = millis();
      Serial.println("[MQTT] Link lost → reconnecting...");
      mqttConnected = false;
      connectMQTT();
    }
    return;
  }

  // 2) Just log other ERRORs, don’t restart everything
  if (data.indexOf("ERROR") != -1) {
    Serial.println("[MQTT] Non-fatal ERROR: " + data);
    // Don't do anything else here
  }

  // 3) Handle incoming RPC / commands (unchanged logic)
  if (data.indexOf("v1/devices/me/rpc/request/") != -1) {
    int start = data.indexOf('{');
    int end   = data.indexOf('}');
    if (start != -1 && end != -1) {
      received_data(data.substring(start, end + 1));
    }
  }

  // You can also parse +CMQTTRX... here if you want downlink topics.
}

void connectToSTA() {
  Serial.print("Connecting to WiFi...");
  WiFi.disconnect();
  WiFi.begin(settings.std_ssid, settings.std_password);
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 50) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\nConnected! IP: " + WiFi.localIP().toString());
  } else {
    Serial.println("\nFailed to connect to WiFi");
  }
}

void readfile(String file_name){
  String name = "/" + file_name;
  File file = SPIFFS.open(name, FILE_READ);
  if (!file) {
    Serial.println("read Failed to open file for reading");
    return;
  }

  DynamicJsonDocument doc(256);
  DeserializationError error = deserializeJson(doc, file);
  if (error) {
    Serial.print("read Failed to parse JSON: ");
    Serial.println(error.c_str());
    return;
  }
  Serial.println("File Name : " + name + " ");
  serializeJson(doc, Serial);
  Serial.println();
}

void loadAutoUpdateState() {
  prefs.begin("settings", false);
  auto_update_enabled = prefs.getBool("auto_ota", false);
  loggingEnabled = prefs.getBool("log_enabled", false);
  nvramAutoSaveEnabled = prefs.getBool("nvram_autosave", false);
  prefs.end();
}

void saveLoginSettings() {
  DynamicJsonDocument doc(256);
  doc["login_user"] = login.username;
  doc["login_pass"] = login.password;
  Serial.println(login.username);
  Serial.println(login.password);
  File file = SPIFFS.open("/login.json", FILE_WRITE);
  if (!file) {
    Serial.println("Failed to open file for writing");
    return;
  }
  serializeJson(doc, file);
  file.close();
  readfile("login.json");
}

void loadLoginSettings() {
  File file = SPIFFS.open("/login.json", FILE_READ);
  if (!file) {
    Serial.println("Failed to open file for reading");
    return;
  }

  DynamicJsonDocument doc(256);
  DeserializationError error = deserializeJson(doc, file);
  if (error) {
    Serial.print("loadLoginSettings Failed to parse JSON: ");
    Serial.println(error.c_str());
    return;
  }
  strncpy(login.username, doc["login_user"] | "", sizeof(login.username) - 1);
  strncpy(login.password, doc["login_pass"] | "", sizeof(login.password) - 1);
}

void saveSettings() {
  DynamicJsonDocument doc(256);
  doc["mode"] = settings.mode;
  doc["std_ssid"] = settings.std_ssid;
  doc["std_pass"] = settings.std_password;
  doc["ap_user"] = settings.ap_user;
  doc["ap_pass"] = settings.ap_pass;
  doc["apn"] = settings.apn;
  doc["custom_apn"] = settings.custom_apn;

  doc["use_http"] = settings.use_http;
  doc["use_tcp"] = settings.use_tcp;
  doc["use_mqtt"] = settings.use_mqtt;
  doc["http_url"] = settings.http_url;
  doc["http_delay"] = settings.http_delay;
  doc["http_auth_type"] = settings.http_auth_type;
  doc["http_token"] = settings.http_token;
  doc["http_key_value"] = settings.http_key_value;
  doc["tcp_ip"] = settings.tcp_ip;
  doc["tcp_port"] = settings.tcp_port;
  doc["tcp_delay"] = settings.tcp_delay;
  doc["mqtt_broker"] = settings.mqtt_broker;
  doc["mqtt_port"] = settings.mqtt_port;
  doc["mqtt_uplink"] = settings.mqtt_uplink;
  doc["mqtt_downlink"] = settings.mqtt_downlink;
  doc["mqtt_delay"] = settings.mqtt_delay;
  doc["mqtt_auth_type"] = settings.mqtt_auth_type;
  doc["mqtt_username"] = settings.mqtt_username;
  doc["mqtt_password"] = settings.mqtt_password;
  doc["mqtt_token"] = settings.mqtt_token;

  // Open file for writing
  File file = SPIFFS.open("/settings.json", FILE_WRITE);
  if (!file) {
    Serial.println("saveSettings Failed to open file for writing");
    return;
  }
  // Serialize JSON to file
  serializeJson(doc, file);
  file.close();
}

void loadSettings() {

  File file = SPIFFS.open("/settings.json", FILE_READ);
  if (!file) {
    Serial.println("Failed to open file for reading");
    return;
  }
  DynamicJsonDocument doc(256);
  DeserializationError error = deserializeJson(doc, file);
  if (error) {
    Serial.print("loadSettings Failed to parse JSON: ");
    Serial.println(error.c_str());
    return;
  }
  strncpy(settings.mode, doc["mode"] | "", sizeof(settings.mode) - 1);
  strncpy(settings.apn, doc["apn"] | "", sizeof(settings.apn) - 1);
  strncpy(settings.std_ssid, doc["std_ssid"] | "", sizeof(settings.std_ssid) - 1);
  strncpy(settings.std_password, doc["std_pass"] | "", sizeof(settings.std_password) - 1);
  strncpy(settings.ap_user, doc["ap_user"] | "", sizeof(settings.ap_user) - 1);
  strncpy(settings.ap_pass, doc["ap_pass"] | "", sizeof(settings.ap_pass) - 1);
  strncpy(settings.custom_apn, doc["custom_apn"] | "", sizeof(settings.custom_apn) - 1);
  
  strncpy(settings.http_url, doc["http_url"] | "", sizeof(settings.http_url) - 1);
  strncpy(settings.http_token, doc["http_token"] | "", sizeof(settings.http_token) - 1);
  strncpy(settings.http_key_value, doc["http_key_value"] | "", sizeof(settings.http_key_value) - 1);
  strncpy(settings.tcp_ip, doc["tcp_ip"] | "", sizeof(settings.tcp_ip) - 1);
  strncpy(settings.mqtt_broker, doc["mqtt_broker"] | "", sizeof(settings.mqtt_broker) - 1);
  strncpy(settings.mqtt_uplink, doc["mqtt_uplink"] | "", sizeof(settings.mqtt_uplink) - 1);
  strncpy(settings.mqtt_downlink, doc["mqtt_downlink"] | "", sizeof(settings.mqtt_downlink) - 1);
  strncpy(settings.mqtt_auth_type, doc["mqtt_auth_type"] | "", sizeof(settings.mqtt_auth_type) - 1);
  strncpy(settings.http_auth_type, doc["http_auth_type"] | "", sizeof(settings.http_auth_type) - 1);
  strncpy(settings.mqtt_username, doc["mqtt_username"] | "", sizeof(settings.mqtt_username) - 1);
  strncpy(settings.mqtt_password, doc["mqtt_password"] | "", sizeof(settings.mqtt_password) - 1);
  strncpy(settings.mqtt_token, doc["mqtt_token"] | "", sizeof(settings.mqtt_token) - 1);

  settings.use_http = doc["use_http"];
  settings.use_mqtt = doc["use_mqtt"];
  settings.use_tcp = doc["use_tcp"];
//  settings.http_auth_type = doc["http_auth_type"];
  settings.tcp_port = doc["tcp_port"];
  settings.mqtt_port = doc["mqtt_port"];
  // Protocol Delays
  settings.http_delay = doc["http_delay"];
  settings.tcp_delay = doc["tcp_delay"];
  settings.mqtt_delay = doc["mqtt_delay"];
}

void saveLogininSettings() {
  DynamicJsonDocument doc(256);
  doc["login_user"] = "Admin";
  doc["login_pass"] = login.password;

  File file = SPIFFS.open("/login.json", FILE_WRITE);
  if (!file) {
    Serial.println("Failed to open /login.json for writing");
    return;
  }
  serializeJson(doc, file);
  file.close();
}

void loadLogininSettings() {
  File file = SPIFFS.open("/login.json", FILE_READ);
  if (!file) {
    Serial.println("Using default login settings.");
    strcpy(login.username, "Admin");
    strcpy(login.password, "admin");
    return;
  }

  DynamicJsonDocument doc(256);
  DeserializationError error = deserializeJson(doc, file);
  if (error) {
    Serial.println("Failed to parse login.json. Using defaults.");
    strcpy(login.username, "Admin");
    strcpy(login.password, "admin");
    return;
  }

  strncpy(login.username, doc["login_user"] | "Admin", sizeof(login.username) - 1);
  strncpy(login.password, doc["login_pass"] | "admin", sizeof(login.password) - 1);

  file.close();
}

void deleteFile(fs::FS &fs, const char *path) {
  Serial.printf("Deleting file: %s\r\n", path);
  if (fs.remove(path)) {
    Serial.println("- file deleted");
  } else {
    Serial.println("- delete failed");
  }
}