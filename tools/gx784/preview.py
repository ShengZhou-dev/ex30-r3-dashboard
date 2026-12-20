"""Native GX rendering and BOOT-key tests. All readings and map features are synthetic."""
from pathlib import Path
import subprocess
import tempfile
import sys
import numpy as np
from PIL import Image

root = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(root/'tools/wide'))
from preview import example_map, rgb565

work = root/'.work'
work.mkdir(exist_ok=True)
with tempfile.TemporaryDirectory(dir=work) as tmp:
    for header in ('freertos/FreeRTOS.h','esp_log.h','esp_timer.h','host/ble_hs.h','nimble/nimble_port.h'):
        stub=Path(tmp)/header
        stub.parent.mkdir(parents=True,exist_ok=True)
        stub.touch()
    subprocess.run(['cc','-std=c11','-O1','-fsanitize=address,undefined','-I'+tmp,
        '-Itools/ws7b','-Iws7b/main','-Imain','tools/gx784/test_reconnect.c','ws7b/main/vehicle.c',
        '-o','.work/gx-reconnect'],cwd=root,check=True)
    subprocess.run(['.work/gx-reconnect'],cwd=root,check=True)
for variant in ('hd','old'):
    rgb565(example_map(False, native_7b=variant=='hd')).tofile(work/f'gx054-{variant}.input')
subprocess.run(['cc','-std=c11','-Wall','-Wextra','-Werror','-fsanitize=address,undefined','-O1',
    '-DEX30_GX784=1','-Igx784/main','-Iws7b/main','-Imain','-Iwide',
    'tools/gx784/test.c','gx784/main/controls.c','gx784/main/render_gx.c',
    'ws7b/main/vehicle.c','wide/speed_history.c','-lm','-o','.work/gx054-test'],cwd=root,check=True)
subprocess.run(['.work/gx054-test'],cwd=root,check=True)
for variant in ('startup','three','front','front-day','door-demo','drive','map','edge','legacy','history','regen','battery','fault','pair','slow','expired','retry'):
    f=np.fromfile(work/f'gx054-{variant}.rgb',dtype=np.uint16).reshape(400,1280).astype(np.uint32)
    rgb=np.stack([(f>>11)*255//31,((f>>5)&63)*255//63,(f&31)*255//31],axis=-1).astype(np.uint8)
    target=root/'gx784' if variant in ('startup','three','front','front-day','door-demo','drive','map','regen','battery','history','slow','retry') else work
    Image.fromarray(rgb).save(target/f'preview-gx-{variant}.png')
