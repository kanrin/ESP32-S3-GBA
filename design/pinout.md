# ESP32-S3-DevKitC-1 N16R8 GPIO 与针脚接线表

括号内的 `J1-4` 表示开发板 J1 排针第 4 脚，对应 `GPIO4`。接线前按[官方正面图与排针表](https://docs.espressif.com/projects/esp-dev-kits/en/latest/esp32s3/esp32-s3-devkitc-1/user_guide_v1.1.html#user-guide-s3-devkitc-1-v1-1-board-front)确认 J1、J3 和第 1 脚的位置。下列排针对应关系适用于初版和 v1.1。供电条件见[硬件方案](./README.md)。

## 1. ILI9488 SPI 屏幕

使用 4 线 SPI：SCLK、MOSI、CS、D/C；另加独立 RESET。ESP32-S3 可通过 GPIO Matrix 将 SPI2 外设信号映射到下表引脚，不要求沿用其他 ESP32 开发板的默认 SPI 引脚。

| 屏幕端常见标识 | 网络名 | 开发板连接 | 方向（相对主控） | 说明 |
| --- | --- | --- | --- | --- |
| VCC / VIN | LCD_VCC | 5V（J1-21），限支持 5 V 输入的模块 | 电源 | 若模块要求 3.3 V，使用符合额定电流的 3.3 V 电源 |
| GND | GND | GND（J1-22） | 地 | 与开发板和背光驱动共地 |
| SCK / CLK / SCL | LCD_SCLK | GPIO18（J1-11） | 输出 | SPI 时钟；此处 SCL 是 SPI 标识，不是 I²C |
| SDI / MOSI / SDA / DIN | LCD_MOSI | GPIO17（J1-10） | 输出 | 主控发送数据，连接屏幕 SDI |
| CS / LCD_CS | LCD_CS_N | GPIO16（J1-9） | 输出 | 低电平选中屏幕 |
| DC / D-C / RS | LCD_DC | GPIO15（J1-8） | 输出 | 区分命令与像素数据 |
| RESET / RST / RES | LCD_RST_N | GPIO21（J3-18） | 输出 | 低电平复位，独立于开发板 EN |
| SDO / MISO / DOUT | 未使用 | 不连接 | — | 本阶段只写屏幕，不读取寄存器 |
| LED / BL / BLK | 模块背光电源或使能 | 按本文件第 4 节接线 | 依模块定义 | 不可仅凭引脚名称确定电压、极性或驱动方式 |

```text
ESP32-S3-DevKitC-1                 ILI9488 SPI 模块
J1-21 / 5V ----------------------- VCC（仅适用支持 5 V 的模块）
J1-22 / GND ---------------------- GND
J1-11 / GPIO18 ------------------- SCK / CLK
J1-10 / GPIO17 ------------------- SDI / MOSI
J1-9  / GPIO16 ------------------- CS
J1-8  / GPIO15 ------------------- DC / RS
J3-18 / GPIO21 ------------------- RST
不连接                             SDO / MISO
按模块规格固定开启                  LED / BL

J3-17 / GPIO47 -- 可选背光控制电路 -- 背光控制端（确认电路后启用）
```

以下 SD 接线以独立卡座为基准。使用屏幕模块自带卡座时，先核对原理图，确认卡座的 SPI 信号独立引出且可接入 SPI3。触摸接口 `T_CLK/T_CS/T_DIN/T_DO/T_IRQ` 暂不接线。

## 2. 4×3 按键矩阵

4 行为开漏输出，3 列为上拉输入。每个常开按键和自己的二极管串联在表中对应的行与列之间。R2 / C2 预留，开关和二极管均留空。

| 行线（开漏输出） | C0 / GPIO8（J1-12） | C1 / GPIO9（J1-15） | C2 / GPIO10（J1-16） |
| --- | --- | --- | --- |
| R0 / GPIO4（J1-4） | 上 UP | 下 DOWN | 左 LEFT |
| R1 / GPIO5（J1-5） | 右 RIGHT | A | B |
| R2 / GPIO6（J1-6） | L | R | 预留 |
| R3 / GPIO7（J1-7） | START | SELECT | MENU |

以下为 UP 的接线示例。其他 10 键使用相同电路，每个按键各配一只二极管，同一列的按键共用该列的上拉电阻。

```text
3.3 V ---- [10 kΩ，C0 上拉] ----+
                              |
GPIO8 / C0 -------------------+---- [UP 常开按键] ---- A |>| K ---- GPIO4 / R0
```

二极管阳极 A 朝列，阴极 K（封装通常有色环或标记）接行。扫描时电流从列上拉经按键和二极管流向拉低的行。四脚轻触开关应使用按下才导通的两组触点，接线前可用万用表确认。外部上拉接 3.3 V，每列各 1 只，共 3 只。各列仍启用内部上拉。

扫描时先释放所有行，逐次拉低一行，等待列电平稳定后读取 C0～C2。读到 `0` 表示当前行对应位置按下。释放该行后才能选下一行。完成 4 行后按键位独立去抖，跳过 R2 / C2。开漏输出写 `1` 时为高阻，写 `0` 时拉低。

## 3. SPI microSD 卡座

microSD 使用 `SPI3_HOST`，卡座与 ESP32-S3 均使用 3.3 V 逻辑。下表的脚号指 **microSD 卡触点**。成品模块按丝印和原理图对应，连接器焊盘顺序以其数据手册为准。

| microSD 脚号 | 卡端名称 / SPI 模块丝印 | 开发板连接 | 说明 |
| --- | --- | --- | --- |
| 1 | DAT2 | 不接 GPIO | 裸卡座用 10 kΩ 上拉到 3.3 V |
| 2 | DAT3 / CS | GPIO14（J1-20） | 低电平片选，10 kΩ 上拉到 3.3 V，确保上电未选中 |
| 3 | CMD / DI / MOSI | GPIO11（J1-17） | ESP32-S3 输出，10 kΩ 上拉到 3.3 V |
| 4 | VDD / 3V3 | 3V3（J1-1） | 核算开发板稳压器余量，卡座附近加 100 nF 和约 10 µF 去耦 |
| 5 | CLK / SCK | GPIO12（J1-18） | ESP32-S3 输出时钟 |
| 6 | VSS / GND | GND（J1-22 或 J3-1） | 与开发板共地 |
| 7 | DAT0 / DO / MISO | GPIO13（J1-19） | ESP32-S3 输入，10 kΩ 上拉到 3.3 V |
| 8 | DAT1 | 不接 GPIO | 裸卡座用 10 kΩ 上拉到 3.3 V |

裸卡座的 CMD 和 DAT0～DAT3 各用一只 10 kΩ 上拉电阻。使用成品模块时，核对已有的上拉电阻和去耦电容，再补齐缺少的元件。卡座的机械检测开关 CD 如有引出可留空，固件通过初始化结果判断卡是否可用。

## 4. 背光接线条件

GPIO47（J3-17）定义为 `LCD_BL_CTRL`，**默认不连接、不启用 PWM**。先根据实际屏幕资料确定 LED/BL 的电路类型，再选择接法：

| 实际屏幕接口 | 基础阶段接法 | 启用 GPIO47 时的要求 |
| --- | --- | --- |
| 模块已集成背光驱动，BL 是逻辑使能输入 | 按模块额定电压和有效电平固定使能 | 确认支持 3.3 V 输入及 PWM 后，可接 GPIO47；否则增加电平转换或驱动 |
| LED/BL 是背光电源正端，负端在模块内部接地 | 按规格接背光电源，确认已有或另加限流 | 需适合供电电压的高侧开关或专用驱动；不能把 GPIO 直接接到背光电源端 |
| 独立引出 LED+、LED− | 使用匹配背光参数的恒流驱动，或按规格限流供电 | 可设计 MOSFET 控制，但必须确认内部连接及限流方案 |
| 没有背光控制接口 | 使用模块自带的固定背光 | GPIO47 继续预留 |

只有当 LED− 确实独立引出且允许低侧开关时，才可参考以下结构：

```text
符合背光规格的电源 → 恒流/限流电路 → LED+
                                       背光
                                        LED− → N-MOS 漏极 D
GPIO47 → 100～330 Ω → N-MOS 栅极 G
                          |
                        100 kΩ
                          |
GND ←─────────────────────+──────────── N-MOS 源极 S
```

MOSFET 应在 3.3 V 栅极驱动下具有合适的导通电阻，电流和耐压满足实际背光需求。栅极下拉用于上电默认关断。此图不能直接套用于内部已共地的 LED−，也不能将背光负端开关替代整个屏幕的公共地线。

## 5. 固件引脚定义参考

以下宏为后续 ESP-IDF/Arduino 固件统一命名，不表示仓库已有对应驱动。按键扫描应使用与这里一致的映射。

```c
// LCD：使用可路由的通用 SPI 外设，例如 ESP-IDF 的 SPI2_HOST。
#define PIN_LCD_SCLK       18
#define PIN_LCD_MOSI       17
#define PIN_LCD_MISO       (-1)  // 不接，SPI 总线配置为禁用 MISO
#define PIN_LCD_CS         16
#define PIN_LCD_DC         15
#define PIN_LCD_RST        21
#define PIN_LCD_BL_CTRL    47    // 仅预留，完成背光电路确认后才启用

// microSD，独立 SPI 总线，例如 ESP-IDF 的 SPI3_HOST。
#define PIN_SD_MOSI        11
#define PIN_SD_SCLK        12
#define PIN_SD_MISO        13
#define PIN_SD_CS          14

// 矩阵行，开漏输出，逐行拉低。
#define PIN_KEY_ROW0        4
#define PIN_KEY_ROW1        5
#define PIN_KEY_ROW2        6
#define PIN_KEY_ROW3        7

// 矩阵列，上拉输入，读到低电平表示按下。
#define PIN_KEY_COL0        8
#define PIN_KEY_COL1        9
#define PIN_KEY_COL2       10
```

初始化时先使 LCD_CS 为高、按屏幕规格执行硬件复位，再配置显示方向与像素格式。矩阵行初始化为释放状态，关闭行上拉和下拉。矩阵列设为输入、开启上拉、关闭下拉。背光 GPIO 仅在实际驱动方案完成后初始化。显示分块缓冲区从内部 SRAM 分配，并满足 SPI DMA 对内存能力和对齐的要求。

在 ESP-IDF 中用 `spi_bus_initialize()` 初始化 `SPI3_HOST`，将 `sdmmc_host_t` 的 `slot` 和 `sdspi_device_config_t` 的 `host_id` 都设为 `SPI3_HOST`，设备的 `gpio_cs` 设为 GPIO14，再用 `esp_vfs_fat_sdspi_mount()` 挂载。由驱动以低速识别卡，建议先将 `max_freq_khz` 设为 `4000` 完成读写验证，实测稳定后再尝试提高到 20 MHz。

## 6. 引脚占用汇总

| 引脚集合 | 本阶段用途或限制 |
| --- | --- |
| GPIO4～7 | 4 条矩阵行线，开漏输出 |
| GPIO8～10 | 3 条矩阵列线，上拉输入 |
| GPIO11～14 | microSD MOSI、SCK、MISO、CS |
| GPIO15、16、17、18、21 | LCD DC、CS、MOSI、SCLK、RST |
| GPIO47 | 可选背光控制预留 |
| GPIO1、2 | 未分配，后续扩展候选 |
| GPIO0、3、45、46 | 启动配置相关，避开 |
| GPIO19、20 | 保留原生 USB D− / D+ |
| GPIO26～34 | 未引出到排针 |
| GPIO35～37 | 已引出到 J3，N16R8 的 Octal PSRAM 占用，留空 |
| GPIO38、48 | 分别为 v1.1 和初版的板载 RGB LED（J3-10、J3-16），均留空 |
| GPIO39～42 | 保留外部 JTAG 调试 |
| GPIO43、44 | 保留 UART0 TX / RX |
| EN / RST | 开发板复位（J1-3） |

屏幕使用 5 个 GPIO，按键矩阵使用 7 个 GPIO，microSD 使用 4 个 GPIO，共 16 个必需信号 GPIO。另有 1 个可选背光 GPIO。
