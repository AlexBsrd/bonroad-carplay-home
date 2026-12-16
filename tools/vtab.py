# usage: vtab.py lib.so 0xaddr nslots  -> resolves each slot using relocations + local symbols
import sys,subprocess,struct,re
lib,addr,n=sys.argv[1],int(sys.argv[2],16),int(sys.argv[3])
rel={}
for l in subprocess.run(['arm-linux-gnueabihf-readelf','-rW',lib],capture_output=True,text=True).stdout.splitlines():
    p=l.split()
    if len(p)>=2 and re.fullmatch('[0-9a-f]{8}',p[0]):
        rel[int(p[0],16)]=' '.join(p[4:]) if len(p)>4 else p[2]
syms={}
for l in subprocess.run(['arm-linux-gnueabihf-nm','-C',lib],capture_output=True,text=True).stdout.splitlines():
    p=l.split(' ',2)
    if len(p)==3 and p[0].strip(): syms.setdefault(int(p[0],16),p[2])
# file offset == vaddr minus segment delta
segs=[]
for l in subprocess.run(['arm-linux-gnueabihf-readelf','-lW',lib],capture_output=True,text=True).stdout.splitlines():
    p=l.split()
    if p and p[0]=='LOAD': segs.append((int(p[1],16),int(p[2],16),int(p[4],16)))
d=open(lib,'rb').read()
def rd(va):
    for off,v,sz in segs:
        if v<=va<v+sz: return struct.unpack('<I',d[off+va-v:off+va-v+4])[0]
for i in range(n):
    va=addr+4*i; w=rd(va)
    r=rel.get(va); s=syms.get(w&~1)
    print(f'[{i:2}] +{4*i:3} {w:08x}  {r or ""} {s or ""}'.rstrip())
