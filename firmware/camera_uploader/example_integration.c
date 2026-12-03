/*
 * example_integration.c — 把 camera_uploader 接进现有 ESP32-P4 固件的示例
 *
 * 假设现有固件已经完成：
 *   1. WiFi（STA 模式）连接与重连；
 *   2. UVC 摄像头初始化，能周期性取到 MJPEG/JPEG 帧。
 * 再做三步即可：
 *   (1) WiFi 拿到 IP 后调用 app_start_uploader()；
 *   (2) 摄像头取帧循环里把 JPEG 交给 camera_uploader_submit_frame()；
 *   (3) 需要时用 camera_uploader_get_stats() 打印上传状态。
 *
 * 编译方式见 README.md（把 camera_uploader 目录作为 components/ 下的组件）。
 */
#include <stdio.h>

#include "camera_uploader.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app_cam";

/* ------------------------------------------------------------------ */
/* 1) 启动上传模块（在 WiFi 的 IP_EVENT_STA_GOT_IP 回调里调用，或在联网后调用） */
/* ------------------------------------------------------------------ */
void app_start_uploader(void)
{
    camera_uploader_config_t cfg;
    camera_uploader_default_config(&cfg);

    /* 默认地址来自 menuconfig（Camera uploader -> Photo ingest URL），
     * 也可以在代码里覆盖，例如：
     *   cfg.url = "http://192.168.31.10:500/snapshot";
     *   cfg.interval_ms = 20000;
     */
    esp_err_t err = camera_uploader_init(&cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "camera_uploader_init failed: %s", esp_err_to_name(err));
        return;
    }
    err = camera_uploader_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "camera_uploader_start failed: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "camera uploader started, target=%s", cfg.url);
}

/* ------------------------------------------------------------------ */
/* 2) 取帧并提交（把 uvc_get_jpeg_frame 换成你自己的摄像头取帧 API）  */
/* ------------------------------------------------------------------ */
/*
 * 你的摄像头 API 大致长这样（返回一帧 JPEG，调用方负责释放）：
 *   esp_err_t uvc_get_jpeg_frame(uint8_t **buf, size_t *len, int timeout_ms);
 */
extern esp_err_t uvc_get_jpeg_frame(uint8_t **buf, size_t *len, int timeout_ms);
extern void uvc_release_frame(uint8_t *buf);

void app_uploader_feed_task(void *arg)
{
    (void)arg;
    uint32_t submitted = 0;

    while (1) {
        uint8_t *jpeg = NULL;
        size_t len = 0;

        if (uvc_get_jpeg_frame(&jpeg, &len, 1000) == ESP_OK && jpeg && len > 0) {
            esp_err_t err = camera_uploader_submit_frame(jpeg, len);
            if (err == ESP_OK) {
                submitted++;
                if ((submitted % 20) == 1) {
                    camera_uploader_stats_t st;
                    camera_uploader_get_stats(&st);
                    ESP_LOGI(TAG, "frames=%u ok=%u fail=%u last_http=%d",
                             (unsigned)submitted, (unsigned)st.upload_ok,
                             (unsigned)st.upload_fail, st.last_http_status);
                }
            } else if (err == ESP_ERR_INVALID_SIZE) {
                ESP_LOGW(TAG, "frame too large for uploader: %u bytes", (unsigned)len);
            }
            /* 模块内部已经深拷贝，这里立刻释放摄像头帧 */
            uvc_release_frame(jpeg);
        }
    }
}
