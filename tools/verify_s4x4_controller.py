#!/usr/bin/env python3
"""Build reference-only controller/page-navigation instrumentation; never the app."""
from pathlib import Path
import subprocess,sys
sys.path.insert(0,'tools')
from s4x4_editions import load_symbols
import json
import argparse
parser=argparse.ArgumentParser(description='Build a private SDL controller fixture against the original frontend.')
parser.add_argument('--edition',choices=['gog','cd'],required=True)
parser.add_argument('--build',type=Path,required=True)
parser.add_argument('--pod',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
parser.add_argument('--drive',action='store_true',help='also instrument the original driving HUD')
a=parser.parse_args();ed=a.edition;root=a.build.resolve()
out=a.output.resolve();out.mkdir(parents=True,exist_ok=True)
pod=a.pod.resolve();p=pod/'build/native-glide';runtime=p/'pcrecomp-runtime/runtime'
digest=json.loads((root/'build.json').read_text())['executable_sha256']
flags=['clang','-std=gnu11','-O0','-gline-tables-only','-DRECOMP_RETADDR=0u','-DRECOMP_CPUID_PENTIUM_MMX','-I/opt/homebrew/include','-I'+str(runtime/'recomp32'),'-I'+str(runtime/'win32hle'),'-I'+str(pod/'src/portable'),'-I'+str(Path('tools').resolve())]
flags.append('-DQA_CD='+str(int(ed=='cd')))
flags.extend(['-DS4X4_EXECUTABLE_SHA256=\"'+digest+'\"','-DS4X4_EDITION=\"'+ed+'\"'])
flags.extend(f'-DS4X4_{key}=0x{value:x}u' for key,value in load_symbols(digest).items())
host=Path('tools/s4x4_startup_host.c').read_text().replace('        s4x4_pump_input();\n        return;', '        extern void qa_menu_pad(void); qa_menu_pad();\n        s4x4_pump_input();\n        return;',1)
(out/'host-main.c').write_text(host)
frontend=Path('tools/s4x4_frontend.c').read_text().replace('static SDL_GameController *gamepad;', 'static SDL_GameController *gamepad; extern int qa_pad_instance;').replace('if(!SDL_IsGameController(i))continue;', 'if(SDL_JoystickGetDeviceInstanceID(i)!=qa_pad_instance || !SDL_IsGameController(i))continue;')
(out/'frontend.c').write_text(frontend)
for source in [out/'host-main.c',out/'frontend.c',Path('tools/s4x4_controller_check.c').resolve()]:
 obj=out/(source.stem+'.o');subprocess.run(flags+['-c',source,'-o',obj],check=True)
omitted={'s4x4_startup_host.o','s4x4_frontend.o'};extra=[]
if a.drive:
 hud='sub_'+('0045F280' if ed=='gog' else '004871D0')
 code=(root/(hud+'.c')).read_text().replace('    RECOMP_ENTER(', '    extern void qa_drive_pad(void); qa_drive_pad();\n    RECOMP_ENTER(',1)
 (out/'hud.c').write_text(code)
 subprocess.run(flags+['-c',out/'hud.c','-o',out/'hud.o'],check=True)
 omitted.add(hud+'.o');extra=[out/'hud.o']
objs=[x for x in root.glob('*.o') if x.name not in omitted]
lib=p/'src/portable'
subprocess.run(flags+[root/'dispatch.c',*objs,*extra,out/'host-main.o',out/'frontend.o',out/'s4x4_controller_check.o',lib/'libpod_hle.a',lib/'libpod_pcm_sdl.a',next((p/'sdl-ttf').glob('libSDL2_ttf-2.0d.0.*.dylib')),'/opt/homebrew/lib/libSDL2.dylib','-Wl,-rpath,'+str(p/'sdl-ttf'),'-framework','Cocoa','-framework','OpenGL','-L/opt/homebrew/lib','-lavformat','-lavcodec','-lavutil','-lswscale','-o',out/'host'],check=True)
