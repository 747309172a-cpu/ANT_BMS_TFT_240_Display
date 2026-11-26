# 第三方来源和许可

## ANT 协议参考

本项目 ANT 帧格式、状态查询字节、FFE0/FFE1 服务、可变单体/温度数组的字段偏移与默认 ANT 名称规则参考：

- [WuyongLab/ANT_BMS_Arduino_IDE](https://github.com/WuyongLab/ANT_BMS_Arduino_IDE)
- 原作者：无用脑洞研究所（依上游 README）
- 相关路径：`firmware/src/protocol/ant_protocol.cpp`、`ant_protocol.h`

本项目将所需的电压、压差、MOS 温度和电流/功率读取实现为独立的 C3 固件，附带可选的上游解析结果对照测试。上游桌面工具、主题和其他品牌协议不在本仓库中。本仓库的许可不改变上游项目的权利归属。

如已在本机单独取得上游源码，可以运行：

```bash
bash tools/run_host_tests.sh /path/to/ANT_BMS_Arduino_IDE
```

## GNU FreeFont / Adafruit GFX 字库

以下文件来自 Adafruit GFX 中由 GNU FreeFont FreeSansBold 转换而来的字库，两个 sketch 内各保留一份以支持 Arduino 递归编译：

- `firmware/ANT_BMS_TFT_240_Display/src/Fonts/FreeSansBold*pt7b.h`
- `tools/tft_fake_data_demo/src/Fonts/FreeSansBold*pt7b.h`

来源：[Adafruit-GFX-Library/Fonts](https://github.com/adafruit/Adafruit-GFX-Library/tree/master/Fonts)、[GNU FreeFont](https://www.gnu.org/software/freefont/)。

GNU FreeFont 的字体数据使用 GPL v3 或更新版本，并附字体嵌入例外。转换字库保留原字体的权利归属；GPL 正文见根目录 [LICENSE](LICENSE)，版权和例外正文见 [GNU-FreeFont-copyright.txt](licenses/GNU-FreeFont-copyright.txt)，作者名单见 [GNU-FreeFont-AUTHORS.txt](licenses/GNU-FreeFont-AUTHORS.txt)。可从 [GNU 官方归档](https://ftp.gnu.org/gnu/freefont/) 取得源字体。

两个 `Fonts/gfxfont.h` 的字体数据结构来自 Adafruit GFX，适用 [Adafruit BSD 许可](licenses/Adafruit-GFX-BSD.txt)。

## 初始化时序参考

屏幕复位、唤醒和显示初始化时序参考用户提供的 Arduino-ST7789-Library 案例（原文件注明作者 Ananev Ilya）。正式固件使用独立实现的硬件 SPI 驱动。本仓库不分发本地用于排障的案例库和测试固件。

## 构建依赖

- [Arduino-ESP32](https://github.com/espressif/arduino-esp32)，版本 3.0.7；由 Arduino 包管理器安装，其代码与预编译组件保留各自许可。
- [NimBLE-Arduino](https://github.com/h2zero/NimBLE-Arduino)，版本 2.5.2；由库管理器安装，保留其 Apache-2.0 及依赖组件许可。

本仓库不内置 Arduino CLI、ESP32 工具链或开发者的认证文件。发布合并固件由随附源码与上述依赖构建。
