ESP32-S3 Setup Notes (Mac + PlatformIO)

⚠️ Power Issue (Critical)
	•	The ESP32-S3 must NOT be powered externally (e.g., battery on extension board) while connected via USB.
	•	Only use USB power during development.
	•	If externally powered → macOS may not detect the device at all.

✅ Device Detection
	•	When connected correctly, the board appears as:

/dev/cu.usbmodemXXXX

⸻

📦 Camera Component Setup (ESP-IDF + PlatformIO)
	•	The ESP-IDF camera driver is NOT included automatically in PlatformIO projects.
	•	You must manually add it as a component.

🔧 Steps
	1.	Create a components directory in the project root:

		components/

	2.	Clone the official ESP32 camera repository inside it:

		git clone https://github.com/espressif/esp32-camera.git components/esp32-camera

	3.	No additional configuration is required.
		•	ESP-IDF automatically detects components in the components/ directory
		•	The build system will include esp_camera.h and related sources

✅ Result
	•	#include "esp_camera.h" works
	•	Camera driver compiles without missing dependency errors

⚠️ Notes
	•	Do NOT rely on PlatformIO libraries for esp_camera when using ESP-IDF
	•	Always use the official esp32-camera component from Espressif

⸻

⚠️ Upload Issue (Boot Mode Required)
	•	The ESP32-S3 does not reliably auto-enter flashing mode.
	•	You must manually enter bootloader (download) mode.

🔧 Enter Boot Mode (Required for flashing)
	1.	Connect board via USB
	2.	Press and hold BOOT
	3.	Press and release RESET (EN)
	4.	Release BOOT

	•	macOS may prompt to allow the device → accept
	•	Board is now ready for flashing

⸻

🔍 Visual Confirmation (LEDs)
	•	Normal mode: RGB LED blinking / changing
	•	Boot mode:
	•	Left LED → Green (steady)
	•	Right LED → Blue (steady, no blinking)

⸻

🚀 Result
	•	After entering boot mode → firmware upload works normally
	•	Without this → Failed to connect to ESP32-S3

⸻

🧠 Summary
	•	No external power during USB connection
	•	Always enter boot mode before flashing (unless auto-reset works later)

⸻

