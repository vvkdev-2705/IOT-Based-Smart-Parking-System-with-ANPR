🚗 ESP32 IoT Smart Parking System

An IoT-based smart parking system using ESP32 that provides real-time parking slot monitoring, automated gate control, and remote access via a web dashboard. The system integrates sensors, display, and computer vision for an efficient and intelligent parking solution.


📌 Features
	•	🚘 Real-time parking slot detection using IR sensors
	•	🔐 Automated entry/exit gate using servo motor
	•	📟 OLED display for on-site slot availability
	•	🌐 Web dashboard for remote monitoring
	•	📷 ESP32-CAM for Automatic Number Plate Recognition (ANPR)
	•	⚡ ESP-NOW protocol for fast, low-power communication
	•	💡 LED indicators for gate status


🧠 System Overview

The system uses an ESP32 DevKit as the main controller to process sensor data and manage operations. IR sensors detect vehicle presence at entry, exit, and parking slots. Based on availability, the servo motor controls the gate.
An OLED display shows real-time slot status locally, while a web dashboard allows remote monitoring. The ESP32-CAM captures vehicle images and performs number plate recognition for security and tracking.

🛠️ Components Used
	•	ESP32 DevKit V1
	•	ESP32-CAM Module
	•	IR Sensors (Entry, Exit, Slot Detection)
	•	Servo Motor (MG90S)
	•	0.96” OLED Display (I2C)
	•	LEDs (Red & Green)
	•	Breadboard & Jumper Wires
	•	5V Power Supply


⚙️ Working Principle
	1.	Vehicle arrives at entry → IR sensor detects presence
	2.	System checks slot availability
	3.	If available → gate opens using servo motor
	4.	ESP32-CAM captures vehicle image (ANPR)
	5.	Slot occupancy is updated using IR sensors
	6.	OLED + Web dashboard display real-time status
	7.	Gate closes after entry


🌐 Web Dashboard
	•	Displays:
	•	Available slots
	•	Occupied slots
	•	Car entry/exit logs
	•	Enables remote monitoring from any device


🔗 Communication
	•	Uses ESP-NOW protocol for fast, connectionless communication between ESP modules
	•	Wi-Fi used for web dashboard access


📊 Applications
	•	Smart Cities
	•	Shopping Malls
	•	Office Parking
	•	Temporary Event Parking Systems


🚀 Future Improvements
	•	Mobile app integration
	•	Payment gateway for automated billing
	•	AI-based parking prediction
	•	Cloud database integration
  
  
👨‍💻 Authors
	•	KVNM Krishnavamsi
	•	Kommi Vishal Venkat Vaibhav
	•	M Karthikeya
