import numpy as np, subprocess, sys
from scipy.signal import fftconvolve
sr=44100; rng=np.random.default_rng(1)
LAT=2048
def run(x, amount=0.6, rt60=0.8, early=40, red=15, smooth=0.5, mix=1.0):
    x.astype(np.float32).tofile('in.f32')
    subprocess.check_call(['./run_engine','in.f32','out.f32',str(sr),str(amount),str(rt60),str(early),str(red),str(smooth),str(mix)])
    return np.fromfile('out.f32',dtype=np.float32)

# synthetic "speech": syllable bursts of harmonic tone + breath noise, gaps between
def burst(dur,f0):
    t=np.arange(int(dur*sr))/sr
    s=sum(np.sin(2*np.pi*f0*h*t)/h for h in range(1,25))
    s=s*(0.6+0.4*np.sin(2*np.pi*5*t))
    env=np.minimum(1,np.minimum(t/0.02,(dur-t)/0.05))
    return (s*env+0.05*rng.standard_normal(len(t))*env)
segs=[];marks=[]
pos=0
for dur,f0,gap in [(0.35,140,0.5),(0.45,165,0.6),(0.3,120,0.5),(0.5,150,0.9)]:
    b=burst(dur,f0); marks.append((pos,pos+len(b),pos+len(b),pos+len(b)+int(gap*sr)))
    segs+= [b,np.zeros(int(gap*sr))]; pos+=len(b)+int(gap*sr)
dry=np.concatenate(segs); dry/=np.abs(dry).max()
# room IR: exponential-decay noise, RT60=0.8s, reverb ~ -5 dB below direct (energy)
n=int(1.0*sr); t=np.arange(n)/sr
ir=rng.standard_normal(n)*np.exp(-6.9078*t/0.8); ir[:int(0.012*sr)]=0
ir*=0.35/np.sqrt((ir**2).sum()); ir[0]+=1.0
wet=fftconvolve(dry,ir)[:len(dry)]
wet=np.concatenate([wet,np.zeros(sr)]); drypad=np.concatenate([dry,np.zeros(sr)])
wet/=np.abs(wet).max()

def e(x,a,b): return 10*np.log10((x[a:b]**2).mean()+1e-12)
# 1) transparency at amount 0
y0=run(wet,amount=0)[LAT:]
err=np.abs(y0[:len(wet)-LAT]-wet[:len(wet)-LAT]).max()
print(f"amount=0 max reconstruction error: {err:.2e}")

for name,kw in [("default",{}),("gentle",dict(amount=0.4)),("strong",dict(amount=0.9,red=24))]:
    y=run(wet,**kw)[LAT:]; yy=np.concatenate([y,np.zeros(LAT)])[:len(wet)]
    gap=[];bur=[]
    for (b0,b1,g0,g1) in marks:
        # measure tail in gap after 60ms (past the early part) to 0.5s
        gap.append(e(yy,g0+int(.08*sr),g0+int(.45*sr))-e(wet,g0+int(.08*sr),g0+int(.45*sr)))
        bur.append(e(yy,b0+int(.05*sr),b1-int(.05*sr))-e(wet,b0+int(.05*sr),b1-int(.05*sr)))
    # similarity to dry in log-spectral-ish sense: correlation of envelopes
    def env(x): 
        k=int(0.01*sr); return np.sqrt(np.convolve(x**2,np.ones(k)/k,'same'))
    c_wet=np.corrcoef(env(wet),env(drypad))[0,1]; c_y=np.corrcoef(env(yy),env(drypad))[0,1]
    print(f"{name:8s} tail change in gaps: {np.mean(gap):6.1f} dB | level change in bursts: {np.mean(bur):5.1f} dB | envelope corr to dry: {c_wet:.3f} -> {c_y:.3f}")
