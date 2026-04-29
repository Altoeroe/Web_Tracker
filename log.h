#pragma once
#include <Arduino.h>

extern bool loggingEnabled;

// Simple logging macro (never breaks existing code)
#define LOG(x)        appendLog(String(x))
#define LOGI(x)       appendLog(String("[INFO] ") + x)
#define LOGW(x)       appendLog(String("[WARN] ") + x)
#define LOGE(x)       appendLog(String("[ERROR] ") + x)
#define LOGD(x)       appendLog(String("[DEBUG] ") + x)


// You can call these anywhere, they do NOT modify any logic
void initLogging();
void logLine(const String &line);

// Optional — not required
String readLogFile();
void clearLogFile();
