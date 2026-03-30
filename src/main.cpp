#include <stdio.h>
#include <string.h>

#include "esp_camera.h"
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "mdns.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "freertos/task.h"
#include "nvs_flash.h"

static const char *WIFI_SSID = "TP-Link_F883";
static const char *WIFI_PASSWORD = "nyD8ZSx3";

static const char *TAG = "cam_app";
static EventGroupHandle_t wifi_event_group = NULL;
static constexpr EventBits_t WIFI_CONNECTED_BIT = BIT0;

static httpd_handle_t camera_httpd = NULL;
static sensor_t *g_sensor = NULL;
static int current_jpeg_quality = 30;
static int stable_small_frame_count = 0;

static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=frame";
static const char *STREAM_BOUNDARY = "\r\n--frame\r\n";
static const char *STREAM_PART = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

static void log_psram_info() {
    const size_t total_psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    const size_t free_psram = heap_caps_get_free_size(MALLOC_CAP_SPIRAM);

    if (total_psram == 0) {
        ESP_LOGW(TAG, "PSRAM NOT FOUND or not enabled");
        return;
    }

    ESP_LOGI(TAG, "PSRAM OK");
    ESP_LOGI(TAG, "PSRAM total: %u bytes", static_cast<unsigned>(total_psram));
    ESP_LOGI(TAG, "PSRAM free: %u bytes", static_cast<unsigned>(free_psram));
}

static esp_err_t index_handler(httpd_req_t *req) {
    static const char INDEX_HTML[] = R"rawliteral(
<!DOCTYPE html>
<html>
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width, initial-scale=1">
  <title>ESP32-S3 Camera</title>
  <style>
    body { font-family: Arial, sans-serif; margin: 16px; background: #111; color: #eee; }
    h1 { font-size: 20px; margin-bottom: 12px; }
    .wrap { display: flex; flex-direction: column; gap: 12px; }
    img { max-width: 100%; height: auto; border: 1px solid #333; }
    a { color: #7db7ff; }
  </style>
</head>
<body>
  <div class="wrap">
    <h1>ESP32-S3 Camera Stream</h1>
    <img src="/stream" alt="ESP32 camera stream">
    <div><a href="/capture" target="_blank">Open single capture</a></div>
  </div>
</body>
</html>
)rawliteral";

    httpd_resp_set_type(req, "text/html");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t capture_handler(httpd_req_t *req) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        ESP_LOGE(TAG, "Capture failed");
        return httpd_resp_send_500(req);
    }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=capture.jpg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");

    const esp_err_t res = httpd_resp_send(req, reinterpret_cast<const char *>(fb->buf), fb->len);
    esp_camera_fb_return(fb);
    return res;
}

static esp_err_t stream_handler(httpd_req_t *req) {
    esp_err_t res = httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    if (res != ESP_OK) {
        return res;
    }

    httpd_resp_set_hdr(req, "Cache-Control", "no-store, no-cache, must-revalidate, max-age=0");
    httpd_resp_set_hdr(req, "Pragma", "no-cache");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    char part_buf[64];

    while (true) {
        camera_fb_t *fb = NULL;

        // --- Frame dropping: always take the latest frame ---
        // Drain older frames so we don't accumulate latency
        for (int i = 0; i < 2; i++) {
            camera_fb_t *tmp = esp_camera_fb_get();
            if (!tmp) break;
            if (fb) {
                esp_camera_fb_return(fb);
            }
            fb = tmp;
        }

        if (!fb) {
            ESP_LOGE(TAG, "Stream capture failed");
            return ESP_FAIL;
        }

        // --- Aggressive adaptive JPEG quality ---
        // Keep frame size in a much tighter band to reduce latency spikes.
        const int target_size = 12000;   // aim around 12 KB
        const int low_band    = 9000;    // allow a little headroom below target
        const int high_band   = 15000;   // clamp hard above this to avoid lag spikes
        const int min_quality = 8;      // better image, larger frames
        const int max_quality = 50;      // worse image, smaller frames

        if (g_sensor) {
            const int frame_size = (int)fb->len;
            int step = 0;

            // React aggressively when frames get too large.
            if (frame_size > 30000) {
                step = 8;
                stable_small_frame_count = 0;
            } else if (frame_size > 22000) {
                step = 6;
                stable_small_frame_count = 0;
            } else if (frame_size > high_band) {
                step = 4;
                stable_small_frame_count = 0;
            } else if (frame_size < 5000) {
                stable_small_frame_count++;
                if (stable_small_frame_count >= 4) {
                    step = -3;
                    stable_small_frame_count = 0;
                }
            } else if (frame_size < low_band) {
                stable_small_frame_count++;
                if (stable_small_frame_count >= 6) {
                    step = -1;
                    stable_small_frame_count = 0;
                }
            } else {
                stable_small_frame_count = 0;
            }

            if (step != 0) {
                current_jpeg_quality += step;

                if (current_jpeg_quality < min_quality) current_jpeg_quality = min_quality;
                if (current_jpeg_quality > max_quality) current_jpeg_quality = max_quality;

                g_sensor->set_quality(g_sensor, current_jpeg_quality);
                ESP_LOGI(TAG, "Adaptive: q=%d, size=%u, step=%d", current_jpeg_quality, (unsigned)fb->len, step);
            }
        }

        const size_t header_len = snprintf(part_buf, sizeof(part_buf), STREAM_PART, fb->len);

        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY, strlen(STREAM_BOUNDARY));
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, part_buf, header_len);
        }
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, reinterpret_cast<const char *>(fb->buf), fb->len);
        }
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, "\r\n", 2);
        }

        esp_camera_fb_return(fb);

        if (res != ESP_OK) {
            ESP_LOGW(TAG, "Stream client disconnected or send failed: %s", esp_err_to_name(res));
            break;
        }

        vTaskDelay(pdMS_TO_TICKS(1));
    }

    return res;
}

static void start_camera_server() {
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.server_port = 80;
    config.ctrl_port = 32768;
    config.max_uri_handlers = 8;
    config.stack_size = 8192;

    httpd_uri_t index_uri = {
        .uri = "/",
        .method = HTTP_GET,
        .handler = index_handler,
        .user_ctx = NULL,
    };

    httpd_uri_t capture_uri = {
        .uri = "/capture",
        .method = HTTP_GET,
        .handler = capture_handler,
        .user_ctx = NULL,
    };

    httpd_uri_t stream_uri = {
        .uri = "/stream",
        .method = HTTP_GET,
        .handler = stream_handler,
        .user_ctx = NULL,
    };

    if (httpd_start(&camera_httpd, &config) == ESP_OK) {
        httpd_register_uri_handler(camera_httpd, &index_uri);
        httpd_register_uri_handler(camera_httpd, &capture_uri);
        httpd_register_uri_handler(camera_httpd, &stream_uri);
        ESP_LOGI(TAG, "Camera HTTP server started");
    } else {
        ESP_LOGE(TAG, "Failed to start camera HTTP server");
    }
}

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id, void *event_data) {
    (void)arg;

    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
        ESP_LOGI(TAG, "Wi-Fi station started, connecting...");
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        xEventGroupClearBits(wifi_event_group, WIFI_CONNECTED_BIT);
        esp_wifi_connect();
        ESP_LOGW(TAG, "Wi-Fi disconnected, retrying...");
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = static_cast<ip_event_got_ip_t *>(event_data);
        ESP_LOGI(TAG, "Wi-Fi connected, IP: " IPSTR, IP2STR(&event->ip_info.ip));
        xEventGroupSetBits(wifi_event_group, WIFI_CONNECTED_BIT);
    }
}

static esp_err_t init_wifi() {
    wifi_event_group = xEventGroupCreate();
    if (wifi_event_group == NULL) {
        ESP_LOGE(TAG, "Failed to create Wi-Fi event group");
        return ESP_FAIL;
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    esp_event_handler_instance_t wifi_handler_instance;
    esp_event_handler_instance_t ip_handler_instance;

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, &wifi_handler_instance));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, &ip_handler_instance));

    wifi_config_t wifi_config = {};
    strncpy(reinterpret_cast<char *>(wifi_config.sta.ssid), WIFI_SSID, sizeof(wifi_config.sta.ssid) - 1);
    strncpy(reinterpret_cast<char *>(wifi_config.sta.password), WIFI_PASSWORD, sizeof(wifi_config.sta.password) - 1);
    wifi_config.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;
    wifi_config.sta.pmf_cfg.capable = true;
    wifi_config.sta.pmf_cfg.required = false;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_config));
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));
    ESP_ERROR_CHECK(esp_wifi_start());

    return ESP_OK;
}

static esp_err_t init_mdns() {
    esp_err_t err = mdns_init();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "mDNS init failed: %s", esp_err_to_name(err));
        return err;
    }

    // Set hostname to "camera" so device is reachable at camera.local
    mdns_hostname_set("camera");
    mdns_instance_name_set("ESP32-S3 Camera");

    // Advertise HTTP service
    mdns_service_add(NULL, "_http", "_tcp", 80, NULL, 0);

    ESP_LOGI(TAG, "mDNS initialized: http://camera.local");
    return ESP_OK;
}

static esp_err_t init_camera() {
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

    // Conservative baseline for streaming. Increase later after ESP-IDF path is confirmed stable.
    config.frame_size = FRAMESIZE_VGA;
    config.jpeg_quality = current_jpeg_quality;
    config.fb_count = 3;
    config.fb_location = CAMERA_FB_IN_PSRAM;
    config.grab_mode = CAMERA_GRAB_LATEST;
    config.sccb_i2c_port = 0;

    const esp_err_t err = esp_camera_init(&config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Camera init failed: %s", esp_err_to_name(err));
        return err;
    }

    sensor_t *s = esp_camera_sensor_get();
    g_sensor = s;
    if (s != NULL) {
        s->set_vflip(s, 1);

        // Color / white balance controls exposed by esp32-camera sensor.h
        s->set_whitebal(s, 1);
        s->set_awb_gain(s, 1);
        s->set_wb_mode(s, 0); // auto

        // Exposure / gain controls exposed by esp32-camera sensor.h
        s->set_exposure_ctrl(s, 1);
        s->set_aec2(s, 1);
        s->set_ae_level(s, 2);          // brighter exposure (-2..2)
        s->set_gain_ctrl(s, 2);
        s->set_agc_gain(s, 8);         // boost gain (more brightness, slight noise risk)
        s->set_gainceiling(s, GAINCEILING_8X); // or _16X to allow higher amplification

        // Image cleanup / color stability controls exposed by esp32-camera sensor.h
        s->set_bpc(s, 1);
        s->set_wpc(s, 1);
        s->set_raw_gma(s, 1);
        s->set_lenc(s, 1);
        s->set_denoise(s, 1);
        s->set_sharpness(s, 0);

        // Basic image tuning
        s->set_brightness(s, 2);       // keep image bright, but avoid blowing out details
        s->set_contrast(s, 1);         // slightly softer contrast helps compression stability
        s->set_saturation(s, 1);
        s->set_special_effect(s, 0);
    }

    ESP_LOGI(TAG, "Camera initialized");
    return ESP_OK;
}

extern "C" void app_main(void) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_LOGI(TAG, "Starting camera application...");
    log_psram_info();

    ESP_ERROR_CHECK(init_camera());
    ESP_ERROR_CHECK(init_wifi());

    const EventBits_t bits = xEventGroupWaitBits(
        wifi_event_group,
        WIFI_CONNECTED_BIT,
        pdFALSE,
        pdFALSE,
        pdMS_TO_TICKS(15000));

    if ((bits & WIFI_CONNECTED_BIT) == 0) {
        ESP_LOGE(TAG, "Wi-Fi connection timed out");
        return;
    }

    ESP_ERROR_CHECK(init_mdns());
    start_camera_server();
    ESP_LOGI(TAG, "Open / for stream or /capture for still image");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}