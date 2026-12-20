# R3 snap-fit enclosure

[简体中文](README.md) · **English** · [Home](../README.en.md) · [Design license](NOTICE.md) · [Print kit](https://github.com/ShengZhou-dev/ex30-r3-dashboard/releases/download/v0.5.9/R3-Case-Print-Kit.zip) · [Fit check](R3-FitCheck.3mf) · [Full enclosure](R3-Full.3mf) · [STEP and CAD source](CAD)

![Rear tray above the front bezel, both in print orientation](images/parts.png)

The rear tray (B, top) snaps into the front bezel (A, bottom) at eight points. Each 3MF includes two separate objects in print orientation. Import in millimeters at **100% scale**. [Individual STL files](STL) are also available.

For the illustrated English guide, [download the current repository](https://github.com/ShengZhou-dev/ex30-r3-dashboard/archive/refs/heads/main.zip), extract it and open `enclosure/assembly.en.html` in a browser. Keep the adjacent `images`, `STL` and `CAD` folders in place. The original v0.5.9 print kit contains the same models with a Chinese offline guide.

## Measure first

| Feature | Design dimension |
| --- | --- |
| Assembled case | 215.4 × 77.02 × 20 mm |
| Bare panel | 206.18 × 67.8 × 4.6 mm |
| Active area | 190.08 × 59.4 mm |
| Window at the glass | 191.5 × 60.6 mm |
| Display face to inside of rear wall | 15.6 mm |
| Shared bottom opening | About 50 × 11.2 mm, extending 28–78 mm left from the right edge of the bare panel |

The window follows the active area on the glass. R3 firmware v0.5.9 has zero horizontal offset. If one side is obscured, check the flex orientation, seating and slicer scale. Panel batches may vary.

## Print and fit

1. **Print the right-hand fit check first.** Each test piece is 104.7 mm long. Disconnect power and fit the parts to the right end. Check plug clearance, clips, BOOT and reset button travel, and clearance around the PCB and flex. The test tray has an open back.
2. **Print the full pair.** Reference settings are PETG, a 0.4 mm nozzle, 0.20 mm layers, four walls, five top and bottom layers, 20% infill and no supports. Place the bezel’s front face and the tray’s flat back on the bed. A Bambu A1 slice estimated 93 g. Check your own printer and material settings.
3. **Assemble on a soft pad.** Remove burrs and stringing. Place the bezel face down and lower the panel into its seat, display side down. Viewed from the front, the flex wraps around the left edge and the USB-C cable enters at bottom right. Align the notch, inspect all four edges, and engage the clips along the rim. If you feel resistance, stop and inspect. Avoid pressing on the glass.
4. **Check the corners.** Plug into UART and check for clipping and sideways pressure on the connector. Before removing the case, unplug it. Insert a thin plastic pick at the shallow lower slots and release the clips in turn.

![Bottom opening for two USB-C ports and the buttons](images/ports.png)

Choose a mount and adhesive suitable for the assembly’s weight, temperature and vibration. Keep clear of the steering wheel, pedals, airbags and sight lines. The case has not undergone automotive heat, vibration or crash qualification.

## Adjust the design

The [bezel STEP](CAD/R3-Full-A-Bezel.step) and [tray STEP](CAD/R3-Full-B-Tray.step) share assembly coordinates. The [parametric generator](CAD/r3_case.py) overwrites model files, so run it in a new copy. These commands start at the repository root and use Python 3.12.

```sh
python3.12 -m venv .venv-case
. .venv-case/bin/activate
python -m pip install numpy trimesh==5.2.5 cadquery-ocp-novtk==8.0.1.1.0
mkdir -p .work
CASE_COPY=$(mktemp -d .work/case-copy.XXXXXX)
cp -R enclosure/. "$CASE_COPY/"
python "$CASE_COPY/CAD/r3_case.py"
```

The generator checks solid validity, part interference and watertight meshes. Print another fit check after changing dimensions. The [enclosure design license](NOTICE.md) covers the models and generator. The [documentation license](../LICENSE.md) covers the guide and original illustrations.
