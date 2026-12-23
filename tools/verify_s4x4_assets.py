#!/usr/bin/env python3
"""Build isolated original-loader/texel reference fixtures from an existing lift.

The fixture replaces the diagnostic music-test entry only on GOG. It does
not change the original PE, production objects, content or installed app.
"""
from __future__ import annotations
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from s4x4_editions import GOG, EU_CD, load_symbols


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--edition',choices=['gog','cd'],required=True)
    parser.add_argument('--build',type=Path,required=True)
    parser.add_argument('--game',type=Path,required=True)
    parser.add_argument('--pod',type=Path,required=True)
    parser.add_argument('--output',type=Path,required=True)
    args=parser.parse_args()
    root,game,pod,out=(p.resolve() for p in (args.build,args.game,args.pod,args.output))
    out.mkdir(parents=True,exist_ok=True)
    digest=hashlib.sha256((game/'Screamer4x4_gl.exe').read_bytes()).hexdigest()
    expected=GOG if args.edition=='gog' else EU_CD
    if digest!=expected or json.loads((root/'build.json').read_text())['executable_sha256']!=digest:
        parser.error('edition, build and original executable identity must agree')
    staged=pod/'build/native-glide';runtime=staged/'pcrecomp-runtime/runtime'
    flags=['clang','-std=gnu11','-O0','-gline-tables-only','-DRECOMP_RETADDR=0u',
           '-DRECOMP_CPUID_PENTIUM_MMX','-DQA_CD='+str(int(args.edition=='cd')),
           '-I/opt/homebrew/include','-I'+str(runtime/'recomp32'),
           '-I'+str(runtime/'win32hle'),'-I'+str(pod/'src/portable')]
    flags.extend(f'-DS4X4_{k}=0x{v:x}u' for k,v in load_symbols(digest).items())
    function='sub_'+('004AEDC0' if args.edition=='gog' else '004ACF60')
    code=(root/(function+'.c')).read_text()
    code=code.replace('    RECOMP_ENTER(',
                      '    uint32_t qa_vehicle=g_ecx; extern void qa_binding_dump(unsigned);\n    RECOMP_ENTER(',1)
    # Capture after all geometry/material loading, before physics binding.
    needle='    RECOMP_ICALL(0x'+('00440C00' if args.edition=='gog' else '004402A0')+'u);'
    if code.count(needle)!=1:
        raise RuntimeError('original loader capture site changed')
    code=code.replace(needle,'    qa_binding_dump(qa_vehicle);\n'+needle,1)
    (out/'loader.c').write_text(code)
    fixture=Path(__file__).with_name('s4x4_assets_check.c').resolve()
    commands=[]
    def run(command,**kwargs):
        commands.append([str(x) for x in command])
        return subprocess.run(command,check=True,**kwargs)
    for source in [out/'loader.c',fixture]:
        run(flags+['-c',source,'-o',out/(source.stem+'.o')])
    omitted={function+'.o'}
    if args.edition=='gog':omitted.add('s4x4_music_check.o')
    objects=[p for p in root.glob('*.o') if p.name not in omitted]
    library=staged/'src/portable'
    run(flags+[root/'dispatch.c',*objects,out/'loader.o',out/(fixture.stem+'.o'),
               library/'libpod_hle.a',library/'libpod_pcm_sdl.a',
               next((staged/'sdl-ttf').glob('libSDL2_ttf-2.0d.0.*.dylib')),
               '/opt/homebrew/lib/libSDL2.dylib','-Wl,-rpath,'+str(staged/'sdl-ttf'),
               '-framework','Cocoa','-framework','OpenGL','-L/opt/homebrew/lib',
               '-lavformat','-lavcodec','-lavutil','-lswscale','-o',out/'host'])
    environment=dict(os.environ,SDL_VIDEODRIVER='cocoa',SDL_AUDIODRIVER='dummy',
                     S4X4_BINDING_DUMP=str(out),S4X4_AUTOMATED_TEST='1',
                     S4X4_INTRO_TEST_FRAMES='32',S4X4_CAPTURE_LIMIT='0')
    # Copied content and generated saves exist only inside this private scope.
    with tempfile.TemporaryDirectory(prefix='game-',dir=out) as temporary:
        copy=Path(temporary)/'content';run(['cp','-Rc',game,copy])
        for name in ['Saved/PLAYER TEAM.sav','Saved/AUTOSAVE.rpl','Cfg/Restart.Cfg']:
            (copy/name).unlink(missing_ok=True)
        exe=copy/'Screamer4x4_gl.exe'
        if args.edition=='gog':
            with (out/'texels.log').open('w') as log:
                run([out/'host',exe,'music-test'],cwd=copy,env=environment,
                    stdout=log,stderr=subprocess.STDOUT,timeout=30)
        environment.update(S4X4_MENU_INPUT='320:173,320:150,500:438,320:126,500:438,500:438,500:438',
                           S4X4_POST_MENU_SWAPS='20')
        # The diagnostic checkpoint exits the private process after loading.
        environment.pop('S4X4_EXPECT_RETURN',None)
        environment.pop('S4X4_CLOSE_AT_CHECKPOINT',None)
        environment.pop('S4X4_DRIVE_INPUT',None)
        with (out/'loader.log').open('w') as log:
            run([out/'host',exe,'trace'],cwd=copy,env=environment,
                stdout=log,stderr=subprocess.STDOUT,timeout=120)
    required=['body.vertices','body.faces','body.transform','texture.base']
    result=dict(edition=args.edition,executable_sha256=digest,commands=commands,
                fixture_sha256=hashlib.sha256(fixture.read_bytes()).hexdigest(),
                artifacts={name:hashlib.sha256((out/name).read_bytes()).hexdigest() for name in required})
    (out/'reference.json').write_text(json.dumps(result,indent=2)+'\n')
    print(json.dumps(dict(edition=args.edition,captured=required)))


if __name__=='__main__':main()
