#!/usr/bin/env python3
"""Generate a native diagnostic lift of a verified 4x4 OpenGL PE with POD's toolkit."""
import argparse
from concurrent.futures import ThreadPoolExecutor
import hashlib
import json
import os
import shutil
from pathlib import Path
import re
import struct
import subprocess
import sys
import tempfile
import zlib
from s4x4_editions import GOG, crt_tables, load_symbols

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('exe', type=Path)
parser.add_argument('--pod', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
parser.add_argument('--trace-timeout', type=int, default=45,
                    help='Seconds allowed per full-game trace, including loading and frame capture')
parser.add_argument('--post-menu-swaps',type=int,default=0,help='Capture after this many uninterrupted swaps outside the menu poll after the final input')
parser.add_argument('--drive-key',type=lambda value:int(value,16),help='Hold a DirectInput scan code from swap 12 until the post-menu checkpoint')
parser.add_argument('--drive-input',default='',help='Events by driving frame: +01/-01 for Escape, @X:Y to move, down/up for the left button')
parser.add_argument('--expect-return-page',type=int,help='Verify the original frontend page after leaving the course via the pause menu')
parser.add_argument('--close-at-checkpoint',action='store_true',help='Post WM_CLOSE and run the original shutdown after recording the frame')
parser.add_argument('--object-tables',action='store_true',help='Translate method tables assigned by original constructors before launching')
parser.add_argument('--expect-page',type=int,help='Require both content runs to end on this original menu page')
parser.add_argument('--menu-input',default='',help='Comma-separated DirectInput hex scans or X:Y clicks in the 640x480 menu')
parser.add_argument('--rea-catalog',type=Path,help='REA list_procedures JSON for this executable')
parser.add_argument('--range',action='append',default=[],help='Pretranslate catalog functions in START-END (hex)')
parser.add_argument('--group',action='append',type=lambda x:int(x,0),default=[],
                    help='Pretranslate a verified routine and two levels of direct guest calls')
parser.add_argument('--build-only', action='store_true', help='Generate and link without running diagnostic tests')
parser.add_argument('--seed-result', type=Path, help='Rebuild functions from a previous trace before rediscovery')
args = parser.parse_args()
if args.trace_timeout < 1:
    parser.error('--trace-timeout must be positive')
actions = args.menu_input.split(',') if args.menu_input else []
for action in actions:
    if re.fullmatch(r'[0-9a-fA-F]{1,2}',action) and 0<int(action,16)<255:
        continue
    if re.fullmatch(r'[0-9]{1,3}:[0-9]{1,3}',action):
        x,y=map(int,action.split(':'))
        if x<640 and y<480:
            continue
    parser.error(f'Invalid menu input {action!r}')
if not 0<=args.post_menu_swaps<=600:
    parser.error('Choose a post-menu swap limit from 0 through 600')
if args.drive_key is not None and not (0<args.drive_key<255 and args.post_menu_swaps>12):
    parser.error('--drive-key needs a nonzero scan code below FF and more than 12 swaps')
if args.drive_input:
    if args.drive_key or not args.post_menu_swaps:
        parser.error('--drive-input requires a swap limit and replaces --drive-key')
    last_frame = 0
    for action in args.drive_input.split(','):
        event = re.fullmatch(r'([0-9]+):(?:[+-]([0-9a-fA-F]{1,2})|@(\d+):(\d+)|down|up)',action)
        if (not event or not max(1,last_frame)<=int(event[1])<args.post_menu_swaps or
                (event[2] and not 0<int(event[2],16)<255) or
                (event[3] and (int(event[3])>=640 or int(event[4])>=480))):
            parser.error(f'Invalid driving event {action!r}')
        last_frame=int(event[1])
if args.expect_return_page is not None and (not args.drive_input or args.expect_return_page<0):
    parser.error('--expect-return-page requires an in-course input sequence and a nonnegative page')
if args.expect_page is not None and args.post_menu_swaps:
    parser.error('Choose either a frontend page or a post-menu checkpoint')
if len(actions)>64:
    parser.error('Specify up to 64 menu inputs')
exe, pod, out = (p.resolve() for p in (args.exe, args.pod, args.output))
image = exe.read_bytes()
digest = hashlib.sha256(image).hexdigest()
try:
    guest = load_symbols(digest)
except ValueError as exc:
    sys.exit(str(exc))
out.mkdir(parents=True, exist_ok=True)
sys.path.insert(0, str(pod / 'work/pcrecomp/tools/lift'))
from generate import (Lifter, analyze_pe, build_iat_map, true_extent, EXTENT_REACH,
                      linear_disassemble_function, lift_function_linear)
from capstone import Cs, CS_ARCH_X86, CS_MODE_32
from capstone.x86 import X86_OP_IMM, X86_OP_MEM
md = Cs(CS_ARCH_X86, CS_MODE_32)
md.detail = True
pe = analyze_pe(str(exe))
base, limit = pe.code_start, pe.code_end
section = next(s for s in pe.sections if pe.image_base + s.virtual_address == base)
code = image[section.raw_offset:section.raw_offset + section.raw_size]
entry = pe.image_base + pe.entry_point_rva
iat = build_iat_map(pe)
lifter = Lifter(iat_map=iat, lifted=set(), precise_carry=True, precise_sbb=True)
graphics_slots = {slot:name for slot,(dll,name) in iat.items() if dll.lower() in ('opengl32.dll','glu32.dll')
                  or (dll.lower()=='gdi32.dll' and name=='SwapBuffers')}
graphics_references = {name:set() for name in graphics_slots.values()}
extension_literals = {}
for data in pe.sections:
    if not data.is_data or data.is_code:
        continue
    raw = image[data.raw_offset:data.raw_offset+data.raw_size]
    for token in re.finditer(rb'(?<![!-~])(?:GL_(?:EXT|NV)_[A-Za-z0-9_]+|(?:gl|wgl)[A-Z][A-Za-z0-9_]*(?:EXT|NV))\0',raw):
        extension_literals[pe.image_base+data.virtual_address+token.start()] = token[0][:-1].decode('ascii')
extension_references = {name:set() for name in extension_literals.values()}
build = pod / 'build/native-glide'
runtime = build / 'pcrecomp-runtime/runtime'
portable = pod / 'src/portable'
flags = ['clang', '-std=gnu11', '-O0', '-gline-tables-only', '-DRECOMP_RETADDR=0u', '-DRECOMP_CPUID_PENTIUM_MMX',
         '-I/opt/homebrew/include', '-I'+str(runtime/'recomp32'), '-I'+str(runtime/'win32hle'), '-I'+str(portable)]
links = [str(build/'src/portable/libpod_hle.a'), str(build/'src/portable/libpod_pcm_sdl.a'),
         str(next((build/'sdl-ttf').glob('libSDL2_ttf-2.0d.0.*.dylib'))),
         '/opt/homebrew/lib/libSDL2.dylib', '-Wl,-rpath,'+str(build/'sdl-ttf'), '-framework', 'Cocoa','-framework','OpenGL','-L/opt/homebrew/lib','-lavformat','-lavcodec','-lavutil','-lswscale']
host = Path(__file__).with_name('s4x4_startup_host.c').resolve()
objects = {}
callees = {}
table_candidates = set()
method_tables = {}
callback_targets = set()
callback_arity = {guest['ARRAY_CONSTRUCTOR']: 4, guest['ARRAY_DESTRUCTOR']: 4,
                  guest['REGISTER_ATEXIT']: 1}
readonly = next(section for section in pe.sections if section.name=='.rdata')
readonly_start = pe.image_base + readonly.virtual_address
readonly_size = min(readonly.raw_size,readonly.virtual_size)
prefix = '''#define RECOMP_GENERATED_CODE
#include "recomp_types.h"
#include <stdlib.h>
#include <math.h>
#include <string.h>
recomp_func_t startup_lookup(uint32_t);
extern int s4x4_playing;
void s4x4_check_mode_list(void);
void s4x4_menu_poll(void);
void s4x4_set_menu_active(int);
#define recomp_lookup_manual startup_lookup
'''
# Cache only exact generated C compiled with the same compiler, flags and
# expanded guest-runtime headers. Native platform shims are always rebuilt.
pool = ThreadPoolExecutor(max_workers=min(4,os.cpu_count() or 1))
compilations = []
headers = subprocess.check_output(flags+['-E','-dD','-x','c','-'],input=prefix.encode())
stamp = hashlib.sha256(headers+repr(flags).encode()+subprocess.check_output(['clang','--version'])).hexdigest()
cached = args.seed_result.resolve().parent if args.seed_result else None
if cached and (not (cached/'compiler.sha256').is_file() or (cached/'compiler.sha256').read_text().strip()!=stamp):
    cached=None
(out/'compiler.sha256').write_text(stamp+'\n')

def add_function(va):
    reached = set()
    end, clean = true_extent(md, code, base, va, min(va+EXTENT_REACH, limit), {va}, reached=reached)
    if not reached: raise ValueError(f'Empty body at {va:x}')
    insns, leaders = linear_disassemble_function(md, code, base, min(reached), end, reached=reached)
    leaders.add(va)
    name = f'sub_{va:08X}'
    body = lift_function_linear(lifter, name, insns, leaders, va)
    recent_pushes = []
    for insn in insns:
        ops = insn.operands
        if insn.is_call or insn.is_jump or insn.is_ret:
            arity = callback_arity.get(insn.get_branch_target())
            if insn.is_call and arity and len(recent_pushes)>=arity:
                callback = recent_pushes[-arity]
                if callback is not None and base<=callback<limit:
                    callback_targets.add(callback)
            recent_pushes.clear()
        elif insn.mnemonic=='push':
            recent_pushes.append(ops[0].imm if ops and ops[0].type==X86_OP_IMM else None)
        if args.object_tables and insn.mnemonic=='mov' and len(ops)==2 and ops[0].type==X86_OP_MEM and ops[0].size==4 and ops[1].type==X86_OP_IMM:
            address = ops[1].imm
            if address%4==0 and readonly_start<=address<readonly_start+readonly_size:
                table_candidates.add(address)
        for operand in ops:
            if operand.type==X86_OP_IMM and operand.imm in extension_literals:
                extension_references[extension_literals[operand.imm]].add(insn.address)
            if operand.type==X86_OP_MEM and not operand.mem.base and not operand.mem.index:
                import_name = graphics_slots.get(operand.mem.disp)
                if import_name:
                    graphics_references[import_name].add(insn.address)
    callees[va] = {int(value,16) for value in re.findall(r'RECOMP_ICALL\(0x([A-Fa-f0-9]+)u\)', body)
                   if base <= int(value,16) < limit}
    instrumented = []
    rows_free = f'/* 0x{guest["MENU_ROWS_FREE_CALL"]:08X}: call '
    cleared_rows = False
    image_free = f'/* 0x{guest["MENU_IMAGE_FREE_CALL"]:08X}: call '
    cleared_image = False
    for line in body.splitlines():
        if 'RECOMP_ENTER(' in line:
            instrumented.append(f'    static unsigned seen; if (!s4x4_playing && !seen) {{ seen=1; fprintf(stderr,"enter {va:08x}\\n"); }}')
            if va == guest['MENU_IMAGE_TRANSFER']:
                instrumented.append('    const uint32_t menu_image_owner=g_ecx;')
            if va == guest['RACE_RESULT']:
                instrumented.append('    s4x4_set_menu_active(1);')
            if va == guest['INPUT_KEYBOARD']:
                # The original Load Team dialog has its own DirectInput loop.
                # It can wait for a key without making another buffer swap.
                callers = (guest['FRONTEND'], guest['FRONTEND_FILE_DIALOG'])
                condition = ' || '.join(f'g_cur_func=={caller:#x}' for caller in callers)
                instrumented.append(f'    if ({condition}) s4x4_menu_poll();')
            if va == guest['INPUT_MOUSE']:
                instrumented.append('    extern void s4x4_menu_pointer(uint32_t);')
                instrumented.append('    s4x4_menu_pointer(g_ecx);')
            if va == guest['DISPLAY_SELECT']:
                instrumented.append('    if (!s4x4_playing) s4x4_check_mode_list();')
            if va == guest['WNDPROC']:
                instrumented.append('    if (!s4x4_playing) fprintf(stderr,"wndproc hwnd=%08x message=%04x\\n",MEM32(esp+4),MEM32(esp+8));')
        if any(marker in line for marker in ('UNIMPLEMENTED:', 'UNHANDLED:', 'unsupported width')):
            instrumented.append(f'    fprintf(stderr,"unsupported in {va:08x}\\n"); exit(71);')
        instrumented.append(line)
        if va == guest['MENU_IMAGE_TRANSFER'] and image_free in line:
            # The original uploads/releases its 640x480 image here but leaves
            # +0x98 pointing at it. Shutdown then passes it to HeapFree again.
            # Clear the released owner, as with the row-array handoff below.
            instrumented.append('    MEM32(menu_image_owner+0x98)=0;')
            cleared_image=True
        if va == guest['FRONTEND'] and rows_free in line:
            # The frontend releases this array on entry to a course. The
            # WinMain shutdown path tests the same field before destroying it.
            instrumented.append('    MEM32(ebp + 0x299F0) = 0; s4x4_set_menu_active(0);')
            cleared_rows = True
    if va == guest['FRONTEND'] and not cleared_rows:
        raise ValueError('Missing verified frontend row-release instruction')
    if va == guest['MENU_IMAGE_TRANSFER'] and not cleared_image:
        raise ValueError('Missing verified frontend image-release instruction')
    src = out/(name+'.c')
    content=prefix+'\n'.join(instrumented)+'\n'
    obj = src.with_suffix('.o')
    reuse=cached and (cached/src.name).is_file() and (cached/obj.name).is_file() and (cached/src.name).read_text()==content
    src.write_text(content)
    if reuse:
        if cached!=out:
            shutil.copyfile(cached/obj.name,obj)
    else:
        compilations.append(pool.submit(subprocess.run,flags+['-c',str(src),'-o',str(obj)],check=True))
    objects[va] = obj

def build_probe():
    for job in compilations:
        job.result()
    compilations.clear()
    decls = [f'void sub_{va:08X}(void);' for va in sorted(objects)]
    rows = [f'{{0x{va:x},sub_{va:08X}}},' for va in sorted(objects)]
    table = out/'dispatch.c'
    table.write_text('#include "recomp_types.h"\n'+'\n'.join(decls)+
                     '\nconst recomp_dispatch_entry_t recomp_dispatch_table[]={\n'+'\n'.join(rows)+
                     f'\n}};\nconst uint32_t recomp_dispatch_count={len(rows)};\n')
    subprocess.run(flags+[str(table),*map(str,platform_objects),*map(str,objects.values()),
                          *links,'-o',str(out/'startup')], check=True)

platform_sources = [host] + [host.with_name('s4x4_'+name+'.c') for name in
    ('window_hle','display_hle','wgl','gl','sound','services','xaudio','movie','music_check','wgl_check','display_check','dinput7','input_check','frontend')]
profile_flags = [f'-DS4X4_{name}=0x{address:x}u' for name,address in guest.items()]
edition = 'GOG' if digest==GOG else 'European CD'
profile_flags.extend([f'-DS4X4_EXECUTABLE_SHA256="{digest}"',f'-DS4X4_EDITION="{edition}"'])
platform_objects = []
for source in [*platform_sources,host.with_name('s4x4_cocoa_pointer.m'),portable/'dinput.c',portable/'input_sdl.c']:
    obj = out/(source.stem+'.o')
    subprocess.run(flags+profile_flags+['-c',str(source),'-o',str(obj)],check=True)
    platform_objects.append(obj)

def add_group(root,depth):
    pending = {root}
    for level in range(depth+1):
        following = set()
        for va in sorted(pending):
            if va not in objects:
                add_function(va)
            following.update(callees[va])
        pending = following

def translate_method_tables():
    # On this PE the constructors store the address of the first method in
    # the object. Stop at the next such address or the first non-code slot.
    while True:
        pending = callback_targets.union(*callees.values()).difference(objects)
        if not pending and not table_candidates.difference(method_tables):
            break
        for callback in sorted(pending):
            add_group(callback,1)
        for start in sorted(table_candidates.difference(method_tables)):
            methods = []
            for slot in range(start,readonly_start+readonly_size-3,4):
                if slot!=start and slot in table_candidates:
                    break
                target = struct.unpack_from('<I',image,readonly.raw_offset+slot-readonly_start)[0]
                if not base<=target<limit:
                    break
                methods.append(target)
            method_tables[start] = methods
            for target in set(methods):
                add_group(target,1)

def run(mode, with_content=False, capture=None):
    with tempfile.TemporaryDirectory(dir=out) as cwd:
        if with_content:
            # The engine opens subdirectories as well as the root COD files.
            clone = subprocess.run(['/bin/cp','-Rc',str(exe.parent)+'/.',cwd],capture_output=True)
            if clone.returncode:
                shutil.copytree(exe.parent,cwd,dirs_exist_ok=True)
        log = out/('content-trace.log' if with_content and mode=='trace' else mode+'.log')
        environment=dict(os.environ,SDL_VIDEODRIVER='cocoa' if mode in ('trace','wgl-test') else 'dummy',SDL_AUDIODRIVER='dummy')
        if mode=='wgl-test':
            environment['S4X4_EXTENSION_PROCEDURES']=' '.join(sorted(
                name for name in extension_references if not name.startswith('GL_')))
        if mode=='trace':
            environment['S4X4_MENU_INPUT']=args.menu_input
            environment['S4X4_POST_MENU_SWAPS']=str(args.post_menu_swaps)
            environment['S4X4_INTRO_TEST_FRAMES']='32'
            environment['S4X4_DRIVE_KEY']=str(args.drive_key or 0)
            environment['S4X4_DRIVE_INPUT']=args.drive_input
            environment.pop('S4X4_EXPECT_RETURN',None)
            if args.expect_return_page is not None:
                environment['S4X4_EXPECT_RETURN']='1'
            environment.pop('S4X4_CLOSE_AT_CHECKPOINT',None)
            if args.close_at_checkpoint:
                environment['S4X4_CLOSE_AT_CHECKPOINT']='1'
        if capture:
            capture.mkdir(exist_ok=True)
            environment['S4X4_CAPTURE_DIR']=str(capture)
            environment['S4X4_CAPTURE_LIMIT']=str(8+3*len(actions))
        with log.open('w') as stream:
            timeout = args.trace_timeout if mode == 'trace' else 45
            try:
                result = subprocess.run([str(out/'startup'),str(exe),mode],cwd=cwd,stdout=stream,
                                    stderr=subprocess.STDOUT,timeout=timeout,
                                    env=environment)
                status=result.returncode
            except subprocess.TimeoutExpired:
                status=124
                stream.write(f'diagnostic timeout after {timeout} seconds\n')
        if capture:
            # Preserve only newly produced original-game screenshots before
            # discarding the writable clone. The guest names these s4x4_N.tga.
            for picture in Path(cwd).glob('s4x4_*.tga'):
                if re.fullmatch(r's4x4_\d+\.tga',picture.name) and not (exe.parent/picture.name).exists():
                    shutil.copyfile(picture,capture/picture.name)
        return status, log.read_text()

# Keep static coverage separate from the original functions actually entered.
if args.seed_result:
    previous = json.loads(args.seed_result.read_text())
    if previous.get('executable_sha256',GOG)!=digest:
        parser.error('Seed and executable refer to different editions')
    for address in previous.get('entries', []):
        va = int(address, 16)
        if va != entry and base <= va < limit:
            add_function(va)
# Needed only for the separate input service check after normal startup.
for name in ('INPUT_KEYBOARD','INPUT_MOUSE','INPUT_CLOSE','INPUT_RELEASE','CRT_AUX','INPUT_INIT','PIXEL_FORMAT','DISPLAY_SELECT','ENUM_CALLBACK'):
    va = guest[name]
    if va not in objects:
        add_function(va)
if args.range:
    if not args.rea_catalog:
        parser.error('--range requires --rea-catalog')
    evidence = json.loads(args.rea_catalog.read_text())['response']['result']['structuredContent']
    procedures = evidence['normalized_result']
    for value in args.range:
        lo,hi = (int(part,16) for part in value.split('-'))
        for proc in procedures:
            address = proc['address']
            if address.startswith('0x') and lo<=int(address,16)<hi:
                va=int(address,16)
                if base<=va<limit and va not in objects:
                    add_function(va)
for group in args.group:
    add_group(group,2)
if args.object_tables:
    for lo,hi in crt_tables[digest]:
        data = next(sec for sec in pe.sections if pe.image_base+sec.virtual_address<=lo and
                    hi<=pe.image_base+sec.virtual_address+sec.raw_size)
        pos = data.raw_offset+lo-pe.image_base-data.virtual_address
        for (address,) in struct.iter_unpack('<I',image[pos:pos+hi-lo]):
            if address:
                if not base<=address<limit:
                    raise ValueError('Invalid CRT initializer address')
                add_group(address,1)
if args.build_only:
    if entry not in objects:
        add_function(entry)
    if args.object_tables:
        translate_method_tables()
    build_probe()
    (out/'build.json').write_text(json.dumps(dict(executable_sha256=digest,
        entries=[hex(a) for a in sorted(objects)], edition=edition), indent=2)+'\n')
    print(out/'startup')
    sys.exit(0)

target = entry
for iteration in range(256):
    if iteration:
        add_group(target,1)
    elif target not in objects:
        add_function(target)
    if args.object_tables:
        translate_method_tables()
    build_probe()
    if iteration == 0: strict_status, _ = run('strict')
    status, trace = run('trace', with_content=True)
    missing = re.search(r'missing-dispatch ([0-9a-f]+) from', trace)
    if not (status == 70 and missing):
        missing = re.search(r'FATAL: no lifted function at 0x([0-9A-Fa-f]+)', trace)
        if not missing: break
    target = int(missing[1], 16)
    if target in objects or not base <= target < limit: break
# Repeat from entry with the supplied files in a disposable game directory.
(out/'discovery-trace.log').write_text(trace)
content_status, content_trace = run('trace', with_content=True, capture=out/'frames')
events = content_trace.splitlines()
def window_boundary(log):
    if args.close_at_checkpoint and not re.search(r'posting WM_CLOSE at checkpoint.*?\[win32hle\] ExitProcess\(0\)',log,re.S):
        return False
    markers = [f'enter {guest["WINMAIN"]:08x}', '[hle] s4x4.movie.playmovie', '4x4 movie frames=32 pcm_frames=', 'result=skip', 'message=0081', 'message=0001', '[hle] EnumWindows',
               f'enter {guest["ENUM_CALLBACK"]:08x}', f'enum callback={guest["ENUM_CALLBACK"]:08x}' , 'result=1',
               'spi action=0061 running=1', '[hle] ShowWindow', '[hle] SetFocus',
               '[hle] DirectInputCreateEx', '[hle] DI7.CreateDeviceEx', '[hle] DI7.SetDataFormat',
               '[hle] DI7.SetCooperativeLevel', '[hle] DI7.Acquire', '[hle] DI7.CreateDevice',
               '[hle] DI7.SetDataFormat', '[hle] DI7.SetCooperativeLevel', '[hle] DI7.Acquire',
               '[hle] EnumDisplaySettingsA', 'verified guest modes=', 'display mode 640x480x16 flags=4',
               '[hle] ChoosePixelFormat', 'WGL PFD requested 16/32 selected ', '[hle] DescribePixelFormat',
               '[hle] SetPixelFormat', '[hle] wglCreateContext', '[hle] wglMakeCurrent', 'WGL current dc=',
               '[hle] GetClientRect', f'enter {guest["GRAPHICS_CAPS"]:08x}', 'GL string 1f03', '[hle] glGetIntegerv', 'GL string 1f02', '[hle] SwapBuffers',
               'DirectSoundBuffer unsupported IID {279AFA84-4981-11CE-A521-0020AF0BE560}',
               f'enter {guest["MUSIC_INIT"]:08x}', 'XAudio opened Music', f'enter {guest["FRONTEND"]:08x}', 'checkpoint ']
    start = 0
    for marker in markers:
        position = log.find(marker, start)
        if position < 0:
            return False
        start = position + len(marker)
    if args.expect_page is not None:
        return f'menu checkpoint page={args.expect_page} ' in log
    if args.expect_return_page is not None:
        return f'return checkpoint page={args.expect_return_page} ' in log
    if args.post_menu_swaps:
        if args.drive_key and f'drive key down {args.drive_key:02x} at swap 12' not in log:
            return False
        return re.search(rf'^post-menu checkpoint polls=\d+ swaps={args.post_menu_swaps}$',log,re.M) is not None
    return True

fixture_status, _ = run('window-test')
input_status, _ = run('input-test')
display_status, _ = run('display-test')
wgl_status, wgl_trace = run('wgl-test')
music_status, _ = run('music-test',with_content=True)
services_status, _ = run('services-test')
graphics = set(graphics_references)
def gl_calls(log):
    return graphics.intersection(line[6:] for line in log.splitlines() if line.startswith('[hle] '))
live = gl_calls(content_trace)
fixture_only = gl_calls(wgl_trace)-live
unverified = graphics-live-fixture_only
# Independent FFmpeg CLI decode of the same frame presented at the diagnostic skip.
reference=subprocess.check_output(['ffmpeg','-loglevel','error','-i',str(exe.parent/'Movies/intro.avi'),
    '-vf',r'select=eq(n\,31),format=rgba','-sws_flags','bilinear','-frames:v','1','-f','rawvideo','pipe:1'])
movie_crc=f'rgba_adler32={zlib.adler32(reference):08x} result=skip'
checkpoint_re=r'^(?:menu checkpoint page=\d+ selection=\d+ polls=\d+|post-menu checkpoint polls=\d+ swaps=\d+|return checkpoint page=\d+ after driving input)$'
checkpoints=[re.search(checkpoint_re,log,re.M) for log in (trace,content_trace)]
same_page=all(checkpoints) and checkpoints[0][0]==checkpoints[1][0]
expected = (strict_status == 0 and services_status == 0 and content_status == status and status == 0
            and not unverified and same_page and movie_crc in trace and movie_crc in content_trace
            and (out/'frames/checkpoint.ppm').is_file() and window_boundary(trace) and window_boundary(content_trace) and fixture_status == 0
            and input_status == 0 and display_status == 0 and wgl_status == 0 and music_status == 0)
result = dict(verified_boundary=expected, services_test_status=services_status, music_test_status=music_status, wgl_test_status=wgl_status, display_test_status=display_status, input_test_status=input_status, reached_functions=len({e for e in events if e.startswith('enter ')}), window_test_status=fixture_status, content_status=content_status, strict_status=strict_status, trace_status=status, entry=hex(entry),
              entries=[hex(va) for va in sorted(objects)], generated_functions=len(objects), winmain_entered=f'enter {guest["WINMAIN"]:08x}' in events,
              imported_calls=[e[6:] for e in events if e.startswith('[hle] ')], tail=events[-16:])
result.update(executable_sha256=digest,graphics_imports=len(graphics),graphics_game=sorted(live),graphics_fixture_only=sorted(fixture_only),
              graphics_static_references={name:[hex(va) for va in sorted(refs)] for name,refs in sorted(graphics_references.items())},
              extension_static_references={name:[hex(va) for va in sorted(refs)] for name,refs in sorted(extension_references.items())},
              method_tables={hex(start):[hex(va) for va in methods] for start,methods in sorted(method_tables.items()) if methods},
              drive_key=args.drive_key,
              drive_input=args.drive_input,
              expected_return_page=args.expect_return_page,
              original_close=args.close_at_checkpoint,
              graphics_unverified=sorted(unverified),intro_frame_32_adler32=f'{zlib.adler32(reference):08x}',
              menu_checkpoint=checkpoints[-1].group(0) if checkpoints[-1] else None,
              menu_input=args.menu_input,expected_page=args.expect_page)
(out/'result.json').write_text(json.dumps(result,indent=2)+'\n')
print(json.dumps({k:v for k,v in result.items() if k not in ('imported_calls', 'entries')},indent=2))

if not expected:
    sys.exit('Observed startup boundary changed. Inspect the recorded trace.')
