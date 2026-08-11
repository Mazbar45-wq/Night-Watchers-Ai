#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <ArduinoJson.h>
#include <Firebase_ESP_Client.h>

// Provide the token generation process info
#include "addons/TokenHelper.h"
#include "addons/RTDBHelper.h"

// ==================== WIFI CONFIGURATION ====================
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";
const char* targetSSID = "YOUR_TARGET_WIFI";

// ==================== FIREBASE CONFIGURATION ====================
// 🔥 YOU MUST REPLACE THESE WITH YOUR FIREBASE PROJECT DETAILS 🔥
// Go to Firebase Console > Realtime Database > Copy the URL
#define FIREBASE_HOST "YOUR_FIREBASE_DATABASE_URL"
#define FIREBASE_AUTH "YOUR_FIREBASE_TOKEN"

WebServer server(80);
const int ledPin = 2;

// Firebase objects
FirebaseData fbdo;
FirebaseAuth auth;
FirebaseConfig config;

unsigned long sendDataPrevMillis = 0;
bool signupOK = false;

// Detection variables
int currentRSSI = 0;
String detection = "Initializing...";
bool targetFound = false;
int baselineRSSI = 0;
int historyCount = 0;
int rssiHistory[20];
bool calibrated = false;
int detectionConfidence = 0;

// Add historical data for graphs
int rssiHistoryGraph[60];
int historyIndex = 0;

// Session tracking for Firebase
unsigned long sessionStartTime = 0;
int detectionCount = 0;
bool lastDetectionState = false;

// ==================== FIREBASE FUNCTIONS ====================

void initFirebase() {
  Serial.println("\n🔥 Initializing Firebase...");
  
  // Assign the database URL
  config.database_url = FIREBASE_HOST;
  
  // ✅ CORRECTED: Use 'legacy_token' for newer library versions
  config.signer.tokens.legacy_token = FIREBASE_AUTH;
  
  Firebase.begin(&config, &auth);
  Firebase.reconnectWiFi(true);
  
  Serial.println("✅ Firebase initialized with Legacy Token!");
}

void sendToFirebase() {
  if (!Firebase.ready()) {
    Serial.println("⚠️ Firebase not ready, skipping upload");
    return;
  }
  
  String basePath = "/night_watcher";
  
  // 1. Send current RSSI value
  if (Firebase.RTDB.setInt(&fbdo, basePath + "/current_rssi", currentRSSI)) {
    Serial.println("✅ RSSI sent to Firebase: " + String(currentRSSI));
  } else {
    Serial.println("❌ Failed to send RSSI: " + fbdo.errorReason());
  }
  
  // 2. Send detection status
  if (Firebase.RTDB.setString(&fbdo, basePath + "/status", detection)) {
    Serial.println("✅ Status sent: " + detection);
  } else {
    Serial.println("❌ Failed to send status: " + fbdo.errorReason());
  }
  
  // 3. Send confidence level
  if (Firebase.RTDB.setInt(&fbdo, basePath + "/confidence", detectionConfidence)) {
    Serial.println("✅ Confidence sent: " + String(detectionConfidence));
  }
  
  // 4. Send baseline RSSI
  if (Firebase.RTDB.setInt(&fbdo, basePath + "/baseline", baselineRSSI)) {
    Serial.println("✅ Baseline sent: " + String(baselineRSSI));
  }
  
  // 5. Send deviation
  int deviation = abs(currentRSSI - baselineRSSI);
  if (Firebase.RTDB.setInt(&fbdo, basePath + "/deviation", deviation)) {
    Serial.println("✅ Deviation sent: " + String(deviation));
  }
  
  // 6. Send target online status
  if (Firebase.RTDB.setBool(&fbdo, basePath + "/target_found", targetFound)) {
    Serial.println("✅ Target status sent: " + String(targetFound ? "Online" : "Offline"));
  }
  
  // 7. Send timestamp
  if (Firebase.RTDB.setFloat(&fbdo, basePath + "/last_update", millis() / 1000.0)) {
    Serial.println("✅ Timestamp sent");
  }
  
  // 8. If human detected, increment detection count and log alert
  if (detection.indexOf("HUMAN") >= 0 && !lastDetectionState) {
    detectionCount++;
    lastDetectionState = true;
    
    // Get and update total detections
    Firebase.RTDB.getInt(&fbdo, basePath + "/total_detections");
    int total = fbdo.intData();
    Firebase.RTDB.setInt(&fbdo, basePath + "/total_detections", total + 1);
    
    // Log alert
    String alertPath = basePath + "/alerts/" + String(millis());
    Firebase.RTDB.setString(&fbdo, alertPath + "/type", "HUMAN_DETECTED");
    Firebase.RTDB.setInt(&fbdo, alertPath + "/rssi", currentRSSI);
    Firebase.RTDB.setInt(&fbdo, alertPath + "/confidence", detectionConfidence);
    Firebase.RTDB.setFloat(&fbdo, alertPath + "/timestamp", millis() / 1000.0);
    
    Serial.println("🚨 Human detection logged to Firebase!");
  } else if (detection.indexOf("HUMAN") < 0) {
    lastDetectionState = false;
  }
  
  // 9. Store RSSI history (array of last 60 values)
  String graphPath = basePath + "/rssi_graph";
  String rssiIndexPath = graphPath + "/index";
  Firebase.RTDB.getInt(&fbdo, rssiIndexPath);
  int idx = fbdo.intData();
  
  Firebase.RTDB.setInt(&fbdo, graphPath + "/values/" + String(idx), currentRSSI);
  Firebase.RTDB.setInt(&fbdo, rssiIndexPath, (idx + 1) % 60);
  
  Serial.println("📤 All data sent to Firebase!");
}

void createNewSession() {
  if (!Firebase.ready()) return;
  
  sessionStartTime = millis();
  detectionCount = 0;
  
  String sessionPath = "/night_watcher/sessions/" + String(millis());
  Firebase.RTDB.setFloat(&fbdo, sessionPath + "/start_time", millis() / 1000.0);
  Firebase.RTDB.setString(&fbdo, sessionPath + "/status", "active");
  
  Serial.println("📊 New session created in Firebase!");
}

// ==================== WEB PAGE ====================
const char webpage[] PROGMEM = R"=====(
<!DOCTYPE html>
<html lang="en">
<head>
    <meta charset="UTF-8">
    <meta name="viewport" content="width=device-width, initial-scale=1.0, user-scalable=no">
    <title>Night Watchers AI | SSTC Bhilai</title>
    <style>
        * {
            margin: 0;
            padding: 0;
            box-sizing: border-box;
        }
        
        body {
            font-family: 'Courier New', 'Segoe UI', monospace;
            background: linear-gradient(135deg, #0a0f2a 0%, #03060c 100%);
            color: #00ffcc;
            min-height: 100vh;
            padding: 20px;
            position: relative;
        }
        
        .container {
            max-width: 900px;
            margin: 0 auto;
            animation: fadeIn 0.8s ease-out;
        }
        
        @keyframes fadeIn {
            from { opacity: 0; transform: translateY(20px); }
            to { opacity: 1; transform: translateY(0); }
        }
        
        .header {
            text-align: center;
            padding: 30px;
            background: rgba(10, 20, 35, 0.7);
            backdrop-filter: blur(10px);
            border-radius: 20px;
            margin-bottom: 20px;
            border: 1px solid rgba(0, 255, 204, 0.3);
        }
        
        .glitch {
            font-size: 2.5em;
            font-weight: bold;
            text-shadow: 0 0 10px #00ffcc, 0 0 20px #00ffcc;
            animation: glitch 3s infinite;
        }
        
        @keyframes glitch {
            0%, 100% { transform: skew(0deg); }
            95% { transform: skew(0deg); }
            96% { transform: skew(5deg); text-shadow: -2px 0 #ff00cc; }
            97% { transform: skew(-3deg); text-shadow: 2px 0 #00ffcc; }
        }
        
        .university {
            font-size: 0.9em;
            margin-top: 10px;
            opacity: 0.8;
        }
        
        .team {
            display: flex;
            justify-content: center;
            gap: 15px;
            margin-top: 20px;
            flex-wrap: wrap;
        }
        
        .member {
            background: rgba(0, 0, 0, 0.6);
            padding: 10px 20px;
            border-radius: 15px;
            border: 1px solid #00ffcc;
            transition: all 0.3s ease;
        }
        
        .member:hover {
            transform: translateY(-5px);
            box-shadow: 0 5px 20px rgba(0, 255, 204, 0.3);
        }
        
        .member-name {
            font-weight: bold;
            font-size: 1.1em;
        }
        
        .member-role {
            font-size: 0.7em;
            opacity: 0.7;
        }
        
        .card {
            background: rgba(10, 20, 35, 0.7);
            backdrop-filter: blur(10px);
            border-radius: 20px;
            padding: 25px;
            margin-bottom: 20px;
            border: 1px solid rgba(0, 255, 204, 0.3);
            transition: all 0.3s ease;
        }
        
        .card:hover {
            transform: translateY(-3px);
            box-shadow: 0 5px 20px rgba(0, 255, 204, 0.1);
        }
        
        .card-title {
            font-size: 1.2em;
            text-align: center;
            margin-bottom: 20px;
            text-transform: uppercase;
            letter-spacing: 2px;
        }
        
        .rssi-value {
            font-size: 4em;
            text-align: center;
            font-weight: bold;
            margin: 20px 0;
            font-family: monospace;
        }
        
        .signal-bar {
            background: rgba(0, 0, 0, 0.5);
            border-radius: 15px;
            height: 40px;
            overflow: hidden;
            margin: 20px 0;
        }
        
        .signal-fill {
            height: 100%;
            background: linear-gradient(90deg, #00ffcc, #00cc99);
            transition: width 0.5s cubic-bezier(0.68, -0.55, 0.265, 1.55);
            display: flex;
            align-items: center;
            justify-content: flex-end;
            padding-right: 15px;
            color: #000;
            font-weight: bold;
        }
        
        .status {
            text-align: center;
            font-size: 1.4em;
            padding: 20px;
            border-radius: 15px;
            margin: 15px 0;
            transition: all 0.3s ease;
        }
        
        .status-human {
            background: linear-gradient(135deg, rgba(255, 68, 68, 0.3), rgba(255, 0, 0, 0.2));
            color: #ff4444;
            animation: pulse 0.8s infinite;
            border: 1px solid #ff4444;
        }
        
        .status-movement {
            background: linear-gradient(135deg, rgba(255, 170, 68, 0.3), rgba(255, 100, 0, 0.2));
            color: #ffaa44;
            animation: movePulse 1s infinite;
        }
        
        @keyframes pulse {
            0%, 100% { transform: scale(1); box-shadow: 0 0 0 0 rgba(255, 68, 68, 0.7); }
            50% { transform: scale(1.02); box-shadow: 0 0 0 10px rgba(255, 68, 68, 0); }
        }
        
        @keyframes movePulse {
            0%, 100% { text-shadow: 0 0 0px #ffaa44; }
            50% { text-shadow: 0 0 10px #ffaa44; }
        }
        
        .stats-grid {
            display: grid;
            grid-template-columns: repeat(2, 1fr);
            gap: 15px;
        }
        
        .stat-item {
            text-align: center;
            padding: 15px;
            background: rgba(0, 0, 0, 0.5);
            border-radius: 15px;
            transition: all 0.3s ease;
        }
        
        .stat-item:hover {
            transform: scale(1.05);
            background: rgba(0, 255, 204, 0.1);
        }
        
        .stat-value {
            font-size: 2em;
            font-weight: bold;
            background: linear-gradient(135deg, #00ffcc, #ff00cc);
            -webkit-background-clip: text;
            -webkit-text-fill-color: transparent;
            background-clip: text;
        }
        
        .stat-label {
            font-size: 0.8em;
            opacity: 0.8;
            margin-top: 5px;
        }
        
        .btn {
            background: linear-gradient(135deg, #00cc99, #00ffcc);
            color: #000;
            border: none;
            padding: 12px 25px;
            border-radius: 30px;
            cursor: pointer;
            font-weight: bold;
            font-size: 1em;
            margin: 5px;
            transition: all 0.3s ease;
        }
        
        .btn:hover {
            transform: scale(1.05);
            box-shadow: 0 5px 20px rgba(0, 255, 204, 0.4);
        }
        
        .btn:active {
            transform: scale(0.95);
        }
        
        .btn-danger {
            background: linear-gradient(135deg, #ff4444, #cc0000);
            color: white;
        }
        
        .footer {
            text-align: center;
            padding: 20px;
            background: rgba(10, 20, 35, 0.7);
            backdrop-filter: blur(10px);
            border-radius: 20px;
            margin-top: 20px;
            font-size: 0.8em;
        }
        
        .fb-status {
            position: fixed;
            bottom: 20px;
            right: 20px;
            background: rgba(0, 0, 0, 0.8);
            padding: 8px 15px;
            border-radius: 20px;
            font-size: 0.7em;
            z-index: 100;
        }
        
        .fb-connected {
            color: #00ffcc;
        }
        
        .fb-disconnected {
            color: #ff4444;
        }
        
        @media (max-width: 768px) {
            .glitch { font-size: 1.5em; }
            .rssi-value { font-size: 2.5em; }
            .stats-grid { grid-template-columns: 1fr; }
            .status { font-size: 1.1em; }
        }
    </style>
</head>
<body>
    <div class="container">
        <div class="header">
            <div class="glitch">
                🔷 NIGHT WATCHERS AI 🔷
            </div>
            <div class="university">
                SHRI SHANKARACHARYA TECHNICAL CAMPUS, BHILAI
            </div>
            <div class="university" style="font-size: 0.7em;">
                Department of Computer Science & Engineering | Project Exhibition 2024
            </div>
            <div class="team">
                <div class="member">
                    <div class="member-name">👩 TISHA TAUNK</div>
                    <div class="member-role">Lead Visionary & Project Head</div>
                </div>
                <div class="member">
                    <div class="member-name">🧠 MOHD AZBAR</div>
                    <div class="member-role">AI Architect & ML Specialist</div>
                </div>
                <div class="member">
                    <div class="member-name">⚡ YASH SHRIVASTAVA</div>
                    <div class="member-role">Systems Engineer & IoT Expert</div>
                </div>
            </div>
        </div>

        <div class="card">
            <div class="card-title">
                📡 SIGNAL STRENGTH ANALYSIS
            </div>
            <div class="rssi-value" id="rssi">-- dBm</div>
            <div class="signal-bar">
                <div id="signalFill" class="signal-fill" style="width: 0%">0%</div>
            </div>
            <div style="text-align: center;">
                Target: <strong>Yash</strong> <span id="targetOnline"></span>
            </div>
        </div>

        <div class="card">
            <div class="card-title">
                👁️ DETECTION STATUS
            </div>
            <div id="status" class="status status-normal">
                <i>Initializing...</i>
            </div>
            <div class="stat-item">
                <div class="stat-value" id="confidence">0%</div>
                <div class="stat-label">Detection Confidence</div>
            </div>
        </div>

        <div class="card">
            <div class="card-title">
                📊 SYSTEM STATISTICS
            </div>
            <div class="stats-grid">
                <div class="stat-item">
                    <div class="stat-value" id="baseline">--</div>
                    <div class="stat-label">Baseline RSSI</div>
                </div>
                <div class="stat-item">
                    <div class="stat-value" id="deviation">--</div>
                    <div class="stat-label">Current Deviation</div>
                </div>
                <div class="stat-item">
                    <div class="stat-value" id="peakRSSI">--</div>
                    <div class="stat-label">Peak Signal</div>
                </div>
                <div class="stat-item">
                    <div class="stat-value" id="avgRSSI">--</div>
                    <div class="stat-label">Average Signal</div>
                </div>
            </div>
        </div>

        <div class="card">
            <div class="card-title">
                🎮 CONTROL PANEL
            </div>
            <div style="text-align: center;">
                <button class="btn" onclick="recalibrate()">
                    🔄 RECALIBRATE SYSTEM
                </button>
                <button class="btn" onclick="exportData()">
                    💾 EXPORT DATA
                </button>
                <button class="btn btn-danger" onclick="resetAlerts()">
                    🔔 RESET ALERTS
                </button>
            </div>
        </div>

        <div class="footer">
            <div id="timestamp">
                Last update: --
            </div>
            <div id="systemMsg">
                Powered by ESP32 | Firebase Realtime Database
            </div>
        </div>
    </div>

    <div class="fb-status">
        🔥 Firebase: <span id="fbStatus" class="fb-connected">Connected</span>
    </div>

    <script>
        let peakRSSI = -100;
        let sumRSSI = 0;
        let readingsCount = 0;
        let lastUpdate = 0;

        async function updateData() {
            try {
                const response = await fetch('/data');
                const data = await response.json();
                
                // Update RSSI
                document.getElementById('rssi').innerHTML = data.rssi + ' dBm';
                
                // Update signal bar
                let percent = (data.rssi + 100) * 2;
                percent = Math.min(100, Math.max(0, percent));
                const signalFill = document.getElementById('signalFill');
                signalFill.style.width = percent + '%';
                signalFill.innerHTML = Math.round(percent) + '%';
                
                // Update stats
                document.getElementById('baseline').innerHTML = data.baseline + ' dBm';
                document.getElementById('deviation').innerHTML = data.deviation;
                document.getElementById('confidence').innerHTML = data.confidence + '%';
                document.getElementById('targetOnline').innerHTML = data.targetFound ? 
                    '✅ Online' : '❌ Offline';
                
                // Update peak and average
                if (data.rssi > peakRSSI) {
                    peakRSSI = data.rssi;
                    document.getElementById('peakRSSI').innerHTML = peakRSSI + ' dBm';
                }
                sumRSSI += data.rssi;
                readingsCount++;
                document.getElementById('avgRSSI').innerHTML = Math.round(sumRSSI / readingsCount) + ' dBm';
                
                // Update status with animations
                const statusDiv = document.getElementById('status');
                if(data.status.includes('HUMAN')) {
                    statusDiv.innerHTML = '🚨 ' + data.status + ' 🚨';
                    statusDiv.className = 'status status-human';
                    
                    // Vibrate if supported
                    if(navigator.vibrate) {
                        navigator.vibrate([200, 100, 200]);
                    }
                } else if(data.status.includes('MOVEMENT')) {
                    statusDiv.innerHTML = '⚠️ ' + data.status;
                    statusDiv.className = 'status status-movement';
                } else {
                    statusDiv.innerHTML = '🟢 ' + data.status;
                    statusDiv.className = 'status';
                }
                
                // Update Firebase status
                const fbStatus = document.getElementById('fbStatus');
                if(data.dbReady) {
                    fbStatus.innerHTML = 'Connected';
                    fbStatus.className = 'fb-connected';
                } else {
                    fbStatus.innerHTML = 'Disconnected';
                    fbStatus.className = 'fb-disconnected';
                }
                
                // Update timestamp
                document.getElementById('timestamp').innerHTML = 'Last update: ' + new Date().toLocaleTimeString();
                lastUpdate = Date.now();
                
            } catch(error) {
                console.error('Error:', error);
                document.getElementById('systemMsg').innerHTML = '⚠️ Error: ' + error.message;
            }
        }

        function recalibrate() {
            if(confirm('⚠️ WARNING: Recalibration will reset baseline readings.\nPlease ensure no movement for 20 seconds during calibration. Continue?')) {
                fetch('/recalibrate', { method: 'POST' })
                    .then(() => {
                        document.getElementById('systemMsg').innerHTML = '🔄 Recalibration started! Please wait 20 seconds...';
                        setTimeout(() => {
                            location.reload();
                        }, 20000);
                    });
            }
        }

        function exportData() {
            const data = {
                timestamp: new Date().toISOString(),
                currentRSSI: document.getElementById('rssi').innerText,
                status: document.getElementById('status').innerText,
                confidence: document.getElementById('confidence').innerText,
                baseline: document.getElementById('baseline').innerText,
                deviation: document.getElementById('deviation').innerText
            };
            
            const dataStr = JSON.stringify(data, null, 2);
            const blob = new Blob([dataStr], {type: 'application/json'});
            const url = URL.createObjectURL(blob);
            const a = document.createElement('a');
            a.href = url;
            a.download = `nightwatcher_data_${Date.now()}.json`;
            a.click();
            URL.revokeObjectURL(url);
        }

        function resetAlerts() {
            document.getElementById('systemMsg').innerHTML = '✅ Alerts reset on dashboard!';
            setTimeout(() => {
                document.getElementById('systemMsg').innerHTML = 'Powered by ESP32 | Firebase Realtime Database';
            }, 3000);
        }

        // Check connection status
        setInterval(() => {
            if (Date.now() - lastUpdate > 5000) {
                document.getElementById('systemMsg').innerHTML = '⚠️ Connection lost! Reconnecting...';
            }
        }, 1000);

        // Start updates
        setInterval(updateData, 1000);
        updateData();
        
        // Console welcome
        console.log('%c Night Watchers AI v3.0 | Firebase Edition', 'color: #00ffcc; font-size: 16px; font-weight: bold;');
        console.log('%c Developed by: Tisha Taunk, Mohd Azbar, Yash Shrivastava', 'color: #ffaa44;');
        console.log('%c SSTC Bhilai - CSE Department', 'color: #00ffcc;');
    </script>
</body>
</html>
)=====";

// ==================== WEB SERVER HANDLERS ====================
void handleRoot() {
  server.send(200, "text/html", webpage);
}

void handleData() {
  StaticJsonDocument<200> doc;
  doc["rssi"] = currentRSSI;
  doc["status"] = detection;
  doc["confidence"] = detectionConfidence;
  doc["deviation"] = abs(currentRSSI - baselineRSSI);
  doc["baseline"] = baselineRSSI;
  doc["targetFound"] = targetFound;
  doc["dbReady"] = Firebase.ready();
  
  String output;
  serializeJson(doc, output);
  server.send(200, "application/json", output);
}

void handleRecalibrate() {
  calibrated = false;
  historyCount = 0;
  detection = "🔄 RECALIBRATING...";
  server.send(200, "text/plain", "Recalibrating...");
}

void handleNotFound() {
  server.send(404, "text/plain", "Not Found");
}

// ==================== SCAN FOR TARGET ====================
void scanForTarget() {
  int n = WiFi.scanNetworks();
  
  if (n == 0) {
    targetFound = false;
    detection = "⚠️ NO NETWORKS FOUND";
    detectionConfidence = 0;
    WiFi.scanDelete();
    return;
  }
  
  targetFound = false;
  
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    int rssi = WiFi.RSSI(i);
    
    if (ssid == targetSSID) {
      currentRSSI = rssi;
      targetFound = true;
      
      // Store for baseline
      rssiHistory[historyCount % 20] = currentRSSI;
      historyCount++;
      
      // Store for graph
      rssiHistoryGraph[historyIndex % 60] = currentRSSI;
      historyIndex++;
      
      // Calibrate after 20 readings
      if (!calibrated && historyCount >= 20) {
        long sum = 0;
        for(int j = 0; j < 20; j++) {
          sum += rssiHistory[j];
        }
        baselineRSSI = sum / 20;
        calibrated = true;
        
        // Create new session in Firebase
        createNewSession();
        
        Serial.printf("✅ Calibration complete! Baseline RSSI: %d dBm\n", baselineRSSI);
      }
      
      // Detection logic
      if (calibrated) {
        int deviation = abs(currentRSSI - baselineRSSI);
        
        if (deviation > 8) {
          detection = "🚨 HUMAN DETECTED!";
          detectionConfidence = min(95, 70 + (deviation - 8) * 2);
        } else if (deviation > 4) {
          detection = "⚠️ MOVEMENT DETECTED";
          detectionConfidence = 50 + (deviation - 4) * 5;
        } else {
          detection = "🟢 SECURE - NO HUMAN";
          detectionConfidence = 10;
        }
      } else {
        detection = "🔄 CALIBRATING... " + String(20 - historyCount) + " left";
        detectionConfidence = 0;
      }
      
      break;
    }
  }
  
  if (!targetFound) {
    detection = "⚠️ TARGET OFFLINE: " + String(targetSSID);
    detectionConfidence = 0;
  }
  
  WiFi.scanDelete();
}

// ==================== SETUP ====================
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n\n");
  Serial.println("╔══════════════════════════════════════════════════╗");
  Serial.println("║     NIGHT WATCHERS AI SYSTEM v3.0               ║");
  Serial.println("║     with Firebase Realtime Database             ║");
  Serial.println("║     SSTC BHILAI - CSE DEPARTMENT                ║");
  Serial.println("╚══════════════════════════════════════════════════╝");
  Serial.println("\n👥 Development Team:");
  Serial.println("   • Tisha Taunk - Lead Visionary");
  Serial.println("   • Mohd Azbar - AI Architect");
  Serial.println("   • Yash Shrivastava - Systems Engineer\n");
  
  // Initialize LED
  pinMode(ledPin, OUTPUT);
  digitalWrite(ledPin, LOW);
  
  // Initialize arrays
  for(int i = 0; i < 20; i++) {
    rssiHistory[i] = -60;
  }
  for(int i = 0; i < 60; i++) {
    rssiHistoryGraph[i] = -60;
  }
  
  // Connect to WiFi
  Serial.printf("📡 Connecting to WiFi: %s\n", ssid);
  WiFi.begin(ssid, password);
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 30) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("✅ WiFi Connected Successfully!");
    Serial.print("📡 ESP32 IP Address: ");
    Serial.println(WiFi.localIP());
    Serial.println("🌐 Open your browser and navigate to:");
    Serial.print("   http://");
    Serial.println(WiFi.localIP());
    
    MDNS.begin("nightwatcher");
    MDNS.addService("http", "tcp", 80);
    Serial.println("✅ MDNS: http://nightwatcher.local");
  } else {
    Serial.println("❌ WiFi Connection Failed!");
  }
  
  // Initialize Firebase
  initFirebase();
  
  // Setup server routes
  server.on("/", handleRoot);
  server.on("/data", handleData);
  server.on("/recalibrate", HTTP_POST, handleRecalibrate);
  server.onNotFound(handleNotFound);
  server.begin();
  
  Serial.println("\n✅ HTTP Server Started");
  Serial.println("══════════════════════════════════════════════════");
  Serial.println("🎯 System Ready! Monitoring for target: " + String(targetSSID));
  Serial.println("══════════════════════════════════════════════════\n");
  
  // Initial scan
  scanForTarget();
}

// ==================== LOOP ====================
void loop() {
  server.handleClient();
  
  static unsigned long lastScan = 0;
  static unsigned long lastHeartbeat = 0;
  static unsigned long lastBlink = 0;
  static unsigned long lastFirebaseSend = 0;
  
  // Scan every 2 seconds
  if (millis() - lastScan >= 2000) {
    lastScan = millis();
    scanForTarget();
    
    // Print status for debugging
    if (targetFound) {
      Serial.printf("📊 RSSI: %d dBm | Deviation: %d | Status: %s | Confidence: %d%%\n", 
                    currentRSSI, abs(currentRSSI - baselineRSSI), 
                    detection.c_str(), detectionConfidence);
    } else {
      Serial.printf("📊 Target '%s' OFFLINE | Status: %s\n", targetSSID, detection.c_str());
    }
  }
  
  // Send data to Firebase every 3 seconds
  if (millis() - lastFirebaseSend >= 3000) {
    lastFirebaseSend = millis();
    sendToFirebase();
  }
  
  // Non-blocking LED heartbeat
  if (millis() - lastHeartbeat >= 2000) {
    lastHeartbeat = millis();
    digitalWrite(ledPin, HIGH);
    lastBlink = millis();
  }
  
  if (millis() - lastBlink >= 100 && digitalRead(ledPin) == HIGH) {
    digitalWrite(ledPin, LOW);
  }
}