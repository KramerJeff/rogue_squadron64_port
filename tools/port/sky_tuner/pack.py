import sys,glob,json,base64,io,os
from pathlib import Path
import numpy as np
from PIL import Image
from levels import NAMES,OWN,STARS
from shader_text import page_shader
L,C,H=int(sys.argv[1]),sys.argv[2],Path(__file__).resolve().parent
def img(p): return np.asarray(Image.open(p).convert("RGB")).astype(np.float32)/255
def enc(a,q=93):
    b=io.BytesIO(); Image.fromarray((np.clip(a,0,1)*255+.5).astype(np.uint8)).save(b,"WEBP",quality=q,method=4)
    return "data:image/webp;base64,"+base64.b64encode(b.getvalue()).decode()
fills=[]; edges=[]; scenes=[]; cols=[[],[]]
for fp in sorted(glob.glob(C+"/*/facts_*.json"),key=lambda p:p[-9:]):
    f=json.load(open(fp)); d=os.path.dirname(fp); n=fp[-9:-5]
    g=lambda k:img(f"{d}/{k}_{n}.png")
    raw,B,Wh,BB,BW=(g(k) for k in ("raw","black","white","bodyblack","bodywhite"))
    T=np.clip(Wh-B,0,1); h,w=T.shape[:2]
    clear=(T.min(2)>.998)&(B.max(2)<.002)
    ys,xs=np.nonzero(clear)
    print("scene",n,"sky %.0f%%"%(100*clear.mean()),end=" ")
    if len(ys)<w*h*.03: print("skipped: almost no sky"); continue
    flat=B[(T.max(2)<.004)&(np.abs(B-np.array(f["haze"])).max(2)<.04)]
    if len(flat)>200: fills.append(np.median(flat,0))
    q=np.array(f.pop("corners"),dtype=np.float64)
    if len(q)<4: print("skipped: the sky's corners are missing"); continue
    M,_,rank,_=np.linalg.lstsq(q[:,:3],q[:,3:],rcond=None)
    if rank<3: print("skipped: the camera cannot be worked out"); continue
    e=q[:,:3]@M; d3=q[:,3:]
    err=np.degrees(np.arccos(np.clip((e*d3).sum(1)/np.linalg.norm(e,axis=1)/np.linalg.norm(d3,axis=1),-1,1))); print("camera error %.2f deg"%err.max(),end=" ")
    if err.max()>.5: raise SystemExit("the camera is wrong")
    pick=np.random.default_rng(1).choice(len(ys),min(6000,len(ys)),replace=False); ys,xs=ys[pick],xs[pick]
    e=np.stack([(xs+.5)/w*2-1,1-(ys+.5)/h*2,np.ones(len(xs))],1)@M; up=e[:,1]/np.linalg.norm(e,axis=1)
    if len(flat)>200: edges.append(float(np.quantile(up,.002)))
    c=raw[ys,xs]
    cols[0].append(c[(up>.2)&(up<.4)]); cols[1].append(c[up>.6])
    body=float(np.abs(BB-B).max(2).max()); hasbody=bool((np.abs(BB-B).max(2)>.03).sum()>200); print("moon or suns in view" if hasbody else "")
    s=dict(f,cam=[float(v) for v in M.reshape(-1)/np.abs(M).max()],raw=enc(raw),black=enc(B),through=enc(T),body=hasbody)
    if hasbody: s["bodyblack"]=enc(BB); s["bodythrough"]=enc(BW-BB)
    scenes.append(s)
def deep(a,fallback):
    a=np.concatenate(a) if a else np.zeros((0,3))
    if len(a)<200: return fallback
    l=a.sum(1); return [round(float(v),3) for v in np.median(a[l<=np.quantile(l,.4)],0)]
haze=[round(float(q),4) for q in (np.median(fills,0) if fills else scenes[0]["haze"])]
for s in scenes: s["haze"]=haze
horizon=round(float(np.clip(np.median(edges) if edges else 0,-.1,.12))+.006,4); horizon=max(horizon,.045)
json.dump({"haze":haze,"horizon":horizon},open(C+"/haze.json","w")); print("haze",haze,"horizon",horizon)
low=deep(cols[0],haze); top=deep(cols[1],[v*.6 for v in low]); 
allc=np.concatenate(cols[0]+cols[1]); lum=allc.sum(1); lit=np.median(allc[lum>=np.quantile(lum,.98)],0)
lit=lit/max(lit.max(),.01)*min(1.0,max(lit.max()*1.1,.25)); shade=[round(float(a*.45+b*.35),3) for a,b in zip(lit,low)]
start=dict(SKY_LOW=low,SKY_TOP=top,CLOUD_LIGHT=[round(float(v),3) for v in lit],CLOUD_SHADE=shade)
if L==1: start=dict(SKY_LOW=[.27,.53,.80],SKY_TOP=[.12,.32,.62],CLOUD_LIGHT=[1.0,.98,.945],CLOUD_SHADE=[.50,.60,.74])
if L in STARS: start["CLOUD_AMOUNT"]=0.0; start["WISPS"]=0.0
info=dict(level=L,name=NAMES[L],own=OWN.get(L,""),horizon=horizon,low=scenes[0]["low"],start=start,scenes=scenes)
out=H.parents[2]/"build/sky_mockup"; out.mkdir(parents=True,exist_ok=True)
page=(H/"page.html").read_text().replace("/*DATA*/",json.dumps(info)).replace("/*SKY*/",json.dumps(page_shader())).replace("/*PARAMS*/",(H/"params.json").read_text())
out=out/("sky_%02d_%s.html"%(L,NAMES[L].lower().replace(" ","_"))); out.write_text(page)
print(out,"%.1f MB"%(len(page)/1e6),start)
