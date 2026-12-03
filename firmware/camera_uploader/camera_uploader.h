/*
 * camera_uploader.h — ESP32 (P4) 端 JPEG 定时上传模块
 *
 * 把摄像头采集到的 JPEG 帧定时 POST 到 tomatosmart 平台的照片接收服务：
 *     http://<运行平台的电脑 IP>:500/snapshot
 * 接收端要求：原始 JPEG/PNG 数据（Content-Type: image/jpeg），单张 ≤ 8 MB、
 * ≤ 2400 万像素；平台在 60 秒内收不到新照片就判定为“过期”，因此建议每 20 秒上传一次。
 *
 * 使用方式（详见 README.md）：
 *   1. WiFi 已连接并拿到 IP 后调用 camera_uploader_init() + camera_uploader_start()；
 *   2. 摄像头每采到一帧 JPEG，调用 camera_uploader_submit_frame(jpeg, len)；
 *   3. 模块内部任务自动按间隔上传“最新一帧”，失败自动重试，不会阻塞采集任务。
 */
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 默认接收地址：平台所在电脑在局域网内的 IP + 500 端口。
 * 注意：电脑 IP 变化时，请在 menuconfig -> Camera uploader 里改，或初始化时覆盖 cfg.url。 */
#define CAMERA_UPLOADER_DEFAULT_URL "http://10.72.35.185:500/snapshot"
#define CAMERA_UPLOADER_DEFAULT_INTERVAL_MS 20000
#define CAMERA_UPLOADER_DEFAULT_TIMEOUT_MS 8000
#define CAMERA_UPLOADER_DEFAULT_MAX_FRAME_BYTES (512 * 1024)

typedef struct {
    const char *url;              /* 接收地址，例如 "http://10.72.35.185:500/snapshot"；内部会复制保存 */
    uint32_t interval_ms;         /* 两次上传的最小间隔，默认 20000ms（平台 60 秒判过期） */
    uint32_t timeout_ms;          /* 单次 HTTP 超时，默认 8000ms */
    size_t max_frame_bytes;       /* 允许的最大帧字节数，默认 512KB；超过的帧会被丢弃 */
    uint32_t task_stack_size;     /* 上传任务栈，默认 6144 */
    unsigned task_priority;       /* 上传任务优先级，默认 5 */
} camera_uploader_config_t;

typedef struct {
    uint32_t upload_ok;           /* 成功次数 */
    uint32_t upload_fail;         /* 失败次数 */
    int last_http_status;         /* 最近一次 HTTP 状态码，0 表示未拿到 */
    size_t last_frame_bytes;      /* 最近一次尝试的帧大小 */
    int64_t last_try_us;          /* 最近一次尝试时间（esp_timer_get_time，0=尚未尝试） */
    int64_t last_ok_us;           /* 最近一次成功时间（esp_timer_get_time，0=尚未成功） */
} camera_uploader_stats_t;

/* 填默认配置（可先调用，再覆盖需要的字段）。 */
void camera_uploader_default_config(camera_uploader_config_t *cfg);

/* 初始化模块（创建锁/信号量，保存配置）。重复初始化返回 ESP_ERR_INVALID_STATE。 */
esp_err_t camera_uploader_init(const camera_uploader_config_t *cfg);

/* 启动后台上传任务。需先 init。 */
esp_err_t camera_uploader_start(void);

/* 停止并释放后台上传任务（保留 pending 缓冲）。 */
void camera_uploader_stop(void);

/* 提交一帧 JPEG（内部深拷贝，调用后调用方可以立即复用/释放自己的缓冲）。
 * 只保留最新一帧：上传未完成期间连续提交，会被最新帧覆盖。 */
esp_err_t camera_uploader_submit_frame(const void *jpeg, size_t len);

/* 查询统计信息。 */
void camera_uploader_get_stats(camera_uploader_stats_t *out);

/* 是否已启动。 */
bool camera_uploader_running(void);

#ifdef __cplusplus
}
#endif
