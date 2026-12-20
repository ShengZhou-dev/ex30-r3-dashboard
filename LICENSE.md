# EX30 R3 · 许可范围 / Licensing

Copyright © 2026 [ShengZhou-dev](https://github.com/ShengZhou-dev)

[中文首页](README.md) · [English home](README.en.md) · [Third-party notices](THIRD_PARTY.en.md)

以下许可分别适用于本项目中作者有权授权的部分，包括 [V0.5.9](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9) 中对应的原创内容。按所使用的文件选择对应条款。各项许可均允许在遵守条款的前提下商用。

These grants cover the original work that the author has the right to license, including the corresponding material in the [v0.5.9 release](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/tag/v0.5.9). The applicable license depends on the component. Each permits commercial use subject to its terms.

| 范围 / Scope | 许可证全文 / License text |
| --- | --- |
| P4 固件、EX30 GPS、软件工具与测试 / Firmware, iOS app, software tools and tests | [MPL-2.0](licenses/MPL-2.0.txt) |
| 可打印外壳与建模源码 / Printable enclosure and parametric design source | [CERN-OHL-W-2.0](licenses/CERN-OHL-W-2.0.txt) |
| 原创文档和装配图 / Original documentation and assembly illustrations | [CC-BY-SA-4.0](licenses/CC-BY-SA-4.0.txt) |

## 软件 / Software

The original software in `gx784/`, `main/`, `wide/`, `ws7b/`, `ios/` and `tools/` is licensed under the [Mozilla Public License 2.0](licenses/MPL-2.0.txt). This includes original code, project and build files, tests, and original application assets, subject to the exceptions below. The following Exhibit A notice applies to the covered files.

> This Source Code Form is subject to the terms of the Mozilla Public
> License, v. 2.0. If a copy of the MPL was not distributed with this
> file, You can obtain one at http://mozilla.org/MPL/2.0/.

分发固件或 App 时，请告知接收者如何取得 MPL 覆盖的对应源码。对其中受许可文件的修改须按 MPL 提供。外壳建模脚本按下方硬件条款授权。

When distributing executables, tell recipients how to obtain the corresponding MPL-covered source, including changes to covered files, under the MPL. The enclosure generator is covered by the hardware grant below.

## 外壳 / Enclosure

The original enclosure design in `enclosure/CAD/` (including `r3_case.py` and the STEP files), `enclosure/STL/` and `enclosure/*.3mf` is licensed under the [CERN Open Hardware Licence Version 2 – Weakly Reciprocal](licenses/CERN-OHL-W-2.0.txt). This covers both the fit check and the complete enclosure.

**Source Location** · [github.com/ShengZhou-dev/ex30-r3-dashboard/tree/main/enclosure](https://github.com/ShengZhou-dev/ex30-r3-dashboard/tree/main/enclosure)

交付打印件时，请向接收者提供对应的完整设计源文件，或告知获取地址。若修改了设计，请标明日期和改动，并根据硬件许可提供修改版设计源文件。详见[外壳声明](enclosure/NOTICE.md)。

When supplying printed parts, provide the Complete Source or notify recipients of its Source Location. For modified designs, identify the changes and date, and provide the corresponding modified design under the hardware license. See the [enclosure notice](enclosure/NOTICE.md).

## 说明与插图 / Documentation and illustrations

The project's original documentation in both languages, including the READMEs, `docs/`, assembly HTML, `enclosure/images/` and `gx784/preview-*.png`, is licensed under [Creative Commons Attribution-ShareAlike 4.0 International](licenses/CC-BY-SA-4.0.txt). This grant covers the original explanatory content. Embedded software and third-party material retain their respective licenses.

建议署名 / Suggested credit — [EX30 R3 Dashboard](https://github.com/ShengZhou-dev/ex30-r3-dashboard) by ShengZhou-dev, [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/).

分享时请保留署名、原作和许可链接，标明修改。分享改编作品时须按相同或兼容的许可授权。

When sharing, retain attribution, link to the source and license, and indicate changes. Share adaptations under the same or a compatible license.

## 例外 / Exceptions

字体、第三方组件、上游许可文本和声明各自沿用原条款。上述授权不授予第三方商标或地图数据的权利，也不表示厂商认可本项目。请参阅[第三方说明](THIRD_PARTY.md)。

Fonts, third-party components, license texts and upstream notices retain their own terms. These grants confer no rights to third-party trademarks or map data and imply no manufacturer endorsement. See [third-party notices](THIRD_PARTY.en.md).

The full license texts linked above govern. 各项许可条款以所链接的完整原文为准。
