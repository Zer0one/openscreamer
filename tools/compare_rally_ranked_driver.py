"""Compare player telemetry at matching input indices in a DOS and native ranked replay."""
import argparse
import hashlib
import json
from pathlib import Path
import struct

# Fields emitted in this order by the STARTL observer at the input fetch.
FIELDS=[('x',0x4d8,'i'),('height',0x4dc,'i'),('z',0x4e0,'i'),('heading',0x4e8,'f'),
        ('speed',0x500,'f'),('requested_steer',0x660,'f'),('wheel_angle',0xbc,'f'),
        ('gear',0xc80,'i'),('rpm',0xc7c,'f'),('flags',None,'I'),('lap',None,'i'),
        ('accelerator',0x1ec,'f'),('front_brake',0x1e4,'f'),('rear_brake',0x1e8,'f'),
        ('grounded',0x510,'f'),('turn_rate',0x44,'f'),('slip',0x4d4,'f')]

ROSTER=struct.Struct('<3i2fIif')
ROSTER_FIELDS=('x','height','z','heading','speed','finish_flags','lap','race_time')

def compare_field(dos,native):
    stride=6*ROSTER.size
    assert len(dos)%stride==len(native)%stride==0
    frames=len(dos)//stride-1
    assert frames>0 and frames<=len(native)//stride<=frames+1
    racers=[]
    for car in range(6):
        differences={}
        finish={}
        for tick in range(1,frames+1):
            original=list(ROSTER.unpack_from(dos,tick*stride+car*ROSTER.size))
            port=list(ROSTER.unpack_from(native,(tick-1)*stride+car*ROSTER.size))
            # Native timing owns the two finish bits. The DOS word also
            # contains collision, overtaking and presentation flags.
            original[5]&=3
            for side,row in [('dos',original),('native',port)]:
                if row[5]&1 and side not in finish:
                    finish[side]=dict(tick=tick,position=row[:3],lap=row[6],time=row[7])
            for name,reference,actual in zip(ROSTER_FIELDS,original,port):
                if reference!=actual and name not in differences:
                    differences[name]=dict(tick=tick,dos=reference,native=actual)
        racers.append(dict(car=car,first_difference=differences,finish=finish))
    return dict(aligned_updates=frames,racers=racers)

def compare_traffic(dos,native):
    """DOS samples before the next fetch, while the port samples after each update."""
    layout=struct.Struct('<5fif')
    stride=6*layout.size
    if len(native)%stride or len(dos)!=len(native)+stride or not native:
        raise ValueError('Expected a six-driver trace and one extra initial DOS sample')
    total=len(native)//stride
    keys=('requested_steer','wheel_angle','accelerator','front_brake','rear_brake','gear','rpm')
    racers=[]
    for car in range(6):
        fields={key:dict(matching=0,first_difference=None,max_difference=0) for key in keys}
        for tick in range(total):
            at=tick*stride+car*layout.size
            expected=layout.unpack_from(dos,at+stride)
            actual=layout.unpack_from(native,at)
            for key,original,port in zip(keys,expected,actual):
                row=fields[key]
                if original==port:
                    row['matching']+=1
                else:
                    if row['first_difference'] is None:
                        row['first_difference']=dict(tick=tick+1,dos=original,native=port)
                    row['max_difference']=max(row['max_difference'],abs(original-port))
        racers.append(dict(car=car,fields=fields))
    return dict(aligned_updates=total,racers=racers)


def compare(dos,native):
    record_size=0xcc8
    assert len(dos)%72==0 and len(native)%record_size==0
    frames=len(dos)//72-1
    assert frames>0 and frames<=len(native)//record_size<=frames+1
    report={name:dict(first_difference=None,matching=0,max_difference=0)
            for name,offset,fmt in FIELDS if offset is not None}
    for i in range(1,frames+1):
        assert struct.unpack_from('<I',dos,72*i)[0]==i
        for slot,(name,offset,fmt) in enumerate(FIELDS,1):
            if offset is None:
                continue
            expected=struct.unpack_from('<'+fmt,dos,72*i+4*slot)[0]
            actual=struct.unpack_from('<'+fmt,native,(i-1)*record_size+offset)[0]
            row=report[name]
            if expected==actual:
                row['matching']+=1
            else:
                row['max_difference']=max(row['max_difference'],abs(expected-actual))
                if row['first_difference'] is None:
                    row['first_difference']=dict(tick=i,dos=expected,native=actual)
    return dict(aligned_updates=frames,fields=report)

def compare_editions(baseline, directory, replay, driver, field):
    """Check the same ranked file and complete player/roster traces in each DOS run."""
    recording = replay.read_bytes()
    records, = struct.unpack_from('<I', recording)
    if records < 2 or len(recording) != 724 + 32 * records:
        raise ValueError(f'{replay}: incomplete ranked recording')
    digest = hashlib.sha256(recording).hexdigest()
    if len(driver) != records * 72 or len(field) != records * 6 * ROSTER.size:
        raise ValueError('STARTL traces must include the initial and terminal observations')
    results = {}
    for name in ('STARTL', 'STARTH', 'START65L', 'START65H', 'STRT3FX'):
        root = baseline if name == 'STARTL' else directory / name
        run = json.loads((root / 'result.json').read_text())
        checks = {
            'executable': run.get('executable', 'STARTL') == name,
            'recording': run['sha256'] == digest and run['records'] == records,
            'consumed': run['consumed'] == records - 1,
            'body_matched': run['body_matched'],
            'returned_to_high_scores': run['returned_to_high_scores'],
            'driver_matches_startl': (root / 'driver.dat').read_bytes() == driver,
            'field_matches_startl': (root / 'field.dat').read_bytes() == field,
        }
        if not all(checks.values()):
            raise ValueError(f'{name}: failed ' + ', '.join(k for k, ok in checks.items() if not ok))
        results[name] = checks
    return dict(records=records, recording_sha256=digest,
                driver_sha256=hashlib.sha256(driver).hexdigest(),
                field_sha256=hashlib.sha256(field).hexdigest(), editions=results)

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for arg in ('dos','native','output'):
        p.add_argument('--'+arg,type=Path,required=True)
    p.add_argument('--dos-traffic',type=Path)
    p.add_argument('--native-traffic',type=Path)
    p.add_argument('--dos-field',type=Path)
    p.add_argument('--native-field',type=Path)
    p.add_argument('--editions',type=Path,help='Directory with STARTH, START65L, START65H and STRT3FX captures, using --dos from STARTL')
    p.add_argument('--replay',type=Path,help='Original-format recording used in every capture')
    opts=p.parse_args()
    if bool(opts.dos_traffic)!=bool(opts.native_traffic):
        p.error('Both traffic traces are required')
    if bool(opts.dos_field)!=bool(opts.native_field):
        p.error('Both field traces are required for a six-car comparison')
    if bool(opts.editions)!=bool(opts.replay) or (opts.editions and not opts.dos_field):
        p.error('The family comparison requires --editions, --replay and both field traces')
    driver=opts.dos.read_bytes()
    result=compare(driver,opts.native.read_bytes())
    if opts.dos_traffic:
        result['traffic']=compare_traffic(opts.dos_traffic.read_bytes(),opts.native_traffic.read_bytes())
        assert result['traffic']['aligned_updates']==result['aligned_updates']
    if opts.dos_field:
        field=opts.dos_field.read_bytes()
        result['field']=compare_field(field,opts.native_field.read_bytes())
        assert result['field']['aligned_updates']==result['aligned_updates']
    if opts.editions:
        result['dos_family']=compare_editions(opts.dos.parent,opts.editions,opts.replay,driver,field)
    opts.output.write_text(json.dumps(result,indent=2)+'\n')
    for field,row in result['fields'].items():
        print(field,row['matching'],'/',result['aligned_updates'],row['first_difference'])
