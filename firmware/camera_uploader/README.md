# ESP32-P4 摄像头照片推送模块（camera_uploader）

把 UVC 摄像头采集到的 **JPEG 帧**定时 `POST` 到 tomatosmart 平台的照片接收服务，让网页「远程摄像头」实时显示画面并可用于成熟度识别。

- 接收服务地址：`http://<运行平台的电脑局域网 IP>:500/snapshot`（当前电脑 IP：`10.72.35.185`）
- 平台契约：原始 JPEG（`Content-Type: image/jpeg`），单张 ≤ **8 MB**、≤ **2400 万像素**；平台超过 **60 秒**收不到新照片就会判定“过期”，因此建议上传间隔 **20 秒**。
- 本模块不负责 WiFi 和摄像头采集，只做“取最新一帧 → 定时上传”，可贴进现有 `01_WiFi_SCAN` 固件。

## 文件清单

| 文件 | 说明 |
| --- | --- |
| `camera_uploader.h` | 模块接口（init / start / submit_frame / stop / stats） |
| `camera_uploader.c` | 实现：深拷贝最新帧 + 独立任务 + `esp_http_client` POST |
| `Kconfig` | menuconfig 配置项（URL、间隔、超时、帧上限、PSRAM） |
| `CMakeLists.txt` | 作为 ESP-IDF 组件编译 |
| `example_integration.c` | 集成示例代码（WiFi 拿 IP 后启动、取帧后提交） |
| `README.md` | 本文档 |

## 接收端行为（平台已部署好）

| 请求 | 行为 |
| --- | --- |
| `POST /snapshot`，原始 JPEG/PNG 请求体 | 200 + JSON `{"ok":true,...}`，照片立即出现在「远程摄像头」和成熟度识别页 |
| `GET /snapshot` | 返回最新照片（404 = 还没有照片；60 秒无新照片后 404 并提示过期） |
| 图片校验 | 必须是完整可解码的 JPEG/PNG，否则 422；超过 8 MB 返回 413 |
| 网页状态 | 后端连通接收服务但无照片时显示“接收服务已运行，但尚未收到 ESP32-P4 上传的照片” |

> 电脑上的接收链路：`局域网 IP:500` → nginx（web 容器）→ FastAPI `POST /snapshot`。电脑防火墙已放行 TCP 500。

## 集成步骤（3 步）

### 1. 把组件放进固件工程

```bash
# 设固件工程根目录为 <your-project>
cp -r camera_uploader <your-project>/components/camera_uploader
```

在 `main/CMakeLists.txt` 里加依赖：

```cmake
idf_component_register(SRCS "main.c"
                       INCLUDE_DIRS "."
                       REQUIRES camera_uploader)
```

### 2. WiFi 拿到 IP 后启动上传模块

```c
#include "camera_uploader.h"

void app_start_uploader(void)
{
    camera_uploader_config_t cfg;
    camera_uploader_default_config(&cfg);
    /* 可选：代码里直接指定地址，不依赖 menuconfig */
    // cfg.url = "http://10.72.35.185:500/snapshot";

    ESP_ERROR_CHECK(camera_uploader_init(&cfg));
    ESP_ERROR_CHECK(camera_uploader_start());
}
```

如果固件用 `esp_event`，在 `IP_EVENT_STA_GOT_IP` 事件里调用 `app_start_uploader()` 即可；重新联网（IP 变化）后重复调用是幂等的（已启动时 `start()` 直接返回）。

### 3. 摄像头每次取到 JPEG 后提交

```c
/* 你的 UVC/摄像头取帧函数：把一帧 JPEG 的缓冲和长度交出来 */
if (uvc_get_jpeg_frame(&jpeg_buf, &jpeg_len) == ESP_OK) {
    camera_uploader_submit_frame(jpeg_buf, jpeg_len);
    /* 模块内部已深拷贝，可以立即释放 jpeg_buf */
}
```

模块内部逻辑：
- 只保留**最新一帧**；上传期间新帧会覆盖旧的未上传帧（不会积压）。
- 独立任务按 `interval_ms`（默认 20 秒）上传，失败自动在下个间隔重试，不阻塞采集任务。
- 上传成功/失败都打印日志：`cam_upload: uploaded 123456 bytes (HTTP 200, 210.0 ms)`。

## menuconfig 配置

`idf.py menuconfig` → **Camera uploader (tomato server)**：

| 配置项 | 默认值 | 说明 |
| --- | --- | --- |
| Photo ingest URL | `http://10.72.35.185:500/snapshot` | 平台电脑当前 IP；换网络时必改 |
| Minimum upload interval | `20000` ms | 不要超过 59000（平台 60 秒判过期） |
| HTTP request timeout | `8000` ms | |
| Max JPEG frame size | `524288` bytes | 超过丢弃；平台上限 8 MB |
| Uploader task stack size | `6144` | |
| Prefer PSRAM for frame buffers | 开 | 有 PSRAM 时优先用 PSRAM |

## 上传地址怎么填

| 场景 | 上传 URL |
| --- | --- |
| 电脑和 ESP32-P4 都在 `NANANA`（当前电脑 IP `10.72.35.185`） | `http://10.72.35.185:500/snapshot` |
| 电脑在 `WIFItomatoSmart` 内网（电脑固定 IP `192.168.31.10`） | `http://192.168.31.10:500/snapshot` |

⚠️ 平台电脑的 IP 由路由器 DHCP 分配时可能变化：**建议在路由器给电脑做 MAC-IP 绑定**，或在每次换网络后同步修改这里的 URL（直接改 menuconfig 或 `cfg.url`）。

## 验证方法

1. 固件启动后看串口日志：出现 `cam_upload: uploaded ... (HTTP 200, ...)` 即上传成功；
2. 平台网页「成熟度管理中心 → 远程摄像头」会显示照片（SSE 即时刷新，无需等待轮询）；
3. 电脑上验证接收服务：

```powershell
# 返回 404 + JSON 提示表示接收服务正常但还没有照片
Invoke-WebRequest -Uri "http://127.0.0.1:500/snapshot" -UseBasicParsing

# 用一张 JPEG 模拟上传（测试用，会覆盖最新照片）
curl.exe -X POST -H "Content-Type: image/jpeg" --data-binary "@C:\path\to\frame.jpg" http://127.0.0.1:500/snapshot
```

## 常见问题

| 现象 | 原因与处理 |
| --- | --- |
| 网页一直提示“尚未收到 ESP32-P4 上传的照片” | 设备没有成功 POST：检查 WiFi 是否与电脑同网、电脑 IP 是否填对、电脑防火墙 500 端口、路由器是否隔离了客户端 |
| HTTP 413 | 帧超过平台 8 MB 上限，降低分辨率/画质 |
| HTTP 422 | 帧不是完整可解码 JPEG：UVC MJPEG 若缺少 DHT 等表，PIL 无法解码。需在设备端把 MJPEG 解码为 RGB 后再用 JPEG 编码器重新编码后上传 |
| 上传成功但网页照片不刷新 | 确认页面用的是「远程摄像头」而非设备抓拍；刷新一次页面 |
| 换网络后上传失败 | 电脑 IP 变了：更新 menuconfig 里的 URL；建议给电脑做 DHCP 保留 |
| 只有 AP 模式（192.168.4.1）能用 | 本模块要求设备作为 STA 连到与电脑相同的路由器（NANANA）；若坚持 AP 模式，应改回“电脑连摄像头热点 + 后端 GET /image”的方案 |

## 接线与依赖说明

- 本模块使用 ESP-IDF 组件 `esp_http_client` / `esp_timer`，无需额外依赖或证书（纯 HTTP 局域网）。
- 若固件编译时 PSRAM 未启用，`Prefer PSRAM` 会自动回退到内部 RAM（注意大帧可能内存不足）。
- 模块与现有固件的 WiFi/AP 逻辑不冲突：只要 WiFi 已连接即可；HTTP 上传期间会短暂占用网络。
