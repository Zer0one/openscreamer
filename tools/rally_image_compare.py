"""Bounded native GPU comparison at the RGB565 presentation precision.

A few last-bit blend-rounding differences may vary between Metal and OpenGL.
A missing surface, wrong depth, wrong texture or broad colour shift must fail.
"""
from pathlib import Path

def compare_rgb565(first:Path,second:Path):
 a=first.read_bytes().split(b'\n',3);b=second.read_bytes().split(b'\n',3)
 assert a[:3]==b[:3] and a[0]==b'P6' and a[2]==b'255','image format/dimensions differ'
 width,height=map(int,a[1].split());a=a[3];b=b[3];assert len(a)==len(b)==width*height*3
 changed=0;maximum=0;byte_error=0
 for i in range(0,len(a),3):
  if a[i:i+3]==b[i:i+3]:continue
  changed+=1
  for k,shift in [(0,3),(1,2),(2,3)]:
   error=abs((a[i+k]>>shift)-(b[i+k]>>shift));maximum=max(maximum,error);byte_error=max(byte_error,abs(a[i+k]-b[i+k]));assert error<=1,('more than one RGB565 step',i//3,k,error)
 assert changed<=width*height*.0001,('widespread GPU difference',changed,width*height)
 return {'exact':changed==0,'different_pixels':changed,'pixels':width*height,'maximum_rgb565_steps':maximum,'maximum_byte_error':byte_error,'limits':{'rgb565_steps':1,'changed_fraction':.0001}}
