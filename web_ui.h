#ifndef WEB_UI_H
#define WEB_UI_H

#include <Arduino.h>
#include "config.h"

// CSS / layout helpers
String getCommonCSS();
String getConfirmModalScript();
String getNavBarStyle();
String getNavBar(String activeTab = "home");
String commonDialogCSS();
String network_config_home();
String about_device_dialog();
String developerUnlockScript();

// Response helpers
void sendStyledError(const String& message,
                     const String& backLink = "/reset",
                     const String& backText = "Go Back");

void sendStyledlogResponse(const String& message,
                           const String& redirect = "/");

void sendStyledRebootMessage(const String& message,
                             const String& btn1Text = "Continue to Page",
                             const String& btn1Link = "/interface",
                             const String& btn2Text = "Reboot",
                             const String& btn2Link = "/reboot");

void sendStyledmodResponse(const String& message,
                           const String& backLink = "/",
                           const String& backText = "Go Back",
                           bool isSuccess = true);

String getDeleteModalScript();

// HTTP handlers (pages)
void handleRoot();
void handleSettingsGet();
void handleSettingsPost();

void handleLoginGet();
void handleLoginPost();

void handleResetGet();
void handleResetPost();

void handleLogout();
void handleConfirmLogout();

void handleOTAGet();
void handleOTAUpdate();

void handleRebootGet();
void handleRebootPost();

void handleProfileGet();
void handleProfilePost();

void handleDeveloper();
void handleDevSendPair();
void handleDevPairLog();
void handleDevHotStart();
void handleDevWarmStart();
void handleDevColdStart();
void handleDevSaveSettings();

void handleNotFound();

// Web server routes setup
void initWebServer();

void writeLog(const String &msg);
String readLogFile();
void clearLogFile();

#endif