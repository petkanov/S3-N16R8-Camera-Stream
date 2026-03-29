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

📏 Camera Frame Size Reference (esp32-camera)

🟢 Very small (ultra fast, lowest latency)
	•	FRAMESIZE_96X96
	•	FRAMESIZE_QQVGA     // 160x120
	•	FRAMESIZE_QCIF      // 176x144
	•	FRAMESIZE_HQVGA     // 240x176
	•	FRAMESIZE_240X240

🟡 Small / balanced
	•	FRAMESIZE_QVGA      // 320x240
	•	FRAMESIZE_CIF       // 400x296
	•	FRAMESIZE_HVGA      // 480x320
	•	FRAMESIZE_VGA       // 640x480

🟠 Medium (quality ↑, latency risk ↑)
	•	FRAMESIZE_SVGA      // 800x600
	•	FRAMESIZE_XGA       // 1024x768
	•	FRAMESIZE_HD        // 1280x720
	•	FRAMESIZE_SXGA      // 1280x1024

🔴 Large (pushing limits)
	•	FRAMESIZE_UXGA      // 1600x1200
	•	FRAMESIZE_FHD       // 1920x1080
	•	FRAMESIZE_P_HD      // 720x1280
	•	FRAMESIZE_P_3MP     // 864x1536
	•	FRAMESIZE_QXGA      // 2048x1536

💡 Notes
	•	Higher resolution = more detail + higher latency risk
	•	Adaptive JPEG + frame dropping helps keep latency under control
	•	Recommended starting points: QVGA → VGA

⸻
