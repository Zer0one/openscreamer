"""Compare the native DOS choices codec and score table initialization with five executables."""
import ctypes as C
import json
from pathlib import Path
import subprocess
import tempfile
from rally_f0_choice import exercise,rank_entries

size=34048
class Row(C.Structure):
    _fields_=[('time',C.c_float),('name',C.c_char*4),('replay',C.c_uint),('team',C.c_uint),('model',C.c_uint)]

def check(native,fixture):
    disk=C.create_string_buffer(size);encoded=C.create_string_buffer(size)
    result={}
    for name in rank_entries:
        def compare(stage,original):
            if stage=='defaults':native.rally_choice_disk_init(disk)
            else:native.rally_choice_disk_decode(disk,fixture)
            if disk.raw!=original:
                differences=[hex(i) for i,(a,b) in enumerate(zip(disk.raw,original)) if a!=b]
                raise AssertionError((name,stage,len(differences),differences[:16]))
            if stage=='decoded':
                native.rally_choice_disk_encode(disk,encoded)
                assert encoded.raw==fixture
        x86=exercise(name,fixture,compare)
        results=[]
        for case in x86['rank_cases']:
            # STARTL fixture uses Arcade, first circuit and first length slot.
            groups=[native.rally_score_group(0,0,0,lap) for lap in (0,1)]
            for group,time in zip(groups,[case['total_time'],case['lap_time']]):
                native.rally_choice_disk_init(disk)
                for i in range(15):
                    assert native.rally_score_insert(disk,group,C.byref(Row(10+i,f'{i:03d}'.encode(),0,2,3)))==i
                rank=-5
                if case['case']!='not_finished':
                    rank=native.rally_score_insert(disk,group,C.byref(Row(time,b'NEW',0,2,3)))
                if group==groups[0]:assert rank==case['returned_index']
                expected=[(float(i+10),f'{i:03d}'.encode()) for i in range(15)]
                if rank>=0:expected.insert(rank,(time,b'NEW'))
                for index,(t,n) in enumerate(expected[:15]):
                    row=Row();assert native.rally_score_read(disk,group,index,C.byref(row))
                    assert (row.time,row.name,row.replay,row.team,row.model)==(t,n,0,2,3)
            results.append(case['case'])
        result[name]=dict(bytes=size,groups=105,places=15,rank_cases=results,defaults=x86['defaults_sha256'])
    return result

if __name__=='__main__':
    fixture=Path('build/assessment/rally-dosbox/SR/CONFIG/CHOICE.DAT').read_bytes()
    with tempfile.TemporaryDirectory() as t:
        lib=Path(t)/'choice.dylib';subprocess.run(['cc','-Iport/src','-dynamiclib','port/src/screamerrally/sr_save_choice.c','-o',lib],check=True)
        result=check(C.CDLL(str(lib)),fixture)
    output=Path('build/verification/rally-f4');output.mkdir(parents=True,exist_ok=True)
    (output/'choice-disk.json').write_text(json.dumps(result,indent=2)+'\n')
    print(len(result),'original/native full defaults, decode, encode, and ranking comparisons')
