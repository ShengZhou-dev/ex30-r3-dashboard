# 安装与验证

**简体中文** · [English](install.en.md) · [项目许可](../LICENSE.md)

[首页](../README.md) · [操作手册](../gx784/README.md) · [打印说明](../enclosure/README.md) · [V0.5.9 下载页](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9)

## 1. 核对板卡并备份

以下流程只适用于已有兼容引导程序、原厂分区布局和可用 C5 从机固件的 **高信 ESP32P4X_AIBox R3**。示例使用 macOS、[ESP-IDF 5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/index.html) 和其中的 esptool 4.x。操作时断开车载供电，在桌上只用一根 USB 数据线接 **UART** 口。

| 核对项 | 本项目对应的硬件 |
| --- | --- |
| P4 | ESP32-P4 v3.2，16 MB Flash，保留原厂引导和分区表 |
| 屏 | 高信 7.84 英寸 NV3051F，400 × 1280，两条 MIPI DSI 通道，GX-304004 / GX119 转接排线 |
| P4 引脚 | 屏复位 GPIO26、背光 GPIO30、BOOT GPIO35。详见[板级入口](../gx784/main/main.c)。 |
| 无线 | ESP32-C5，ESP-Hosted，单线 SDIO，40 MHz。CLK、CMD、D0、D1 分别为 GPIO18、19、14、15，启动和复位为 GPIO53、54。 |

**先确认 C5。** 本项目只更新 P4。蓝牙需要 C5 运行支持 HCI over SDIO 的配套固件。首次使用可以请商家确认已装好。参考板使用[厂商仓库](https://gitee.com/Ergou-/esp32-p4xc5-aibox)的[配套镜像目录](https://gitee.com/Ergou-/esp32-p4xc5-aibox/tree/89a1dea377ffedca634fd261dc8caf50da641717/main/c5_firmware)。厂商主程序可能改写 C5，默认屏配置也可能不同。本文的 P4 备份不包含 C5，遇到无线芯片未识别请先核对板卡批次和厂商说明。

激活 ESP-IDF 5.5.4 环境后执行。请先用 `python -m serial.tools.list_ports -v` 查找实际串口，将下方示例替换成自己的端口。确保另一端没有开启串口监视器。

```sh
PORT=/dev/cu.usbmodemXXXX
python -m esptool --chip esp32p4 --port "$PORT" flash_id
```

确认芯片、容量、板卡和屏幕匹配后，创建独立目录备份。保管好备份，它可能含配对记录和设备标识，不要上传。

```sh
BACKUP_DIR=$(mktemp -d "$HOME/r3-backup.XXXXXX")
BACKUP="$BACKUP_DIR/p4-16mb.bin"
echo "$BACKUP"
python -m esptool --chip esp32p4 --port "$PORT" read_flash 0x0 0x1000000 "$BACKUP"
python -m esptool --chip esp32p4 --port "$PORT" verify_flash 0x0 "$BACKUP"
```

以下各节在同一个终端执行，保留 `PORT` 和 `BACKUP`。任何一步失败先停止。若设备是空白板、开启了安全启动或 Flash 加密、引导程序不明或分区不同，请联系供应商确认。不要强制写入，也不要整片擦除。

## 2. 选择应用来源

### 使用发布包

从 [Releases](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9) 下载 `EX30-R3-v0.5.9-firmware.zip`，校验发布页的 `SHA256SUMS.txt`。解压后进入包含 `check_flash.py` 的目录执行。

```sh
APP=ex30-r3-v0.5.9-app.bin
python check_flash.py --app "$APP" --backup "$BACKUP"
```

### 从源码编译

从仓库根目录执行。首次构建需要获取 [锁定的组件](../gx784/dependencies.lock)。目录名 `ws7b/main` 指共享的绘图与车况代码，构建目标始终是 R3。

```sh
./gx784/build.sh build
APP=gx784/build/ex30_gx784.bin
python tools/gx784/check_flash.py --build gx784/build --backup "$BACKUP"
```

检查工具只读取本地文件。它验证应用镜像、芯片类型、版本、长度和摘要，并比对备份中从 `0x8000` 开始的 3072 字节分区表。参考布局见 [partitions.csv](../gx784/partitions.csv)。它无法识别实际屏幕、引导兼容性或 C5 版本。仅在确认同一块板的备份、看到 `Backup partition layout matches` 且硬件也相符时继续。

## 3. 只更新 P4 应用

在刚才的目录内执行。下面只写入从 `0x10000` 开始的 factory 应用，保留原来的分区表、NVS 和 assets。保持供电直至写入和独立回读校验结束。

```sh
python -m esptool --chip esp32p4 --port "$PORT" write_flash 0x10000 "$APP"
python -m esptool --chip esp32p4 --port "$PORT" verify_flash 0x10000 "$APP"
```

启动时松开 BOOT，确认出现居中的 Drive 页。需要检查串口时使用 115200 波特率。正常启动依次能看到 `EX30 GX R3 V0.5.9`、`First 1280x400 dashboard frame presented`、`HCI over SDIO`、`Advertising EX30 GPS` 和 `MC+ startup`。屏幕先亮、蓝牙稍后启动属于正常情况。若只有画面而没有蓝牙，先检查 C5。

**回退**　保留对应板卡的原始备份。已有同板、同分区的上一版 P4 应用时，可按同样方法写回该应用并校验。不要把整片备份当应用写入 `0x10000`。如需原厂恢复，请按板卡供应商说明处理。

## 4. 安装 EX30 GPS

1. 用 Xcode 打开 [ios/EX30GPS.xcodeproj](../ios/EX30GPS.xcodeproj)，选择 EX30GPS target。最低部署版本是 iOS 17.0。
2. 在 Signing & Capabilities 选择自己的 Team，将示例 Bundle Identifier `org.example.ex30gps` 改为唯一标识。选择自己的 iPhone 编译运行。公开包未包含个人签名或已签名的 IPA。
3. 在 iPhone 打开蓝牙，启动 App，点「开始发送」。首次配对时输入仪表显示的六位码。若要使用地图，允许使用期间的精确定位。开启地图后，在「R3 仪表」选择「地图」。
4. 在中国大陆可对照系统地图检查「中国大陆地图校正」开关，境外关闭。锁屏或后台时无法保证底图连续刷新。显示陈旧位置时请回到前台核对定位。

连接后可在手机上选择驾驶视角、底色、亮度和 MC+ 状态。第一次使用前请看[按键与连接说明](../gx784/README.md)。只有在符合[车辆诊断口要求](https://www.volvocars.com/tw/support/car/ex30/article/47d2c97fd33effd3c0a8cc3718c999b7-e1da020cd919ef8bc0a8cc37305f60cc-8664b2fa77a7e089c0a8296870d1a409/)的情况下才使用车辆数据功能。

## 5. 开发者验证

以下命令在仓库根目录运行，无需连接设备。模拟测试需要 macOS、Clang、Swift、Python 3、NumPy 和 Pillow。最后一项还需要 `IDF_PATH` 和第 2 节的构建目录。

```sh
python3 tools/gx784/preview.py
python3 tools/gx784/test_remote.py
python3 tools/gx784/test_phone.py
python3 tools/gx784/test_clock.py
python3 tools/gx784/test_traffic.py
python3 tools/ws7b/test_map.py
python3 tools/ws7b/test_notifications.py gx784/build
```

模拟包括屏幕旋转与居中、功率单位、按键、MC+ 重连、手机遥控、日出日落、地图分包和被动监听。截图中的车速和地图均为模拟数据。另可用 `python3 tools/gx784/check_boot.py capture.log` 检查包含单次复位的串口日志。

V0.5.9 公开版重新构建时将共享代码中的本机文件路径改为相对标识。应用源码与实车版本一致，构建时间和文件摘要会不同。公开工程已通过 ESP-IDF 构建、模拟测试和 Xcode 无签名 Release 编译，公开二进制未单独复刷上车。
