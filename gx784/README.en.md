# R3 controls and troubleshooting

[简体中文](README.md) · **English** · [Home](../README.en.md) · [Installation](../docs/install.en.md) · [Enclosure](../enclosure/README.en.md) · [Licenses](../LICENSE.md)

The R3 starts on **Drive**. The default illustration shows the rear of the EX30 from slightly above. Choose the 45° front view on the phone to change it. The R3 remembers your choice. The display is centered at 1280 × 400. Readings and streets in these previews are simulated.

![Drive with the front three-quarter illustration](preview-gx-front.png)

[Light theme](preview-gx-front-day.png) · [Rear view](preview-gx-drive.png) · [Vehicle illustration](ex30-front-45.png)

## BOOT button

Leave BOOT released during power-up. The board uses GPIO35 to select its [boot mode](https://docs.espressif.com/projects/esptool/en/latest/esp32p4/advanced-topics/boot-mode-selection.html) at reset. Wait for Drive to appear and adjust the settings while parked.

| Gesture | Action |
| --- | --- |
| Short press | Cycle through Drive → Map → History → Drive. Battery details appear after History only with a fresh OBD reading of 0 km/h. |
| Hold for about 1.2 seconds | Search for or retry the MC+. During a search, this cancels it. While connected, it disconnects the adapter. During passive monitoring it requests a stop. |
| Double press | Cycle through 100%, 75%, 50% and 25% brightness. The R3 remembers the level. It dims pixels while keeping the existing backlight switching behavior. |

## Using the iPhone

Use EX30 GPS v0.5.8 with R3 firmware v0.5.9. Turn off other nearby displays named EX30 GPS. Tap **开始发送** (Start sending) and enter the six-digit pairing code from the dashboard when prompted. Once the phone receives the status, the **R3 仪表** (R3 dashboard) panel appears. The app polls the status about once per second while in the foreground, so button presses also show up on the phone.

| Label in the app | Action |
| --- | --- |
| 驾驶 · 地图 · 车速历史 · 电池详情 | Select Drive, Map, Speed history or Battery details. Battery details require a fresh OBD speed of zero. |
| 驾驶视角 | Choose 车尾俯视 (rear view) or 侧前方 45° (front three-quarter view). The display returns to Drive and saves the selection. |
| 仪表底色 | 日出日落 follows sunrise and sunset. 白底 and 黑底 lock the light and dark themes. Select 日出日落 again to restore automatic switching. |
| 画面亮度 | Select 25%, 50%, 75% or 100%. BOOT controls the same setting. |
| 重新搜索仪表 | Re-scan for the dashboard from the phone. This keeps the MC+ connection and saved adapter intact. |
| vLinker MC+ | 连接 starts a search. 取消搜索 and 取消连接 cancel the current attempt. 断开 disconnects. 重试 retries. |
| 停止发送 | Stop the phone feed. The R3 can continue talking to the MC+. |

## Connecting the MC+ and checking the readings

Follow [Volvo’s diagnostic port instructions](https://www.volvocars.com/uk/support/car/ex30/article/47d2c97fd33effd3c0a8cc3718c999b7-e1da020cd919ef8bc0a8cc37305f60cc-8664b2fa77a7e089c0a8296870d1a409/). Use vehicle data only with authorized equipment. The R3 connects directly to the adapter. Park before changing connections and rely on the factory instruments.

1. **First connection.** With the adapter awake and advertising, hold BOOT for about 1.2 seconds or tap **连接**. A green **MC+** indicates a readable response. **OBD** on the left confirms a vehicle-speed reading. The R3 remembers the adapter even when that reading is zero.
2. **Later starts.** The R3 searches automatically without the phone. **Auto MC+** means searching. **Retrying MC+** means waiting. It retries up to five times after delays of 2, 4, 8, 16 and 30 seconds. Each scan lasts up to 20 seconds. If all retries fail, the record remains. Check the reason on Drive and hold BOOT to try again.
3. **Forget the adapter.** Cancel the MC+ connection or disconnect it manually with the app or BOOT. To restore automatic reconnection, connect manually and wait for a valid OBD speed.

**Power and consumption.** The large number is net pack power in kW. A blue bar above zero shows discharge and a green bar below zero shows regeneration. The smaller reading is instantaneous consumption in kWh/100 km. A dash appears below 5 km/h, after 1.8 seconds without a speed update, when only phone speed is available, or when the speed and power samples are too far apart in time. GPS speed is never used to calculate consumption.

**Battery.** The car’s dashboard charge reading takes priority. **BMS** identifies the fallback battery management system value, which can differ from the factory display. Battery details close when the vehicle starts moving or the OBD speed expires.

[Startup](preview-gx-startup.png) · [Low speed](preview-gx-slow.png) · [Retry](preview-gx-retry.png) · [Regeneration](preview-gx-regen.png) · [History](preview-gx-history.png) · [Battery](preview-gx-battery.png)

## Map, clock and theme

- **Map.** Enable **向仪表发送苹果地图** (Send Apple Maps to the display). Tap **地图** or short-press BOOT from Drive. Receiving a map alone leaves Drive selected. The R3 accepts 880 × 416 snapshots and legacy 640 × 304 snapshots, with separate position updates. The map can shrink to keep the marker clear of the clock and side panels while retaining attribution.
- **Stale position.** After 15 seconds the marker turns gray and **Last fix** appears in orange. The map clears when the phone disconnects. If the image stops updating, check precise location and bring the app to the foreground. Outside mainland China turn off **中国大陆地图校正** (Mainland China map correction).
- **Clock.** The paired phone sets the date and local time over the encrypted link without needing a GPS fix. The R3 advances the clock across midnight while powered. After a power cycle, the clock stays hidden until the next sync.
- **Sunrise and sunset.** The app uses the phone’s location, date and time zone with [NOAA’s solar calculation](https://gml.noaa.gov/grad/solcalc/solareqns.PDF). Map correction does not affect this calculation. The clock message contains local time, mode and sunrise/sunset times without coordinates. Without a location fix the current theme stays in effect. After disconnection, the last schedule remains active while the display has power. A manual override can help in garages.

## Reconnecting after the car has been locked

If the R3 shows **MC+** and **OBD** but the phone cannot find it, open EX30 GPS and tap **重新搜索仪表**. Leave the MC+ controls alone. If you previously stopped sending or closed the app, tap **开始发送** again.

The app checks for stalled connections while running and when it returns to the foreground. It re-scans after 12 seconds of stalled connection or paired communication and allows 45 seconds for initial discovery and pairing. The R3 checks advertising every two seconds and releases an idle phone session after 90 seconds. The two Bluetooth links are managed independently.

## 30-second passive traffic check

This optional test counts visible CAN traffic. An on-car door test showed no identifiable change in the counters. The test does not decode door or gear states. [The door illustration](preview-gx-door-demo.png) is a design mock-up. Always check the vehicle itself.

1. Where diagnostic use is authorized, park safely, select **P**, and keep the vehicle awake. The MC+ must be connected and the R3 must have a fresh zero-speed reading. Speed alone cannot confirm Park.
2. Keep EX30 GPS sending in the foreground. Under **R3 仪表**, scroll below MC+ and tap **开始监听 30 秒** (Start monitoring). Confirm **已挂 P 挡，开始监听** only after selecting Park. The 30 seconds start when the R3 sends the monitoring command, after setup.
3. Remain stationary. Normal speed and battery polling pauses. The screen may show GPS speed or dashes. To stop early, tap **停止监听** or hold BOOT for about 1.2 seconds. Losing the phone link also requests a stop.
4. Wait for normal OBD readings to resume before leaving. If the MC+ fails to exit, disconnects unexpectedly or readings fail to return, stay parked and check the adapter. Reconnect manually only after confirming monitoring has stopped.
5. Open **最近一次监听报告** (Latest report) or tap **分享** (Share). The phone retains a text summary with valid frames, distinct IDs, unrecognized lines and three 10-second counts. Distinct IDs and unrecognized lines display up to 255+. The R3 temporarily deduplicates IDs in memory. It does not store raw frames or forward them to the phone.

| Result | Interpretation |
| --- | --- |
| Valid frames | Some traffic is visible. Counts alone cannot identify a door signal. |
| Full 30 seconds with zero frames | This interface and protocol showed no traffic during the test. Other networks may still carry data. |
| Unrecognized lines only | The parser could not classify the input. Broadcast visibility is unknown. |
| Setup rejected, overflow, disconnect or interruption | The incomplete result is useful only for troubleshooting. |

Normal dashboard operation makes vehicle read requests. For this check the R3 waits for pending reads to finish and asks the adapter to set silent mode, filters and frame format. The timed window issues no vehicle diagnostic requests. On exit the R3 waits for the adapter prompt before initializing normal polling again. Polling remains stopped if the exit cannot be confirmed.

[Adapter reference](https://www.vgatemall.com/products-detail/i-5/) · [ELM327 command reference](https://www.elmelectronics.com/wp-content/uploads/2016/07/ELM327DSH.pdf#page=19) · [Vehicle data references](../THIRD_PARTY.en.md)
