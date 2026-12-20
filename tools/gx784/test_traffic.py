"""Replay R3 firmware notifications and pass the binary reports to the actual iPhone decoder."""
from pathlib import Path
from tempfile import TemporaryDirectory
from subprocess import run, check_output
root=Path(__file__).resolve().parents[2]
work=root/'.work'
work.mkdir(exist_ok=True)
swift=r'''
import Foundation
let reports=Array(FileHandle.standardInput.readDataToEndOfFile())
precondition(reports.count==30)
func status(_ offset: Int, moving: Bool=false) -> R3Status {
    var b:[UInt8] = [0x52,1,0,100,6,moving ? 0 : 1,0,0,0,1]
    b+=Array(reports[offset..<(offset+10)])
    return R3Status(Data(b))!
}
let listening=status(0)
let complete=status(10)
let empty=status(20)
precondition(listening.traffic!.active && listening.traffic!.elapsed==29)
precondition(complete.traffic!.bins == [2,1,2] && complete.traffic!.total==5)
precondition(complete.traffic!.distinct==3 && complete.traffic!.rejected==3)
precondition(empty.traffic!.finished && empty.traffic!.total==0)
precondition(R3Action.traffic(true).packet(for:complete,sequence:9)==Data([0x52,1,5,1,9,0]))
precondition(R3Action.traffic(true).packet(for:status(10,moving:true),sequence:9)==nil)
precondition(R3Action.traffic(false).packet(for:listening,sequence:10)==Data([0x52,1,5,0,10,0]))
precondition(R3Action.traffic(true).packet(for:listening,sequence:10)==nil)
precondition(R3Action.adapter(false).packet(for:listening,sequence:10)==nil)
precondition(TrafficReport([4,29,0,0,0,0,0,0,0,0])==nil)
precondition(TrafficReport([4,30,0,0,0,0,0,0,1,0])==nil)
precondition(TrafficReport([99,30,0,0,0,0,0,0,0,0])==nil)
print(complete.traffic!.summary)
print(empty.traffic!.summary)
'''
with TemporaryDirectory(dir=work) as d:
    d=Path(d)
    for name in ['freertos/FreeRTOS.h','esp_log.h','esp_timer.h','host/ble_hs.h','nimble/nimble_port.h']:
        p=d/name
        p.parent.mkdir(parents=True,exist_ok=True)
        p.touch()
    run(['cc','-std=c11','-O1','-DEX30_GX784=1','-fsanitize=address,undefined','-I'+str(d),
         '-Itools/ws7b','-Iws7b/main','-Igx784/main','-Imain','tools/gx784/test_traffic.c',
         'gx784/main/traffic.c','ws7b/main/vehicle.c','-o',d/'mock'],cwd=root,check=True)
    data=check_output([d/'mock'])
    (d/'main.swift').write_text(swift)
    run(['swiftc','-module-cache-path',work/'swift-cache',root/'ios/EX30GPS/InstrumentRemote.swift',
         d/'main.swift','-o',d/'test'],check=True)
    run([d/'test'],input=data,check=True)
print('Mock 30s, polling exclusion, cancel, restore, stale/moving, unsupported, no prompt, overflow, loss and Swift decode OK')
