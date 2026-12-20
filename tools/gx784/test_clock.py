"""Phone clock frames, local scheduler and the reconnect deadlines, without hardware."""
from pathlib import Path
import subprocess as sp
from tempfile import TemporaryDirectory

root = Path(__file__).resolve().parents[2]
swift = r'''
import Foundation
let zone = TimeZone(secondsFromGMT: 8*3600)!
func sample(_ iso: String, _ choice: ThemeChoice = .automatic, lat: Double? = 39.9,
            lon: Double? = 116.4, tz: TimeZone = zone) -> SunClock {
    let result = SunClock(date: ISO8601DateFormatter().date(from:iso)!, zone:tz,
                          choice:choice, latitude:lat, longitude:lon)
    FileHandle.standardOutput.write(result.data)
    return result
}
let winter=sample("2026-12-21T04:00:00Z")
precondition(winter.isDay==true && (440...465).contains(winter.sunrise) && (999...1020).contains(winter.sunset))
let summer=sample("2026-06-21T12:30:00Z")
precondition(summer.isDay==false && (275...300).contains(summer.sunrise) && (1160...1195).contains(summer.sunset))
precondition(sample("2026-12-21T04:00:00Z",.night).isDay==false)
precondition(sample("2026-12-21T15:59:59Z",.day).isDay==true)
precondition(sample("2026-12-21T04:00:00Z",lat:nil).isDay==nil)
precondition(sample("2026-12-21T04:00:00Z",lat:89).isDay==false)
precondition(sample("2026-06-21T04:00:00Z",lat:89).isDay==true)
let west=sample("2026-06-22T02:00:00Z",lat:37.77,lon:-122.4,tz:TimeZone(secondsFromGMT:-7*3600)!)
precondition(west.isDay==true && (330...365).contains(west.sunrise))
for t:Double in [0,11.9,12,44,45,90] {
    func stale(_ c:Double?=nil,_ d:Double?=nil,_ r:Double?=nil,_ w:Double?=nil,_ paired:Bool=true) -> Bool {
        PhoneLinkHealth.stalled(now:t,connecting:c,discovering:d,reading:r,writing:w,paired:paired)
    }
    precondition(stale(0)==(t>=12) && stale(nil,0)==(t>=45))
    precondition(stale(nil,nil,0)==(t>=12) && stale(nil,nil,nil,0)==(t>=12))
    precondition(stale(nil,nil,nil,0,false)==(t>=45) && !stale())
}
'''
c = r'''
#include "gx_clock.h"
#include <stdio.h>
#include <assert.h>
int main(void) {
    uint8_t b[12];
    gx_clock_t clock={0};
    assert(!gx_local_minute(clock,9000000));
    for(int i=0;i<8;i++) {
        assert(fread(b,1,12,stdin)==12);
        assert(!gx_parse_clock(b,11,100,&clock));
        assert(gx_parse_clock(b,12,100,&clock));
        uint32_t m=gx_local_minute(clock,100);
        if (i==4) {
            assert(gx_daylight(clock,m,true) && !gx_daylight(clock,m,false));
        } else {
            bool expected=i==0||i==3||i==6||i==7;
            assert(gx_daylight(clock,m,!expected)==expected);
        }
        if (clock.mode==2) {
            assert(!gx_daylight(clock,clock.sunrise-1,true));
            assert(gx_daylight(clock,clock.sunrise,false));
            assert(gx_daylight(clock,clock.sunset-1,false));
            assert(!gx_daylight(clock,clock.sunset,true));
        }
        if (i==3) assert(m%1440==1439 && gx_local_minute(clock,1000100)==m+1);
    }
    b[8]=255;b[9]=255; assert(!gx_parse_clock(b,12,100,&clock));
    b[2]=4; assert(!gx_parse_clock(b,12,100,&clock));
    clock=(gx_clock_t){.mode=2,.sunrise=1410,.sunset=50};
    assert(gx_daylight(clock,1450,false) && !gx_daylight(clock,100,true));
    puts("Sunrise/sunset, overrides, time zones, no fix, midnight, polar days and phone deadlines OK");
}
'''
work=root/'.work'
work.mkdir(exist_ok=True)
with TemporaryDirectory(dir=work) as d:
    d=Path(d)
    (d/'main.swift').write_text(swift)
    (d/'test.c').write_text(c)
    sp.run(['swiftc','-module-cache-path',work/'swift-cache',root/'ios/EX30GPS/SunClock.swift',d/'main.swift','-o',d/'phone'],check=True)
    sp.run(['cc','-Wall','-Werror','-I'+str(root/'gx784/main'),d/'test.c','-o',d/'test'],check=True)
    sp.run([d/'test'],check=True,input=sp.check_output([d/'phone']))
