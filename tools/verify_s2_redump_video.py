"""Inspect all four S2 video executables on both install paths of each Redump disc."""
import hashlib
import json
from pathlib import Path
from compare_s2_redump_code import exe_files
from rally_f0_page_routes import directory
from unle import parse_le, materialize, apply_fixups
from verify_65k_depth_glass import verify as glass
from verify_65k_effect_tables import native_pixel, verify as effects
from verify_rally_face_rows import selector


def one_signature(image, reference, start, size):
    signature = reference[start:start+size]
    pos = image.index(signature)
    assert image.find(signature,pos+1) == -1
    return pos


def main():
    media = directory/'s2-redump'
    reference = Path('build/render-research/65-flat.bin').read_bytes()
    names = ('STARTL.EXE','STARTH.EXE','START65L.EXE','START65H.EXE')
    editions, images = {}, {}
    with native_pixel() as pixel:
        for path in sorted(media.glob('Screamer 2 *.json')):
            disc = json.loads(path.read_text())
            edition = editions[path.stem] = {}
            for name, data in exe_files(disc['archive'],disc['data_track'],names):
                digest = hashlib.sha256(data).hexdigest()
                edition[name] = digest
                if digest in images:
                    continue
                header, objects = parse_le(data)
                image = materialize(data,header,objects)
                apply_fixups(data,header,objects,image)
                image = bytes(image)
                row = images[digest] = dict(size=len(data),md5=hashlib.md5(data).hexdigest(),
                                             image_sha256=hashlib.sha256(image).hexdigest())
                entry = one_signature(image,reference,0x7d7ec+6,74)-6
                row['face_row_selector'] = selector(image,entry)
                if name.split('/')[-1] in ('START65L.EXE','START65H.EXE'):
                    half = one_signature(image,reference,0x50306,10)
                    mix = one_signature(image,reference,0x50400,30)
                    bright = one_signature(image,reference,0x50591,11)
                    writer = one_signature(image,reference,0xe781b,80)
                    row['glass'] = glass(image,half,[half+n for n in (10,0x58,0xa6)],writer)
                    row['effects'] = effects(image,mix,bright,mix+0x26,pixel)
                    row['effect_generators'] = [hex(mix),hex(bright)]
            assert len(edition) == 8
    assert len(editions) > 0
    report = dict(editions=editions,images=images)
    (media/'video-editions.json').write_text(json.dumps(report,indent=2)+'\n')
    print(len(editions),'discs,',sum(map(len,editions.values())),'files,',len(images),
          'distinct,',sum('glass' in row for row in images.values()),'distinct 65K tested')


if __name__ == '__main__':
    main()
