# 可把这个目录作为 ESP-IDF 组件直接放进你的固件工程 components/ 下：
#   cp -r camera_uploader <固件工程>/components/camera_uploader
# 然后在 main/CMakeLists.txt 的 idf_component_register 里加 REQUIRES camera_uploader
idf_component_register(
    SRCS "camera_uploader.c"
    INCLUDE_DIRS "."
    REQUIRES esp_http_client esp_timer
)
