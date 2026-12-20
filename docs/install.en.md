# Install and verify the R3 dashboard

[简体中文](install.md) · **English** · [Home](../README.en.md) · [Controls](../gx784/README.en.md) · [Enclosure](../enclosure/README.en.md) · [Release files](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9)

## 1. Identify the hardware and back up the P4

Use these steps only on a **GX ESP32P4X_AIBox R3** with a compatible bootloader, the original partition layout and compatible C5 firmware. The commands use macOS, [ESP-IDF 5.5.4](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32p4/get-started/index.html) and its esptool 4.x environment. Disconnect vehicle power. Work on a desk with one USB data cable plugged into **UART**.

| Check | Reference hardware |
| --- | --- |
| P4 | ESP32-P4 revision 3.2 with 16 MB flash, original bootloader and partition table |
| Display | GX 7.84-inch NV3051F, 400 × 1280, two MIPI DSI lanes, GX-304004 / GX119 adapter flex |
| P4 pins | Panel reset GPIO26, backlight GPIO30, BOOT GPIO35. See [board initialization](../gx784/main/main.c). |
| Wireless | ESP32-C5 with ESP-Hosted over 40 MHz 1-bit SDIO. CLK, CMD, D0 and D1 use GPIO18, 19, 14 and 15. C5 boot and reset use GPIO53 and 54. |

**Check the C5 first.** This project updates only the P4. Bluetooth requires compatible C5 firmware with HCI over SDIO. Ask the seller to confirm it is installed. The reference board used these [C5 images](https://gitee.com/Ergou-/esp32-p4xc5-aibox/tree/89a1dea377ffedca634fd261dc8caf50da641717/main/c5_firmware) from the [supplier project](https://gitee.com/Ergou-/esp32-p4xc5-aibox). The supplier's main application can overwrite the C5 and may default to another panel. A P4 backup excludes the C5. If the wireless chip is missing at startup, check the board revision and the supplier's instructions.

Activate ESP-IDF 5.5.4 and run `python -m serial.tools.list_ports -v`. Replace the placeholder below with your UART device and close other serial monitors.

```sh
PORT=/dev/cu.usbmodemXXXX
python -m esptool --chip esp32p4 --port "$PORT" flash_id
```

After checking the chip, flash size, board and panel, create a separate backup directory. Keep this file private because it can contain pairing records and device identifiers.

```sh
BACKUP_DIR=$(mktemp -d "$HOME/r3-backup.XXXXXX")
BACKUP="$BACKUP_DIR/p4-16mb.bin"
echo "$BACKUP"
python -m esptool --chip esp32p4 --port "$PORT" read_flash 0x0 0x1000000 "$BACKUP"
python -m esptool --chip esp32p4 --port "$PORT" verify_flash 0x0 "$BACKUP"
```

Keep this terminal open so `PORT` and `BACKUP` remain set. Stop on any error. If the board is blank, uses secure boot or flash encryption, has a different layout, or has an unknown bootloader, check with the supplier. Avoid forced writes and full-chip erases.

## 2. Choose one application source

### Use the release binary

Download `EX30-R3-v0.5.9-firmware.zip` from [Releases](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9). Compare its SHA-256 digest with the entry in `SHA256SUMS.txt`. Extract the archive and change to the directory containing `check_flash.py`.

```sh
APP=ex30-r3-v0.5.9-app.bin
python check_flash.py --app "$APP" --backup "$BACKUP"
```

### Build from source

Run the following from the repository root. The first build downloads the [pinned dependencies](../gx784/dependencies.lock). The `ws7b/main` folder contains shared drawing and vehicle code. The target here is the R3.

```sh
./gx784/build.sh build
APP=gx784/build/ex30_gx784.bin
python tools/gx784/check_flash.py --build gx784/build --backup "$BACKUP"
```

The offline checker reads local files. It verifies the application image, chip type, version, length and digest, and checks 3,072 bytes of the partition table at `0x8000` in the backup. See [partitions.csv](../gx784/partitions.csv). It cannot identify the panel, check bootloader compatibility or determine the C5 firmware version. Proceed only if the backup belongs to this board, the checker prints `Backup partition layout matches` and you have verified the hardware.

## 3. Update the P4 application

Stay in the directory used in the previous step. The following commands write the factory application at `0x10000` and verify it by reading it back. The partition table, NVS and assets remain intact. Maintain power until verification finishes.

```sh
python -m esptool --chip esp32p4 --port "$PORT" write_flash 0x10000 "$APP"
python -m esptool --chip esp32p4 --port "$PORT" verify_flash 0x10000 "$APP"
```

Release BOOT during startup. Look for a centered Drive page. A serial monitor at 115200 baud should show these messages in order.

1. `EX30 GX R3 V0.5.9`
2. `First 1280x400 dashboard frame presented`
3. `HCI over SDIO`
4. `Advertising EX30 GPS`
5. `MC+ startup`

The screen starts before Bluetooth. If you see the dashboard but cannot find it over BLE, check the C5.

**Rollback.** Keep the original backup for this board. If you have an earlier compatible application image for this layout, repeat the application write and verify steps with that file. Never write the entire flash backup to `0x10000`. Follow the board supplier's instructions for a complete factory restore.

## 4. Install EX30 GPS

1. Open [ios/EX30GPS.xcodeproj](../ios/EX30GPS.xcodeproj) in Xcode and select the EX30GPS target. The deployment target is iOS 17.0.
2. Under **Signing & Capabilities**, select your own Team and replace `org.example.ex30gps` with a unique bundle identifier. Select your iPhone, then build and run. The repository excludes personal signing credentials and signed IPA files.
3. Enable Bluetooth, launch EX30 GPS and tap **开始发送** (Start sending). Enter the six-digit code shown on the dashboard. For maps, allow precise location while using the app. Enable map sharing and choose **地图** (Map) under **R3 仪表** (R3 dashboard).
4. In mainland China, compare the blue dot with the system Maps app to check **中国大陆地图校正** (Mainland China map correction). Turn it off elsewhere. Map refreshes can pause in the background or when the phone locks. Bring the app to the foreground if the location looks stale.

Read the [controls guide](../gx784/README.en.md) before first use. Follow [Volvo's diagnostic port guidance](https://www.volvocars.com/uk/support/car/ex30/article/47d2c97fd33effd3c0a8cc3718c999b7-e1da020cd919ef8bc0a8cc37305f60cc-8664b2fa77a7e089c0a8296870d1a409/) before using vehicle data.

## 5. Developer checks

Run these from the repository root without attaching a device. The tests use macOS, Clang, Swift, Python 3, NumPy and Pillow. The last check also needs `IDF_PATH` and the build directory from step 2.

```sh
python3 tools/gx784/preview.py
python3 tools/gx784/test_remote.py
python3 tools/gx784/test_phone.py
python3 tools/gx784/test_clock.py
python3 tools/gx784/test_traffic.py
python3 tools/ws7b/test_map.py
python3 tools/ws7b/test_notifications.py gx784/build
```

The tests cover centering and rotation, power units, BOOT input, MC+ reconnection, phone control, solar times, map packets and passive monitoring. The previews use synthetic readings and streets. To check a serial log containing a single reset, run `python3 tools/gx784/check_boot.py capture.log`.

The v0.5.9 release build replaces local file paths in shared code with relative identifiers. It uses the application source tested in the car. The build time and digest differ. The public project passed ESP-IDF compilation, offline checks and an unsigned Xcode Release build. The rebuilt release binary has not had a separate vehicle test.

[Licenses](../LICENSE.md) · [Third-party notices](../THIRD_PARTY.en.md)
