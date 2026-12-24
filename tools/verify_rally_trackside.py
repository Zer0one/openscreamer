#!/usr/bin/env python3
"""Compare the five STARTL trackside pose routines and nearest-row selector to the native code."""
import ctypes as C
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from rally_f0_page_routes import profiles
from verify_rally_car import Original
from verify_series_camera_modes import fixtures, PAIRS

wrapper = """
#include "screamerrally/sr_race_trackside.h"
void pose(unsigned char *c,const unsigned char *object,int kind,float dt){
    rally_trackside_row row;
    rally_chase_pose p;
    float orbit[2],speed;
    int position[3],current,previous;
    memcpy(&row,c+0x60,32);row.kind=kind;
    memcpy(&p,c+0x48,24);memcpy(orbit,c+0x38,8);
    memcpy(position,object,12);memcpy(&speed,object+0x28,4);
    memcpy(&current,c+0x24,4);memcpy(&previous,c+0x28,4);
    rally_trackside_pose(&p,&row,position,speed,dt,current!=previous,orbit);
    memcpy(c+0x48,&p,24);memcpy(c+0x38,orbit,8);
}
int nearest(const unsigned char *rows,int count,int current,const int *position){
    rally_trackside cam={.count=count,.index=current};
    memcpy(cam.rows,rows,count*32);
    return rally_trackside_nearest(&cam,position);
}
"""


def main():
    data=Path(profiles['rally']['image']).read_bytes()
    assert hashlib.sha256(data).hexdigest()==profiles['rally']['image_sha256']
    orig=Original(data)
    rows=list(fixtures(128))
    report={}
    with tempfile.TemporaryDirectory() as tmp:
        library=Path(tmp)/'camera.dylib'
        subprocess.run(['cc','-shared','-O2','-ffp-contract=off','-Iport/src','-x','c','-',
                        '-o',str(library)],input=wrapper,text=True,check=True)
        native=C.CDLL(str(library))
        for kind,(name,_,entry,_) in enumerate(PAIRS[:5]):
            maximum=[0]*8
            for cam,car,body,_,dt in rows:
                c=C.create_string_buffer(bytes(cam))
                native.pose(c,bytes(body),kind,C.c_float(dt))
                orig.u.mem_write(orig.CAR,bytes(cam))
                orig.u.mem_write(0x260000,bytes(car))
                orig.u.mem_write(0x270000,bytes(body))
                orig.f(0x135d10,dt)
                orig.run(entry)
                result=orig.u.mem_read(orig.CAR,len(cam))
                for i,(at,f) in enumerate([(0x48,'i'),(0x4c,'i'),(0x50,'i'),(0x54,'f'),(0x58,'f'),(0x5c,'f'),(0x38,'f'),(0x3c,'f')]):
                    a=struct.unpack_from('<'+f,result,at)[0]
                    b=struct.unpack_from('<'+f,c,at)[0]
                    maximum[i]=max(maximum[i],abs(a-b))
            assert max(maximum[:3])==0 and max(maximum[3:])<.00005,(name,maximum)
            report[name]=dict(cases=len(rows),maximum_absolute_error=maximum)
        for track in (3,4,5):
            raw=Path(f'build/assessment/series/rally-dec/MAP{track}/CAMERAS{track}.MCM').read_bytes()
            count,=struct.unpack_from('<I',raw)
            fixtures_checked=0
            for offset in (0,64,10000):
                for idx in range(count):
                    cam,car,body,*_=rows[idx]
                    cam,body=bytearray(cam),bytearray(body)
                    cam[0x60:0x60+32*count]=raw[4:]
                    struct.pack_into('<i',cam,0xa60,count)
                    struct.pack_into('<i',cam,0x24,idx-1)
                    pos=list(struct.unpack_from('<3i',raw,4+idx*32))
                    pos[0]+=offset
                    struct.pack_into('<3i',body,0,*pos)
                    orig.u.mem_write(orig.CAR,bytes(cam))
                    orig.u.mem_write(0x260000,bytes(car))
                    orig.u.mem_write(0x270000,bytes(body))
                    orig.run(0x140e4)
                    chosen,=struct.unpack('<i',orig.u.mem_read(orig.CAR+0x24,4))
                    assert native.nearest(raw[4:],count,idx-1,(C.c_int*3)(*pos))==chosen,(track,idx,offset,chosen)
                    fixtures_checked+=1
            report[f'MAP{track}']=dict(cases=fixtures_checked,rows=count)
    output=Path('build/verification/rally-f1/trackside-oracles.json')
    output.parent.mkdir(parents=True,exist_ok=True)
    output.write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report))

if __name__=='__main__':
    main()
