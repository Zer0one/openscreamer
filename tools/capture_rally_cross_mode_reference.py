"""Capture STARTL replay headers on the same Time Attack to Arcade menu route."""
import json
import struct
import time

from capture_rally_attract_reference import arguments
from capture_rally_spring_reference import capture


def run(output,tmp,base,cmd,arm,wait,read,word,key,active):
    def at(pc):
        return f'\n160 {base+pc:x}\n' in cmd('EXEC EV CS EIP')
    def advance(pc,button):
        cmd('BREAK')
        arm(pc)
        for _ in range(65):
            if at(pc):break
            key(button)
        wait([pc],4)
    def select(number):
        for _ in range(10):
            if word(active)==number:return
            key('RIGHT')
        raise RuntimeError('Main selection '+str(word(active)))
    def header(name):
        data=b''.join(read(word(base+op),n) for op,n in
                      [(0x29f84,168),(0x29fa8,168),(0x29f5b,380)])
        (output/(name+'.bin')).write_bytes(data)
        return data[336:]
    select(2)
    advance(0x3ddf4,'ENTER')
    previous=header('attack')
    assert struct.unpack_from('<I',previous,0x120)[0]==4
    cmd('EXEC BPDEL *')
    cmd('EXEC RUN')
    time.sleep(1)
    advance(0x3d838,'ESC')
    arm(0x3db3b)
    time.sleep(.4)
    key('UP')
    key('ENTER')
    wait([0x3db3b],8)
    assert '\n3\n' in cmd('EXEC EV EAX')
    arm()
    time.sleep(.9)
    advance(0x30610,'ESC')
    arm()
    time.sleep(.6)
    select(0)
    advance(0x3ddf4,'ENTER')
    current=header('arcade')
    assert struct.unpack_from('<I',current,0x120)[0]==1
    slots=[struct.unpack_from('<I',current,32+i*44)[0] for i in range(6)]
    print('Arcade slots after Time Attack:',slots)
    result=dict(slots=slots,splits=struct.unpack_from('<5f',current,0x12c),
                replay_name=current[0x144:0x158].hex(),show_ghost=struct.unpack_from('<I',current,0x160)[0])
    (output/'result.json').write_text(json.dumps(result,indent=2)+'\n')


if __name__=='__main__':
    p=arguments()
    p.set_defaults(pro_track=None,fresh_profile=True)
    args=p.parse_args()
    if args.exe!='STARTL':p.error('These menu and recorder addresses belong to STARTL')
    capture(args,main_probe=run)
