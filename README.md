# ESP32-S3 GBA 硬件原型

基于 ESP32-S3-DevKitC-1 N16R8、ILI9488 SPI 屏幕、SPI microSD 和 4×3 按键矩阵的硬件原型。矩阵安装 11 个按键，预留 1 个键位。

- [硬件设计与验证计划](./design/README.md)
- [GPIO 分配及 DevKitC-1 J1/J3 排针接线表](./design/pinout.md)

## 固件开发

工程使用 PlatformIO 和 ESP-IDF 5.5.3。`esp32-s3-devkitc-1-n16r8` 环境配置为 16 MB Flash、240 MHz CPU 和 8 MB Octal PSRAM。PSRAM 在启动时初始化，并加入分配堆。较大的 `malloc()` 分配可使用外部内存，也可以用 `heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT)` 显式分配。

建议用 Python 3.12 运行 PlatformIO Core。已安装 `uv` 时，可用 `uvx --python 3.12 --from platformio==6.2.0 pio run` 直接构建。已安装 `pio` 时，在仓库根目录执行以下命令。

```sh
pio run
pio run -t upload
pio device monitor
```

使用开发板的 USB 转 UART 口烧录和查看日志，串口速率为 115200。连接多块板时，可用 `pio device list` 确认端口，再通过 `--upload-port` 和 `--port` 指定目标。

烧录后应看到 `PSRAM detected: 8 MiB`，以及非零的 `PSRAM heap` 容量和剩余容量。PlatformIO 编译摘要中的 `320KB RAM` 来自板卡定义的内部 RAM 统计，PSRAM 容量以启动日志为准。

ESP-IDF 会优先使用已有的 `sdkconfig.esp32-s3-devkitc-1-n16r8`。如果修改 `sdkconfig.defaults` 后旧配置仍生效，可先备份该生成文件，再将它移出项目根目录并重新构建。`pio run -t clean` 只清理构建产物。
