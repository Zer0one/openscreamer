#!/usr/bin/env python3
"""Compile the real rasterizer's asset-free material test using a CMake build."""
import argparse
from pathlib import Path
import shlex
import subprocess

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
p.add_argument('--output',type=Path,default=Path('build/verification/software-materials'))
a=p.parse_args();root=Path(__file__).resolve().parents[1];b=a.build.resolve();o=a.output.resolve();o.mkdir(parents=True,exist_ok=True)
flags=(b/'CMakeFiles/openscreamer.dir/flags.make').read_text().splitlines()
args=[]
for key in ('C_DEFINES','C_INCLUDES','C_FLAGS'):
    args+=shlex.split(next(line.split(' = ',1)[1] for line in flags if line.startswith(key+' = ')))
obj=o/'software_materials.o';exe=o/'software_materials'
link=shlex.split((b/'CMakeFiles/openscreamer.dir/link.txt').read_text())
subprocess.run([link[0],*args,'-c',root/'port/tests/software_materials.c','-o',obj],check=True)
link[link.index('CMakeFiles/openscreamer.dir/src/main.c.o')]=str(obj)
link[link.index('-o')+1]=str(exe)
subprocess.run(link,cwd=b,check=True)
subprocess.run([exe],check=True)
