#include <Arduino.h>
#include "esp_camera.h"
#include <WiFi.h>
#include <WebServer.h>

// ====== WIFI CONFIG ======
const char* ssid = "TP-Link_F883";
const char* password = "nyD8ZSx3";

WebServer server(80);

void handleCapture() {
    camera_fb_t *fb = esp_camera_fb_get();

    if (!fb) {
        server.send(500, "text/plain", "Camera capture failed");
        return;
    }

    WiFiClient client = server.client();

    // Proper HTTP response
    client.printf("HTTP/1.1 200 OK\r\n");
    client.printf("Content-Type: image/jpeg\r\n");
    client.printf("Content-Length: %u\r\n", fb->len);
    client.printf("Connection: close\r\n");
    client.printf("\r\n");

    client.write(fb->buf, fb->len);

    esp_camera_fb_return(fb);
}

void handleStream() {
    WiFiClient client = server.client();

    // Send HTTP headers for MJPEG stream
    client.print("HTTP/1.1 200 OK\r\n");
    client.print("Content-Type: multipart/x-mixed-replace; boundary=frame\r\n");
    client.print("Connection: close\r\n\r\n");

    while (client.connected()) {
        camera_fb_t *fb = esp_camera_fb_get();

        if (!fb) {
            Serial.println("Capture failed");
            break;
        }

        client.printf("--frame\r\n");
        client.printf("Content-Type: image/jpeg\r\n");
        client.printf("Content-Length: %u\r\n\r\n", fb->len);

        client.write(fb->buf, fb->len);
        client.print("\r\n");

        esp_camera_fb_return(fb);

        if (!client.connected()) break;

        delay(50); // control frame rate (~20 FPS max theoretical)
    }
}

void setup() {
    Serial.begin(115200);
    delay(2000);

    Serial.println("Starting camera...");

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

    config.frame_size = FRAMESIZE_QQVGA;
    config.jpeg_quality = 30;
    config.fb_count = 2;

    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
    config.sccb_i2c_port = 0;

    esp_err_t err = esp_camera_init(&config);

    if (err != ESP_OK) {
        Serial.printf("Camera init failed: 0x%x\n", err);
        return;
    }

    Serial.println("Camera initialized");

    WiFi.begin(ssid, password);
    Serial.print("Connecting to WiFi");

    while (WiFi.status() != WL_CONNECTED) {
        delay(500);
        Serial.print(".");
    }

    Serial.println();
    Serial.println("WiFi connected");
    Serial.print("IP: ");
    Serial.println(WiFi.localIP());

    server.on("/capture", HTTP_GET, handleCapture);
    server.on("/", HTTP_GET, []() {
        server.send(200, "text/html",
            "<html><body><h1>ESP32 Camera Stream</h1>"
            "<img src='/stream' />"
            "</body></html>");
    });
    server.on("/stream", HTTP_GET, handleStream);
    server.begin();
}

void loop() {
    server.handleClient();
}