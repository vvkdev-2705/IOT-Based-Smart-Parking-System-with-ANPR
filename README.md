# 🚗 ESP32 IoT Smart Parking System (ANPR + ESP-NOW)

## 📌 Overview
A complete IoT-based smart parking system using ESP32 that enables real-time slot monitoring, automated gate control, and license plate recognition (ANPR). The system integrates multiple ESP32 boards using ESP-NOW and provides a web dashboard for monitoring and logs.

---

## 🏗️ System Architecture

- **ESP32 DevKit (Main Controller)**
  - Handles sensors, gate control, OLED display, and web server


- **ESP32-CAM**
  - Captures vehicle images
  - Sends license plate data via ESP-NOW

- **ESP-NOW**
  - Enables fast, low-latency communication between ESP32 devices

- **Web Server**
  - Displays parking availability and vehicle logs

---

## 🔧 Hardware Requirements

- ESP32 DevKit V1  
- ESP32-CAM (AI Thinker)  
- 6 × IR Sensors  
- MG90S Servo Motor  
- OLED Display (SSD1306, I2C)  
- Red LED + Green LED  
- 5V Stable Power Supply  

---

## 💻 Software Requirements

- Arduino IDE  
- ESP32 Board Package  

### Libraries Used:
- WiFi.h  
- WebServer.h  
- esp_now.h  
- esp_camera.h  
- ESP32Servo  
- Adafruit_GFX  
- Adafruit_SSD1306  

---

## 🔌 Pin Configuration

### 📍 ESP32 DevKit ( Main Controller )

| Component   | GPIO |
|------------|------|
| IR Entry   | 27   |
| IR Exit    | 26   |
| Slot 1     | 32   |
| Slot 2     | 33   |
| Slot 3     | 34   |
| Slot 4     | 35   |
| Servo      | 13   |
| Red LED    | 25   |
| Green LED  | 14   |
| OLED SDA   | 21   |
| OLED SCL   | 22   |

---

## ▶️ Upload Instructions

### 🔹 ESP32 Main Board
- Board: ESP32 Dev Module  
- Upload: `ESP32_main_code.ino`

### 🔹 ESP32-CAM
- Board: AI Thinker ESP32-CAM  
- Use FTDI programmer  
- Upload: `ESP32_CAM_code.ino`

---

## 🚀 Running the System

1. Power both ESP32 boards  
2. Open Serial Monitor (115200 baud rate)  
3. Connect both boards to WiFi (2.4 GHz only)  
4. Note the IP address from serial output  
5. Open browser → Enter IP address  

---

## 🧠 System Working

### 🚗 Entry Flow
- Entry IR detects vehicle  
- System checks available slots  
- If slot available:
  - Gate opens (servo control)  
  - Green LED ON  
  - ESP32-CAM captures image  
  - Plate data sent via ESP-NOW  
  - Stored with timestamp  

---

### 🚙 Exit Flow
- Exit IR detects vehicle  
- Gate opens  
- Slot is marked as free  

---

### 🅿️ Slot Detection
- IR sensors (Active LOW)  
- LOW → Occupied  
- System updates:
  - OLED display  
  - Web dashboard  

---

## 🌐 Web Dashboard

Accessible via ESP32 IP address

### Features:
- Live parking slot availability  
- System logs  
- Plate history (last 5 vehicles)  
- Timestamped entries  

---

## 🔐 ANPR Setup (Plate Recognizer API)

### 🌐 Step 1: Create Account
- Visit: https://platerecognizer.com  
- Sign up for a free account  

---

### 🔑 Step 2: Get API Token
- Go to Dashboard  
- Navigate to API Keys  
- Copy your API token  

---

### ⚙️ Step 3: Add Token in Code
Replace your API key in ESP32-CAM code:

```cpp
const char* api_key = "YOUR_API_KEY";
