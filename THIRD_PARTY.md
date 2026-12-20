# 组件来源与许可说明

**简体中文** · [English](THIRD_PARTY.en.md) · [项目许可](LICENSE.md)

[项目许可](LICENSE.md)分别说明软件、外壳和文档的授权范围。下列第三方组件和素材各自保留原许可与署名。

## 固件与图形

- [ESP-IDF v5.5.4](https://github.com/espressif/esp-idf/tree/v5.5.4) 和 [ESP-Hosted](https://github.com/espressif/esp-hosted-mcu) 来自 Espressif Systems 及相关贡献者，参见 [Apache License 2.0](licenses/Apache-2.0.txt)。组件版本及源在 [dependencies.lock](gx784/dependencies.lock) 中。仓库不含下载的组件目录。
- 固件所用组件的许可及声明见 [NimBLE](licenses/NimBLE-LICENSE.txt)、[NimBLE NOTICE](licenses/NimBLE-NOTICE.txt)、[FreeRTOS](licenses/FreeRTOS.md)、[Newlib](licenses/Newlib.txt)、[TinyCrypt](licenses/TinyCrypt.txt)、[Mbed TLS](licenses/MbedTLS.txt)。Mbed TLS 采用上游提供的 Apache-2.0 选项。
- [Barlow](https://github.com/jpt/barlow) 字体由 The Barlow Project Authors 提供，采用 [SIL Open Font License 1.1](assets/fonts/OFL.txt)。字形表由 [font.py](tools/ws7b/font.py) 生成。
- 屏幕初始化参数依据实测高信 R3 的 NV3051F 面板配置整理。板级资料与 C5 镜像请查看[厂商工程](https://gitee.com/Ergou-/esp32-p4xc5-aibox)。项目不含原厂整片备份或厂商 C5 固件。
- 车型图用于演示驾驶视角，含 AI 生成的插图。示例地图由[测试脚本](tools/wide/preview.py)生成。App 在手机上通过 MapKit 请求位置地图，仓库不分发真实地图数据。

## 实现参考

- [EX30 字段实测记录](https://github.com/ifmeidan/ex-30-driver-display/blob/main/ex30-companion-runner/docs/pid_map.md) 和 [OBDb EX30](https://github.com/OBDb/Volvo-EX30) 提供了车型数据的参考。此项目实际轮询的读取项见 [vehicle.c](ws7b/main/vehicle.c)。
- [Vgate vLinker MC+](https://www.vgatemall.com/products-detail/i-5/) 与[适配器服务布局](https://buildforpeople.dev/docs/opencarmind/hardware/adapters.html)用于蓝牙适配器接入参考。
- 日出日落时间参考 [NOAA 太阳位置算法](https://gml.noaa.gov/grad/solcalc/solareqns.PDF)。

产品名和商标归各自权利人所有。列出名称是为了说明实测组合和兼容范围。
