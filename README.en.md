# EX30 auxiliary dashboard · 7.84-inch R3

[简体中文](README.md) · **English** · [Download v0.5.9](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9) · [Installation](docs/install.en.md) · [Printing](enclosure/README.en.md) · [Controls](gx784/README.en.md) · [Licenses](LICENSE.md)

This wide display puts speed and heading on the left, a car view, location map or speed history in the middle, and battery power, consumption and charge on the right. The R3 connects to the vLinker MC+ and the iPhone over two separate Bluetooth Low Energy connections. Once connected, the MC+ can keep supplying vehicle data even when the phone stops sending.

![A 3D rendering of the snap-fit enclosure with the simulated Drive screen](enclosure/images/front.png)

The prototype ran R3 firmware v0.5.9 and EX30 GPS v0.5.8 on one Volvo EX30 Single Motor Extended Range. The image above is a render of the printable design with simulated readings. Other board revisions, vehicle variants and software versions may behave differently.

> [!WARNING]
> This independent project is an auxiliary display. Rely on the car’s own instruments for speed and vehicle status. Keep the display and cable clear of your view, controls and airbag deployment paths. Adjust it only while parked. [Volvo’s diagnostic port guidance](https://www.volvocars.com/uk/support/car/ex30/article/47d2c97fd33effd3c0a8cc3718c999b7-e1da020cd919ef8bc0a8cc37305f60cc-8664b2fa77a7e089c0a8296870d1a409/) says to connect only authorized equipment. This project has no Volvo approval. Consult an authorized Volvo workshop before using the diagnostic port. You can test the display, GPS and map on a desk.

## Parts list

| Part | Qty | What to check |
| --- | ---: | --- |
| GX (高信) 7.84-inch IPS panel | 1 | Native 400 × 1280, sold as the 900-brightness variant. NV3051F controller, 40-pin MIPI connection, GX-304004 / GX119 markings on the tested adapter flex. Landscape output is 1280 × 400. |
| GX ESP32P4X_AIBox **R3** | 1 | ESP32-P4 revision 3.2, 16 MB flash and an onboard ESP32-C5. Check the PCB label. Ask the seller for a matched panel and flex cable, a working display and compatible C5 firmware. [Board reference](https://gitee.com/Ergou-/esp32-p4xc5-aibox) |
| [Vgate vLinker MC+](https://www.vgatemall.com/products-detail/i-5/) | 1 | Optional for vehicle data. The R3 connects directly to the adapter over BLE. No custom CAN cable is required. |
| USB-C data cable | 1 | The USB-C socket marked **UART**, next to the buttons, was used for programming and power. Check that the plug clears the enclosure. |
| Printed enclosure and mount | 1 set | Front bezel A and rear tray B, eight clips, approximately 215.4 × 77.0 × 20.0 mm assembled. Supply your own mount and fasteners. |
| iPhone and Mac | As needed | EX30 GPS runs on iOS 17 or later and provides maps, time, automatic day/night switching and remote controls. Build it with Xcode and your own signing team. The MC+ and BOOT button can operate without the phone. |

For Chinese marketplaces, useful search terms are **高信 GX 7.84 寸 400×1280 900 亮度 ESP32-P4-C5** and **Vgate vLinker MC+**. Match the panel controller, flex cable and board revision. This image is incompatible with the Waveshare 7B and HDMI controller boards.

## First setup

1. **Test the board on a desk.** [Back up the P4 and check the partition layout](docs/install.en.md) before updating the application. Release BOOT at power-on. Drive should open with a 24-pixel margin on either side.
2. **Pair the phone.** Install EX30 GPS with Xcode. Tap **开始发送** (Start sending) and enter the six-digit code from the display. Choose **地图** (Map) to view your location or **驾驶视角** (Driving view) to change the illustration.
3. **Check the fit.** Print [the right-hand test pieces](enclosure/R3-FitCheck.3mf) before [the full enclosure](enclosure/R3-Full.3mf). Check the clips, buttons and plug. Firmware v0.5.9 centers the picture without a horizontal offset.
4. **Confirm the speed source.** Where diagnostic use is authorized, park first and hold BOOT for about 1.2 seconds or tap **连接** (Connect). **OBD** beside the speed means the R3 has received a vehicle-speed reading and can remember the adapter. A Bluetooth link alone does not confirm a valid reading.

## Reading the display

![Simulated Drive screen with the 45-degree front view](gx784/preview-gx-front.png)

| Light theme | Location map with fictional streets |
| --- | --- |
| ![Light theme](gx784/preview-gx-front-day.png) | ![Illustrative map](gx784/preview-gx-map.png) |
| **Regeneration** | **Battery details while parked** |
| ![Power flowing back to the pack](gx784/preview-gx-regen.png) | ![Pack voltage, current, power and charge](gx784/preview-gx-battery.png) |

- **Speed and energy.** Vehicle speed takes priority, with phone GPS as a fallback. The large power reading stays in kW. The smaller instantaneous consumption reading uses kWh/100 km and shows a dash below 5 km/h or when samples are missing. Charge marked **BMS** can differ from the factory display.
- **Map and time.** EX30 GPS sends MapKit snapshots and position updates. This is a location display without turn-by-turn guidance. Background operation, GPS quality and BLE throughput affect refreshes. The phone also provides time and local sunrise and sunset for automatic theme changes.
- **Limits.** The car and lane markings are static illustrations. Live gear and door status are unavailable. Opening and closing the doors produced no identifiable change in the [30-second passive traffic check](gx784/README.en.md#30-second-passive-traffic-check). It counts traffic while parked without decoding the payloads.

## Project guide

| Path | Contents |
| --- | --- |
| [gx784](gx784/README.en.md) | ESP-IDF project, display initialization, renderer, controls, clock and traffic check |
| [main](main) · [wide](wide) · [ws7b/main](ws7b/main) | Shared phone protocol, map receiver, speed history, MC+ and drawing code. Build from `gx784`. |
| [ios](ios) | EX30 GPS Xcode project and Swift sources. The app interface is in Chinese. The [English controls guide](gx784/README.en.md) includes the labels shown on the phone. |
| [enclosure](enclosure/README.en.md) | 3MF, STL, STEP, parametric design source and illustrated assembly guide |
| [tools](tools) | Preview generator, offline tests and image checks |

## Licenses

[Software and tests · MPL 2.0](licenses/MPL-2.0.txt) · [Enclosure and CAD generator · CERN-OHL-W 2.0](enclosure/NOTICE.md) · [Original guides and illustrations · CC BY-SA 4.0](licenses/CC-BY-SA-4.0.txt)

Read the [scope and attribution details](LICENSE.md) and [third-party notices](THIRD_PARTY.en.md) before redistributing files or printed parts.

When reporting a problem, include the board revision, firmware and app versions, and steps to reproduce it. Redact locations, Bluetooth addresses, pairing codes and license plates. Keep full flash backups and signing files private.
