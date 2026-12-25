#!/usr/bin/env python3
"""Compile the real rasterizer's asset-free material test using a CMake build."""
import argparse
from pathlib import Path
import subprocess

from source_tree import SourceTree

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--build',type=Path,default=Path('build/macos-arm64'))
p.add_argument('--output',type=Path,default=Path('build/verification/software-materials'))
a=p.parse_args();root=Path(__file__).resolve().parents[1];b=a.build.resolve();o=a.output.resolve();o.mkdir(parents=True,exist_ok=True)
tree=SourceTree(o/'source')
tree.write('host/sdl/main.c','#define main openscreamer_program_main\n'+tree.text['host/sdl/main.c'])
filler=tree.function('raster_job')[0]
tree.write(filler,tree.text[filler]+'\n#undef main\n'+(root/'port/tests/software_materials.c').read_text())
subprocess.run([tree.link(b)],check=True)
