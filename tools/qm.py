import sys,struct,os
MAGIC=bytes.fromhex('3CB86418CAEF9C95CD211CBF60A1BDDD')
def carve(path,outdir):
    d=open(path,'rb').read(); os.makedirs(outdir,exist_ok=True); res=[]
    i=d.find(MAGIC)
    while i>=0:
        ln=struct.unpack('>I',d[i-4:i])[0]
        res.append((i,ln)); open(f'{outdir}/qm_{i:x}.qm','wb').write(d[i:i+ln])
        i=d.find(MAGIC,i+1)
    return res
def parse(q):
    p=16; secs={}
    while p<len(q):
        tag=q[p]; ln=struct.unpack('>I',q[p+1:p+5])[0]; secs[tag]=q[p+5:p+5+ln]; p+=5+ln
    msgs=[]; m=secs.get(0x69,b''); p=0; cur={}
    while p<len(m):
        t=m[p]; p+=1
        if t==1: msgs.append(cur); cur={}; continue
        if t in (3,):  # translation utf16
            ln=struct.unpack('>I',m[p:p+4])[0]; p+=4
            if ln==0xFFFFFFFF: s=None
            else: s=m[p:p+ln].decode('utf-16-be','replace'); p+=ln
            cur.setdefault('tr',[]).append(s); continue
        if t in (6,7,8): # source8, context, comment
            ln=struct.unpack('>I',m[p:p+4])[0]; p+=4
            cur[{6:'src',7:'ctx',8:'cmt'}[t]]=m[p:p+ln].decode('latin-1'); p+=ln; continue
        if t==5: p+=4; continue  # hash
        if t==2: ln=struct.unpack('>I',m[p:p+4])[0]; p+=4+ln; continue # obsolete1 utf16
        if t==4: ln=struct.unpack('>I',m[p:p+4])[0]; p+=4+ln; continue
        break
    lang=secs.get(0xA7,b'').decode('latin-1')
    return lang,msgs,sorted(hex(k) for k in secs)
if __name__=='__main__':
    for i,ln in carve(sys.argv[1],sys.argv[2]):
        q=open(f'{sys.argv[2]}/qm_{i:x}.qm','rb').read()
        lang,msgs,secs=parse(q)
        print(hex(i),ln,repr(lang),len(msgs),secs, [ (m.get('src'),m.get('tr')) for m in msgs[:2]])
