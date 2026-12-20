"""Compile the real projection and packet writer in isolation on macOS."""
import subprocess
from pathlib import Path
root=Path(__file__).resolve().parents[2]
tmp=root/'.work'
tmp.mkdir(exist_ok=True)
s=(root/'ios/EX30GPS/PositionMap.swift').read_text()
swift=tmp/'ws7-map-test.swift'
swift.write_text('import Foundation\nimport CoreLocation\nenum DisplayTheme { case day, night }\n'+
                 s[s.index('enum MapProjection'):s.index('/// Basemaps')]+s[s.index('struct MapTransfer'):]+'''
let a = CLLocationCoordinate2D(latitude:39.915,longitude:116.404)
let b = MapProjection.display(a,mainland:true)
precondition(abs(b.latitude-39.9164043)<0.00001 && abs(b.longitude-116.4102445)<0.00001)
precondition(MapProjection.display(a,mainland:false).latitude==a.latitude)
let ny = CLLocationCoordinate2D(latitude:40.73,longitude:-73.99)
precondition(MapProjection.display(ny,mainland:true).longitude==ny.longitude)
let t = Date.now
let pin = MapMarker(id: 18, x: 440, y: 208, radius: 15)
let expected:[UInt8]=[184,1,208,0,15]
precondition(pin.coordinates==expected && pin.update(at:t).count==8)
for length in [1,256,10907,56765,65535] {
    let data = Data((0..<length).map { UInt8(truncatingIfNeeded:$0) })
    for payload in [20,182,253,512] {
        for marker: MapMarker? in [nil,pin] {
            var transfer=MapTransfer(data,fix:t,theme:.day,marker:marker)
            let header=transfer.next(maximum:payload,now:t)!
            precondition(header.count==(marker == nil ? 5:11) && header[0]==(marker == nil ? 1:6))
            precondition(Int(header[1]) + 256*Int(header[2])==length)
            if marker != nil { precondition(Array(header.suffix(6))==[18]+expected) }
            var copy = Data()
            while let next=transfer.next(maximum:payload,now:t) {
                precondition(next.count<=payload && next[0]==2 && Int(next[1])+256*Int(next[2])==copy.count)
                copy.append(next.dropFirst(3))
            }
            precondition(copy==data && transfer.finished)
        }
    }
}
var stale=MapTransfer(Data([1,2]),fix:t,theme:.night,marker:pin)
precondition(stale.next(maximum:253,now:t.addingTimeInterval(15))==nil)
print("Coordinate test vector, disabled and overseas guards, 40 map/MTU combinations, expiry OK")
''')
subprocess.run(['swift','-module-cache-path',str(tmp/'swift-cache'),str(swift)],cwd=root,check=True)
