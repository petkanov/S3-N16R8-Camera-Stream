#include <Arduino.h>
#include "esp_camera.h"

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println("Starting camera...");

    if (!psramFound()) {
        Serial.println("PSRAM NOT FOUND");
    } else {
        Serial.println("PSRAM OK");
        Serial.printf("PSRAM size: %u bytes\n", ESP.getPsramSize());
        Serial.printf("Free PSRAM: %u bytes\n", ESP.getFreePsram());
    }

    camera_config_t config = {};

    config.ledc_channel = LEDC_CHANNEL_0;
    config.ledc_timer = LEDC_TIMER_0;

    config.pin_d0 = 11;
    config.pin_d1 = 9;
    config.pin_d2 = 8;
    config.pin_d3 = 10;
    config.pin_d4 = 12;
    config.pin_d5 = 18;
    config.pin_d6 = 17;
    config.pin_d7 = 16;

    config.pin_xclk = 15;
    config.pin_pclk = 13;
    config.pin_vsync = 6;
    config.pin_href = 7;

    config.pin_sccb_sda = 4;
    config.pin_sccb_scl = 5;

    config.pin_pwdn = -1;
    config.pin_reset = -1;

    config.xclk_freq_hz = 20000000;
    config.pixel_format = PIXFORMAT_JPEG;

    config.frame_size = FRAMESIZE_SVGA; //FRAMESIZE_UXGA(1600x1200) FRAMESIZE_XGA(1024x768) FRAMESIZE_SVGA(800x600) FRAMESIZE_VGA; FRAMESIZE_QVGA; FRAMESIZE_QQVGA;  smaller
    config.jpeg_quality = 10;            // lower quality value = more memory
    config.fb_count = 1;                // Use more frame buffers (optional but powerful) - smoother capture, but more PSRAM usage. Double buffering (important for streaming later)

    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    config.sccb_i2c_port = 0;

    esp_err_t err = esp_camera_init(&config);

    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x\n", err);
        return;
    }

    Serial.println("Camera initialized");

    camera_fb_t *fb = esp_camera_fb_get();

    if (!fb) {
        Serial.println("Capture failed");
        return;
    }

    Serial.printf("Captured image: %d bytes\n", fb->len);

    esp_camera_fb_return(fb);
}

void loop() {
    delay(5000);
}