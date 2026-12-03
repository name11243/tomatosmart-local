/*
 * camera_uploader.c — ESP32 (P4) 端 JPEG 定时上传模块实现
 *
 * 依赖 ESP-IDF 自带组件：freertos / esp_http_client / esp_timer / heap。
 * 不依赖 WiFi 组件本身，只要调用前已经联网即可。
 */
#include "camera_uploader.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "cam_upload";

/* ---- menuconfig 默认值（没有启用 Kconfig 时用头文件默认值） ---- */
#ifndef CONFIG_CAMERA_UPLOADER_URL
#define CONFIG_CAMERA_UPLOADER_URL CAMERA_UPLOADER_DEFAULT_URL
#endif
#ifndef CONFIG_CAMERA_UPLOADER_INTERVAL_MS
#define CONFIG_CAMERA_UPLOADER_INTERVAL_MS CAMERA_UPLOADER_DEFAULT_INTERVAL_MS
#endif
#ifndef CONFIG_CAMERA_UPLOADER_TIMEOUT_MS
#define CONFIG_CAMERA_UPLOADER_TIMEOUT_MS CAMERA_UPLOADER_DEFAULT_TIMEOUT_MS
#endif
#ifndef CONFIG_CAMERA_UPLOADER_MAX_FRAME_BYTES
#define CONFIG_CAMERA_UPLOADER_MAX_FRAME_BYTES CAMERA_UPLOADER_DEFAULT_MAX_FRAME_BYTES
#endif
#ifndef CONFIG_CAMERA_UPLOADER_STACK_SIZE
#define CONFIG_CAMERA_UPLOADER_STACK_SIZE 6144
#endif
#ifndef CONFIG_CAMERA_UPLOADER_TASK_PRIORITY
#define CONFIG_CAMERA_UPLOADER_TASK_PRIORITY 5
#endif
#ifndef CONFIG_CAMERA_UPLOADER_USE_PSRAM
#define CONFIG_CAMERA_UPLOADER_USE_PSRAM 1
#endif

#define CAM_UPLOADER_URL_MAX 192

typedef struct {
    char url[CAM_UPLOADER_URL_MAX];
    uint32_t interval_ms;
    uint32_t timeout_ms;
    size_t max_frame_bytes;

    SemaphoreHandle_t lock;      /* 保护 pending 缓冲与统计 */
    SemaphoreHandle_t wake;      /* 有新帧时通知上传任务 */

    uint8_t *pending;            /* 最新一帧（深拷贝） */
    size_t pending_len;
    size_t pending_cap;
    uint8_t *working;            /* 正在上传的帧 */
    size_t working_cap;

    bool initialized;
    volatile bool started;       /* 供上传任务轮询 stop 标志 */
    TaskHandle_t task;

    camera_uploader_stats_t stats;
} uploader_state_t;

static uploader_state_t s;

static uint8_t *frame_alloc(size_t size)
{
#if CONFIG_CAMERA_UPLOADER_USE_PSRAM
    uint8_t *p = heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (p) {
        return p;
    }
#endif
    return heap_caps_malloc(size, MALLOC_CAP_8BIT);
}

static void frame_free(uint8_t *p)
{
    if (p) {
        heap_caps_free(p);
    }
}

void camera_uploader_default_config(camera_uploader_config_t *cfg)
{
    if (!cfg) {
        return;
    }
    memset(cfg, 0, sizeof(*cfg));
    cfg->url = CONFIG_CAMERA_UPLOADER_URL;
    cfg->interval_ms = (uint32_t)CONFIG_CAMERA_UPLOADER_INTERVAL_MS;
    cfg->timeout_ms = (uint32_t)CONFIG_CAMERA_UPLOADER_TIMEOUT_MS;
    cfg->max_frame_bytes = (size_t)CONFIG_CAMERA_UPLOADER_MAX_FRAME_BYTES;
    cfg->task_stack_size = (uint32_t)CONFIG_CAMERA_UPLOADER_STACK_SIZE;
    cfg->task_priority = (unsigned)CONFIG_CAMERA_UPLOADER_TASK_PRIORITY;
}

esp_err_t camera_uploader_init(const camera_uploader_config_t *cfg)
{
    if (s.initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!cfg || !cfg->url || cfg->url[0] == '\0') {
        return ESP_ERR_INVALID_ARG;
    }

    memset(&s, 0, sizeof(s));
    snprintf(s.url, sizeof(s.url), "%s", cfg->url);
    s.interval_ms = cfg->interval_ms ? cfg->interval_ms : CONFIG_CAMERA_UPLOADER_INTERVAL_MS;
    s.timeout_ms = cfg->timeout_ms ? cfg->timeout_ms : CONFIG_CAMERA_UPLOADER_TIMEOUT_MS;
    s.max_frame_bytes = cfg->max_frame_bytes ? cfg->max_frame_bytes : CONFIG_CAMERA_UPLOADER_MAX_FRAME_BYTES;

    s.lock = xSemaphoreCreateMutex();
    s.wake = xSemaphoreCreateBinary();
    if (!s.lock || !s.wake) {
        if (s.lock) {
            vSemaphoreDelete(s.lock);
        }
        if (s.wake) {
            vSemaphoreDelete(s.wake);
        }
        memset(&s, 0, sizeof(s));
        return ESP_ERR_NO_MEM;
    }

    s.initialized = true;
    ESP_LOGI(TAG, "init: target=%s interval=%ums max_frame=%u",
             s.url, (unsigned)s.interval_ms, (unsigned)s.max_frame_bytes);
    return ESP_OK;
}

/* POST 一帧原始 JPEG 到接收服务。返回 ESP_OK 且 http_status 在 2xx 视为成功。 */
static esp_err_t post_jpeg(const uint8_t *data, size_t len, int *http_status)
{
    esp_http_client_config_t cfg = {
        .url = s.url,
        .method = HTTP_METHOD_POST,
        .timeout_ms = (int)s.timeout_ms,
        .buffer_size = 4096,
        .buffer_size_tx = 4096,
        .keep_alive_enable = false,
        .disable_auto_redirect = true,
    };

    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (!client) {
        return ESP_ERR_NO_MEM;
    }

    esp_http_client_set_header(client, "Content-Type", "image/jpeg");
    esp_http_client_set_header(client, "Connection", "close");
    esp_http_client_set_header(client, "X-Camera-Sender", "esp32p4");

    esp_err_t err = esp_http_client_open(client, (int)len);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "open failed: %s", esp_err_to_name(err));
        esp_http_client_cleanup(client);
        return err;
    }

    size_t written = 0;
    while (written < len) {
        int ret = esp_http_client_write(client, (const char *)data + written, (int)(len - written));
        if (ret <= 0) {
            ESP_LOGW(TAG, "write failed after %u/%u bytes", (unsigned)written, (unsigned)len);
            err = ESP_FAIL;
            break;
        }
        written += (size_t)ret;
    }

    if (err == ESP_OK) {
        /* fetch_headers 会读完响应头；随后 status_code 才有效。 */
        (void)esp_http_client_fetch_headers(client);
        *http_status = esp_http_client_get_status_code(client);

        char body[192];
        int read = esp_http_client_read(client, body, sizeof(body) - 1);
        if (read > 0) {
            body[read] = '\0';
            ESP_LOGD(TAG, "response(%d): %s", *http_status, body);
        }
        if (*http_status < 200 || *http_status >= 300) {
            ESP_LOGW(TAG, "server rejected frame: HTTP %d", *http_status);
            err = ESP_FAIL;
        }
    }

    esp_http_client_close(client);
    esp_http_client_cleanup(client);
    return err;
}

/* 取最新 pending 帧并上传；返回 ESP_OK 表示 HTTP 2xx。 */
static esp_err_t upload_latest(void)
{
    size_t len = 0;

    if (xSemaphoreTake(s.lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }
    if (s.pending_len == 0) {
        xSemaphoreGive(s.lock);
        return ESP_ERR_INVALID_STATE;
    }
    if (s.working_cap < s.pending_len) {
        uint8_t *nb = frame_alloc(s.pending_len);
        if (!nb) {
            xSemaphoreGive(s.lock);
            ESP_LOGW(TAG, "no memory for working buffer (%u bytes)", (unsigned)s.pending_len);
            return ESP_ERR_NO_MEM;
        }
        frame_free(s.working);
        s.working = nb;
        s.working_cap = s.pending_len;
    }
    memcpy(s.working, s.pending, s.pending_len);
    len = s.pending_len;
    s.pending_len = 0; /* 上传这一帧期间，新帧会重新填 pending */
    xSemaphoreGive(s.lock);

    s.stats.last_frame_bytes = len;
    int64_t t0 = esp_timer_get_time();
    s.stats.last_try_us = t0;

    int status = 0;
    esp_err_t err = post_jpeg(s.working, len, &status);
    int64_t elapsed_us = esp_timer_get_time() - t0;

    if (xSemaphoreTake(s.lock, pdMS_TO_TICKS(200)) == pdTRUE) {
        s.stats.last_http_status = status;
        if (err == ESP_OK) {
            s.stats.upload_ok++;
            s.stats.last_ok_us = esp_timer_get_time();
        } else {
            s.stats.upload_fail++;
        }
        xSemaphoreGive(s.lock);
    }

    if (err == ESP_OK) {
        ESP_LOGI(TAG, "uploaded %u bytes (HTTP %d, %.1f ms)", (unsigned)len, status,
                 (double)elapsed_us / 1000.0);
    } else {
        ESP_LOGW(TAG, "upload failed: err=%s http=%d bytes=%u", esp_err_to_name(err), status, (unsigned)len);
    }
    return err;
}

static void uploader_task(void *arg)
{
    (void)arg;
    int64_t last_try_us = 0;
    const int64_t interval_us = (int64_t)s.interval_ms * 1000;

    ESP_LOGI(TAG, "task started (url=%s interval=%ums)", s.url, (unsigned)s.interval_ms);

    while (s.started) {
        /* 有新帧或被 stop() 唤醒；1 秒超时用于检查 started 标志。 */
        (void)xSemaphoreTake(s.wake, pdMS_TO_TICKS(1000));

        int64_t now = esp_timer_get_time();
        if (last_try_us != 0 && now - last_try_us < interval_us) {
            continue; /* 距上次尝试太近，等待下一帧再判断 */
        }
        last_try_us = now;
        (void)upload_latest(); /* 失败也不阻塞，下个间隔再试 */
    }

    ESP_LOGI(TAG, "task exit");
    s.task = NULL;
    vTaskDelete(NULL);
}

esp_err_t camera_uploader_start(void)
{
    if (!s.initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (s.started) {
        return ESP_OK;
    }
    s.started = true;
    BaseType_t ok = xTaskCreate(uploader_task, "cam_upload", CONFIG_CAMERA_UPLOADER_STACK_SIZE, NULL,
                                CONFIG_CAMERA_UPLOADER_TASK_PRIORITY, &s.task);
    if (ok != pdPASS) {
        s.started = false;
        s.task = NULL;
        return ESP_ERR_NO_MEM;
    }
    return ESP_OK;
}

void camera_uploader_stop(void)
{
    if (!s.initialized) {
        return;
    }
    if (s.started) {
        s.started = false;
        (void)xSemaphoreGive(s.wake);
        /* 等任务自己退出（最多约 1.5 秒），超时则强制删除。 */
        for (int i = 0; i < 15 && s.task; i++) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
        if (s.task) {
            vTaskDelete(s.task);
            s.task = NULL;
        }
    }
}

esp_err_t camera_uploader_submit_frame(const void *jpeg, size_t len)
{
    if (!s.initialized) {
        return ESP_ERR_INVALID_STATE;
    }
    if (!jpeg || len == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    if (len > s.max_frame_bytes) {
        ESP_LOGW(TAG, "frame too large, dropped: %u > %u", (unsigned)len, (unsigned)s.max_frame_bytes);
        return ESP_ERR_INVALID_SIZE;
    }

    if (xSemaphoreTake(s.lock, pdMS_TO_TICKS(100)) != pdTRUE) {
        return ESP_ERR_TIMEOUT;
    }

    if (len > s.pending_cap) {
        uint8_t *nb = frame_alloc(len);
        if (!nb) {
            xSemaphoreGive(s.lock);
            ESP_LOGW(TAG, "no memory for pending frame (%u bytes)", (unsigned)len);
            return ESP_ERR_NO_MEM;
        }
        frame_free(s.pending);
        s.pending = nb;
        s.pending_cap = len;
    }
    memcpy(s.pending, jpeg, len);
    s.pending_len = len;
    xSemaphoreGive(s.lock);

    (void)xSemaphoreGive(s.wake);
    return ESP_OK;
}

void camera_uploader_get_stats(camera_uploader_stats_t *out)
{
    if (!out) {
        return;
    }
    if (s.initialized && xSemaphoreTake(s.lock, pdMS_TO_TICKS(100)) == pdTRUE) {
        *out = s.stats;
        out->last_frame_bytes = s.stats.last_frame_bytes;
        xSemaphoreGive(s.lock);
    } else {
        memset(out, 0, sizeof(*out));
    }
}

bool camera_uploader_running(void)
{
    return s.started;
}
