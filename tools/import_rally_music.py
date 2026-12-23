#!/usr/bin/env python3
"""Import private Redump CD-DA BIN tracks as MP3 music; never bundle the output.
Requires ffmpeg. Leaves the ZIP and game containers unchanged. A destination file
already present is retained. CD PCM is interpreted as stereo 44100 Hz signed LE.
"""
import argparse,json,subprocess,zipfile,hashlib,re
from pathlib import Path
p=argparse.ArgumentParser(description=__doc__);p.add_argument('archive',type=Path);p.add_argument('--output',type=Path,required=True);a=p.parse_args();a.output.mkdir(parents=True,exist_ok=True)
results=[]
with zipfile.ZipFile(a.archive) as z:
 for entry in z.infolist():
  match=re.search(r'\(Track (\d+)\)\.bin$',entry.filename,re.I)
  if not match or int(match[1])<2:continue
  track=int(match[1]);out=a.output/f'track_{track:02d}.mp3'
  if out.exists():results.append(dict(track=track,retained=True));continue
  temporary=out.with_suffix('.tmp.mp3');digest=hashlib.sha256()
  process=subprocess.Popen(['ffmpeg','-hide_banner','-loglevel','error','-f','s16le','-ar','44100','-ac','2','-i','pipe:0','-c:a','libmp3lame','-q:a','2','-y',str(temporary)],stdin=subprocess.PIPE)
  try:
   with z.open(entry) as source:
    while data:=source.read(1024*1024):digest.update(data);process.stdin.write(data)
   process.stdin.close();assert process.wait()==0
   temporary.replace(out)
  finally:
   if process.poll() is None:process.kill();process.wait()
  results.append(dict(track=track,source_sha256=digest.hexdigest(),source_bytes=entry.file_size,duration=entry.file_size/176400,output_bytes=out.stat().st_size));print('Imported CD track',track,flush=True)
(a.output/'import.json').write_text(json.dumps(results,indent=2)+'\n')
