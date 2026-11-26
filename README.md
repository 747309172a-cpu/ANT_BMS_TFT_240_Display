# ANT BMS TFT Display · ESP32-C3

使用 **ESP32-C3 + 1.3 寸 ST7789 240×240 SPI 彩屏**，通过 BLE 读取蚂蚁 ANT BMS，显示电量、单体压差、输出功率与 MOS 温度。无需 OLED、数码管、LVGL 或外接蓝牙模块。

## 显示示意图

下图由项目实际绘图代码渲染，使用模拟数据；用于说明布局，不是屏幕实拍。

![ESP32-C3 TFT 界面：电池、电量、压差、功率和 MOS 温度](docs/display_preview.png)

- 左上：圆柱形电池；右上：电量百分比，两者随电量由红、橙、黄过渡至绿色。
- 左下：单体最大与最小电压之差，按 **mV** 显示，`015` 表示 `0.015 V`。
- 右下上格：输出功率，按 **W** 显示，支持负数，例如刹车回馈时的 `-1250`。
- 右下下格：MOS 温度，按 **℃** 显示，带温度计图标。

压差和功率不显示单位标签。负功率示例：

![负功率显示示例](docs/tft_signed_power_negative.png)

## 硬件要求

| 硬件 | 要求 |
|---|---|
| 主控 | ESP32-C3 开发板/核心板，4 MB Flash，例如 C3FN4/FH4；引出 GPIO0、1、2、9、20、21 |
| USB | 板上 Type-C/USB 接到 C3 原生 USB，支持 USB Serial/JTAG 下载；仅供电的接口不适用本文下载方式 |
| 屏幕 | **1.3 寸、240×240、ST7789、SPI、3.3 V 逻辑**，当前验证接法为 7 针、无 CS 模块 |
| 保护板 | 支持本项目 **BLE FFE0/FFE1、7E A1 状态帧**的蚂蚁 ANT BMS；不保证兼容所有蚂蚁型号/协议版本 |
| 供电 | 调试时 USB 给 C3 供电，屏幕 VCC 接开发板 3V3，两者共地；电源需能稳定带动主控、BLE/Wi-Fi 和背光 |
| 按键 | BOOT 接 GPIO9，低电平按下，用于长按进入手机配置 |

C3 自带 BLE，无需 HC-05 等蓝牙模块。手机只开启蓝牙、修改蓝牙名称，并不一定会发送 BLE 广播，不能据此判断扫描功能是否正常。

本项目电量按 **69.00 V = 0%、84.00 V = 100%** 线性计算并限制在 0–100%，属于电压估算，**不是直接采用 BMS 的 SOC**。其他电池电压范围必须修改阈值。

## 接线要求

**以下 GPIO 编号指芯片 GPIO，不是排针序号。屏幕 SCL/SDA 在这里是 SPI 信号，不是 I²C。**

| TFT 屏幕引脚 | ESP32-C3 接线 | 说明 |
|---|---|---|
| GND | **GND** | 共地 |
| VCC | **3V3** | 实际 3.3 V 电源，不能用 GPIO 高电平代替 |
| SCL / SCK / CLK | **RXD0 / GPIO20** | 硬件 SPI 时钟 |
| SDA / MOSI / DIN | **TXD0 / GPIO21** | 硬件 SPI 数据输出，不需要 MISO |
| RES / RST | **GPIO2** | 屏幕复位 |
| DC / A0 | **GPIO1** | 数据/命令选择；不是 GPIO0 |
| BLK / BL / LED | **GPIO0** | 固件启动后输出高电平，适用于高电平开启背光的控制输入 |
| CS | 当前屏幕无此引脚 | 若屏幕带 CS，将 `Config::Pins::TftCs` 设为 GPIO10 并接 GPIO10 |

SPI 使用 `SPI.begin(20, -1, 21, -1)` 经芯片 GPIO 矩阵映射，仍是**硬件 SPI**。当前参数为 **40 MHz、MSB first、Mode 3（时钟空闲高，上升沿采样）**。接线应短而可靠；若出现花屏，可先在配置中降为 24 MHz 或 4 MHz，保持 Mode 3。

- RXD0/TXD0 已用于屏幕，不能同时连接外部 UART0 收发器。本项目通过原生 USB 下载和输出日志。
- GPIO2 为启动配置脚，外设不能在复位时把它拉到妨碍启动的电平；BOOT/GPIO9 保留给下载及配置按键。
- 不同屏幕的背光脚可能是控制输入，也可能直接连接 LED，接线前核对模块资料；大电流背光不能直接由 GPIO 驱动。
- 车载使用时需使用合适的降压电源，不能把 69–84 V 电池电压直接接入 C3 或屏幕。

## 直接下载固件（Linux）

`release/` 提供两个 **4 MB 合并固件**，都从地址 **0x0** 下载：

| 固件 | 用途 |
|---|---|
| `ANT_BMS_TFT_240_Display_ESP32C3_240x240_ST7789_4MB_USB.bin` | 正式版：通过 BLE 自动搜索/连接 BMS |
| `ANT_BMS_TFT_Fake_Data_Demo_ESP32C3_4MB.bin` | DEMO：无需 BMS，每 5 秒切换模拟值，检查颜色、布局及负功率 |

1. 按上表接线，用支持数据的 USB 线连接 C3 与电脑。
2. 安装工具并验证固件：

   ```bash
   python3 -m venv .venv
   .venv/bin/pip install esptool==4.6.2
   (cd release && sha256sum -c SHA256SUMS.txt)
   ls /dev/ttyACM* /dev/ttyUSB* 2>/dev/null
   ```

3. 烧录正式版（按实际设备名替换 `/dev/ttyACM0`）：

   ```bash
   .venv/bin/python -m esptool --chip esp32c3 --port /dev/ttyACM0 --baud 460800 \
     write_flash 0x0 release/ANT_BMS_TFT_240_Display_ESP32C3_240x240_ST7789_4MB_USB.bin
   ```

4. 下载完成后自动重启。首次没有有效 BMS 数据时显示横线；找到兼容设备后显示数值。

若串口权限不足，将当前用户加入 `dialout` 组后重新登录：`sudo usermod -aG dialout "$USER"`。若自动进入下载模式失败，按住 BOOT、按一下 RESET，再松开 BOOT 后重试；仅按住 RESET 不会进入配置模式。

**合并固件覆盖包括 NVS 在内的 4 MB 区域，会清除已保存的 BMS 选择。** 从源码编译后如需保留配置，可只烧录应用：

```bash
.venv/bin/python -m esptool --chip esp32c3 --port /dev/ttyACM0 --baud 460800 \
  write_flash 0x10000 build/ANT_BMS_TFT_240_Display.ino.bin
```

## BLE 搜索和手机配置

默认按原项目规则搜索：名称包含 `ANT@` 或以 `ANT` 开头；连接后检查 FFE0/FFE1 服务与特征。已保存设备时按其 MAC 地址和地址类型连接。上电自动运行，无需手机一直连接。

1. 正常运行时长按 **BOOT 约 10 秒**。
2. 手机连接 Wi-Fi **`ant-oled`**，密码 **`antoled123`**。
3. 打开 **http://192.168.4.1**，管理密码 **`123456`**。
4. 网页持续动态扫描附近 ANT BLE 设备。选择保护板并保存，设备重启后自动按所选地址连接。

配置模式中 Wi-Fi 热点与 BLE 扫描同时工作；进入配置时会断开当前 BMS 连接。上述密码是公开默认值，可在 `src/config.h` 中修改后重新编译。

## 刷新和颜色规则

- 每 **200 ms** 请求一次 BMS 状态（目标每秒 5 次，实际响应由保护板决定）。压差、温度、功率收到有效数据后在下一绘制周期更新。
- 电量数字和填充在约 **500 ms** 内平滑过渡；动画每 **20 ms** 调度一次，目标上限约 50 FPS，实际值取决于绘图、BLE 与 Wi-Fi 负载。
- 电量低于 **5%** 时，电池填充和百分比以 **600 ms 亮、600 ms 暗**交替提醒。
- 数据超过 **8 秒**未更新时显示横线；**20 秒**没有有效状态则重新连接。断开后自动重试。
- 屏幕**仅在 ESP32 启动时初始化一次**，运行中不定时清屏、唤醒或重新初始化。屏幕单独断电后需重启 C3。
- 使用一个固定 **34,776 字节**模块缓存，先合成再传输，数值不变时不重复绘制；字体与电池均不逐帧申请内存。

| 数值 | 蓝色 | 绿色 | 黄色 | 橙色 | 红色 |
|---|---|---|---|---|---|
| 压差（mV） | — | 0–20 | 21–30 | 31–50 | ≥51 |
| MOS 温度（℃） | ≤10 | 11–30 | — | 31–50 | ≥51 |
| 功率绝对值（W） | — | ≤400 | 401–1500 | 1501–2000 | ≥2001 |

功率保留正负号，仅分色使用绝对值；压差超过 999 或功率绝对值超过 9999 时显示 `Err`。电量采用连续渐变色。

## 从源码编译

推荐环境：**Arduino ESP32 core 3.0.7**、**NimBLE-Arduino 2.5.2**。使用自定义 ST7789 驱动，无需安装 TFT_eSPI、Adafruit_GFX 或 LVGL。

先安装 [Arduino CLI](https://arduino.github.io/arduino-cli/latest/installation/)，再运行：

```bash
bash tools/setup_arduino.sh
bash tools/compile.sh
```

Arduino IDE 用户：打开 `firmware/ANT_BMS_TFT_240_Display/ANT_BMS_TFT_240_Display.ino`；选择 `ESP32C3 Dev Module`，Flash 4 MB，分区 `No OTA (2MB APP/2MB SPIFFS)`，`USB CDC On Boot: Enabled`。通过库管理器安装 NimBLE-Arduino 2.5.2。

常用命令：

```bash
# 构建正式版和 DEMO、更新 release/ 及校验和
bash tools/package_usb.sh

# Linux 主机测试，需要 g++，含 AddressSanitizer/UBSan
bash tools/run_host_tests.sh

# 生成 README 中的界面预览，需要 Python Pillow
python3 -m pip install Pillow
bash tools/render_preview.sh
```

主要参数：[config.h](firmware/ANT_BMS_TFT_240_Display/src/config.h)。DEMO 使用一份对应配置和显示代码副本；修改共用绘图或引脚后需同步到 `tools/tft_fake_data_demo/src/`。

```text
firmware/ANT_BMS_TFT_240_Display/  正式固件、ANT 协议、手机配置与显示代码
tools/tft_fake_data_demo/        独立屏幕演示，不连接 BMS
tests/                          协议、配色、真实绘图模拟和 USB 日志测试
docs/                           由绘图代码生成的界面示意图
release/                        正式版/DEMO 合并固件和 SHA256 校验和
```

## 验证范围

- 协议帧拼接、CRC、69–84 V 电量映射、负功率及分色边界测试。
- 实际绘图代码模拟 100 次循环、计时回绕、圆角边框和缓存边界；模拟 48 小时稳定数值无周期初始化/重绘。
- USB 未连接或缓冲区满时跳过日志，避免等待发送拖住主循环。
- 板上曾进行 45 秒快速变值、同时 BLE 扫描的检查，未观察到持续内存下降；这不等同于长期实车验证。

40 MHz 的显示效果依赖屏幕与接线。无 TE 同步信号，不保证完全无撕裂。真实 BMS 型号兼容性、每秒 5 次响应与长期运行请在目标硬件上验证。

## 来源与许可

ANT 协议解析参考 [WuyongLab/ANT_BMS_Arduino_IDE](https://github.com/WuyongLab/ANT_BMS_Arduino_IDE) 的 ANT 协议实现，并有可选的解析结果对照测试。本项目面向 ESP32-C3 与固定 240×240 界面，不包含原项目的桌面 UI Designer 或多品牌支持。

字体来自 Adafruit GFX 的 GNU FreeFont/FreeSansBold 转换字库；详见 [第三方说明](THIRD_PARTY_NOTICES.md)。本仓库自有代码使用 [GNU GPL v3 或更新版本](LICENSE)，第三方文件按各自许可分发。
