


# Components Directory

This directory is used by **ESP-IDF (Espressif IoT Development Framework)** as a place to store project-level components.

Any library placed inside `components/` is automatically discovered and compiled by the ESP-IDF build system. PlatformIO (when using the ESP-IDF framework) respects this behavior and includes these components without any additional configuration.

In simple terms:
- `components/` = local, explicit dependencies
- No need for `lib_deps` or external package managers
- Full control over versions and source code

---

# Camera (esp32-camera)

The ESP32 camera driver is **not included by default** in ESP-IDF projects.
To use `esp_camera.h`, the official camera component must be added manually.

## Setup

Clone the official repository into this directory:

```bash
git clone https://github.com/espressif/esp32-camera.git components/esp32-camera
```

## Why this works

ESP-IDF automatically scans the `components/` directory and registers each folder as a buildable component. Once the `esp32-camera` repository is placed here:

- Headers like `esp_camera.h` become available
- Source files are compiled and linked into the project
- No additional configuration is required in PlatformIO

## Notes

- This approach is preferred over PlatformIO libraries when using ESP-IDF
- For reproducible builds, consider pinning the repository to a specific commit or using a git submodule

---

Quick reminder: if camera compilation fails, check that this repository exists in `components/`.