"""Summarise a cooled S25 run directory: python3 -I s25/analyze2.py s25/run3"""
import re,json,math,sys
R=sys.argv[1]
def pct(v,p): s=sorted(v); return s[max(0,math.ceil(p*len(s)/100)-1)]
def med(v): s=sorted(v); n=len(s); return (s[n//2-1]+s[n//2])/2
def tl(t):
    a=re.search(r'(\d+)\s+maximum resident set size',t); b=re.search(r'(\d+)\s+peak memory footprint',t)
    return round(int(a.group(1))/1048576,1), round(int(b.group(1))/1048576,1)
res={}
for i in (1,2,3):
    t=open(f'{R}/legacy-{i}.log').read()
    w=[float(x) for x in re.findall(r'^wall_sample \d+ ([\d.]+) ms',t,re.M)]
    sec={k:float(m.group(1)) for k in ['frame (wall)','gpu-side world pass (GPU ms)','w3d wait for GPU','prepare viewmodel','held model raster','renderWorldPixels','EndDrawing (GPU+swap)'] for m in [re.search(re.escape(k)+r'\s+([\d.]+) ms/frame',t)] if m}
    res[f'legacy-{i}']=dict(n=len(w),med=med(w),p95=pct(w,95),p99=pct(w,99),max=max(w),sec=sec,mem=tl(t))
    for v in ['opaque-serial','combined-serial','combined-paced']:
        t=open(f'{R}/{v}-{i}.log').read()
        fr=[tuple(map(float,m)) for m in re.findall(r'^frame (\d+) ([\d.]+) cpu ([\d.]+) gpu ([-\d.e]+)',t,re.M)]
        m=[f for f in fr if f[0]>30]; w=[f[1] for f in m]; c=[f[2] for f in m]; g=[f[3] for f in m]
        res[f'{v}-{i}']=dict(n=len(m),med=med(w),p95=pct(w,95),p99=pct(w,99),max=max(w),cpu_med=med(c),cpu_p99=pct(c,99),
            gpu_med=med(g),gpu_p95=pct(g,95),gpu_p99=pct(g,99),gpu_max=max(g),missing=sum(x<0 for x in g),
            extra=int(re.search(r'FRAMES_WITH_EXTRA_COMMIT (\d+)',t).group(1)),f1=fr[0][1],
            startup=float(re.search(r'STARTUP_TO_FIRST_FRAME_MS ([\d.]+)',t).group(1)),
            metal_mb=float(re.search(r'METAL_ALLOCATED_MB ([\d.]+)',t).group(1)),mem=tl(t),shaders=t.count('compiled successfully'))
json.dump(res,open(f'{R}/summary.json','w'),indent=1)
for k,d in res.items(): print(k,{a:(round(b,2) if isinstance(b,float) else b) for a,b in d.items()})
