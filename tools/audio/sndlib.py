import numpy as np, struct, zlib, wave, os
SR=48000
def read_wav(p):
    with open(p,"rb") as f: d=f.read()
    # minimal RIFF parse
    i=12; fmt=None; data=None
    while i<len(d):
        cid=d[i:i+4]; sz=struct.unpack("<I",d[i+4:i+8])[0]; body=d[i+8:i+8+sz]
        if cid==b"fmt ": fmt=struct.unpack("<HHIIHH",body[:16])
        elif cid==b"data": data=body
        i+=8+sz+(sz&1)
    tag,ch,sr,_,_,bits=fmt
    if tag==3: x=np.frombuffer(data,dtype=np.float32)
    elif bits==16: x=np.frombuffer(data,dtype=np.int16)/32768.0
    elif bits==24:
        b=np.frombuffer(data,dtype=np.uint8).reshape(-1,3); x=((b[:,0].astype(np.int32)|(b[:,1].astype(np.int32)<<8)|(b[:,2].astype(np.int32)<<16))<<8>>8)/8388608.0
    else: raise Exception("fmt %s"%(fmt,))
    x=x.reshape(-1,ch).mean(1).astype(np.float64)
    return x, sr
def write_wav16(p, x, sr=SR):
    x=np.clip(x,-1,1); y=(x*32767).astype("<i2")
    with wave.open(p,"wb") as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(sr); w.writeframes(y.tobytes())
def env_db(x, hop=240, win=480):
    n=max(1,(len(x)-win)//hop+1)
    e=np.array([np.sqrt(np.mean(x[i*hop:i*hop+win]**2)+1e-12) for i in range(n)])
    return 20*np.log10(e+1e-9)
def events(x, sr=SR, rise=18, fall=10, mingap=0.06, minlen=0.03, hop=240):
    e=env_db(x,hop); floor=np.percentile(e,10)
    on=e>floor+rise; ev=[]; i=0; n=len(e)
    while i<n:
        if on[i]:
            s=i
            # walk back to where it left the floor+fall
            while s>0 and e[s-1]>floor+fall: s-=1
            j=i
            quiet=0
            while j<n:
                if e[j]<floor+fall: quiet+=1
                else: quiet=0
                if quiet*hop/sr>=mingap: break
                j+=1
            end=j-quiet
            if (end-s)*hop/sr>=minlen:
                seg=x[s*hop:end*hop+hop]
                pk=20*np.log10(np.max(np.abs(seg))+1e-9)
                sp=np.abs(np.fft.rfft(seg*np.hanning(len(seg)))) if len(seg)>16 else np.zeros(2)
                fr=np.fft.rfftfreq(len(seg),1/sr) if len(seg)>16 else np.zeros(2)
                cen=float((sp*fr).sum()/(sp.sum()+1e-9))
                ev.append(dict(t0=s*hop/sr,t1=end*hop/sr+hop/sr,peak=pk,cen=cen))
            i=j+1
        else: i+=1
    return ev, floor
def png(path, img):
    h,w,_=img.shape
    raw=b"".join(b"\x00"+img[r].astype(np.uint8).tobytes() for r in range(h))
    def chunk(t,d): c=struct.pack(">I",len(d))+t+d; return c+struct.pack(">I",zlib.crc32(t+d)&0xffffffff)
    open(path,"wb").write(b"\x89PNG\r\n\x1a\n"+chunk(b"IHDR",struct.pack(">IIBBBBB",w,h,8,2,0,0,0))+chunk(b"IDAT",zlib.compress(raw,6))+chunk(b"IEND",b""))
def draw_strip(x, sr, ev, W=1600, H=140, label_marks=True):
    img=np.full((H,W,3),255,np.uint8)
    n=len(x); cols=np.linspace(0,n,W+1).astype(int)
    for c in range(W):
        seg=x[cols[c]:max(cols[c]+1,cols[c+1])]
        a=np.max(np.abs(seg)) if len(seg) else 0
        a=np.clip((20*np.log10(a+1e-9)+60)/60,0,1)
        h=int(a*(H-10)/2); m=H//2
        img[m-h:m+h+1,c]=(40,40,40)
    for k,e in enumerate(ev):
        c0=int(e["t0"]/(n/sr)*W); c1=min(W-1,int(e["t1"]/(n/sr)*W))
        img[0:6,c0:c1+1]=(220,40,40) if k%2==0 else (40,40,220)
        img[:,c0]=(0,170,0)
    # 1s ticks
    for s in range(int(n/sr)+1):
        c=int(s/(n/sr)*W)
        if c<W: img[H-8:H,c]=(0,0,0)
    return img
def onsets(x, sr=SR, hop=48, jump=14, refr=0.025, thresh_rel=-38):
    """Transient onsets: envelope (1 ms hop) jumps >= jump dB within 6 ms and is within thresh_rel dB of the clip peak."""
    e=env_db(x,hop,hop*2); pk=e.max(); out=[]; last=-1
    for i in range(6,len(e)):
        if e[i]-e[i-6]>=jump and e[i]>pk+thresh_rel and (last<0 or (i-last)*hop/sr>refr):
            # refine to local max within 10 ms
            j=i+int(np.argmax(e[i:i+10])) if i+10<=len(e) else i
            out.append((i*hop/sr, e[j])); last=i
    return out
def draw_zoom(x, sr, t0, t1, W=1600, H=110):
    seg=x[int(t0*sr):int(t1*sr)]
    img=draw_strip(seg, sr, [], W, H)
    for t,db in onsets(seg, sr):
        c=int(t/(t1-t0)*W)
        if c<W: img[:,c]=(220,0,0)
    for k in range(int((t1-t0)*10)+1):
        c=int(k*0.1/(t1-t0)*W)
        if c<W: img[0:12,c]=(0,0,255)
    return img
