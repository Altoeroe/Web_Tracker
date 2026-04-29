#include "log.h"
#include <SPIFFS.h>

static const char *LOG_PATH = "/logs.txt";
static const size_t MAX_LOG_SIZE = 40 * 1024;   // 40 KB max

// Generates timestamps without requiring RTC or GNSS
static String timestamp() {
  unsigned long ms = millis();
  unsigned long sec = ms / 1000;
  unsigned long min = sec / 60;
  unsigned long hr  = min / 60;
  sec %= 60;
  min %= 60;

  char buf[32];
  sprintf(buf, "[%02lu:%02lu:%02lu.%03lu] ", hr, min, sec, ms % 1000);
  return String(buf);
}

static void rotateLog() {
  if (!SPIFFS.exists(LOG_PATH)) return;

  File f = SPIFFS.open(LOG_PATH, FILE_READ);
  if (!f) return;

  if (f.size() < MAX_LOG_SIZE) {
    f.close();
    return;
  }
  f.close();

  // truncate — simplest safe rotation
  SPIFFS.remove(LOG_PATH);
}

void initLogging() {
  logLine("=== Logging Initialized ===");
}

void logLine(const String &line) {
  rotateLog();

  File f = SPIFFS.open(LOG_PATH, FILE_APPEND);
  if (!f) {
    Serial.println("[LOGGER] Failed to open log file");
    return;
  }

  String out = timestamp() + line + "\n";
  f.print(out);
  f.close();

  // Mirror to serial (optional)
  if (loggingEnabled) Serial.print(out);
}

String readLogFile() {
  if (!SPIFFS.exists(LOG_PATH)) return "";

  File f = SPIFFS.open(LOG_PATH, FILE_READ);
  if (!f) return "";

  String data;
  while (f.available()) data += (char)f.read();
  f.close();
  return data;
}

void clearLogFile() {
  SPIFFS.remove(LOG_PATH);
  logLine("=== Log Cleared ===");
}
