#include "web_ui.h"
#include "config.h"
#include <HTTPClient.h>

// We need access to the global server instance & prefs from the .ino
extern WebServer server;
extern Preferences prefs;

// Settings + login come from .ino
extern SettingsConfig settings;
extern LoginCredentials login;

// Auth flag
extern bool isAuthenticated;

// Version / product info
extern const char* PRODUCT_NAME;
extern const char* PRODUCT_VERSION;
extern const char* SOFTWARE_VERSION;

// GNSS globals for network page
extern bool gnssHasFix;
extern float lastLat;
extern float lastLon;
extern float lastSpeed;
extern float lastAlt;
extern float lastAcc;
extern int   lastSat;
extern String lastTimestamp;

// Auto-OTA flag
extern bool auto_update_enabled;

// Developer log & PAIR helpers
extern String pairLog;
String sendPAIR(const String &cmd);

void sendStyledError(const String& message, const String& backLink, const String& backText) {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Error</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <style>
      body {
        font-family: Arial, sans-serif;
        background-color: #f8f9fa;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .login-container {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        width: 100%;
        max-width: 400px;
        box-sizing: border-box;
      }
      h2 {
        color: #dc3545;
        text-align: center;
        margin-top: 0;
      }
      p {
        text-align: center;
        color: red;
        margin: 20px 0;
      }
      .button-link {
        display: inline-block;
        margin-top: 20px;
        padding: 10px 20px;
        background-color: #007bff;
        color: white;
        text-decoration: none;
        border-radius: 6px;
        text-align: center;
        width: 80%;
      }
      .button-link:hover {
        background-color: #0056b3;
      }
    </style>
  </head>
  <body>
    <div class="login-container">
      <h2>Error</h2>
      <p>)rawliteral" + message + R"rawliteral(</p>
      <a class="button-link" href=")rawliteral" + backLink + R"rawliteral(">)rawliteral" + backText + R"rawliteral(</a>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void sendStyledlogResponse(const String& message, const String& redirect) {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Success</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <style>
      body {
        font-family: Arial, sans-serif;
        background-color: #f8f9fa;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .login-container {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        width: 100%;
        max-width: 400px;
        box-sizing: border-box;
      }
      h2 {
        color: #28a745;
        text-align: center;
        margin-top: 0;
      }
      p {
        text-align: center;
        margin: 20px 0;
      }
      .button-link {
        display: inline-block;
        margin-top: 20px;
        padding: 10px 20px;
        background-color: #007bff;
        color: white;
        text-decoration: none;
        border-radius: 6px;
        text-align: center;
        width: 80%;
      }
      .button-link:hover {
        background-color: #0056b3;
      }
    </style>
  </head>
  <body>
    <div class="login-container">
      <h2>Success!</h2>
      <p>)rawliteral" + message + R"rawliteral(</p>
      <a class="button-link" href=")rawliteral" + redirect + R"rawliteral(">)rawliteral" + (redirect == "/" ? "Back to Home" : "Try Again") + R"rawliteral(</a>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

String getCommonCSS() {
  return R"rawliteral(
  <style>
    body {
      margin: 0;
      font-family: Arial, sans-serif;
      background-color: #f8f9fa;
    }
    .content {
      padding: 20px;
      max-width: 600px;
      margin: auto;
      background-color: white;
      border-radius: 10px;
      box-shadow: 0 4px 12px rgba(0,0,0,0.1);
      margin-top: 30px;
      margin-bottom: 50px;
    }
    h2 {
      color: #2c3e50;
      text-align: center;
      font-size: 24px;
      margin-bottom: 20px;
    }

    label.section-label {
      display: block;
      font-weight: bold;
      margin-top: 15px;
    }

    label.checkbox-container {
      display: block;
      position: relative;
      padding-left: 35px;
      margin-bottom: 15px;
      cursor: pointer;
      font-size: 16px;
      user-select: none;
    }

    label.checkbox-container input {
      position: absolute;
      opacity: 0;
      height: 0;
      width: 0;
    }

    .checkmark {
      position: absolute;
      top: 2px;
      left: 0;
      height: 20px;
      width: 20px;
      background-color: #eee;
      border-radius: 4px;
    }

    label.checkbox-container:hover input ~ .checkmark {
      background-color: #ccc;
    }

    label.checkbox-container input:checked ~ .checkmark {
      background-color: #007bff;
    }

    .checkmark:after {
      content: "";
      position: absolute;
      display: none;
      left: 7px;
      top: 3px;
      width: 5px;
      height: 10px;
      border: solid white;
      border-width: 0 3px 3px 0;
      transform: rotate(45deg);
    }

    label.checkbox-container input:checked ~ .checkmark:after {
      display: block;
    }

    input[type="text"],
    input[type="password"],
    input[type="number"],
    select {
      width: 100%;
      padding: 10px;
      margin-bottom: 10px;
      border: 1px solid #ccc;
      border-radius: 6px;
      box-sizing: border-box;
    }

    input[type="submit"] {
      background-color: #28a745;
      color: white;
      padding: 12px 20px;
      border: none;
      border-radius: 6px;
      font-size: 16px;
      cursor: pointer;
      transition: background-color 0.3s ease;
    }

    input[type="submit"]:hover {
      background-color: #218838;
    }

    /* Confirmation Modal */
    .confirm-modal {
      display: none;
      position: fixed;
      z-index: 1200;
      left: 0; top: 0;
      width: 100%; height: 100%;
      overflow: auto;
      background-color: rgba(0,0,0,0.5);
    }

    .modal-content {
      background-color: #fff;
      margin: 15% auto;
      padding: 20px;
      border: 1px solid #888;
      width: 80%;
      max-width: 400px;
      border-radius: 10px;
      text-align: center;
      box-shadow: 0 5px 15px rgba(0,0,0,0.3);
    }

    .modal-footer {
      margin-top: 20px;
    }

    .modal-footer button {
      padding: 10px 20px;
      font-size: 16px;
      border: none;
      border-radius: 5px;
      cursor: pointer;
      margin: 0 10px;
    }

    .btn-confirm {
      background-color: #007bff;
      color: white;
    }

    .btn-cancel {
      background-color: #6c757d;
      color: white;
    }

    .btn-confirm:hover {
      background-color: #0056b3;
    }

    .btn-cancel:hover {
      background-color: #5a6268;
    }

    .saved-note {
      font-size: 14px;
      color: #555;
      margin-top: 4px;
      margin-bottom: 4px;
    }
  </style>
  )rawliteral";
}

String getConfirmModalScript() {
  return R"rawliteral(
  <!-- Confirmation Modal -->
  <div id="confirmModal" class="confirm-modal" style="display:none;">
    <div class="modal-content">
      <p>Are you sure you want to save?</p>
      <div class="modal-footer">
        <button type="button" class="btn-cancel" onclick="confirmAction(false)">Cancel</button>
        <button type="button" class="btn-confirm" onclick="confirmAction(true)">Save</button>
      </div>
    </div>
  </div>

  <script>
    let currentForm = null;

    function confirmSave(event) {
      event.preventDefault(); // Prevent actual submit
      currentForm = event.target; // Save form reference
      document.getElementById("confirmModal").style.display = "block";
      return false;
    }

    function confirmAction(isConfirmed) {
      document.getElementById("confirmModal").style.display = "none";
      if (isConfirmed && currentForm) {
        currentForm.submit(); // Actually submit the form
      } else {
        currentForm = null;
      }
    }
  </script>
  )rawliteral";
}

String getNavBar(String activeTab) {
  String navBar = R"rawliteral(
    <div class="navbar">
  )rawliteral";

  navBar += "<span class='nav-logo'>Ethicstech</span>";

  navBar += "<a href='/' class='nav-link " + String(activeTab == "home" ? "active" : "") + "'>Home</a>";
  navBar += "<a href='/settings' class='nav-link " + String(activeTab == "settings" ? "active" : "") + "'>Network Settings</a>";
  navBar += "<a href='/ota' class='nav-link " + String(activeTab == "ota" ? "active" : "") + "'>OTA Update</a>";
  navBar += "<a href='/reboot' class='nav-link " + String(activeTab == "reboot" ? "active" : "") + "'>Reboot</a>";
  navBar += "<a href='/logout' class='nav-link " + String(activeTab == "logout" ? "active" : "") + "'>Logout</a>";

  // Developer tab (hidden by default, unlocked via 5-click secret)
  navBar += "<a id='devtab' href='/developer' style='display:none;' class='nav-link "
        + String(activeTab == "developer" ? "active" : "")
        + "'>Developer</a>";

  // Profile on the far right
  navBar += "<a href='/profile' class='nav-link profile-link "
        + String(activeTab == "profile" ? "active" : "") + "'>👤 "
        + String(login.username) + "</a>";

  navBar += "</div>";
  return navBar;
}

String getNavBarStyle() {
  return R"rawliteral(
    <style>
      .navbar {
        position: sticky;
        top: 0;
        z-index: 1000;
        display: flex;
        align-items: center;
        padding: 10px 24px;
        background: radial-gradient(circle at top left, #4f46e5, #111827);
        box-shadow: 0 4px 18px rgba(0,0,0,0.25);
      }

      .nav-logo {
        font-weight: 700;
        font-size: 18px;
        color: #f9fafb;
        margin-right: 24px;
      }

      .navbar .nav-link {
        color: #e5e7eb;
        text-decoration: none;
        font-size: 15px;
        margin-right: 14px;
        padding: 8px 10px;
        border-radius: 999px;
        transition: background 0.2s ease, color 0.2s ease, transform 0.15s ease;
        white-space: nowrap;
      }

      .navbar .nav-link:hover {
        background: rgba(255,255,255,0.08);
        transform: translateY(-1px);
      }

      .navbar .nav-link.active {
        background: #f9fafb;
        color: #111827;
        font-weight: 600;
        box-shadow: 0 2px 8px rgba(15,23,42,0.4);
      }

      .navbar .profile-link {
        margin-left: auto;
        background: rgba(15,23,42,0.85);
        border: 1px solid rgba(148,163,184,0.7);
        padding: 8px 14px;
        display: flex;
        align-items: center;
        gap: 6px;
      }

      .navbar .profile-link:hover {
        background: rgba(15,23,42,1);
      }

      @media screen and (max-width: 700px) {
        .navbar {
          flex-wrap: wrap;
          padding: 8px 12px;
        }
        .nav-logo {
          width: 100%;
          margin-bottom: 6px;
        }
        .navbar .profile-link {
          margin-left: 0;
          margin-top: 6px;
        }
      }
    </style>
  )rawliteral";
}

void sendStyledRebootMessage(const String& message,
                             const String& backLink,
                             const String& backText,
                             const String& rebootText,
                             const String& rebootLink) {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Saved</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
    <style>
      body {
        font-family: Arial, sans-serif;
        background-color: #f0f2f5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        flex-direction: column;
      }
      .result-card {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        text-align: center;
      }
      h2.success {
        color: #28a745;
      }
      .btn-link {
        display: inline-block;
        margin-top: 20px;
        padding: 10px 20px;
        background-color: #007bff;
        color: white;
        text-decoration: none;
        border-radius: 6px;
        margin-right: 10px;
        font-size: 16px;
      }
      .btn-link:hover {
        background-color: #0056b3;
      }
    </style>
  </head>
  <body>
    <div class="result-card">
      <h2 class="success">✅ Settings Saved</h2>
      <p>)rawliteral"
  + message
  + R"rawliteral(</p>
      <a class="btn-link" href=")rawliteral"
  + backLink
  + R"rawliteral(">)rawliteral"
  + backText
  + R"rawliteral(</a>
      <a class="btn-link" href=")rawliteral"
  + rebootLink
  + R"rawliteral(">)rawliteral"
  + rebootText
  + R"rawliteral(</a>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleDeveloper() {
  if (!isAuthenticated) {
    server.sendHeader("Location", "/login");
    server.send(302);
    return;
  }

  String html = R"rawliteral(
  <html>
  <head>
    <title>Developer Console</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
  )rawliteral"
  + getNavBarStyle() +  // your existing navbar style
  R"rawliteral(
    <style>
      .terminal {
        background:#111;
        color:#0f0;
        padding:12px;
        height:300px;
        overflow:auto;
        border-radius:10px;
        font-family: monospace;
        white-space: pre-wrap;
        margin-top:15px;
        border:1px solid #333;
      }
      input, button {
        padding:12px;
        font-size:16px;
        margin-top:10px;
        margin-right:6px;
        border-radius:8px;
        border:1px solid #888;
      }
      button {
        background:#0080ff;
        color:white;
        border:none;
      }
      button:hover {
        background:#0060cc;
      }
    </style>

    <script>
      function sendPair(){
        let cmd = document.getElementById("paircmd").value.trim();

        if(!cmd.startsWith("PAIR")){
          alert("Only PAIR commands allowed!");
          return;
        }

        fetch('/dev/send_pair', {
          method: 'POST',
          credentials: 'include',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ cmd: cmd })
        })
        .then(r => r.json())
        .then(j => {
          if(j.ok){ fetchLog(); }
          else alert("Send failed");
        });
      }

      function fetchLog(){
        fetch('/dev/pair_log', { credentials:'include' })
          .then(r => r.text())
          .then(t => {
            let box = document.getElementById("pairlog");
            box.innerText = t;
            box.scrollTop = box.scrollHeight;
          });
      }

      function clearLog(){
        document.getElementById("pairlog").innerText="";
      }

      setInterval(fetchLog, 2000);
    </script>
  </head>

  <body>
  )rawliteral"
  + getNavBar("developer") +
  R"rawliteral(

  <div style="padding:20px;">
    <h2>Developer – GNSS PAIR Console</h2>

    <button onclick="fetch('/dev/clear_tamper')" 
       style="background:#a33; color:white; padding:8px 12px; border-radius:6px;">
     Clear Tamper Flag
    </button>



    <h3>NVRAM Auto Save</h3>
    <button onclick="fetch('/dev/enable_nvram')" style="background:#2ecc71;">Enable Auto Save</button>
    <button onclick="fetch('/dev/disable_nvram')" style="background:#e74c3c;">Disable Auto Save</button>


    <!-- LOGGING CONTROL -->
    <h3>📄 Logging Control</h3>
    <p>Current Status: <b>{{LOG_STATUS}}</b></p>

    <a href="/dev/enable_log" 
       style="display:inline-block;padding:10px 15px;background:#28a745;color:white;
              text-decoration:none;border-radius:6px;margin-right:10px;">
      Enable Logging
    </a>

    <a href="/dev/disable_log" 
       style="display:inline-block;padding:10px 15px;background:#dc3545;color:white;
              text-decoration:none;border-radius:6px;">
      Disable Logging
    </a>

    <br><br>

    <a href="/logs" 
       style="display:inline-block;padding:10px 15px;background:#007bff;color:white;
              text-decoration:none;border-radius:6px;margin-right:10px;">
      View Logs
    </a>

    <a href="/clear_logs" 
       style="display:inline-block;padding:10px 15px;background:#555;color:white;
              text-decoration:none;border-radius:6px;">
      Clear Logs
    </a>

    <hr style="margin:20px 0;">

    <!-- 🔥 GNSS START COMMAND BUTTONS -->
    <div style="margin-bottom:15px;">
      <button onclick="fetch('/dev/hot_start')" style="margin-right:10px;">🔥 Hot Start</button>
      <button onclick="fetch('/dev/warm_start')" style="margin-right:10px;">🌡 Warm Start</button>
      <button onclick="fetch('/dev/cold_start')" style="margin-right:10px;">❄ Cold Start</button>
      <button onclick="fetch('/dev/save_settings')" style="margin-right:10px; background:#2E7D32; color:white;">💾 Save Settings</button>
    </div>
    <!-- END OF BUTTONS -->

    <input id="paircmd" placeholder="PAIR066,1,1,1,1,1,1" style="width:80%;">
    <button onclick="sendPair()">Send</button>
    <button onclick="clearLog()" style="background:#444;">Clear</button>

    <div id="pairlog" class="terminal"></div>
  </div>

  </body>
  </html>
  )rawliteral";

  String status = loggingEnabled ? "ENABLED" : "DISABLED";
  html.replace("{{LOG_STATUS}}", status);

  server.send(200, "text/html", html);
}

void handleLoginGet() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Ethicstech GNSS Tracker</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>

    <style>
      body {
        font-family: Arial, sans-serif;
        background-color: #f0f2f5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .login-container {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        width: 100%;
        max-width: 400px;
        box-sizing: border-box;
      }
      h2 {
        text-align: center;
        color: #333;
        margin-top: 0;
      }
      input[type="text"],
      input[type="password"] {
        padding: 10px;
        margin-bottom: 15px;
        width: 100%;
        border: 1px solid #ccc;
        border-radius: 6px;
        font-size: 16px;
        box-sizing: border-box;
      }
      input[type="submit"] {
        background-color: #007bff;
        color: white;
        padding: 10px;
        width: 100%;
        border: none;
        border-radius: 6px;
        font-size: 16px;
        cursor: pointer;
        transition: background-color 0.3s ease;
      }
      input[type="submit"]:hover {
        background-color: #0056b3;
      }
      .login-footer {
        text-align: center;
        margin-top: 15px;
        font-size: 14px;
        color: #888; /* grey */
        width: 100%;
        padding: 10px 0;
        border-top: 1px solid #e9ecef;
      }
      .forgot-link {
        text-align: right;
        font-size: 14px;
        margin-top: -10px;
        margin-bottom: 20px;
      }
      .forgot-link a {
        color: #007bff;
        text-decoration: none;
        cursor: pointer;
        
      }
      .forgot-link a:hover {
        text-decoration: underline;
      }
    </style>
  </head>
  <body>
    <div class="login-container">
      <h2>Ethicstech GNSS Tracker</h2>
      <h2>Login</h2>
      <form method='POST' action='/login'>
        Username: <input type='text' name='username' placeholder='Enter username' value='Admin' required><br>
        Password: <input type='password' name='password' placeholder='Enter password' required><br>
        <input type='submit' value='Login'>
      </form>
      <!-- Forgot Password Link -->
      <div class="forgot-link">
        <a href="/reset">Forgot Password?</a>
      </div>
      
      <div class="login-footer">© 2025 Ethicstech GNSS Tracker</div>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleLoginPost() {
  if (!server.hasArg("username") || !server.hasArg("password")) {
    server.send(400, "text/plain", "Missing fields");
    return;
  }

  String inputUser = server.arg("username");
  String inputPass = server.arg("password");

  bool validUser = (inputUser == login.username);
  bool validPass = (inputPass == login.password);

  if (inputUser == login.username && inputPass == login.password) {
    isAuthenticated = true;
    server.sendHeader("Location", "/");
    server.send(303, "text/plain", "Redirecting...");
  } else {
    String html = R"rawliteral(
    <html>
    <head>
      <title>Login</title>
      <meta name='viewport' content='width=device-width, initial-scale=1'>
      <style>
        body {
          margin: 0;
          font-family: Arial, sans-serif;
          background-color: #f8f9fa;
        }
        .login-container {
          display: flex;
          align-items: center;
          justify-content: center;
          height: 100vh;
        }
        .login-card {
          background-color: white;
          padding: 30px;
          border-radius: 10px;
          box-shadow: 0 4px 12px rgba(0,0,0,0.1);
          text-align: center;
          width: 100%;
          max-width: 400px;
        }
        h2 {
          color: #dc3545;
          margin-bottom: 20px;
        }
        p {
          font-size: 16px;
          margin: 20px 0;
        }
        a.button {
          display: inline-block;
          padding: 10px 20px;
          background-color: #007bff;
          color: white;
          text-decoration: none;
          border-radius: 6px;
          font-size: 16px;
          transition: background-color 0.3s ease;
        }
        a.button:hover {
          background-color: #0056b3;
        }
      </style>
    </head>
    <body>
      <div class="login-container">
        <div class="login-card">
          <h2>Login Failed</h2>
          <p class="error">
      )rawliteral";

      if (!validUser && !validPass) {
        html += "Invalid username and password.";
      } else if (!validUser) {
        html += "Invalid username.";
      } else if (!validPass) {
        html += "Invalid password.";
      }

      html += R"rawliteral(
          </p>
          <a class="button" href="/login">Try Again</a>
        </div>
      </div>
    </body>
    </html>
    )rawliteral";

    server.send(200, "text/html", html);
  }
}

void handleResetGet() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Reset Password</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>

    <style>
      body {
        font-family: Arial, sans-serif;
        background-color: #f0f2f5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .login-container {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        width: 100%;
        max-width: 400px;
        box-sizing: border-box;
      }
      h2 {
        text-align: center;
        color: #333;
        margin-top: 0;
      }
      input[type="number"],
      input[type="text"],
      input[type="password"] {
        width: 100%;
        padding: 10px;
        margin-bottom: 15px;
        border: 1px solid #ccc;
        border-radius: 6px;
        font-size: 16px;
        box-sizing: border-box;
      }

      .login-footer {
        text-align: center;
        margin-top: 15px;
        font-size: 14px;
        color: #888;
      }

      /* 🎯 Unified Button Style */
      .form-button {
        display: inline-block;
        padding: 10px 20px;
        background-color: #28a745;
        color: white;
        text-decoration: none;
        border-radius: 6px;
        font-size: 16px;
        margin-top: 10px;
        text-align: center;
        min-width: 48%; /* Equal width for both buttons */
        box-sizing: border-box;
        transition: background-color 0.3s ease;
        cursor: pointer;
      }

      .form-button:hover {
        background-color: #218838;
      }

      /* Flex layout for buttons */
      .button-row {
        display: flex;
        justify-content: space-between;
        gap: 10px;
        margin-top: 20px;
      }

      .button-row > * {
        flex: 1; /* Equal spacing */
      }
    </style>
  </head>
  <body>
    <div class="login-container">
      <h2>Reset Password</h2>
      <form method='POST' action='/reset'>
        Enter Reset PIN:<br>
        <input type='number' name='pin' required><br>
        New Password:<br>
        <input type='password' name='new_pass' placeholder='New password' required><br>

        <!-- 🔘 Unified Button Row -->
        <div class="button-row">
          <a class="form-button btn-back" href="/login">Back to Login</a>
          <input type='submit' value='Reset' class="form-button">
        </div>
      </form>

      <!-- Footer -->
      <div class="login-footer">
        © 2025 Ethicstech GNSS Tracker
      </div>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleResetPost() {
  if (!server.hasArg("pin")) {
    sendStyledError("Please enter the reset PIN.");
    return;
  }

  String enteredPin = server.arg("pin");
  String newPassword = server.arg("new_pass");

  if (enteredPin != RESET_PIN) {
     sendStyledError("Invalid PIN. Access denied.", "/reset", "Try Again");
    return;
  }

  if ( newPassword.length() == 0) {
    sendStyledError("password are required.", "/reset", "Try Again");
    return;
  }

  // ✅ Use new_user and new_pass from the form
  strncpy(login.password, newPassword.c_str(), sizeof(login.password));

  // ✅ Save to flash memory
  saveLoginSettings();

  // ✅ Show success message
  sendStyledlogResponse("Password reset successfully!", "/");
}

void handleProtectedPage(void (*pageHandler)()) {
  if (!isAuthenticated) {
    server.sendHeader("Location", "/login");
    server.send(303, "text/plain", "Redirecting to login...");
    return;
  }
  pageHandler();
}

void handleDevHotStart() {
  sendPAIR("PAIR004");
  server.send(200, "text/plain", "OK");
}

void handleDevWarmStart() {
  sendPAIR("PAIR005");
  server.send(200, "text/plain", "OK");
}

void handleDevColdStart() {
  sendPAIR("PAIR006");
  server.send(200, "text/plain", "OK");
}

void handleDevSaveSettings() {
  sendPAIR("PAIR513");
  server.send(200, "text/plain", "OK");
}

void handleLogout() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Ethicstech GNSS Tracker</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <style>
      body {
        font-family: Arial, sans-serif;
        background-color: #f0f2f5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        margin: 0;
      }
      .logout-card {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        text-align: center;
        max-width: 400px;
        width: 90%;
      }
      h2 {
        color: #2c3e50;
        margin-top: 0;
      }
      p {
        color: #555;
        margin-bottom: 20px;
      }
      .btn {
        display: inline-block;
        padding: 10px 20px;
        margin: 5px;
        border: none;
        border-radius: 6px;
        cursor: pointer;
        text-decoration: none;
        font-size: 16px;
        color: white;
      }
      .btn.logout {
        background-color: #ff003c;
      }
      .btn.reboot {
        background-color: #007bff;
      }
      .btn.cancel {
        background-color: #6c757d;
        color: white;
      }
      .btn:hover {
        opacity: 0.9;
      }
    </style>
  </head>
  <body>
    <div class="logout-card">
      <h2>Logout</h2>
      <p>If you saved any changes, they will not take effect until you reboot.</p>

      <!-- Logout Button -->
      <a class="btn logout" href="/confirm_logout">Logout</a>

      <!-- Reboot Button -->
      <a class="btn reboot" href="/reboot">Reboot</a>
      <!-- Reboot Button -->
      <a class="btn cancel" href="/">Cancel</a>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

String commonDialogCSS() {
  return R"rawliteral(
  <style>
    /* Global body & layout */
    body {
      margin: 0;
      font-family: "Segoe UI", system-ui, -apple-system, BlinkMacSystemFont, sans-serif;
      background: radial-gradient(circle at top left, #eef2ff 0, #f9fafb 40%, #e5e7eb 100%);
      min-height: 100vh;
      color: #111827;
    }

    .page-container {
      max-width: 1200px;
      margin: 24px auto;
      padding: 16px;
      display: flex;
      flex-wrap: wrap;
      gap: 20px;
      justify-content: center;
      align-items: flex-start;
    }

    /* Card-style panels (About + Network) */
    .about-panel {
      left: 1px;
      right: auto;
      z-index: 998;

      /* 🔥 Updated widths for PC */
      width: 520px;
      max-width: 520px;
      min-width: 350px;

      border-left-color: #6f42c1;
    }

    .dialog-panel {
      position: fixed;
      top: 90px;
      right: 30px;
      width: 380px;                 /* NEW wider panel */
      max-width: 380px;
      height: calc(100vh - 120px);
      overflow-y: auto;

      background: rgba(255,255,255,0.60);
      backdrop-filter: blur(20px);
      border-radius: 16px;
      padding: 20px;
      border-left: 4px solid #007bff;

      box-shadow: 0 12px 35px rgba(0,0,0,0.15);
      animation: fadeInRight 0.6s ease;

      z-index: 1400;
    }

    @keyframes fadeInRight {
        from { opacity: 0; transform: translateX(15px); }
        to   { opacity: 1; transform: translateX(0); }
    }

    .about-panel {
      border-left: 4px solid #6366f1;
    }

    .dialog-panel {
      border-left: 4px solid #0ea5e9;
    }

    @keyframes cardFadeIn {
      from { opacity: 0; transform: translateY(8px); }
      to   { opacity: 1; transform: translateY(0); }
    }

    /* 📱 Improved Mobile Layout */
    @media screen and (max-width: 800px) {

      body {
        padding-top: 70px;
      }

      /* Panels become FULL WIDTH on mobile */
      .dialog-panel,
      .about-panel {
        position: relative !important;
        margin: 16px auto !important;
        right: auto !important;
        left: 0 !important;
        top: auto !important;

        width: 94vw !important;
        max-width: 94vw !important;
        min-width: 94vw !important;

        height: auto !important;

        animation: none !important;
        opacity: 1 !important;
        transform: none !important;
      }

      /* Increase spacing */
      .about-panel .feature-list li {
        margin-bottom: 12px !important;
        font-size: 16px !important;
      }

      .info-box {
        padding: 16px !important;
        font-size: 16px !important;
      }

      .section-title {
        font-size: 20px !important;
      }

      .version-label, .version-value {
        font-size: 16px !important;
      }
    }

    /* Status dots & LEDs */
    .status-indicator,
    .led-indicator {
      display: inline-block;
      width: 11px;
      height: 11px;
      border-radius: 999px;
      background-color: #9ca3af;
      margin-right: 8px;
      vertical-align: middle;
      box-shadow: 0 0 0 rgba(0,0,0,0);
      transition: background-color 0.25s ease, box-shadow 0.25s ease;
    }

    .status-online,
    .led-green {
      background-color: #22c55e;
      box-shadow: 0 0 10px rgba(34,197,94,0.8);
    }

    .status-offline,
    .led-red {
      background-color: #ef4444;
      box-shadow: 0 0 8px rgba(239,68,68,0.8);
    }

    .status-disabled,
    .led-gray {
      background-color: #6b7280;
    }

    /* Headings inside panels */
    h4, .about-header {
      font-size: 17px;
      font-weight: 700;
      margin-top: 0;
      margin-bottom: 8px;
      color: #111827;
      display: flex;
      align-items: center;
      gap: 6px;
    }

    .about-header-small {
      font-size: 15px;
      font-weight: 600;
      margin-top: 16px;
      margin-bottom: 6px;
      color: #111827;
    }

    /* Sections & cards inside panels */
    .network-section,
    .about-section-box {
      background-color: #f9fafb;
      border-radius: 12px;
      padding: 10px 12px;
      margin-top: 8px;
      border: 1px solid #e5e7eb;
      transition: transform 0.2s ease, box-shadow 0.2s ease, background 0.2s ease;
    }

    .network-section:hover,
    .about-section-box:hover {
      transform: translateY(-2px);
      box-shadow: 0 8px 20px rgba(15,23,42,0.08);
      background-color: #ffffff;
    }

    .network-section h5 {
      margin: 0 0 6px 0;
      font-size: 14px;
      color: #111827;
    }

    .network-section p {
      margin: 3px 0;
      font-size: 13px;
      color: #4b5563;
    }

    /* About feature list */
    .about-section-box ul {
      padding-left: 18px;
      margin: 4px 0;
      list-style: none;
    }

    .about-section-box li::before {
      content: "•";
      display: inline-block;
      margin-right: 6px;
      color: #6366f1;
    }

    .pin-container {
      margin-top: 4px;
      display: grid;
      grid-template-columns: 1fr;
      gap: 4px;
    }

    .pin-item {
      background-color: #f3f4f6;
      border-radius: 8px;
      padding: 6px 8px;
      font-size: 13px;
      color: #374151;
      border: 1px solid #e5e7eb;
    }

    .pin-title {
      font-weight: 600;
      color: #111827;
    }

    .version-label {
      font-weight: 600;
      font-size: 13px;
      color: #111827;
    }

    .version-value {
      color: #6366f1;
      font-family: monospace;
      font-size: 13px;
    }

    .manual-button {
      display: inline-block;
      margin-top: 10px;
      padding: 8px 16px;
      background: linear-gradient(135deg, #6366f1, #3b82f6);
      color: #f9fafb;
      text-align: center;
      text-decoration: none;
      border-radius: 999px;
      font-size: 13px;
      font-weight: 500;
      box-shadow: 0 6px 16px rgba(79,70,229,0.4);
      transition: transform 0.2s ease, box-shadow 0.2s ease, filter 0.2s ease;
    }

    .manual-button:hover {
      transform: translateY(-1px);
      box-shadow: 0 10px 24px rgba(79,70,229,0.55);
      filter: brightness(1.03);
    }

    .contact-row {
      display: flex;
      margin-top: 10px;
      gap: 8px;
    }

    .contact-box {
      flex: 1;
      padding: 6px 10px;
      text-align: center;
      border-radius: 999px;
      font-size: 12px;
      font-weight: 500;
      color: #f9fafb;
      cursor: pointer;
      text-decoration: none;
      background: #4b5563;
      transition: background 0.2s ease, transform 0.2s ease;
    }

    .contact-box:hover {
      background: #374151;
      transform: translateY(-1px);
    }

    .footer-container {
      margin-top: 14px;
      padding-top: 10px;
      border-top: 1px solid #e5e7eb;
      font-size: 11px;
      color: #9ca3af;
      text-align: center;
    }
  </style>
  )rawliteral";
}

String network_config_home() {
  return R"rawliteral(
  <style>
    /* Specific overrides if needed */
  </style>

  <script>
    function updateNetworkStatus() {
      fetch('/network_status')
        .then(res => res.json())
        .then(data => {

          // Gateway ID
          document.getElementById('gateway-id').textContent = data.mac_address;

          // Mode
          let modeText = data.mode;
          switch(modeText) {
            case "STA Only":
              modeText = "WiFi Only";
              break;
            case "AP Only":
              modeText = "AP Only";
              break;
            case "Both":
              modeText = "Both(AP & WiFi)";
              break;
            default:
              modeText = modeText; // Fallback
          }
          document.getElementById('mode').textContent = modeText;

          // SIM
          const simInserted = data.sim_inserted;
          const simOnline = data.sim_online;
          document.getElementById('sim-inserted').textContent = simInserted ? "Yes" : "No";
          document.getElementById('sim-online').textContent = simOnline ? "Online" : "Offline";
          document.getElementById('sim-ip').textContent = simOnline ? data.sim_ip : "--";

          document.getElementById('sim-status-dot').className = 'status-indicator ' +
            (simOnline ? 'status-online' : simInserted ? 'status-offline' : 'status-offline');

          // GNSS
          document.getElementById('gnss-status').textContent =
              data.gnss_active ? "Active (Fix)" : "No Fix";
          document.getElementById('gnss-sat').textContent =
              data.gnss_satellites ?? "--";
          document.getElementById('gnss-status-dot').className =
              "status-indicator " + (data.gnss_active ? "status-online" : "status-offline");
          
          // 🟦 TAMPER MODE + STATUS
          document.getElementById('tamper-mode').textContent = data.tamper_mode;
          document.getElementById('tamper-status').textContent = data.tamper_status;

          let dot = document.getElementById('tamper-dot');
          dot.className = "status-indicator " + 
              (data.tamper_status === "Triggered" ? "status-offline" : "status-online");

          // WiFi
          const isWiFiEnabled = data.mode === "STA Only" || data.mode === "Both";
          const isWiFiConnected = data.wifi_connected;

          document.getElementById('wifi-status').textContent = isWiFiEnabled ? (isWiFiConnected ? "Connected" : "Not Connected") : "Disabled";
          document.getElementById('wifi-ssid').textContent = isWiFiEnabled ? data.wifi_ssid : "--";
          document.getElementById('wifi-ip').textContent = isWiFiEnabled && isWiFiConnected ? data.wifi_ip : "--";

          document.getElementById('wifi-status-dot').className = 'status-indicator ' +
            (isWiFiEnabled ? (isWiFiConnected ? 'status-online' : 'status-offline') : 'status-disabled');

          // Ethernet
          // const ethOnline = data.eth_online;
          // document.getElementById('eth-status').textContent = ethOnline ? "Online" : "Offline";
          // document.getElementById('eth-ip').textContent = ethOnline ? data.eth_ip : "--";

          // document.getElementById('eth-status-dot').className = 'status-indicator ' +
          //   (ethOnline ? 'status-online' : 'status-offline');

          // AP
          const apActive = data.mode === "AP Only" || data.mode === "Both";
          document.getElementById('ap-status').textContent = apActive ? "Active" : "Inactive";
          document.getElementById('ap-ssid').textContent = apActive ? data.ap_ssid : "--";
          document.getElementById('ap-ip').textContent = apActive ? data.ap_ip : "--";

          document.getElementById('ap-status-dot').className = 'status-indicator ' +
            (apActive ? 'status-online' : 'status-offline');

           // 🔵 Protocol Status
          document.getElementById('http-status').textContent = data.use_http ? "Enabled" : "Disabled";
          document.getElementById('tcp-status').textContent = data.use_tcp ? "Enabled" : "Disabled";
          document.getElementById('mqtt-status').textContent = data.use_mqtt ? "Enabled" : "Disabled";

          document.getElementById('http-status-dot').className = 'status-indicator ' +
            (data.use_http ? 'status-online' : 'status-disabled');

          document.getElementById('tcp-status-dot').className = 'status-indicator ' +
            (data.use_tcp ? 'status-online' : 'status-disabled');

          document.getElementById('mqtt-status-dot').className = 'status-indicator ' +
            (data.use_mqtt ? 'status-online' : 'status-disabled');
        });
    }

    
  </script>

  <!-- 📡 Network Config Dialog -->
  <div class="dialog-panel">
    <h4 style="margin-top:0;">📡 Network Info</h4>

    <!-- Gateway ID -->
    <div class="network-section">
      <h5>Gateway ID</h5>
      <p>ID: <span id="gateway-id">--</span></p>
    </div>

    <!-- Mode -->
    <div class="network-section">
      <h5>Access Mode</h5>
      <p>Status: <span id="mode">Loading...</span></p>
    </div>

    <!-- SIM -->
    <div class="network-section">
      <h5>SIM</h5>
      <p><span id="sim-status-dot" class="status-indicator"></span> <span id="sim-online">--</span></p>
      <p style="margin-bottom:0;"><small>Inserted: <span id="sim-inserted">--</span></small></p>
      <p style="margin-bottom:0;"><small>IP: <span id="sim-ip">--</span></small></p>
    </div>

    <!-- 🛰 GNSS Status -->
    <div class="network-section">
      <h5>GNSS</h5>
      <p>
        <span id="gnss-status-dot" class="status-indicator"></span>
        <strong><span id="gnss-status">--</span></strong>
      </p>
      <p style="margin-bottom:0;">
        <small>Satellites: <span id="gnss-sat">--</span></small>
      </p>
    </div>

    <!-- TAMPER STATUS -->
    <div class="network-section">
      <h5>Tamper</h5>
      <p>
        <span id="tamper-dot" class="status-indicator"></span>
        <strong id="tamper-status">--</strong>
      </p>
      <p style="margin-bottom:0;"><small>Mode: <span id="tamper-mode">--</span></small></p>
    </div>

    <!-- WiFi -->
    <div class="network-section">
      <h5>WiFi</h5>
      <p><span id="wifi-status-dot" class="status-indicator"></span> <span id="wifi-status">--</span></p>
      <p style="margin-bottom:0;"><small>SSID: <span id="wifi-ssid">--</span></small></p>
      <p style="margin-bottom:0;"><small>IP: <span id="wifi-ip">--</span></small></p>
    </div>

    <!-- Ethernet 
    <div class="network-section">
      <h5>Ethernet</h5>
      <p><span id="eth-status-dot" class="status-indicator"></span> <span id="eth-status">--</span></p>
      <p style="margin-bottom:0;"><small>IP: <span id="eth-ip">--</span></small></p>
    </div>
    -->

    <!-- Access Point -->
    <div class="network-section">
      <h5>AP</h5>
      <p><span id="ap-status-dot" class="status-indicator"></span> <span id="ap-status">--</span></p>
      <p style="margin-bottom:0;"><small>SSID: <span id="ap-ssid">--</span></small></p>
      <p style="margin-bottom:0;"><small>IP: <span id="ap-ip">--</span></small></p>
    </div>
    <!-- 🔵 Communication Protocols -->
    <div class="network-section">
      <h5>Protocols</h5>
      <!-- MQTT -->
      <p>
        <span id="mqtt-status-dot" class="status-indicator"></span>
        <strong>MQTT:</strong> <span id="mqtt-status">--</span>
      </p>

      <!-- HTTP -->
      <p>
        <span id="http-status-dot" class="status-indicator"></span>
        <strong>HTTP:</strong> <span id="http-status">--</span>
      </p>

      <!-- TCP/IP -->
      <p>
        <span id="tcp-status-dot" class="status-indicator"></span>
        <strong>TCP/IP:</strong> <span id="tcp-status">--</span>
      </p>
    </div>
  </div>
  )rawliteral";
}

String about_device_dialog() {
  return R"rawliteral(
  <style>
    .about-panel {
    position: fixed;
    top: 90px;                     /* under navbar */
    left: 30px;                    /* stick to left */
    width: 660px;
    max-height: calc(100vh - 120px);
    overflow-y: auto;

    background: rgba(255,255,255,0.60);
    backdrop-filter: blur(20px);
    border-radius: 16px;
    padding: 26px;
    border: 1px solid rgba(255,255,255,0.45);

    box-shadow: 0 12px 35px rgba(0,0,0,0.12);
    animation: fadeInUp 0.6s ease-out;

    z-index: 1500;                /* ALWAYS above everything left-side */
  }

  @keyframes fadeInUp {
    from { opacity: 0; transform: translateY(15px); }
    to   { opacity: 1; transform: translateY(0); }
  }

    /* Slide animations */
    .feature-list li {
      margin-bottom: 6px;
      padding-left: 6px;
      opacity: 0;
      animation: slideIn 0.45s ease forwards;
    }
    .feature-list li:nth-child(1) { animation-delay: 0.05s; }
    .feature-list li:nth-child(2) { animation-delay: 0.10s; }
    .feature-list li:nth-child(3) { animation-delay: 0.15s; }
    .feature-list li:nth-child(4) { animation-delay: 0.20s; }
    .feature-list li:nth-child(5) { animation-delay: 0.25s; }

    @keyframes slideIn {
      from { opacity: 0; transform: translateX(-8px); }
      to   { opacity: 1; transform: translateX(0); }
    }

    .section-title {
      font-size: 18px;
      font-weight: 600;
      margin-top: 24px;
      color: #202020;
      border-left: 4px solid #3b82f6;
      padding-left: 8px;
    }

    .info-box {
      background: #ffffffdd;
      border-radius: 12px;
      padding: 12px;
      margin-bottom: 10px;
      box-shadow: 0px 4px 18px rgba(0,0,0,0.05);
      transition: 0.25s ease;
    }
    .info-box:hover {
      transform: translateY(-4px);
      box-shadow: 0px 8px 25px rgba(0,0,0,0.10);
    }

    .manual-button {
      display: inline-block;
      margin-top: 18px;
      padding: 10px 20px;
      background: #2563eb;
      color: white;
      border-radius: 8px;
      text-decoration: none;
      transition: 0.2s ease;
      box-shadow: 0px 4px 12px rgba(37,99,235,0.25);
    }
    .manual-button:hover {
      background: #1e4ecf;
      transform: translateY(-2px);
    }

    .footer-container {
      margin-top: 26px;
      text-align: center;
      color: #777;
      font-size: 13px;
      padding-top: 12px;
      border-top: 1px solid #ddd;
    }
  </style>

  <div class="about-panel">

    <!-- Product Title (tap 5 times to unlock Developer tab) -->
    <h3 id="page_title" style="margin:0; font-weight:700; font-size:22px;">
      📘 Ethicstech GNSS Tracker
    </h3>

    <!-- Developer Unlock Logic -->
    )rawliteral"
    + developerUnlockScript() +
    R"rawliteral(

    <div class="section-title">Features</div>
    <ul class="feature-list">
      <li>Web UI for configuration (WiFi, AP, APN, MQTT, HTTP)</li>
      <li>Send live telemetry via MQTT / HTTP(S) </li>
      <li>High-accuracy multi-band GNSS with IRNSS/NavIC support</li>
      <li>Firmware OTA updates with zero downtime</li>
    </ul>

    <div class="section-title">Technical Overview</div>
    <div class="info-box"><strong>Power Supply</strong> → Recommended input: 12V to 24V</div>
    <div class="info-box"><strong>GNSS Technology</strong> → GPS + GLONASS + Galileo + BDS + NavIC + QZSS</div>
    <div class="info-box"><strong>GSM Technology</strong> → LTE Cat 1 module with 4G LTE-FDD and 2G GSM/GPRS/EDGE communication </div>
    <div class="info-box"><strong>Protocols</strong> → MQTT, HTTP, HTTPS</div>
    <div class="info-box"><strong>Web UI</strong> → AP Mode + WiFi Station Mode</div>

    <div class="section-title">Version Information</div>
    <div>Product Version: <strong>)rawliteral"
+ String(PRODUCT_VERSION) +
R"rawliteral(</strong></div>
    <div>Software Version: <strong>)rawliteral"
+ String(SOFTWARE_VERSION) +
R"rawliteral(</strong></div>

    <a href="http://139.59.73.240/GNSSTracker/manual.pdf"
       target="_blank" class="manual-button">📄 User Manual</a>

    <div class="footer-container">
      © 2025 Ethicstech GNSS Tracker • All Rights Reserved
    </div>
  </div>

  )rawliteral"
  + developerUnlockScript();   // <-- 🔥 Add unlock script here
}

String developerUnlockScript() {
    return R"rawliteral(
    <script>
    (function(){
      let clicks = 0;
      let lastTap = 0;

      document.addEventListener('click', function(event){
        let title = document.getElementById('page_title');
        if (!title) return;

        if (!title.contains(event.target)) return;

        const now = Date.now();
        if (now - lastTap < 700) clicks++;
        else clicks = 1;
        lastTap = now;

        if (clicks >= 5) {
          const devTab = document.getElementById('devtab');
          if (devTab) devTab.style.display = 'inline-block';
          clicks = 0;
        }
      });
    })();
    </script>
    )rawliteral";
}

void handleRoot() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Ethicstech GNSS Tracker</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
  )rawliteral"
  + getNavBarStyle()
  + commonDialogCSS()
  + developerUnlockScript()
  + R"rawliteral(
    <script>
      window.onload = () => {
        updateNetworkStatus();   // Initial load
        updateIOStatus();
        updateModbusListhandleRoot();
        checkInactivity();
        setInterval(updateModbusList, 5000);
        setInterval(updateNetworkStatus, 5000);
        setInterval(updateIOStatus, 5000);
      };
    </script>
  </head>
  <body>
  )rawliteral"
  + getNavBar("home")
  + R"rawliteral(
    <div class="page-container">
  )rawliteral"
  + about_device_dialog()
  + network_config_home()
  + R"rawliteral(
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleSettingsGet() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Ethicstech GNSS Tracker</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
  )rawliteral"
  + getNavBarStyle()
  + getCommonCSS()
  + getConfirmModalScript()
  + developerUnlockScript()
  + R"rawliteral(
    <style>
      .protocol-section {
        margin-left: 20px;
        display: none;
        padding: 10px;
        border-left: 3px solid #ddd;
      }
    </style>
    <script>
      function updateModeFields() {
        let mode = document.getElementById("mode").value;

        // AP/STA Sections
        const apSection = document.getElementById('ap-fields');
        const staSection = document.getElementById('sta-fields');
        apSection.style.display = (mode === 'AP Only' || mode === 'Both') ? 'block' : 'none';
        staSection.style.display = (mode === 'STA Only' || mode === 'Both') ? 'block' : 'none';

        // Handle APN Mode
        const apn = document.getElementById("apn_mode").value;
        const customApn = document.getElementById("custom-apn");
        customApn.style.display = (apn === 'Custom') ? 'block' : 'none';

        // Ethernet Mode
        //const ethMode = document.getElementById("eth_mode").value;
        //const ethStatic = document.getElementById("eth-static");
        //ethStatic.style.display = (ethMode === 'Static') ? 'block' : 'none';

        // WiFi Mode
        const wifiMode = document.getElementById("wifi_mode").value;
        const wifiStatic = document.getElementById("wifi-static");
        wifiStatic.style.display = (wifiMode === 'Static') ? 'block' : 'none';

        // ✅ Set required based on visibility
        setRequiredBasedOnVisibility(apSection);
        setRequiredBasedOnVisibility(staSection);
        setRequiredBasedOnVisibility(customApn);
        setRequiredBasedOnVisibility(ethStatic);
        setRequiredBasedOnVisibility(wifiStatic);
      }

      function toggleHTTP() {
        let isChecked = document.getElementById('proto_HTTP').checked;
        const httpSection = document.getElementById('http-fields');
        httpSection.style.display = isChecked ? 'block' : 'none';
        setRequiredBasedOnVisibility(httpSection);
    
        showHTTPAuthSection(document.getElementById("http_auth_type").value);
      }

      function toggleMQTT() {
        let isChecked = document.getElementById('proto_MQTT').checked;
        const mqttSection = document.getElementById('mqtt-fields');
        mqttSection.style.display = isChecked ? 'block' : 'none';
        setRequiredBasedOnVisibility(mqttSection);
    
        showMQTTAuthSection(document.getElementById("mqtt_auth_type").value);
      }

      function toggleTCP() {
        let isChecked = document.getElementById('proto_TCP').checked;
        const tcpSection = document.getElementById('tcp-fields');
        tcpSection.style.display = isChecked ? 'block' : 'none';
        setRequiredBasedOnVisibility(tcpSection);
      }

      function showHTTPAuthSection(authType) {
        // Hide all auth sections first
        document.querySelectorAll('.http-auth-group').forEach(el => el.style.display = 'none');
      
        // Clear required from all inputs in HTTP auth groups
        document.querySelectorAll('.http-auth-group input, .http-auth-group select').forEach(input => {
          input.required = false;
        });
      
        // Now show and set required for selected type
        if (authType === 'Bearer') {
          const section = document.getElementById('http-auth-bearer');
          section.style.display = 'block';
          setRequiredBasedOnVisibility(section);
        } else if (authType === 'APIKey') {
          const section = document.getElementById('http-auth-apikey');
          section.style.display = 'block';
          setRequiredBasedOnVisibility(section);
        }
      }
      function showMQTTAuthSection(authType) {
        // Hide all MQTT auth sections
        document.querySelectorAll('.mqtt-auth-group').forEach(el => el.style.display = 'none');
      
        // Clear required from all MQTT auth inputs
        document.querySelectorAll('.mqtt-auth-group input, .mqtt-auth-group select').forEach(input => {
          input.required = false;
        });
      
        // Show and set required based on selection
        if (authType === 'UserPass') {
          const section = document.getElementById('mqtt-auth-userpass');
          section.style.display = 'block';
          setRequiredBasedOnVisibility(section);
        } else if (authType === 'Token') {
          const section = document.getElementById('mqtt-auth-token');
          section.style.display = 'block';
          setRequiredBasedOnVisibility(section);
        }
      }

      function setRequiredBasedOnVisibility(section) {
        if (!section) return;
    
        const isVisible = section.style.display === 'block';
        const inputs = section.querySelectorAll("input, select");
    
        inputs.forEach(input => {
          input.required = isVisible;
        });
      }

      function validateIP(inputId, warningId) {
        let ip = document.getElementById(inputId).value;
        let valid = isValidIP(ip);
        let input = document.getElementById(inputId);
        let warn = document.getElementById(warningId);
    
        input.className = valid ? input.className.replace(/\binvalid-input\b/g, '') : 'invalid-input';
        if (warn) warn.style.display = valid ? 'none' : 'block';
    
        return valid;
      }

      function isValidIP(ip) {
        const pattern = /^(\d{1,3}\.){3}\d{1,3}$/;
        if (!pattern.test(ip)) return false;
        const parts = ip.split('.').map(Number);
        return parts.every(p => p >= 0 && p <= 255);
      }

      function validateForm(event) {
        let valid = true;
    
        // Validate IPs
        valid &= validateIP("eth_ip", "eth_ip_warning");
        valid &= validateIP("eth_gateway", "eth_gateway_warning");
        valid &= validateIP("eth_subnet", "eth_subnet_warning");
        valid &= validateIP("wifi_ip", "wifi_ip_warning");
        valid &= validateIP("wifi_gateway", "wifi_gateway_warning");
        valid &= validateIP("wifi_subnet", "wifi_subnet_warning");
    
        if (!valid) {
          event.preventDefault();
          alert("❌ One or more IP addresses are invalid.");
          return false;
        }
    
        return true;
      }
    
      window.onload = () => {
        updateModeFields();
    
        // Restore protocol sections visibility + required state
        ['HTTP', 'MQTT', 'TCP'].forEach(proto => {
          const checkbox = document.getElementById('proto_' + proto);
          const section = document.getElementById(proto.toLowerCase() + '-fields');
    
          if (checkbox && section) {
            section.style.display = checkbox.checked ? 'block' : 'none';
            setRequiredBasedOnVisibility(section);
          }
        });
    
        // Show saved HTTP/MQTT auth field + apply required
        const httpAuthType = document.getElementById("http_auth_type").value;
        showHTTPAuthSection(httpAuthType);
    
        const mqttAuthType = document.getElementById("mqtt_auth_type").value;
        showMQTTAuthSection(mqttAuthType);
    
        // Attach change handlers
        document.getElementById("mode").addEventListener("change", updateModeFields);
        document.getElementById("apn_mode").addEventListener("change", updateModeFields);
        document.getElementById("eth_mode").addEventListener("change", updateModeFields);
        document.getElementById("wifi_mode").addEventListener("change", updateModeFields);
    
        document.getElementById("http_auth_type").addEventListener("change", function () {
          showHTTPAuthSection(this.value);
        });
    
        document.getElementById("mqtt_auth_type").addEventListener("change", function () {
          showMQTTAuthSection(this.value);
        });
    
        document.getElementById("proto_HTTP").addEventListener("change", toggleHTTP);
        document.getElementById("proto_MQTT").addEventListener("change", toggleMQTT);
        document.getElementById("proto_TCP").addEventListener("change", toggleTCP);
      };

      
    </script>
  </head>
  <body>
  )rawliteral"
  + getNavBar("settings")
  + R"rawliteral(
    <div class="content">
      <h2>Network Settings</h2>

      <form method='POST' action='/settings' onsubmit='return confirmSave(event)'>

        <!-- Mode Selector -->
        <label  class='section-label'>Select Access Mode</label><br>
        <select id='mode' name='mode' onchange='updateModeFields()'>
          <option value='AP Only' )rawliteral" + String(strcmp(settings.mode, "AP Only") == 0 ? "selected" : "") + R"rawliteral(>AP Only</option>
          <option value='STA Only' )rawliteral" + String(strcmp(settings.mode, "STA Only") == 0 ? "selected" : "") + R"rawliteral(>WiFi Only</option>
          <option value='Both' )rawliteral" + String(strcmp(settings.mode, "Both") == 0 ? "selected" : "") + R"rawliteral(>Both(AP & WiFi)</option>
        </select><br><br>

        <!-- AP WiFi Settings -->
        <div id='ap-fields'>
          <label class='section-label'>AP Settings</label><br>
          AP SSID: <input type='text' name='ap_ssid' value=')rawliteral" + String(settings.ap_user) + R"rawliteral(' ><br>
          AP Password: <input type='password' name='ap_pass' value=')rawliteral" + String(settings.ap_pass) + R"rawliteral(' ><br>
        </div><br>

        <!-- STA WiFi Settings -->
        <div id='sta-fields'>
          <label class='section-label'>WiFi Settings</label><br>
          WiFi SSID: <input type='text' name='std_ssid' value=')rawliteral" + String(settings.std_ssid) + R"rawliteral(' ><br>
          WiFi Password: <input type='password' name='std_password' value=')rawliteral" + String(settings.std_password) + R"rawliteral(' ><br>
        </div><br>

        <!-- APN Selection -->
        <label  class='section-label'>Select APN</label><br>
        <select name='apn' id='apn_mode' onchange='updateModeFields()'>
          <option value='Airtel' )rawliteral" + String(strcmp(settings.apn, "Airtel") == 0 ? "selected" : "") + R"rawliteral(>Airtel</option>
          <option value='Jio' )rawliteral" + String(strcmp(settings.apn, "Jio") == 0 ? "selected" : "") + R"rawliteral(>Jio</option>
          <option value='Vodafone' )rawliteral" + String(strcmp(settings.apn, "Vodafone") == 0 ? "selected" : "") + R"rawliteral(>Vodafone</option>
          <option value='BSNL' )rawliteral" + String(strcmp(settings.apn, "BSNL") == 0 ? "selected" : "") + R"rawliteral(>BSNL</option>
          <option value='Custom' )rawliteral" + String(strcmp(settings.apn, "Custom") == 0 ? "selected" : "") + R"rawliteral(>Custom</option>
        </select><br><br>
        <!-- Custom APN Input -->
        <div id="custom-apn" style="display:none;">
          <label class='section-label'>Custom APN:</label><br>
          <input type='text' name='custom_apn' value=')rawliteral" + String(settings.custom_apn) + R"rawliteral(' placeholder='Enter custom APN' ><br><br>
        </div>

        <!-- Communication Protocols -->
        <label class='section-label'>Communication Protocols</label><br>
        <label class='checkbox-container'>Enable MQTT<input type='checkbox' id='proto_MQTT' name='proto_MQTT' onclick='toggleMQTT()' )rawliteral" + String(settings.use_mqtt ? "checked" : "") + R"rawliteral(><span class='checkmark'></span></label>
        <!-- MQTT Section -->
        <div id='mqtt-fields' class='protocol-section'>
          <label class='section-label'>MQTT Configuration</label><br>
          Broker Address: <input type='text' name='mqtt_broker' value=')rawliteral" + String(settings.mqtt_broker) + R"rawliteral(' ><br>
          <!-- Port -->
          Port: <input type='number' name='mqtt_port' min='1' max='65535' value=')rawliteral" + String(settings.mqtt_port) + R"rawliteral(' ><br>

          <!-- Uplink Topic -->
          Publish Topic: <input type='text' name='mqtt_uplink' value=')rawliteral" + String(settings.mqtt_uplink) + R"rawliteral(' ><br>

          <!-- Downlink Topic -->
          Subscribe Topic: <input type='text' name='mqtt_downlink' value=')rawliteral" + String(settings.mqtt_downlink) + R"rawliteral(' ><br>
          MQTT Delay (ms):</label><br>
          <input type='number' name='mqtt_delay' min='0' max='65535' value=')rawliteral" + String(settings.mqtt_delay) + R"rawliteral(' ><br><br>
          Authentication Type:
          <select id='mqtt_auth_type' name='mqtt_auth_type' onchange='showMQTTAuthSection(this.value)'>
            <option value='None'>None</option>
            <option value='UserPass')rawliteral" + String(strcmp(settings.mqtt_auth_type, "UserPass") == 0 ? "selected" : "") + R"rawliteral(>Username & Password</option>
            <option value='Token')rawliteral" + String(strcmp(settings.mqtt_auth_type, "Token") == 0 ? "selected" : "") + R"rawliteral(>Access Token</option>
          </select><br>

          <!-- MQTT Auth Fields -->
          <div id='mqtt-auth-userpass' class='mqtt-auth-group'>
            <label>MQTT Username<input type='text' name='mqtt_username' value=')rawliteral" + String(settings.mqtt_username) + R"rawliteral(' ></label><br>
            <label>MQTT Password<input type='password' name='mqtt_password' value=')rawliteral" + String(settings.mqtt_password) + R"rawliteral(' ></label><br>
          </div>

          <div id='mqtt-auth-token' class='mqtt-auth-group'>
            <label>MQTT Token<input type='text' name='mqtt_token' value=')rawliteral" + String(settings.mqtt_token) + R"rawliteral(' ></label><br>
          </div>
        </div>
        <label class='checkbox-container'>Enable HTTP<input type='checkbox' id='proto_HTTP' name='proto_HTTP' onclick='toggleHTTP()' )rawliteral" + String(settings.use_http ? "checked" : "") + R"rawliteral(><span class='checkmark'></span></label>
        <!-- HTTP Section -->
        <div id='http-fields' class='protocol-section'>
          <label class='section-label'>HTTP Configuration</label><br>
          Endpoint URL: <input type='text' name='http_url' value=')rawliteral" + String(settings.http_url) + R"rawliteral(' ><br>
          HTTP Delay (ms):</label><br>
          <input type='number' name='http_delay' min='0' max='65535' value=')rawliteral" + String(settings.http_delay) + R"rawliteral(' ><br><br>
          
          Authentication Type:
          <select id='http_auth_type' name='http_auth_type' onchange='showHTTPAuthSection(this.value)'>
            <option value='None'>None</option>
            <option value='Bearer')rawliteral" + String(strcmp(settings.http_auth_type, "Bearer") == 0 ? "selected" : "") + R"rawliteral(>Bearer Token</option>
            <option value='APIKey')rawliteral" + String(strcmp(settings.http_auth_type, "APIKey") == 0 ? "selected" : "") + R"rawliteral(>API Key</option>
          </select><br>

          <!-- HTTP Auth Fields -->
          <div id='http-auth-bearer' class='http-auth-group'>
            <label>Bearer Token<input type='text' name='http_token' value=')rawliteral" + String(settings.http_token) + R"rawliteral( '></label><br>
          </div>

          <div id='http-auth-apikey' class='http-auth-group'>
            <label>Key Value<input type='text' name='http_key_value' value=')rawliteral" + String(settings.http_key_value) + R"rawliteral(' ></label><br>
          </div> 
        </div>
        <!-- COMMENT
        <label class='checkbox-container'>Enable TCP/IP<input type='checkbox' id='proto_TCP' name='proto_TCP' onclick='toggleTCP()' )rawliteral" + String(settings.use_tcp ? "checked" : "") + R"rawliteral(><span class='checkmark'></span></label>
        <small style="display:block; margin-top:-5px; margin-bottom:10px; color:#666; font-style:italic;">
          *TCP/IP only works over Ethernet or WiFi connection*
        </small>
        <br>  
        <div id='tcp-fields' class='protocol-section'>
          <label class='section-label'>TCP/IP Configuration</label><br>
          Broker IP: <input type='text' name='tcp_ip' value=')rawliteral" + String(settings.tcp_ip) + R"rawliteral(' ><br>
          Port: <input type='number' name='tcp_port' value=')rawliteral" + String(settings.tcp_port) + R"rawliteral(' ><br>
          TCP Delay (ms):</label><br>
          <input type='number' name='tcp_delay' min='0' max='65535' value=')rawliteral" + String(settings.tcp_delay) + R"rawliteral(' ><br><br>
        </div>
        -->
        <br>
        <input type='submit' value='Save Settings'>
      </form>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleSettingsPost() {
  // Mode selector
  if (server.hasArg("mode")) {
    strncpy(settings.mode, server.arg("mode").c_str(), sizeof(settings.mode));
  }

  // WiFi STA Settings
  if (server.hasArg("std_ssid")) {
    strncpy(settings.std_ssid, server.arg("std_ssid").c_str(), sizeof(settings.std_ssid));
    // WiFi.softAP(settings.std_ssid, settings.std_password);
  }
  if (server.hasArg("std_password")) {
    strncpy(settings.std_password, server.arg("std_password").c_str(), sizeof(settings.std_password));
  }

  // AP Credentials
  if (server.hasArg("ap_ssid")) {
    strncpy(settings.ap_user, server.arg("ap_ssid").c_str(), sizeof(settings.ap_user));
  }
  if (server.hasArg("ap_pass")) {
    strncpy(settings.ap_pass, server.arg("ap_pass").c_str(), sizeof(settings.ap_pass));
  }

  // Save APN Selection
  if (server.hasArg("apn")) {
    strncpy(settings.apn, server.arg("apn").c_str(), sizeof(settings.apn));
  }
  if (server.hasArg("custom_apn")) {
    strncpy(settings.custom_apn, server.arg("custom_apn").c_str(), sizeof(settings.custom_apn) - 1);
  }

  // Communication Protocols
  settings.use_http = server.hasArg("proto_HTTP");
  settings.use_tcp = server.hasArg("proto_TCP");
  settings.use_mqtt = server.hasArg("proto_MQTT");

  // HTTP Fields
  if (settings.use_http) {
    if (server.hasArg("http_url")) {
      strncpy(settings.http_url, server.arg("http_url").c_str(), sizeof(settings.http_url));
    }
    if (server.hasArg("http_delay")) {
      settings.http_delay = server.arg("http_delay").toInt();
    }
    if (server.hasArg("http_auth_type")) {
      strncpy(settings.http_auth_type, server.arg("http_auth_type").c_str(), sizeof(settings.http_auth_type));
    }
    if (server.hasArg("http_token")) {
      strncpy(settings.http_token, server.arg("http_token").c_str(), sizeof(settings.http_token));
    }
    if (server.hasArg("http_key_value")) {
      strncpy(settings.http_key_value, server.arg("http_key_value").c_str(), sizeof(settings.http_key_value));
    }
  }

  // TCP/IP Fields
  if (settings.use_tcp) {
    if (server.hasArg("tcp_ip")) {
      strncpy(settings.tcp_ip, server.arg("tcp_ip").c_str(), sizeof(settings.tcp_ip));
    }
    if (server.hasArg("tcp_port")) {
      settings.tcp_port = server.arg("tcp_port").toInt();
    }
    if (server.hasArg("tcp_delay")) {
      settings.tcp_delay = server.arg("tcp_delay").toInt();
    }
  }

  // MQTT Fields
  if (settings.use_mqtt) {
    if (server.hasArg("mqtt_broker")) {
      strncpy(settings.mqtt_broker, server.arg("mqtt_broker").c_str(), sizeof(settings.mqtt_broker));
    }
    if (server.hasArg("mqtt_port")) {
      settings.mqtt_port = server.arg("mqtt_port").toInt();
    }
    if (server.hasArg("mqtt_uplink")) {
      strncpy(settings.mqtt_uplink, server.arg("mqtt_uplink").c_str(), sizeof(settings.mqtt_uplink));
    }
    if (server.hasArg("mqtt_downlink")) {
      strncpy(settings.mqtt_downlink, server.arg("mqtt_downlink").c_str(), sizeof(settings.mqtt_downlink));
    }
    if (server.hasArg("mqtt_delay")) {
      settings.mqtt_delay = server.arg("mqtt_delay").toInt();
    }
    if (server.hasArg("mqtt_auth_type")) {
      strncpy(settings.mqtt_auth_type, server.arg("mqtt_auth_type").c_str(), sizeof(settings.mqtt_auth_type));
    }
    if (server.hasArg("mqtt_username")) {
      strncpy(settings.mqtt_username, server.arg("mqtt_username").c_str(), sizeof(settings.mqtt_username));
    }
    if (server.hasArg("mqtt_password")) {
      strncpy(settings.mqtt_password, server.arg("mqtt_password").c_str(), sizeof(settings.mqtt_password));
    }
    if (server.hasArg("mqtt_token")) {
      strncpy(settings.mqtt_token, server.arg("mqtt_token").c_str(), sizeof(settings.mqtt_token));
    }
  }

  saveSettings();
  sendStyledRebootMessage("Your Network Settings have been saved successfully.<br>To apply the new configuration, please reboot.<br>You can go back to continue editing or making changes.",
                         "Back to Settings", "/settings",
                         "Reboot", "/reboot");
}

void handleConfirmLogout() {
  isAuthenticated = false;
  server.sendHeader("Location", "/login");
  server.send(303, "text/plain", "Redirecting...");
}

void handleNotFound() {
  server.send(404, "text/plain", "Not found");
}

void sendStyledmodResponse(const String& message, const String& backLink, const String& backText, bool isSuccess) {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Result</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
    <style>
      body {
        margin: 0;
        font-family: Arial, sans-serif;
        background-color: #f0f2f5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        flex-direction: column;
      }
      .result-card {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        text-align: center;
        width: 100%;
        max-width: 400px;
      }
      h2.success {
        color: #28a745;
      }
      h2.error {
        color: #dc3545;
      }
      a.button-link {
        display: inline-block;
        margin-top: 20px;
        padding: 10px 20px;
        background-color: #007bff;
        color: white;
        text-decoration: none;
        border-radius: 6px;
      }
      a.button-link:hover {
        background-color: #0056b3;
      }
    </style>
  </head>
  <body>
    <div class="result-card">
      <h2 class=")rawliteral" + String(isSuccess ? "success" : "error") + R"rawliteral(">)rawliteral" + message + R"rawliteral(</h2>
      <a class="button-link" href=")rawliteral" + backLink + R"rawliteral(">)rawliteral" + backText + R"rawliteral(</a>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

String getDeleteModalScript() {
  return R"rawliteral(
  <!-- Confirmation Modal -->
  <div id="confirmModal" style="
    display: none;
    position: fixed;
    z-index: 999;
    left: 0; top: 0;
    width: 100%; height: 100%;
    background-color: rgba(0,0,0,0.5);
  ">
    <div style="
      background-color: #fff;
      margin: 15% auto;
      padding: 20px;
      border: 1px solid #888;
      width: 80%;
      max-width: 400px;
      border-radius: 10px;
      text-align: center;
    ">
      <h3>Are you sure?</h3>
      <p>This will delete the selected Modbus device.</p>
      <button onclick="closeConfirmModal(false)" style="background:#6c757d; color:white; padding:10px 20px; border:none; border-radius:5px; margin-right:10px;">Cancel</button>
      <button id="confirmDeleteBtn" style="background:#dc3545; color:white; padding:10px 20px; border:none; border-radius:5px;">Delete</button>
    </div>
  </div>

  <script>
    let deleteUrl = "";

    function showConfirmModal(url) {
      deleteUrl = url;
      document.getElementById("confirmModal").style.display = "block";
    }

    function closeConfirmModal(confirmed) {
      if (confirmed) {
        window.location.href = deleteUrl;
      }
      document.getElementById("confirmModal").style.display = "none";
    }

    // Replace all delete links with custom modal
    document.addEventListener("DOMContentLoaded", () => {
      const deleteLinks = document.querySelectorAll(".btn-delete");
      deleteLinks.forEach(link => {
        link.onclick = (e) => {
          e.preventDefault();
          const url = link.getAttribute("href");
          showConfirmModal(url);
        };
      });
    });
  </script>
  )rawliteral";
}

bool UpdateOTAFromURL(String firmwareURL) {
  HTTPClient http;
  if (!http.begin(firmwareURL)) {
    Serial.println("HTTP Begin failed");
    return false;
  }

  int response = http.GET();
  if (response != HTTP_CODE_OK) {
    Serial.printf("Firmware download failed | Code: %d\n", response);
    http.end();
    return false;
  }

  int totalSize = http.getSize();
  WiFiClient* stream = http.getStreamPtr();

  if (!Update.begin(totalSize)) {
    Serial.println("Update.begin failed");
    Update.printError(Serial);
    http.end();
    return false;
  }

  size_t written = 0;
  while (http.connected() && written < totalSize) {
    while (stream->available()) {
      uint8_t b = stream->read(); // Read one byte
      written += Update.write(&b, 1); // Write to flash
    }
  }

  if (written != totalSize) {
    Serial.println("Update.write() mismatch");
    http.end();
    return false;
  }

  if (Update.end(true)) {
    Serial.println("Update written successfully");
    return true;
  } else {
    Update.printError(Serial);
    return false;
  }

  http.end();
  return false;
}

String getDeviceFolderName() {
  String mac = WiFi.macAddress(); // Returns full MAC as string
  mac.replace(":", "");          // AA:BB:CC:DD:EE:FF → AA-BB-CC-DD-EE-FF
  return mac;
}

void startAutoOTAUpdateTask(void *pvParameters) {
  for (;;) {
    if (!auto_update_enabled || !WiFi.isConnected()) {
      vTaskDelay(pdMS_TO_TICKS(3600000)); // Wait 1 hour
      continue;
    }

    HTTPClient http;

    String mac = getDeviceFolderName();
    String versionURL = "http://139.59.73.240/" + mac + "/version.txt";

    Serial.println("Checking for update at: " + versionURL);

    if (!http.begin(versionURL)) {
      Serial.println("Failed to connect to version URL");
      http.end();
      vTaskDelay(pdMS_TO_TICKS(3600000));
      continue;
    }

    int httpResponse = http.GET();
    if (httpResponse == HTTP_CODE_OK) {
      String remoteVersion = http.getString().c_str();
      remoteVersion.trim();

      if (remoteVersion > String(SOFTWARE_VERSION)) {
        Serial.println("New version found. Starting OTA...");

        String binURL = "http://139.59.73.240/" + mac + "/firmware.bin";
        if (!UpdateOTAFromURL(binURL)) {
          Serial.println("Auto OTA Update Failed");
        } else {
          Serial.println("Auto OTA Update Success. Rebooting...");
          delay(1000);
          ESP.restart();
        }
      } else {
        Serial.println("No update available.");
      }
    } else {
      Serial.printf("Version check failed | Code: %d\n", httpResponse);
    }

    http.end();
    vTaskDelay(pdMS_TO_TICKS(3600000)); // Check every hour
  }
}

void handleOTAGet() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Ethicstech GNSS Tracker</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
  )rawliteral"
  + getNavBarStyle()
  + getCommonCSS()
  + developerUnlockScript()
  + R"rawliteral(
    <style>
      .content {
        padding: 20px;
        max-width: 600px;
        margin: auto;
        background-color: white;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        margin-top: 30px;
        margin-bottom: 50px;
      }
      h2 {
        text-align: center;
        color: #2c3e50;
        font-size: 24px;
        margin-bottom: 20px;
      }
      .warning {
        color: red;
        font-weight: bold;
        margin-bottom: 20px;
      }
      .progress-container {
        width: 100%;
        background-color: #eee;
        border-radius: 10px;
        overflow: hidden;
        margin: 20px 0;
      }
      .progress-bar {
        width: 0%;
        height: 30px;
        background-color: #007bff;
        line-height: 30px;
        color: white;
        text-align: center;
        font-size: 16px;
      }
      #status {
        margin-top: 20px;
        font-size: 16px;
      }

      /* Toggle Switch */
      .switch {
        position: relative;
        display: inline-block;
        width: 50px;
        height: 24px;
        vertical-align: middle;
      }

      .switch input {
        opacity: 0;
        width: 0;
        height: 0;
      }

      .slider {
        position: absolute;
        cursor: pointer;
        top: 0; left: 0;
        right: 0; bottom: 0;
        background-color: #ccc;
        transition: .4s;
        border-radius: 34px;
      }

      .slider:before {
        position: absolute;
        content: "";
        height: 20px;
        width: 20px;
        left: 2px;
        bottom: 2px;
        background-color: white;
        transition: .4s;
        border-radius: 50%;
      }

      input:checked + .slider {
        background-color: #007bff;
      }

      input:checked + .slider:before {
        transform: translateX(26px);
        background-color: white;
      }

      /* Modal Styles */
      .modal-overlay {
        display: none;
        position: fixed;
        top: 0; left: 0;
        width: 100%; height: 100%;
        background: rgba(0,0,0,0.6);
        z-index: 999;
        justify-content: center;
        align-items: center;
        flex-direction: column;
      }

      .modal-box {
        background: white;
        padding: 20px;
        border-radius: 10px;
        max-width: 320px;
        width: 90%;
        text-align: center;
        box-shadow: 0 4px 12px rgba(0,0,0,0.2);
      }

      .modal-box h3 {
        margin-top: 0;
        font-size: 18px;
        color: #2c3e50;
      }

      .modal-btn-group {
        margin-top: 20px;
        display: flex;
        justify-content: space-between;
        gap: 10px;
      }

      .modal-btn {
        flex: 1;
        padding: 10px 14px;
        font-size: 14px;
        border: none;
        border-radius: 4px;
        cursor: pointer;
        color: white;
        text-decoration: none;
        text-align: center;
      }

      .btn-reboot {
        background-color: #28a745;
      }

      .btn-cancel-modal {
        background-color: #6c757d;
      }

      .btn-reboot:hover {
        background-color: #218838;
      }

      .btn-cancel-modal:hover {
        background-color: #5a6268;
      }
    </style>
  </head>
  <body>
  )rawliteral"
  + getNavBar("ota")
  + R"rawliteral(
    <div class="content">
      <h2>Firmware OTA Update</h2>

      <!-- Auto Firmware Update Toggle -->
      <label class='section-label'>Auto Firmware Update</label>
      <label class='switch'>
        <input type='checkbox' id='auto_ota' name='auto_ota' )rawliteral"
+ String(auto_update_enabled ? "checked" : "")
+ R"rawliteral(>
        <span class='slider'></span>
      </label>
      <small style='display:block; margin-top:5px;'>Auto-check & install updates hourly</small><br>

      <p class="warning">⚠️ Do not turn off or disconnect during update!</p>

      <form id="upload_form">
        <input type="file" name="update" id="file" accept=".bin"><br><br>
        <input type="submit" value="Upload Firmware">
      </form>

      <br>
      <div class="progress-container">
        <div class="progress-bar" id="progress-bar">0%</div>
      </div>
      <p id="status"></p>
    </div>

    <!-- ✅ Confirmation Modal -->
    <div class="modal-overlay" id="rebootModal">
      <div class="modal-box">
        <h3 id="modal-title">Auto Update Enabled</h3>
        <p>You need to reboot for changes to take effect.</p>
        <div class="modal-btn-group">
          <a href="/reboot" class="modal-btn btn-reboot">Reboot</a>
          <button class="modal-btn btn-cancel-modal" onclick="closeModal()">Cancel</button>
        </div>
      </div>
    </div>

    <script>
      const form = document.getElementById('upload_form');
      const progressBar = document.getElementById('progress-bar');
      const status = document.getElementById('status');

      // Upload handler stays the same...
      form.onsubmit = function(e) {
        e.preventDefault();
        const fileInput = document.getElementById('file');
        if (!fileInput.files.length) {
          alert("Please select a valid firmware file (.bin)");
          return false;
        }

        const formData = new FormData();
        formData.append('update', fileInput.files[0]);

        const xhr = new XMLHttpRequest();

        xhr.upload.onprogress = function(e) {
          if (e.lengthComputable) {
            const percent = Math.round((e.loaded / e.total) * 100);
            progressBar.style.width = percent + '%';
            progressBar.innerText = percent + '%';
            status.innerText = 'Uploading... Please wait.';
          }
        };

        xhr.onload = function() {
          if (xhr.status === 200) {
            progressBar.style.backgroundColor = '#28a745';
            progressBar.innerText = 'Success!';
            status.innerHTML = "✅ Firmware updated.<br>Rebooting...";
            setTimeout(() => location.reload(), 2000);
          } else {
            progressBar.style.backgroundColor = '#dc3545';
            progressBar.innerText = 'Failed';
            status.innerText = '❌ Upload failed.';
          }
        };

        xhr.onerror = function() {
          progressBar.style.backgroundColor = '#dc3545';
          progressBar.innerText = 'Error';
          status.innerText = '❌ Upload failed!';
        };

        xhr.open('POST', '/update');
        xhr.send(formData);

        return false;
      };

      // Save auto update state
      const autoOtaCheckbox = document.getElementById('auto_ota');
      let wasChecked = autoOtaCheckbox.checked;

      autoOtaCheckbox.addEventListener('change', function () {
        const newState = this.checked;
        fetch('/set_auto_ota?enable=' + (newState ? '1' : '0'))
          .then(res => res.text())
          .then(text => {
            document.getElementById('rebootModal').style.display = 'flex';

            // Update modal message based on toggle state
            const title = document.getElementById('modal-title');
            if (newState) {
              title.textContent = "Auto Update Enabled";
            } else {
              title.textContent = "Auto Update Disabled";
            }

            wasChecked = newState;
          })
          .catch(err => {
            console.error("Failed to save auto OTA", err);
            this.checked = wasChecked; // Revert on error
          });
      });

      function closeModal() {
        document.getElementById('rebootModal').style.display = 'none';
        autoOtaCheckbox.checked = wasChecked; // Revert toggle
      }

      window.onload = () => {
        wasChecked = autoOtaCheckbox.checked;
      };
    </script>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleOTAUpdate() {
  HTTPUpload& upload = server.upload();

  if (upload.status == UPLOAD_FILE_START) {
    Serial.println("OTA Update Start");
    if (!Update.begin()) {
      Update.printError(Serial);
      server.send(200, "text/html", "<h2>Update Failed</h2><p>" + String(Update.errorString()) + "</p>");
      return;
    }
  } else if (upload.status == UPLOAD_FILE_WRITE) {
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      Update.printError(Serial);
      server.send(200, "text/html", "<h2>Write Error</h2>");
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    if (Update.end(true)) {
      Serial.printf("Update Success: %u bytes\n", upload.totalSize);
    } else {
      server.send(200, "text/html", "<h2>Update Failed</h2><p>" + String(Update.errorString()) + "</p>");
    }
  }
}

void handleRebootGet() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Ethicstech GNSS Tracker</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
  )rawliteral"
  + getNavBarStyle()
  + getCommonCSS()
  + R"rawliteral(
    <style>
      .content {
        padding: 20px;
        max-width: 600px;
        margin: auto;
        background-color: white;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        margin-top: 30px;
        margin-bottom: 50px;
      }
      h2 {
        text-align: center;
        color: #2c3e50;
        font-size: 24px;
        margin-bottom: 20px;
      }
      p.confirmation {
        text-align: center;
        font-size: 16px;
        margin-bottom: 30px;
      }
      input[type="submit"] {
        display: block;
        width: 100%;
        padding: 12px 20px;
        background-color: #dc3545;
        color: white;
        border: none;
        border-radius: 6px;
        font-size: 16px;
        cursor: pointer;
        transition: background-color 0.3s ease;
      }
      input[type="submit"]:hover {
        background-color: #c82333;
      }
    </style>
  </head>
  <body>
  )rawliteral"
  + getNavBar("reboot")
  + R"rawliteral(
    <div class="content">
      <h2>Reboot Gateway</h2>
      <p class="confirmation">Are you sure you want to reboot?<br>All changes will be applied.</p>
      <form method='POST' action='/reboot'>
        <input type='submit' value='Reboot Device'>
      </form>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleRebootPost() {
  // ✅ Only reboot when POST is received
  String html = R"rawliteral(
  <html>
  <head>
    <title>Rebooting...</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
    <style>
      body {
        margin: 0;
        font-family: Arial, sans-serif;
        background-color: #f0f2f5;
        display: flex;
        justify-content: center;
        align-items: center;
        height: 100vh;
        flex-direction: column;
      }
      .result-card {
        background-color: white;
        padding: 30px;
        border-radius: 10px;
        box-shadow: 0 4px 12px rgba(0,0,0,0.1);
        text-align: center;
      }
      h2.success {
        color: #28a745;
      }
      small {
        display: block;
        margin-top: 10px;
      }
    </style>
  </head>
  <body>
    <div class="result-card">
      <h2 class="success">✅ Rebooting...</h2>
      <small>Please reconnect to WiFi hotspot. </small>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);

  delay(1000); // Give time for browser to receive response
  ESP.restart();
}

void handleProfileGet() {
  String html = R"rawliteral(
  <html>
  <head>
    <title>Profile Settings</title>
    <meta name='viewport' content='width=device-width, initial-scale=1'>
    <meta charset='UTF-8'>
  )rawliteral"
  + getNavBarStyle()
  + getCommonCSS()
  + getConfirmModalScript()
  + R"rawliteral(
    <style>
      .form-group {
        margin-bottom: 20px;
      }
      label.section-label {
        font-weight: bold;
        display: block;
        margin-bottom: 5px;
      }
      input[type="text"],
      input[type="password"] {
        width: 100%;
        padding: 10px;
        border: 1px solid #ccc;
        border-radius: 4px;
        box-sizing: border-box;
      }
    </style>
    <script>
      function toggleAuthMode() {
        let mode = document.getElementById("auth_mode").value;
        document.getElementById("current_password_section").style.display = (mode === 'password') ? 'block' : 'none';
        document.getElementById("reset_pin_section").style.display = (mode === 'pin') ? 'block' : 'none';
      }

      window.onload = () => {
        toggleAuthMode(); // Set correct section visibility
      };
    </script>
  </head>
  <body>
  )rawliteral"
  + getNavBar("profile")
  + R"rawliteral(
    <div class="content">
      <h2>Profile Settings</h2>

      <p><strong>Current User:</strong> )rawliteral" + String(login.username) + R"rawliteral(</p><br>

      <form method='POST' action='/profile'>

        <label class='section-label'>Authentication Method:</label><br>
        <select id='auth_mode' name='auth_mode' onchange='toggleAuthMode()' required>
          <option value='password'>Enter Current Password</option>
          <option value='pin'>Use Reset PIN</option>
        </select><br><br>

        <div id='current_password_section'>
          <label class='section-label'>Current Password:</label><br>
          <input type='password' name='old_password' placeholder='Enter current password'><br><br>
        </div>

        <div id='reset_pin_section' style='display:none;'>
          <label class='section-label'>Reset PIN:</label><br>
          <input type='password' name='reset_pin' placeholder='Enter Reset PIN'><br><br>
        </div>

        <label class='section-label'>New Password:</label><br>
        <input type='password' name='new_password' placeholder='Leave blank to keep same'><br><br>

        <input type='submit' value='Change Credentials'>
      </form>
    </div>
  </body>
  </html>
  )rawliteral";

  server.send(200, "text/html", html);
}

void handleProfilePost() {
  String oldPass = server.arg("old_password");
  String resetPin = server.arg("reset_pin");
  String newUsername = server.arg("new_username");
  String newPassword = server.arg("new_password");

  String authMode = server.arg("auth_mode");

  bool authenticated = false;

  // Check valid authentication method
  if (authMode == "password" && !oldPass.isEmpty()) {
    if (oldPass == login.password) {
      authenticated = true;
    } else {
      sendStyledmodResponse("❌ Incorrect current password.", "/profile", "Go Back", false);
      return;
    }
  } else if (authMode == "pin" && resetPin == RESET_PIN) {
    authenticated = true;
  } else {
    sendStyledmodResponse("❌ Invalid authentication method.", "/profile", "Go Back", false);
    return;
  }

  if (!authenticated) {
    sendStyledmodResponse("❌ Authentication failed. Access denied.", "/profile", "Go Back", false);
    return;
  }

  if (!newPassword.isEmpty()) {
    strncpy(login.password, newPassword.c_str(), sizeof(login.password) - 1);
  }

  saveLogininSettings();

  sendStyledmodResponse("✅ Your credentials have been updated.", "/profile", "Back to Profile", true);
}

void initWebServer() {
  server.on("/login", HTTP_GET, handleLoginGet);
  server.on("/login", HTTP_POST, handleLoginPost);
  server.on("/logout", []() { handleProtectedPage(handleLogout); });
  server.on("/confirm_logout", handleConfirmLogout);

  server.on("/", [](){ handleProtectedPage(handleRoot); });

  server.on("/network_status", HTTP_GET, [](){
    DynamicJsonDocument doc(512);

    doc["mac_address"] = WiFi.macAddress();
    doc["mode"] = settings.mode;
    doc["wifi_ssid"] = settings.std_ssid;
    doc["wifi_ip"] = WiFi.status() == WL_CONNECTED ? WiFi.localIP().toString() : "--";
    doc["wifi_connected"] = WiFi.status() == WL_CONNECTED;
    // doc["eth_ip"] = settings.eth_ip_home;
    // doc["eth_online"] = false; // Replace with real logic if needed
    doc["sim_inserted"] = settings.use_sim_home;
    doc["sim_online"] = settings.sim_connected_home;
    doc["sim_ip"] = settings.sim_connected_home ? settings.sim_ip_home : "--";
    doc["ap_ssid"] = settings.ap_user;
    doc["ap_ip"] = "192.168.4.1";

    // ✅ Communication Protocols
    doc["use_http"] = settings.use_http;
    doc["use_tcp"] = settings.use_tcp;
    doc["use_mqtt"] = settings.use_mqtt;

     // 🛰️ ✅ ADD GNSS STATUS HERE
    doc["gnss_active"] = (lastLat != 0 && lastLon != 0); 
    doc["gnss_satellites"] = lastSat;
    doc["tamper_mode"] = currentMode == MODE_TAMPER ? "Tamper" : "Debug";
    doc["tamper_status"] = tamperLatched ? "Triggered" : "Normal";

    String json;
    serializeJson(doc, json);
    server.send(200, "application/json", json);
  });
  
  server.on("/settings", HTTP_GET, [](){ handleProtectedPage(handleSettingsGet); });
  server.on("/settings", HTTP_POST, [](){ handleProtectedPage(handleSettingsPost); });

  server.on("/profile", HTTP_GET, []() { handleProtectedPage(handleProfileGet); });
  server.on("/profile", HTTP_POST, []() { handleProtectedPage(handleProfilePost); });

  server.on("/reset", HTTP_GET, handleResetGet);
  server.on("/reset", HTTP_POST, handleResetPost);

  server.on("/ota", HTTP_GET, [](){ handleProtectedPage(handleOTAGet); });

  server.on("/dev/clear_tamper", HTTP_GET, []() {
    prefs.begin("system", false);
    prefs.putBool("tampered", false);
    prefs.end();

    tamperLatched = false;

    sendStyledlogResponse("Tamper flag cleared", "/developer");
  });

  server.on("/dev/enable_nvram", HTTP_GET, []() {
    nvramAutoSaveEnabled = true;

    prefs.begin("settings", false);
    prefs.putBool("nvram_autosave", true);
    prefs.end();

    startAutoNavSaveTask();
    Serial.println("NVRAM AUTO SAVE ENABLED");

    sendStyledlogResponse("Auto NVRAM Save Enabled", "/developer");
  });

  server.on("/dev/disable_nvram", HTTP_GET, []() {
    nvramAutoSaveEnabled = false;

    prefs.begin("settings", false);
    prefs.putBool("nvram_autosave", false);
    prefs.end();

    stopAutoNavSaveTask();
    Serial.println("NVRAM AUTO SAVE DISABLED");

    sendStyledlogResponse("Auto NVRAM Save Disabled", "/developer");
  });

  server.on("/dev/enable_log", [](){
    loggingEnabled = true;
    Serial.println("LOGGING ENABLED");
    server.sendHeader("Location", "/developer");
    server.send(302, "Enabled");
  });

  server.on("/dev/disable_log", HTTP_GET, []() {
    loggingEnabled = false;

    prefs.begin("settings", false);
    prefs.putBool("log_enabled", false);
    prefs.end();

    Serial.println("LOGGING DISABLED");

    sendStyledlogResponse("Logging Disabled", "/developer");
  });

  server.on("/logs", HTTP_GET, []() {
    File f = SPIFFS.open("/logs.txt", "r");
    if (!f) {
        server.send(200, "text/plain", "No logs found");
        return;
    }
    server.streamFile(f, "text/plain");
    f.close();
  });

  server.on("/clear_logs", HTTP_GET, []() {
    SPIFFS.remove("/logs.txt");
    Serial.println("LOG FILE CLEARED");
    sendStyledlogResponse("Logs Cleared", "/developer");
  });

  server.on("/developer", handleDeveloper);
  server.on("/dev/send_pair", HTTP_POST, handleDevSendPair);
  server.on("/dev/pair_log", HTTP_GET, handleDevPairLog);
  server.on("/dev/hot_start", handleDevHotStart);
  server.on("/dev/warm_start", handleDevWarmStart);
  server.on("/dev/cold_start", handleDevColdStart);
  server.on("/dev/save_settings", handleDevSaveSettings);

  // OTA Upload Handler - must be unprotected so browser can POST file
  server.on("/update", HTTP_POST, [](){
     // Success handler
    server.sendHeader("Connection", "close");
    server.send(200, "text/plain", Update.hasError() ? "❌ Update Failed" : "✅ Update Successful. Rebooting...");
    delay(1000);
    ESP.restart();
  }, handleOTAUpdate);

  server.on("/manual.pdf", HTTP_GET, [](){
    File file = SPIFFS.open("/manual.pdf", "r");
    if (!file) {
      server.send(404, "text/plain", "Manual not found");
      return;
    }

    server.streamFile(file, "application/pdf");
  });

  server.on("/set_auto_ota", HTTP_GET, [](){
  String enableStr = server.arg("enable");
  auto_update_enabled = (enableStr == "1");

  // Optional: Save to Preferences
  prefs.begin("settings", false);
  prefs.putBool("auto_ota", auto_update_enabled);
  prefs.end();

  server.send(200, "text/plain", auto_update_enabled ? "Auto OTA Enabled" : "Auto OTA Disabled");
});


  server.on("/reboot", HTTP_GET, [](){ handleProtectedPage(handleRebootGet); });
  server.on("/reboot", HTTP_POST, [](){ handleProtectedPage(handleRebootPost); });
  server.onNotFound([](){
    if (!isAuthenticated) {
      server.sendHeader("Location", "/login");
      server.send(303, "text/plain", "Redirecting to login...");
    } else {
      handleNotFound();
    }
  });
}