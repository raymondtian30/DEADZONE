import re,glob,statistics as st,sys,os
R='s25/run'
def pct(v,p):
    s=sorted(v); return s[max(0,min(len(s)-1,int(-(-p*len(s)//100))-1))]
def med(v):
    s=sorted(v); n=len(s); return (s[n//2-1]+s[n//2])/2 if n%2==0 else s[n//2]
def tl(txt):
    rss=re.search(r'(\d+)\s+maximum resident set size',txt); fp=re.search(r'(\d+)\s+peak memory footprint',txt)
    return (int(rss.group(1))/1048576 if rss else None, int(fp.group(1))/1048576 if fp else None)
def metal(name):
    t=open(f'{R}/{name}.log').read()
    fr=[tuple(map(float,m)) for m in re.findall(r'^frame (\d+) ([\d.]+) cpu ([\d.]+) gpu ([-\d.e]+)',t,re.M)]
    w=[f[1] for f in fr if f[0]>30]; c=[f[2] for f in fr if f[0]>30]; g=[f[3] for f in fr if f[0]>30]
    return dict(n=len(w),wall_med=med(w),wall_p95=pct(w,95),wall_p99=pct(w,99),wall_max=max(w),wall_mean=st.mean(w),
        cpu_med=med(c),cpu_p99=pct(c,99),gpu_med=med(g),gpu_p95=pct(g,95),gpu_p99=pct(g,99),gpu_max=max(g),gpu_missing=sum(1 for x in g if x<0),
        f1=fr[0][1],f1gpu=fr[0][3],startup=float(re.search(r'STARTUP_TO_FIRST_FRAME_MS ([\d.]+)',t).group(1)),
        extra=int(re.search(r'FRAMES_WITH_EXTRA_COMMIT (\d+)',t).group(1)),
        footprint_self=float(re.search(r'PEAK_FOOTPRINT_MB ([\d.]+)',t).group(1)),metal_mb=float(re.search(r'METAL_ALLOCATED_MB ([\d.]+)',t).group(1)),
        shaders=t.count('compiled successfully'),layer=re.search(r'LAYER .*',t).group(0),tl=tl(t))
def legacy(i):
    t=open(f'{R}/legacy-{i}.log').read()
    w=[float(x) for x in re.findall(r'wall_sample\D*?([\d.]+)',t)]
    sec={}
    for name in ['frame \\(wall\\)','gpu-side world pass \\(GPU ms\\)','w3d wait for GPU','prepare viewmodel','renderWorldPixels','held model raster']:
        m=re.search(name+r'\s+([\d.]+) ms/frame',t); sec[name.replace('\\','')]=float(m.group(1)) if m else None
    return dict(n=len(w),wall_med=med(w) if w else None,wall_p95=pct(w,95) if w else None,wall_p99=pct(w,99) if w else None,wall_max=max(w) if w else None,sec=sec,tl=tl(t))
out=[]
for i in range(1,6):
    L=legacy(i); out.append(('legacy',i,L))
    for v in ['opaque-paced','opaque-unpaced','combined-paced','combined-unpaced']: out.append((v,i,metal(f'{v}-{i}')))
for n in range(1,4):
    out.append(('cold',n,metal(f'cold-{n}'))); out.append(('warm-after-cold',n,metal(f'warm-after-cold-{n}')))
import json; json.dump(out,open(f'{R}/summary.json','w'),indent=1)
def rng(k,key):
    v=[d[key] for (kk,i,d) in out if kk==k and d.get(key) is not None]; return f"{min(v):.3f}–{max(v):.3f}" if v else 'n/a'
for k in ['legacy','opaque-paced','opaque-unpaced','combined-paced','combined-unpaced']:
    keys=['n','wall_med','wall_p95','wall_p99','wall_max']+([] if k=='legacy' else ['cpu_med','cpu_p99','gpu_med','gpu_p95','gpu_p99','gpu_max','f1','startup','extra','gpu_missing','metal_mb','footprint_self','shaders'])
    print(k, {x:rng(k,x) for x in keys})
    print('  time -l rss/footprint MB', [tuple(round(y,1) for y in d['tl']) for (kk,i,d) in out if kk==k])
    if k=='legacy': print('  sections', [d['sec'] for (kk,i,d) in out if kk==k][0:5])
for k in ['cold','warm-after-cold']:
    print(k, [(round(d['f1'],1),round(d['startup'],1),d['shaders']) for (kk,i,d) in out if kk==k])
