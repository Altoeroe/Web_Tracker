#ifndef CONFIG_H
#define CONFIG_H

#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <Preferences.h>
#include <ArduinoJson.h>
#include <Update.h>
#include <SPIFFS.h>

#define LOG_FILE_PATH "/logs.txt"
#define MAX_LOG_SIZE 100000      // 100 KB
#define TRIM_LOG_SIZE 20000      // remove 20 KB when overflowing

extern Preferences prefs;

// --- TAMPER MODE CONFIG ---
#define BOOT_BUTTON_PIN   0     // ESP32 BOOT button
#define UART_RX_PIN       3     // RX0 used as tamper input

enum RunMode : uint8_t {
    MODE_DEBUG = 0,
    MODE_TAMPER
};

extern RunMode currentMode;
extern bool tamperLatched;

// === Pins (you already have these in your .ino, keep them there as #define) ===
// #define GNSS_RX 9
// #define GNSS_TX 10
// #define GSM_RX 16
// #define GSM_TX 17
// #define GSM_PWR 18
// #define LED 33
// #define RESET_PIN "8122266766"

// === Forward declarations of types & globals that UI needs ===

#ifndef RESET_PIN
#define RESET_PIN "8122266766"
#endif

// ---- Settings structure (EXACTLY as in your .ino) ----
struct SettingsConfig {
  char mode[10] = "AP Only";
  char std_ssid[32] = "";
  char std_password[64] = "";
  char ap_user[32] = "GNSS_Tracker";
  char ap_pass[64] = "admin123";
  char apn[16] = "Airtel";
  char custom_apn[32] = "";

  char eth_ip_home[16] = "192.168.1.100";
  bool use_sim_home = false;
  bool sim_connected_home = false;
  char sim_ip_home[16] = "--";
  bool eth_online_home = false;

  // Communication Protocols
  bool use_http = false;
  bool use_tcp = false;
  bool use_mqtt = false;

  // HTTP Fields
  char http_url[128] = "";
  uint16_t http_delay = 1000;
  char http_auth_type[16] = "None";
  char http_token[64] = "";
  char http_key_value[64] = "";

  // TCP Fields
  char tcp_ip[16] = "";
  uint16_t tcp_port = 5000;
  uint16_t tcp_delay = 1000;

  // MQTT Fields
  char mqtt_broker[64] = "139.59.73.240";
  uint16_t mqtt_port = 1883;
  char mqtt_uplink[32] = "";
  char mqtt_downlink[32] = "";
  uint16_t mqtt_delay = 1000;
  char mqtt_auth_type[16] = "Token";
  char mqtt_username[32] = "rvQW0vSjKXPMcqtFQzKa";
  char mqtt_password[64] = "rvQW0vSjKXPMcqtFQzKa";
  char mqtt_token[64] = "rvQW0vSjKXPMcqtFQzKa";
};

// ---- Login structure (same as .ino) ----
struct LoginCredentials {
  char username[32] = "Admin";
  char password[64] = "admin";
};

// === Extern globals defined in your .ino ===
extern WebServer server;

extern SettingsConfig settings;
extern LoginCredentials login;

extern bool isAuthenticated;
extern bool auto_update_enabled;

extern const char* PRODUCT_NAME;
extern const char* PRODUCT_VERSION;
extern const char* SOFTWARE_VERSION;

extern String DEVICE_ID;

// GNSS status used in /network_status
extern bool gnssHasFix;
extern float lastLat;
extern float lastLon;
extern float lastSpeed;
extern float lastAlt;
extern float lastAcc;
extern int   lastSat;
extern String lastTimestamp;

// Developer / PAIR console
extern String pairLog;
String sendPAIR(const String &cmd);  // implemented in your .ino (PAIR helpers)

// === Helpers used by UI routing ===
void handleProtectedPage(void (*pageHandler)());
void saveSettings();
void saveLoginSettings();
void saveLogininSettings();

// ===== NVRAM Auto Save Control (Global Declarations) =====
extern bool nvramAutoSaveEnabled;
extern TaskHandle_t navSaveTaskHandle;

void startAutoNavSaveTask();
void stopAutoNavSaveTask();

// =======================
// GLOBAL LOGGING MACROS
// =======================

extern bool loggingEnabled;
void appendLog(const String &msg);

#define LOG(x)            { if (loggingEnabled) appendLog(String(x)); }

#endif
