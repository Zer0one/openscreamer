# Third-party notices

OpenScreamer is free software under the GNU General Public License, version 3 (`LICENSE`). It is
a fork of [ItsDanik/openscreamer](https://github.com/ItsDanik/openscreamer), written by Danik with
Claude (Anthropic); the macOS program, Screamer Rally, the 3Dfx editions and the Libretro core are this fork's
([Zer0one/openscreamer](https://github.com/Zer0one/openscreamer)). The source of a released
program is the tagged commit of the same version.

No file of the games, and nothing of their programs, is in a package: the player's own installed
copy of each game is read when the program runs.

A built program holds the parts below, each under its own licence. This file goes with every
package, beside `LICENSE`.

| Part | Where | Licence | In the Libretro core | In the program with a window |
| --- | --- | --- | --- | --- |
| Nuked OPL3, by Nuke.YKT | `port/src/common/nuked/` | LGPL 2.1 or later | yes | yes |
| The EMU8000 of an AWE32, cut down from 86Box's `snd_emu8k.c`, by Miran Grca, Sarah Walker and the authors of the 86Box project, with measurements by the AWE32Emu project | `port/src/common/emu8000.c` | GPL 2 or later (here under version 3, `LICENSE`) | yes | yes |
| Sine, cosine and power sums of FreeBSD's msun, once Sun's fdlibm | `port/src/common/maths.h` | Sun's notice, below | yes | yes |
| stb_vorbis, by Sean Barrett | `port/src/common/third_party/stb_vorbis.c` | public domain, or MIT | yes | yes |
| dr_mp3 and dr_wav, by David Reid | `port/src/common/third_party/` | public domain, or MIT No Attribution | yes | yes |
| The GF1 of a Gravis UltraSound, cut down from 86Box's `snd_gus.c`, by Miran Grca, Sarah Walker and the authors of the 86Box project | `port/src/common/gf1.c` | GPL 2 or later (here under version 3, `LICENSE`) | yes | yes |
| blast, by Mark Adler, from zlib's `contrib` | `port/src/common/third_party/blast/` | zlib, in its files | yes | yes |
| libchdr, by Romain Tisserand and others, from MAME's code by Aaron Giles | `port/src/common/third_party/libchdr/` | BSD 3-Clause, below | yes | yes |
| LZMA SDK (the decoder), by Igor Pavlov | `.../libchdr/deps/lzma-25.01/` | public domain | yes | yes |
| miniz, by Rich Geldreich and others | `.../libchdr/deps/miniz-3.1.1/` | MIT, below | yes | yes |
| Zstandard (the decoder), by Meta Platforms | `.../libchdr/deps/zstd-1.5.7/` | BSD 3-Clause, below | yes | yes |
| dr_flac, by David Reid | `.../libchdr/include/dr_libs/` | public domain, or MIT No Attribution | yes | yes |
| `libretro.h` and `libretro_vulkan.h`, by the RetroArch team | `port/src/host/libretro/` | MIT, below | yes | no |
| Glide adaptation from POD, by sp00nz | `port/src/common/third_party/pod_glide/` | MIT, in its `LICENSE` | macOS only | macOS only |
| Vulkan headers, by the Khronos Group | not in this source: the installed ones, when the core is built | MIT, or Apache 2.0 | macOS only | no |
| SDL2 | not in this source: the installed library | zlib | no | yes |

## Nuked OPL3

Copyright (C) 2013-2020 Nuke.YKT

Nuked OPL3 is free software: you can redistribute it and/or modify it under the terms of the GNU
Lesser General Public License as published by the Free Software Foundation, either version 2.1 of
the License, or (at your option) any later version. It is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS
FOR A PARTICULAR PURPOSE. The licence's text is `port/src/common/nuked/LICENSE`, in a package
`LICENSE-LGPL-2.1`; its source is in
this repository and is built into the program: whoever wants another version of it builds the
program again from this source.

## Sun's fdlibm (through FreeBSD's msun)

```
Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.
Copyright (C) 2004 by Sun Microsystems, Inc. All rights reserved.

Developed at SunPro / SunSoft, a Sun Microsystems, Inc. business.
Permission to use, copy, modify, and distribute this
software is freely granted, provided that this notice
is preserved.
```

## libretro.h

```
Copyright (C) 2010-2024 The RetroArch team

Permission is hereby granted, free of charge,
to any person obtaining a copy of this software and associated documentation files (the "Software"),
to deal in the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software,
and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED,
INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY,
WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
```

## stb_vorbis, dr_mp3, dr_wav

Used under their public-domain dedications; the full statements are at the end of each file.

## libchdr, and what it reads a disc's image with

libchdr reads a disc kept as a CHD (`port/src/host/source_chd.c`). The copy here is libchdr
0.3.0 with the parts it brings, as the source of the Nuance emulator has it (a few casts against
warnings are its only changes); its own statement is `LICENSE.txt` in its folder, and its files
from MAME carry Aaron Giles's notice with the same conditions.

```
Copyright Romain Tisserand
All rights reserved.

Redistribution and use in source and binary forms, with or without
modification, are permitted provided that the following conditions are met:
    * Redistributions of source code must retain the above copyright
      notice, this list of conditions and the following disclaimer.
    * Redistributions in binary form must reproduce the above copyright
      notice, this list of conditions and the following disclaimer in the
      documentation and/or other materials provided with the distribution.
    * Neither the name of the <organization> nor the
      names of its contributors may be used to endorse or promote products
      derived from this software without specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL <COPYRIGHT HOLDER> BE LIABLE FOR ANY
DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND
ON ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

**Zstandard** (only its decoder is here), used under the first of its two licences:

```
BSD License

For Zstandard software

Copyright (c) Meta Platforms, Inc. and affiliates. All rights reserved.

Redistribution and use in source and binary forms, with or without modification,
are permitted provided that the following conditions are met:

 * Redistributions of source code must retain the above copyright notice, this
   list of conditions and the following disclaimer.

 * Redistributions in binary form must reproduce the above copyright notice,
   this list of conditions and the following disclaimer in the documentation
   and/or other materials provided with the distribution.

 * Neither the name Facebook, nor Meta, nor the names of its contributors may
   be used to endorse or promote products derived from this software without
   specific prior written permission.

THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS "AS IS" AND
ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED
WARRANTIES OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE
DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT HOLDER OR CONTRIBUTORS BE LIABLE FOR
ANY DIRECT, INDIRECT, INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES
(INCLUDING, BUT NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES;
LOSS OF USE, DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON
ANY THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
(INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF THIS
SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
```

**miniz**, which libchdr brings, also reads the zips of the tool that packs archives
(`port/src/host/source_zip.c`):

```
Copyright 2013-2014 RAD Game Tools and Valve Software
Copyright 2010-2014 Rich Geldreich and Tenacious Software LLC
All Rights Reserved.

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in
all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
THE SOFTWARE.
```

The **LZMA SDK**'s decoder and **dr_flac** are used under their public-domain dedications
(`deps/lzma-25.01/LICENSE`; the end of `dr_flac.h`). dr_flac also reads the music of an archive
of a game's versions; what writes that music as FLAC (`port/src/common/flac_write.c`) is this
project's own code, under its licence, and miniz writes the archive itself.

## The games

*Screamer* is by Graffiti (later Milestone), *Screamer 2* and *Screamer Rally* by Milestone,
published by Virgin Interactive Entertainment. This project is not affiliated with them, and the
games are not part of it.
