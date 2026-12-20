# R3 卡扣式外壳

**简体中文** · [English](README.en.md) · [项目许可](../LICENSE.md)

[外壳许可](NOTICE.md) · [返回项目](../README.md) · [下载打印套件](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/download/v0.5.9/R3-Case-Print-Kit.zip) · [试装 3MF](R3-FitCheck.3mf) · [完整 3MF](R3-Full.3mf) · [STEP 与源码](CAD)

![前框及后托的打印朝向](images/parts.png)

上方是 B 后托，下方是 A 前框。两个零件用八处卡扣连接。3MF 包含两个独立物体，保留毫米单位、100% 比例和原来的打印朝向。也可以用 [STL 单件](STL)。下载套件后解压，在浏览器打开 `打印与装配.html` 即可离线查看图文说明。[当前源码](https://github.com/ShengZhou-dev/ex30-r3-dashboard/archive/refs/heads/main.zip)还包含英文离线指南 `enclosure/assembly.en.html`。

## 先量尺寸

| 部位 | 模型尺寸 |
| --- | --- |
| 完整外壳 | 215.4 × 77.02 × 20 mm |
| 裸屏建模尺寸 | 206.18 × 67.8 × 4.6 mm |
| 有效显示区 | 190.08 × 59.4 mm |
| 贴屏开窗 | 191.5 × 60.6 mm |
| 屏幕正面至背板内壁 | 15.6 mm |
| 底部共用开口 | 约 50 × 11.2 mm，距裸屏右端 28 至 78 mm |

开窗按显示区相对玻璃的位置建模。R3 V0.5.9 的画面水平偏置为零。若一侧被遮挡，先确认排线朝向、玻璃落槽和切片比例。不同批次可能有尺寸差异。

## 打印和试装

1. **先打右端试装件**。最长约 104.7 mm。断电拔线，套到屏幕右端，轻合前框和后托。检查插头能插到底、BOOT 和复位键可按下、排线与板角没有受力。试装件背面有镂空。
2. **再打完整件**。参考切片使用 PETG、0.4 mm 喷嘴、0.20 mm 层高、4 圈墙、顶底各 5 层、20% 填充、无支撑。前框装饰面和后托平背朝向打印板。Bambu A1 参考切片估算用料约 93 g，实际请按自己的机器和材料复核。
3. **装配**。清理毛刺，在软垫上将前框正面朝下，屏幕显示面朝下落入槽内。从正面看，排线绕过左端，USB-C 开口在右下方。对齐后托开口，沿外框逐段扣合。遇阻先检查板子、排线和卡扣，不按压玻璃。
4. **检查**。接上 UART 口，查看四角是否遮挡，检查线材不会侧推插座。拆卸时断电拔线，使用薄塑料拨片从下沿浅槽逐个松扣。

![双 USB-C 和按键的开口示意，接口位置需实物复核](images/ports.png)

平背便于另配支架。支架和胶贴要能承受实际温度、重量和振动。装车时避开气囊、方向盘、踏板和驾驶视线。模型未经过车规高温、振动或碰撞验证。

## 调整尺寸

[前框 STEP](CAD/R3-Full-A-Bezel.step) 和 [后托 STEP](CAD/R3-Full-B-Tray.step) 使用同一装配坐标系。参数化建模脚本在 [CAD/r3_case.py](CAD/r3_case.py)。先复制一份目录再执行，脚本会覆盖副本里的模型。以下命令在仓库根目录运行，使用 Python 3.12。

```sh
python3.12 -m venv .venv-case
. .venv-case/bin/activate
python -m pip install numpy trimesh==5.2.5 cadquery-ocp-novtk==8.0.1.1.0
mkdir -p .work
CASE_COPY=$(mktemp -d .work/case-copy.XXXXXX)
cp -R enclosure/. "$CASE_COPY/"
python "$CASE_COPY/CAD/r3_case.py"
```

脚本会检查实体有效性、装配干涉和网格封闭性。调整参数后，请重新打印试装件复核。
