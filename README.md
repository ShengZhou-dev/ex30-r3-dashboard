# EX30 副仪表 · 7.84 英寸 R3

**简体中文** · [English](README.en.md) · [项目许可](LICENSE.md)

在方向盘前方增加一块横屏。左侧显示车速和航向，中间可以看 EX30 车图、位置地图或车速历史，右侧同时显示电池净功率、瞬时电耗和电量。R3 通过蓝牙分别连接 vLinker MC+ 和 iPhone，手机关掉发送后，R3 仍能单独显示已连接的 MC+ 读数。

[下载 V0.5.9](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9) · [固件与 iPhone 安装](docs/install.md) · [外壳打印](enclosure/README.md) · [按键与 App 使用](gx784/README.md)

![R3 外壳与 V0.5.9 驾驶页的三维渲染](enclosure/images/front.png)

**当前组合**　R3 固件 V0.5.9 · EX30 GPS V0.5.8（iOS 17 或更高）· Volvo EX30 单电机长续航版。该组合已在一辆车上试用，主要功能正常。其他车型、车辆软件和开发板批次还需分别确认。上图是按打印模型和固件模拟画面生成的效果图。

> [!WARNING]
> 这是个人制作的辅助显示项目，与 Volvo 无隶属关系。车速和车辆状态请以原车仪表为准。安装时避开视线、操控部件和气囊展开区域，停妥后再操作。 [Volvo 的诊断口说明](https://www.volvocars.com/tw/support/car/ex30/article/47d2c97fd33effd3c0a8cc3718c999b7-e1da020cd919ef8bc0a8cc37305f60cc-8664b2fa77a7e089c0a8296870d1a409/)要求不要连接未经授权的设备。本项目没有获得 Volvo 认证，使用诊断功能前请向授权维修中心确认。无需接车即可测试屏幕、手机定位和地图。

## 准备哪些零件

| 部件 | 数量 | 实测规格和选购要点 |
| --- | ---: | --- |
| 高信 GX 7.84 英寸长条屏 | 1 | IPS，原生 400 × 1280，标称 900 亮度款，NV3051F，40 针 MIPI。横放后为 1280 × 400。实测转接排线标记为 GX-304004 / GX119。 |
| 高信 ESP32P4X_AIBox **R3** | 1 | ESP32-P4 v3.2，16 MB Flash，板载 ESP32-C5。购买时请按丝印核对，优先选配好转接排线、能点亮该屏且已装配套 C5 固件的套件。[主板资料](https://gitee.com/Ergou-/esp32-p4xc5-aibox) |
| [Vgate vLinker MC+](https://www.vgatemall.com/products-detail/i-5/) | 1 | 读取车辆数据时使用。R3 直接连接适配器的 BLE 接口，不需要另外制作 CAN 线。 |
| USB-C 数据线 | 1 | 实测用板上靠近按键、丝印 **UART** 的 USB-C 口烧录和供电。装壳前检查插头厚度。 |
| 3D 打印外壳与固定件 | 1 套 | A 前框、B 后托，8 处卡扣。外形约 215.4 × 77.0 × 20.0 mm。支架、引磁片或其他固定件另配。 |
| iPhone 与 Mac | 按需 | 地图、校时、日出日落换色和遥控需要 EX30 GPS。安装 App 需要 Mac、Xcode 和自己的开发签名。只用 MC+ 和实体按键时可以不带手机。 |

可以用「高信 GX 7.84 寸 400×1280 900 亮度 ESP32-P4-C5」和「Vgate vLinker MC+」查找配件。购买前请核对面板驱动、排线和主板版本。微雪 7B、HDMI 驱动板和其他同尺寸面板不能直接套用这个固件。

## 先在桌上试，再装壳

1. **核对硬件**。按[安装指南](docs/install.md)备份 P4，确认分区和 C5 状态，再更新 P4 应用。开机松开 BOOT，应进入 Drive，画面居中，两侧卡片各留 24 像素。
2. **试手机连接**。用 Xcode 安装 EX30 GPS，点「开始发送」，输入仪表上的六位配对码。选择「地图」可查看位置，选择「驾驶视角」可在车尾和侧前方 45° 间切换。
3. **先打小件**。用 [R3-FitCheck.3mf](enclosure/R3-FitCheck.3mf) 测试卡扣、插头和按键，再打 [R3-Full.3mf](enclosure/R3-Full.3mf)。使用当前居中版时无需给画面增加水平偏移。
4. **核对数据源**。在允许使用诊断设备且车辆停妥时，长按 BOOT 约 1.2 秒或在 App 中点「连接」。左侧出现 **OBD** 表示已读到车辆车速，R3 会记住适配器。只看到蓝牙连接图标时还不能据此判断读数有效。

## 屏幕上能看到什么

![侧前方 45 度驾驶页，模拟数据](gx784/preview-gx-front.png)

| 驾驶页 · 浅色 | 位置地图 · 虚构街区 |
| --- | --- |
| ![浅色驾驶页](gx784/preview-gx-front-day.png) | ![地图模拟页](gx784/preview-gx-map.png) |
| **能量回收** | **停车查看电池详情** |
| ![回收功率模拟页](gx784/preview-gx-regen.png) | ![电池详情模拟页](gx784/preview-gx-battery.png) |

- **车速与电耗**　优先用 OBD 车速，缺失时可使用手机 GPS。大字固定显示电池包净功率（kW），小字显示瞬时电耗（kWh/100 km）。低于 5 km/h 或数据不足时，小字显示短横线。标为 BMS 的电量可能与原车显示有差异。
- **地图与时钟**　iPhone 用 MapKit 生成位置地图，通过 BLE 发给仪表。它显示当前位置，不提供逐向导航。定位、后台运行和蓝牙传输会影响刷新。手机还会同步日期、时间和日出日落，支持手动选择白底或黑底。
- **功能边界**　车图和车道线是静态示意。当前没有实车挡位或车门状态。一次开关车门测试中未观察到对应变化。保留了停车时可手动启动的 [30 秒被动监听](gx784/README.md#30-秒被动监听)，它统计流量，不解析车门。

## 项目结构

| 路径 | 内容 |
| --- | --- |
| [gx784](gx784) | ESP-IDF 工程入口、屏幕初始化、界面、按键、时钟和监听 |
| [main](main) · [wide](wide) · [ws7b/main](ws7b/main) | 共享的手机协议、地图接收、车速历史、MC+ 通信和绘图代码。当前构建入口只有 gx784。 |
| [ios](ios) | EX30 GPS 的 Xcode 工程与 Swift 源码 |
| [enclosure](enclosure) | 3MF、STL、STEP、参数化 CAD 源码和装配图 |
| [tools](tools) | 模拟画面、离线测试和镜像检查工具 |

## 许可与署名

| 内容 | 许可证 |
| --- | --- |
| R3 固件、EX30 GPS、软件工具和测试 | [MPL 2.0](licenses/MPL-2.0.txt) |
| 3D 打印外壳、STEP、STL、3MF 和建模脚本 | [CERN-OHL-W 2.0](enclosure/NOTICE.md) |
| 原创说明文档与装配图 | [CC BY-SA 4.0](licenses/CC-BY-SA-4.0.txt) |

分发源码、固件或打印件前，请查看[许可范围与署名方式](LICENSE.md)和[第三方许可](THIRD_PARTY.md)。

提交问题时请注明板卡丝印、固件版本、App 版本和复现步骤。请先遮挡地图位置、蓝牙地址、配对码和车牌，不要上传整片 Flash 备份或签名资料。
