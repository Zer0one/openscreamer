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
| Sine, cosine and power sums of FreeBSD's msun, once Sun's fdlibm | `port/src/common/maths.h` | Sun's notice, below | yes | yes |
| stb_vorbis, by Sean Barrett | `port/src/common/third_party/stb_vorbis.c` | public domain, or MIT | yes | yes |
| dr_mp3 and dr_wav, by David Reid | `port/src/common/third_party/` | public domain, or MIT No Attribution | yes | yes |
| `libretro.h`, by the RetroArch team | `port/src/host/libretro/` | MIT, below | yes | no |
| Glide adaptation from POD, by sp00nz | `port/src/common/third_party/pod_glide/` | MIT, in its `LICENSE` | no | macOS only |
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

## The games

*Screamer* is by Graffiti (later Milestone), *Screamer 2* and *Screamer Rally* by Milestone,
published by Virgin Interactive Entertainment. This project is not affiliated with them, and the
games are not part of it.
