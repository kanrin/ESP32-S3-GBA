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

## 选择 GB 和 GBA ROM

在 FAT32 microSD 根目录创建 `roms` 文件夹并放入未压缩的 `.gb` 和 `.gba` 文件。上电后共用一个游戏库，每页 8 项，标明 GB 或 GBA。按 A 启动该平台的模拟器，一次运行一个游戏。

| 按键 | 操作 |
| --- | --- |
| 上 / 下 | 移动选中项，长按连续移动 |
| L / R | 翻页 |
| A | 检查并启动选中的 ROM |
| B | 关闭加载错误提示，返回列表并保留焦点 |
| MENU | 重新挂载 microSD 并扫描 |

游戏中按 `MENU` 暂停，选择 `Save and exit` 保存退出。GBA 沿用 `/saves/<ROM 文件名>.sav`，GB 使用 `/saves/gb/<ROM 文件名>.sav`。存档写入失败时可以在暂停菜单重试。GB 的 RTC 时钟状态暂不随电池存档持久化。

GBA 由 gpSP 执行，支持最大 32 MiB 的 `.gba`。当前 ROM 缓存为 4 MiB，超出缓存的内容按 32 KiB 分页读卡。黑白 GB 由 Peanut-GB 执行，支持已实现的 ROM、MBC1、MBC2、MBC3 和普通 MBC5 卡带。GB ROM 可按需读取 16 KiB 卡带银行，最高支持 8 MiB。GBC 专用游戏和 `.gbc` 文件暂不支持。[gpSP 说明](./components/gpsp/README.md) · [Peanut-GB 说明](./src/third_party/README.md)

游戏画面居中显示，GB 为 160 × 144，GBA 为 240 × 160。屏幕忙时跳过绘图，游戏逻辑和按键继续执行。串口每 5 秒报告模拟帧率和送屏帧率。音频暂未接线。界面使用 ASCII 字库，其他字符以 `?` 显示，读文件时保留原名。

从旧固件升级时，按上文备份并重新生成 `sdkconfig`，再运行 `pio run -t clean` 和 `pio run -t upload`。新固件需要 PSRAM 外部 BSS、较大的应用分区和 FatFs UTF-8 长文件名配置。

## SPI 外设验收

烧录后，按住 **SELECT** 并开机或复位，进入 `SPI DIAGNOSTICS`。TFT 应从上到下显示红、绿、蓝、白、黑五条色带。SD 测试在 FAT32 卡根目录创建一个临时文件，写入 512 字节，关闭后重新打开比对，最后删除文件。屏幕显示 `SD: READ/WRITE OK` 表示这三步均成功。**A** 重测，**B** 返回游戏列表。此测试无需 `/roms/` 目录。

通过 `pio run -t menuconfig` 下的 `GBA SPI peripherals` 可调整两条 SPI 总线时钟、TFT 色序、180° 旋转与反色。默认 TFT 使用 SPI2、10 MHz，SD 使用 SPI3、4 MHz。也可打开启动诊断选项，直接进入诊断页，无须按住 SELECT。TFT 的 SPI 接口仅写入，串口报告传输完成后仍需目视确认色带。背光按屏幕模块规格接线。针脚及电源见[接线表](./design/pinout.md)。

## 本机模拟回归

在带 CMake 和 C/C++ 工具链的 macOS 或 Linux 环境下运行以下命令。测试生成自制 `.gb` 和 `.gba`，覆盖启动、按键和画面、存档恢复及 ROM 分页读取。

```sh
cmake -S tests -B .pio/gba-regression -DCMAKE_BUILD_TYPE=Release
cmake --build .pio/gba-regression
ctest --test-dir .pio/gba-regression --output-on-failure
```
