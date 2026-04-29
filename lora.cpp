#include "lora.h"
#include <HardwareSerial.h>

#define RAK_RX 16
#define RAK_TX 17

HardwareSerial rakSerial(2);

// ================= CONFIG =================
static String devEUI = "E2F9AB282F56B0B1";
static String appEUI = "80D721DAEE566E52";
static String appKey = "D8F5E9795B005D85B59AFF168396E696";

// ================= STATE =================
static bool joined = false;
static String lineBuffer = "";

// ================= UTIL =================
String toHex(String input) {
  String hex = "";
  char buf[3];
  for (int i = 0; i < input.length(); i++) {
    sprintf(buf, "%02X", input[i]);
    hex += buf;
  }
  return hex;
}

// ================= AT =================
void sendAT(String cmd) {
  Serial.println("[RAK >>] " + cmd);
  rakSerial.println(cmd);
}

bool sendATWait(String cmd, String expected = "OK", int timeout = 2000) {
  sendAT(cmd);

  unsigned long start = millis();
  String line = "";

  while (millis() - start < timeout) {
    while (rakSerial.available()) {
      char c = rakSerial.read();

      if (c == '\n' || c == '\r') {
        if (line.length()) {
          Serial.println("[RAK <<] " + line);
          if (line.indexOf(expected) != -1) return true;
          line = "";
        }
      } else {
        line += c;
      }
    }
  }
  return false;
}

// ================= CONFIG =================
void configureRAK() {
  sendAT("ATZ");
  delay(3000);

  sendAT("AT+NWM=1");
  delay(1000);

  sendATWait("AT+NJM=1");
  sendATWait("AT+BAND=3");

  sendATWait("AT+DEVEUI=" + devEUI);
  sendATWait("AT+APPEUI=" + appEUI);
  sendATWait("AT+APPKEY=" + appKey);

  sendATWait("AT+CLASS=A");
  sendATWait("AT+ADR=1");
}

// ================= JOIN =================
bool doJoin() {
  sendAT("AT+JOIN");

  unsigned long start = millis();
  String line = "";

  while (millis() - start < 15000) {
    while (rakSerial.available()) {
      char c = rakSerial.read();

      if (c == '\n' || c == '\r') {
        if (line.length()) {
          Serial.println("[RAK <<] " + line);

          if (line.indexOf("JOINED") != -1) return true;
          if (line.indexOf("FAILED") != -1) return false;

          line = "";
        }
      } else {
        line += c;
      }
    }
  }
  return false;
}

// ================= INIT =================
void initLoRa() {
  rakSerial.begin(115200, SERIAL_8N1, RAK_RX, RAK_TX);

  delay(2000);
  Serial.println("=== INIT LORA ===");

  configureRAK();

  while (!joined) {
    joined = doJoin();
    if (!joined) {
      Serial.println("[LORA] RETRY JOIN...");
      delay(10000);
    }
  }
}

// ================= HANDLE =================
void handleLoRa() {
  while (rakSerial.available()) {
    char c = rakSerial.read();

    if (c == '\n' || c == '\r') {
      if (lineBuffer.length()) {

        Serial.println("[RAK <<] " + lineBuffer);

        if (lineBuffer.indexOf("JOINED") != -1) {
          joined = true;
        }

        if (lineBuffer.indexOf("+EVT:RX") != -1) {
          Serial.println("[LORA] DOWNLINK RECEIVED");
        }

        lineBuffer = "";
      }
    } else {
      lineBuffer += c;
    }
  }
}

// ================= SEND =================
bool sendLoRaTrackerData(float lat, float lon, float speed, int sats) {

  if (!joined) return false;

  // ⚠️ OPTIMIZED JSON (small!)
  String json = "{";
  json += "\"la\":" + String(lat, 6) + ",";
  json += "\"lo\":" + String(lon, 6) + ",";
  json += "\"s\":" + String(speed, 1) + ",";
  json += "\"sat\":" + String(sats);
  json += "}";

  // ⚠️ Safety (LoRa limit)
  if (json.length() > 80) {
    Serial.println("[LORA] Payload too big!");
    return false;
  }

  String hexPayload = toHex(json);
  String cmd = "AT+SEND=1:" + hexPayload;

  sendAT(cmd);
  return true;
}

bool isLoRaJoined() {
  return joined;
}