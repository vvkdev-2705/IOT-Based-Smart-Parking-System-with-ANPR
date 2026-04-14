🚗 ESP32 IoT Smart Parking System (with ANPR & ESP-NOW)

A complete smart parking solution using ESP32, featuring real-time slot monitoring, automated gate control, web dashboard, and license plate recognition using ESP32-CAM.

----

📦  System Architecture
	•	ESP32 DevKit (Main Controller)
	•	Handles sensors, gate, OLED, web server
	•	ESP32-CAM
	•	Captures vehicle image
	•	Sends plate data via ESP-NOW
	•	ESP-NOW
	•	Fast communication between boards
	•	Web Server
	•	Displays parking status and logs

----

🔧  Hardware Requirements
	•	ESP32 DevKit V1
	•	ESP32-CAM (AI Thinker)
	•	6× IR Sensors
	•	MG90S Servo Motor
	•	OLED Display (SSD1306, I2C)
	•	2 LEDs (Red + Green)
	•	5V Stable Power Supply

----

💻  Software Requirements
	•	Arduino IDE
	•	ESP32 Board Package
	•	Libraries:
	•	WiFi.h
	•	WebServer.h
	•	esp_now.h
	•	esp_camera.h
	•	ESP32Servo
	•	Adafruit_GFX
	•	Adafruit_SSD1306
----

🔌  Pin Configuration (FROM CODE)

📍 ESP32 DevKit (Main)
---------------+---------------
Component      |       GPIO
---------------+---------------
IR Entry      			27
IR Exit					26
Slot 1					32
Slot 2					33
Slot 3					34
Slot 4					35
Servo					13
Red LED					25
Green LED				14
OLED SDA				21
OLED SCL				22

----
▶️  Upload Instructions

🔹 ESP32 Main Board
	•	Board: ESP32 Dev Module
	•	Upload: ESP32_main_code.ino

🔹 ESP32-CAM
	•	Board: AI Thinker ESP32-CAM
	•	Use FTDI programmer
	•	Upload: ESP32_CAM_code.ino

🚀  Running the System
	1.	Power both ESP32 boards
	2.	Open Serial Monitor Main ESP(115200)
	3.	Main ESP and ESP CAM connects to WiFi (2.4Ghz only)
	4.	IP address will be printed
	5.	Open browser → enter IP
----

🧠 8. How It Works (ACTUAL LOGIC)

🚗 Entry Flow
	•	Entry IR detects car
	•	System checks available slots
	•	If available:
	•	Gate opens (servo → 0°)
	•	Green LED ON
	•	ESP32-CAM captures image
	•	Plate sent via ESP-NOW
	•	Stored with timestamp
-----

🚙 Exit Flow
	•	Exit IR detects vehicle
	•	Gate opens
	•	Slot freed
-----

🅿️ Slot Detection
	•	IR sensors (active LOW)
	•	LOW = occupied
	•	System continuously updates:
	•	OLED display
	•	Web dashboard

-----

🌐 Web Dashboard
Access via ESP32 IP
Features:
	•	Live slot count
	•	System logs
	•	Plate history (last 5 vehicles)
	•	Timestamped entries
	
-----

🔐  Setting Up Plate Recognizer API (ANPR)

Your ESP32-CAM uses Plate Recognizer API to detect vehicle number plates. Follow these steps to get your API token.

🌐 Step 1: Create Account
	1.	Go to 👉 https://platerecognizer.com
	2.	Click Sign Up
	3.	Create a free account


🔑 Step 2: Get API Token
	1.	After login, go to Dashboard
	2.	Navigate to API Keys / Token section
	3.	Copy your API token


⚙️ Step 3: Add Token in Code

	
