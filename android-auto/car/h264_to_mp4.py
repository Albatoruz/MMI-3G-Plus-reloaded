"""Packs a recorded phone stream into an MP4 at exactly 30 pictures/s, picture data untouched: h264_to_mp4.py IN.h264 OUT.mp4 [W H]"""
import re, struct, sys
d=open(sys.argv[1],'rb').read(); W,H=(int(sys.argv[3]),int(sys.argv[4])) if len(sys.argv)>4 else (800,480)
p=[(m.start(),m.end()) for m in re.finditer(b'\0\0\0\1|\0\0\1',d)]; p.append((len(d),0))
sps=pps=None; S=[]; K=[]; cur=b''
for (a,b),(e,_) in zip(p,p[1:]):
    x=d[b:e].rstrip(b'\0') if e<len(d) else d[b:e]; t=x[0]&31
    if t==7: sps=sps or x
    elif t==8: pps=pps or x
    elif t in(1,5):
        if x[1]&0x80 or not cur:                       # first_mb_in_slice = 0: a new picture
            if cur: S.append(cur)
            cur=b''
            if t==5: K.append(len(S)+1)
        cur+=struct.pack('>I',len(x))+x
S.append(cur)
B=lambda t,*c: struct.pack('>I4s',8+sum(map(len,c)),t)+b''.join(c)
I=lambda *v: struct.pack('>%dI'%len(v),*v)
M=I(0x10000,0,0,0,0x10000,0,0,0,0x40000000); n=len(S); dur=n*1000//30
avcc=B(b'avcC',b'\1'+sps[1:4]+b'\xff\xe1'+struct.pack('>H',len(sps))+sps+b'\1'+struct.pack('>H',len(pps))+pps)
avc1=B(b'avc1',I(0,1)+bytes(16)+struct.pack('>HH',W,H)+I(0x480000,0x480000,0)+struct.pack('>H',1)+bytes(32)+struct.pack('>Hh',24,-1)+avcc)
def moov(o):
    stbl=B(b'stbl',B(b'stsd',I(0,1),avc1),B(b'stts',I(0,1,n,512)),B(b'stss',I(0,len(K),*K)),B(b'stsc',I(0,1,1,n,1)),B(b'stsz',I(0,0,n,*map(len,S))),B(b'stco',I(0,1,o)))
    minf=B(b'minf',B(b'vmhd',I(1,0,0)),B(b'dinf',B(b'dref',I(0,1),B(b'url ',I(1)))),stbl)
    mdia=B(b'mdia',B(b'mdhd',I(0,0,0,15360,n*512,0x55c40000)),B(b'hdlr',I(0,0),b'vide',bytes(12),b'VideoHandler\0'),minf)
    tkhd=B(b'tkhd',I(3,0,0,1,0,dur,0,0,0,0)+M+I(W<<16,H<<16))
    return B(b'moov',B(b'mvhd',I(0,0,0,1000,dur,0x10000,0x1000000,0,0)+M+bytes(24)+I(2)),B(b'trak',tkhd,mdia))
f=B(b'ftyp',b'isom',I(0x200),b'isomiso2avc1mp41'); o=len(f)+len(moov(0))+8
open(sys.argv[2],'wb').write(f+moov(o)+B(b'mdat',*S))
print(sys.argv[2],n,'pictures, key pictures',K,'biggest',max(map(len,S)))
