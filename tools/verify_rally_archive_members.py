"""Compare retail DAT members and directory flags using the original DOS open and read routines."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import struct
import subprocess
import tempfile

from unicorn import UC_HOOK_CODE
from unicorn.x86_const import UC_X86_REG_EAX, UC_X86_REG_EBX, UC_X86_REG_ECX, UC_X86_REG_EDX, UC_X86_REG_EIP, UC_X86_REG_ESP
from dat_container import read_container
from rally_f0_page_routes import directory, profiles, read, stack
from rally_f0_replays import Original, STOP, u32


def cases(root):
    # Four independently addressable flag combinations, followed by a terminator.
    payload = b'GLASS\r\nRALLY\x1a'
    codes = [256, *payload, 257]
    compressed = sum(v << (9*i) for i,v in enumerate(codes)).to_bytes((len(codes)*9+7)//8,'little')
    chunks = bytearray()
    records = bytearray()
    def entry(name, flag):
        data = compressed if flag & 2 else payload
        field = bytes(c ^ 0x3a for c in name.encode()+b'\0').ljust(16,b'\0')
        records.extend(field+struct.pack('<4I',len(chunks),len(data),len(payload),flag))
        chunks.extend(data)
    for flag in range(4):
        entry('FLAG'+str(flag),flag)
    records.extend(b'\x3a'+bytes(31))
    entry('AFTER.END',0)
    path=root/'FLAGS.DAT'
    path.write_bytes(chunks+records+u32(len(records)))
    requests=[('flag'+str(flag),payload,flag) for flag in range(4)]
    requests += [('AFTER.END',None,None),('ABSENT',None,None)]
    return requests


def originals(name):
    meta=profiles[name]
    image=Path(meta['image']).read_bytes()
    assert hashlib.sha256(image).hexdigest()==meta['image_sha256']
    ops={r['entry']:r['instructions'] for r in read('callback-closure/'+name+'-facts')['functions']}
    def calls(entry):
        return [int(i['text'].split()[1],16) for i in ops[hex(entry)] if i['text'].startswith('CALL 0x')]
    opener=int(read('archive-selection')[name]['archive_open'],16)
    file_open,*_,lookup=calls(opener)
    seek,rd,seek2,rd2,compare,copy,close,seek3,find,close2,reopen,allocate,init,malloc,unpack=calls(lookup)
    assert seek==seek2==seek3 and rd==rd2 and file_open==reopen and close==close2
    [read_member]=[int(addr,16) for addr in ops if calls(int(addr,16))==[unpack,rd]]
    game=Original.from_image(image,{})
    uc=game.machine
    uc.mem_map(0x900000,0x50000)
    state=stack+0x1000
    def intercept(pc,role):
        def run(uc,address,size,user):
            a,d,b,c=(uc.reg_read(reg) for reg in (UC_X86_REG_EAX,UC_X86_REG_EDX,UC_X86_REG_EBX,UC_X86_REG_ECX))
            if role=='open':
                device['at']=0
                result=1
            elif role=='seek':
                assert a==1 and b in (0,1,2)
                offset=struct.unpack('<i',u32(d))[0]
                device['at']=(0,device['at'],len(device['data']))[b]+offset
                result=0
            elif role=='read':
                assert c==1 and d
                data=device['data'][device['at']:device['at']+d*b]
                if data:
                    uc.mem_write(a,data)
                device['at']+=len(data)
                result=len(data)//d
            elif role=='codec':
                assert a==0x8490
                result=0x900000
            elif role=='malloc':
                assert a<=0x20000
                result=0x910000
            else:
                result=0
            uc.reg_write(UC_X86_REG_EAX,result)
        uc.mem_write(pc,b'\xc3')
        uc.hook_add(UC_HOOK_CODE,run,begin=pc,end=pc)
    for pc,role in ((file_open,'open'),(seek,'seek'),(rd,'read'),(close,'close'),(allocate,'codec'),(malloc,'malloc')):
        intercept(pc,role)
    device={}
    def request(data, member):
        device.update(data=data,at=0)
        uc.mem_write(state,bytes(0xc0))
        for at,word in ((stack+0x2000,b'DATA.DAT'),(stack+0x2100,member.encode()),(stack+0x2200,b'rb')):
            uc.mem_write(at,word+b'\0')
        uc.reg_write(UC_X86_REG_EBX,stack+0x2100)
        uc.reg_write(UC_X86_REG_ECX,stack+0x2200)
        result=game.run(opener,state,stack+0x2000)
        if result:
            assert result==0xffffffff and struct.unpack('<I',uc.mem_read(state+0xac,4))[0]==2
            return None,None
        length=struct.unpack('<I',uc.mem_read(state+0x70,4))[0]
        compression,text=struct.unpack('<II',uc.mem_read(state+0x10,8))
        flag=compression|text
        if flag==3:
            dest=struct.unpack('<I',uc.mem_read(state+0x1c,4))[0]
        else:
            dest=0x930000
            uc.reg_write(UC_X86_REG_EBX,length)
            game.run(read_member,state,dest)
        return bytes(uc.mem_read(dest,length)),flag
    return request,dict(open=hex(opener),lookup=hex(lookup),comparison=hex(compare),
                        read_member=hex(read_member),lzw_init=hex(init),lzw_read=hex(unpack))


def native(root):
    exe=root/'pack-reader'
    c='''
#include "host/port.c"
void host_error(const char *text,const char *window){(void)window;fputs(text,stderr);}
int main(int argc,char **argv){
    static keep state; K=&state; K->packed=1;
    snprintf(K->dir_data,sizeof K->dir_data,"%s",argv[1]);
    char member[240];
    while(fgets(member,sizeof member,stdin)){
        member[strcspn(member,"\\n")]=0;
        FILE *file=os_fopen(member,"rb");
        if(!file){int len=-1;fwrite(&len,4,1,stdout);continue;}
        fseek(file,0,SEEK_END);int len=(int)ftell(file);rewind(file);
        fwrite(&len,4,1,stdout);
        char block[8192];size_t n;
        while((n=fread(block,1,sizeof block,file)))fwrite(block,1,n,stdout);
        fclose(file);
    }
    return ferror(stdout);
}'''
    subprocess.run(['cc','-O2','-Wl,-dead_strip','-Iport/src','-Ibuild/macos-arm64','-x','c','-','port/src/engine/options.c','-o',exe],
                   input=c,text=True,check=True)
    return exe


def compare():
    from lzw import lzw_decode
    content=Path('build/assessment/series/rally-cd')
    fixtures={}
    for key,archive in read('asset-index')['archives'].items():
        raw,entries=read_container(content/key)
        assert hashlib.sha256(raw).hexdigest()==archive['sha256']
        # One real member of each stored type in every archive. Bound each original call.
        selected={}
        for row in sorted(entries,key=lambda r:r['uncompressed']):
            if 0<row['uncompressed']<=1800:
                selected.setdefault(row['method'],row)
        batch=[]
        for flag,row in sorted(selected.items()):
            start=row['offset']
            data=raw[start:start+row['stored']]
            if flag&2:
                data=lzw_decode(data,expected=row['uncompressed'])
            batch.append((row['name'].lower(),data,flag))
        if batch:
            fixtures[key]=(content/key,batch)
    with tempfile.TemporaryDirectory() as tmp:
        root=Path(tmp)
        fixtures['FLAGS.DAT']=(root/'FLAGS.DAT',cases(root))
        report={}
        for name in profiles:
            request,roles=originals(name)
            counts=Counter()
            for key,(path,rows) in fixtures.items():
                data=path.read_bytes()
                for member,expected,flag in rows:
                    original,mode=request(data,member)
                    assert original==expected and mode==flag,(name,key,member,len(expected or b''))
                    counts['fixture' if key=='FLAGS.DAT' else 'retail']+=1
            report[name]=dict(image_sha256=profiles[name]['image_sha256'],entries=roles,cases=counts)
        exe=native(root)
        for key,(path,rows) in fixtures.items():
            queries=''.join(f'build/dec/{path.stem}/{member}\n' for member,_,_ in rows)
            output=subprocess.check_output([exe,path.parent],input=queries.encode())
            offset=0
            for member,expected,_ in rows:
                n=struct.unpack_from('<i',output,offset)[0]
                offset+=4
                actual=output[offset:offset+max(0,n)] if n>=0 else None
                assert actual==expected,('native',key,member,n)
                offset+=max(0,n)
            assert offset==len(output)
    return report


if __name__=='__main__':
    report=compare()
    (directory/'archive-members.json').write_text(json.dumps(report,indent=2)+'\n')
    print({name:r['cases'] for name,r in report.items()})
