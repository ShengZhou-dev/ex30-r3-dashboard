# Third-party components and credits

[简体中文](THIRD_PARTY.md) · **English** · [Home](README.en.md) · [Project licenses](LICENSE.md)

The [project license guide](LICENSE.md) covers the original software, enclosure design and documentation. Third-party material retains its own licenses and credits.

## Firmware and artwork

- [ESP-IDF v5.5.4](https://github.com/espressif/esp-idf/tree/v5.5.4) and [ESP-Hosted](https://github.com/espressif/esp-hosted-mcu) are from Espressif Systems and contributors. See [Apache License 2.0](licenses/Apache-2.0.txt). [dependencies.lock](gx784/dependencies.lock) identifies the component sources and versions. The build downloads the managed components.
- Component licenses and notices are included for [NimBLE](licenses/NimBLE-LICENSE.txt), [NimBLE NOTICE](licenses/NimBLE-NOTICE.txt), [FreeRTOS](licenses/FreeRTOS.md), [Newlib](licenses/Newlib.txt), [TinyCrypt](licenses/TinyCrypt.txt) and [Mbed TLS](licenses/MbedTLS.txt). This build uses the upstream Apache-2.0 option for Mbed TLS.
- The Barlow Project Authors provide [Barlow](https://github.com/jpt/barlow) under the [SIL Open Font License 1.1](assets/fonts/OFL.txt). [font.py](tools/ws7b/font.py) generates the glyph tables.
- The display initialization values come from the NV3051F panel configuration on the tested GX R3. See the [supplier project](https://gitee.com/Ergou-/esp32-p4xc5-aibox) for board information and C5 firmware. The repository excludes factory flash dumps and vendor C5 images.
- The vehicle illustrations include AI-generated artwork. The [test fixture](tools/wide/preview.py) draws fictional streets for the map previews. At runtime the iPhone requests location maps through MapKit. The repository contains no real map tiles.

## Implementation references

- The project consulted [EX30 data field notes](https://github.com/ifmeidan/ex-30-driver-display/blob/main/ex30-companion-runner/docs/pid_map.md) and [OBDb EX30](https://github.com/OBDb/Volvo-EX30). The actual polling list is in [vehicle.c](ws7b/main/vehicle.c).
- [Vgate vLinker MC+](https://www.vgatemall.com/products-detail/i-5/) and [adapter service layouts](https://buildforpeople.dev/docs/opencarmind/hardware/adapters.html) informed the BLE integration.
- Sunrise and sunset estimates follow [NOAA's solar position equations](https://gml.noaa.gov/grad/solcalc/solareqns.PDF).

All product names and trademarks belong to their respective owners. References identify the tested equipment and compatibility limits.
