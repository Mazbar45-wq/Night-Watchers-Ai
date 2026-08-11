# 🌙 Night Watchers AI

### Privacy-Preserving Human Presence Detection Using WiFi RSSI

Night Watchers AI is an ESP32-based human presence detection system that uses WiFi signal strength (RSSI) fluctuations instead of cameras to detect human presence and movement.

## 👥 Team

- **Tisha Taunk** — Lead Visionary & Project Head
- **Mohd Azbar** — AI Architect & ML Specialist
- **Yash Shrivastava** — Systems Engineer & IoT Expert

## 🎯 Objective

The system provides privacy-preserving human presence detection by monitoring changes in WiFi RSSI rather than using a camera.

## ⚙️ How It Works

1. ESP32 scans for a target WiFi network.
2. RSSI readings are collected.
3. The system establishes a baseline during calibration.
4. Current RSSI is compared with the baseline.
5. RSSI deviation is used to classify the environment.
6. Data is sent to Firebase Realtime Database.
7. An ESP32-hosted web dashboard displays the system status.

## 🔍 Detection Logic

| RSSI Deviation | Detection |
|---|---|
| ≤ 4 dBm | Secure / No Human |
| 4–8 dBm | Movement Detected |
| > 8 dBm | Human Detected |

The project uses automatic calibration based on 20 readings.

## 🧰 Technologies

- ESP32
- ESP-12E
- Arduino IDE
- C/C++
- WiFi RSSI
- Firebase Realtime Database
- HTML / CSS / JavaScript
- ArduinoJson
- ESP32 WebServer

## ☁️ Firebase

Firebase Realtime Database is used for RSSI values, detection status, confidence, baseline, deviation, alerts, sessions and historical readings.

## 🌐 Web Dashboard

The ESP32 web server provides:

- Live RSSI value
- Signal strength visualization
- Detection status
- Detection confidence
- Baseline and deviation
- Peak and average signal
- Recalibration
- JSON data export
- Firebase connection status

## 📊 Testing Results

| Scenario | Accuracy |
|---|---:|
| No human present | 96% |
| Single person walking | 93% |
| Single person standing still | 85% |
| Multiple persons | 95% |
| Pet movement | 80% |
| Curtain movement | 93% |

The project report gives an overall detection accuracy of approximately **92%**.

## 📈 Performance

- WiFi scan interval: **2 seconds**
- Detection latency: **0.8 seconds**
- Firebase upload: **0.3 seconds**
- Dashboard update: **0.2 seconds**
- Power consumption: **<3W**
- Approximate hardware cost: **under ₹2,500**

## 📁 Repository Structure

```text
Night-Watchers-AI/
├── src/
│   └── Night_Watchers_AI.ino
├── docs/
│   └── Project_Report.pdf
├── images/
├── diagrams/
├── README.md
└── .gitignore
```

## 🔐 Configuration

Before uploading the code to your ESP32, replace the placeholder values in `src/Night_Watchers_AI.ino`:

```cpp
const char* ssid = "YOUR_WIFI_NAME";
const char* password = "YOUR_WIFI_PASSWORD";
const char* targetSSID = "YOUR_TARGET_WIFI";

#define FIREBASE_HOST "YOUR_FIREBASE_DATABASE_URL"
#define FIREBASE_AUTH "YOUR_FIREBASE_TOKEN"
```

**Never commit real WiFi passwords, Firebase tokens, API keys, or other secrets to a public repository.**

## 🔮 Future Scope

- Multiple target tracking
- Machine-learning-based RSSI classification
- Activity recognition
- Email/SMS and push notifications
- Mobile application
- Deep-sleep power optimization
- OLED/buzzer integration
- Multiple ESP32 units for room-level tracking

## 🎓 Academic Project

**Night Watchers AI**  
Computer Science & Engineering  
Shri Shankaracharya Professional University / SSTC, Bhilai


## 📸 Project Gallery

### Hardware Setup
![ESP32 Hardware Setup](images/esp32-hardware-setup.jpg)

### ESP-12E Module
![ESP-12E Module](images/esp12e-module.jpg)

### Live RSSI Dashboard
![Night Watchers AI Dashboard](images/dashboard-rssi.jpg)

### Detection Status & System Statistics
![Detection Dashboard](images/dashboard-detection.jpg)

