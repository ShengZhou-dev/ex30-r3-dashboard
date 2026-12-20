"""Pass the iPhone command bytes through the actual R3 parser, controls and encoder."""
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
root=Path(__file__).resolve().parents[2]
work=root/'.work'
work.mkdir(exist_ok=True)
c=r'''
#include "controls.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    cluster_t ui={.page=DRIVE,.brightness=100,.link=IDLE,.phone.status=DISPLAY_TRACKING};
    gx_command_t cmd;
    uint8_t input[GX_COMMAND_SIZE],output[GX_STATUS_SIZE];
    uint8_t test[]={0x52,1,GX_PAGE,0,1,0};
    assert(!gx_parse(test,5,&cmd) && !gx_parse(test,7,&cmd));
    for(int op=0;op<256;op++) for(int val=0;val<256;val++) {
        test[2]=op; test[3]=val;
        int valid=(op==1 && val<=3)||(op==2 && val && val<=100 && val%25==0)||((op==3 || op==4 || op==5) && val<=1);
        assert(gx_parse(test,6,&cmd)==valid);
    }
    assert(gx_apply(&ui,(gx_command_t){GX_PAGE,3,1})==GX_NEEDS_STOP);
    assert(gx_apply(&ui,(gx_command_t){GX_TRAFFIC,1,1})==GX_NEEDS_STOP);
    ui.car.at[CAR_SPEED]=100;
    ui.car.value[CAR_SPEED]=16;
    assert(gx_apply(&ui,(gx_command_t){GX_PAGE,3,1})==GX_NEEDS_STOP);
    ui.link=LIVE;
    assert(gx_apply(&ui,(gx_command_t){GX_TRAFFIC,1,1})==GX_NEEDS_STOP);
    ui.car.value[CAR_SPEED]=0;
    assert(gx_apply(&ui,(gx_command_t){GX_TRAFFIC,1,1})==GX_OK);
    ui.link=IDLE;
    ui.phone.status=DISPLAY_PAIRING;
    assert(gx_apply(&ui,(gx_command_t){GX_LEVEL,25,2})==GX_UNAVAILABLE);
    ui.phone.status=DISPLAY_TRACKING;
    int count=0;
    while (fread(input,1,sizeof input,stdin)==sizeof input) {
        assert(gx_parse(input,sizeof input,&cmd));
        uint8_t code=gx_apply(&ui,cmd);
        assert(code==GX_OK);
        if (cmd.operation==GX_ADAPTER) ui.link=cmd.value?SCANNING:IDLE;
        gx_encode(gx_snapshot(&ui,cmd.sequence,code),output);
        assert(fwrite(output,1,sizeof output,stdout)==sizeof output);
        assert(fputc(ui.angle,stdout)!=EOF);
        count++;
    }
    assert(count==12);
    ui.energy=true; ui.car.value[CAR_SPEED]=1;
    assert(gx_page_update(&ui,NONE) && !ui.energy && ui.page==DRIVE);
    return 0;
}
'''
swift=r'''
let legacy = R3Status(Data([0x52,1,0,100,2,1,0,0,0]))!
precondition(legacy.frontView == nil && R3Action.view(true).packet(for:legacy,sequence:1)==nil)
precondition(R3Status(Data([0x52,1,0,100,2,1,0,0,0,2]))==nil)
let input = R3Status(Data([0x52,1,0,100,2,1,0,0,0,0]))!
let moving = R3Status(Data([0x52,1,0,100,2,0,0,0,0]))!
precondition(R3Action.page(.battery).packet(for:moving,sequence:1)==nil)
precondition(R3Action.brightness(99).packet(for:input,sequence:1)==nil)
precondition(R3Action.adapter(false).packet(for:input,sequence:1)==nil)
precondition(R3Status(Data([0x52,1,0,100,12,0,0,0,0]))==nil)
precondition(R3Status(Data([0x52,1,0,100,2,0,0,0]))==nil)
let pages:[R3Page]=[.map,.history,.battery,.drive,.drive,.drive,.drive,.drive,.drive,.drive,.drive,.drive]
let levels=[100,100,100,100,25,50,75,100,100,100,100,100]
let actions:[R3Action]=[.page(.map),.page(.history),.page(.battery),.page(.drive),
    .brightness(25),.brightness(50),.brightness(75),.brightness(100),.adapter(true),.adapter(false),.view(true),.view(false)]
var state=input
let received=FileHandle.standardInput.readDataToEndOfFile()
for i in 0..<actions.count {
    let seq=UInt16(510+i)
    let status=R3Status(Data([0x52,1,pages[i].rawValue,UInt8(levels[i]),i==8 ? 3:2,1,
                              UInt8(truncatingIfNeeded:seq),UInt8(seq>>8),0,i==10 ? 1:0]))!
    if received.isEmpty {
        FileHandle.standardOutput.write(actions[i].packet(for:state,sequence:seq)!)
    } else {
        precondition(received.count==120 && R3Status(received.subdata(in:10*i..<10*i+10))==status)
    }
    state=status
}
'''
with TemporaryDirectory(dir=work) as tmp:
    tmp=Path(tmp)
    (tmp/'main.swift').write_text('import Foundation\n'+swift)
    (tmp/'test.c').write_text(c)
    def run(args,**kwargs):
        return subprocess.run(args,cwd=root,check=True,**kwargs)
    run(['cc','-std=c11','-Wall','-Werror','-O1','-fsanitize=address,undefined','-DEX30_GX784=1',
         '-Igx784/main','-Iws7b/main','-Imain','-Iwide',tmp/'test.c','gx784/main/controls.c','-o',tmp/'board'])
    run(['swiftc','-module-cache-path',work/'swift-cache','ios/EX30GPS/InstrumentRemote.swift',
         tmp/'main.swift','-o',tmp/'phone'])
    commands=run([tmp/'phone'],input=b'',capture_output=True).stdout
    response=run([tmp/'board'],input=commands,stdout=subprocess.PIPE).stdout
    run([tmp/'phone'],input=response)
    print('Swift to C to Swift: 12 operations, 65536 command/value pairs, pairing, speed and invalid replies OK')
