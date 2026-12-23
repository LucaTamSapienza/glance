"""Measure the 11 s join and check the decoded masters, previews and phone contact sheets."""
from pathlib import Path
import json, re, statistics, subprocess, sys

def audit_curves():
    """Build the complete film in Blender, sample every animated channel and flag rapid reversals."""
    import bpy
    import numpy as np
    import runpy
    # A fresh full build checks the handoffs even when rendering just one still.
    sys.argv=['blender','--','audit','0','1290']
    film=runpy.run_path(str(Path(__file__).with_name('hero.py')),run_name='check_film')
    scene=film['scene']
    frames=range(1291)
    errors=[]
    count=0
    values={}
    for action in bpy.data.actions:
        channels={}
        # Include every slot of layered actions, as well as legacy single-slot curves.
        for layer in getattr(action,'layers',()):
            for strip in layer.strips:
                for bag in getattr(strip,'channelbags',()):
                    for curve in bag.fcurves: channels[curve.as_pointer()]=curve
        for curve in action.fcurves: channels[curve.as_pointer()]=curve
        for curve in channels.values():
            count+=1
            name=f'{action.name} / {curve.data_path}[{curve.array_index}]'
            samples=np.fromiter((curve.evaluate(f) for f in frames),dtype=np.float64,count=1291)
            if not np.isfinite(samples).all(): raise ValueError('Non-finite samples in '+name)
            if curve.data_path=='energy' or 'Falloff' in curve.data_path:
                values[name]=samples[::3].tolist()
            amplitude=np.ptp(samples)
            if amplitude==0: continue
            delta=np.diff(samples)
            # Ignore exact plateaus of one frame in an A-B-B-A pattern. Never bridge longer holds.
            edges=np.flatnonzero(abs(delta)>amplitude*1.e-7)
            if len(edges)<4: continue
            rapid=(np.diff(edges)<=2)&(np.sign(delta[edges[1:]])!=np.sign(delta[edges[:-1]]))
            big=abs(delta[edges])>.01*amplitude
            turns=rapid&big[1:]&big[:-1]
            for j in np.flatnonzero(turns[2:]&turns[1:-1]&turns[:-2]):
                a,b=int(edges[j]),int(edges[j+3]+1)
                if (action==film['cam'].animation_data.action and curve.data_path=='location'
                    and curve.array_index==0 and 41<=a and b<=66): continue
                errors.append(dict(curve=name,start=a,end=b,samples=samples[a:b+1].round(6).tolist()))
                break
    assert count>0 and len(scene.objects)>0 and values
    path=film['WORK']/'flicker'
    path.mkdir(exist_ok=True)
    data=dict(curves=count,samples=count*1291,first=0,last=1290,errors=errors,thirds=values)
    (path/'curves.json').write_text(json.dumps(data,indent=2))
    print('CURVES',count,'SAMPLES',count*1291,'ERRORS',len(errors),flush=True)
    for problem in errors: print('REVERSAL',problem,flush=True)
    if errors: raise RuntimeError('Rapid alternating animation values')

if '--curves' in sys.argv:
    audit_curves()
    sys.exit(0)

def brightness(path,output):
    """Measure the decoded full-resolution mean luminance at every timestamp before testing peaks."""
    cmd=['ffmpeg','-nostdin','-v','error','-xerror','-i',str(path),'-map','0:v:0',
         '-vf','scale=in_range=tv:out_range=full,format=gray','-pix_fmt','gray','-f','rawvideo','-']
    values=[]
    size=1920*1080
    with subprocess.Popen(cmd,stdout=subprocess.PIPE) as process:
        while True:
            frame=process.stdout.read(size)
            if not frame: break
            if len(frame)!=size: raise ValueError('Incomplete decoded frame')
            values.append(sum(frame)/size)
        if process.wait(): raise RuntimeError('Film decode failed')
    if len(values)!=630: raise ValueError('Expected 630 frames')
    outside=[]
    peaks=[]
    # Only the four directed whip moves can have isolated changes of exposure.
    cues=(387,438,468,495)
    for n in range(384,629):
        a,b,c=values[n-1:n+2]
        if (b-a)*(b-c)<=0: continue
        change=min(abs(b-a),abs(b-c))
        if change<=1: continue
        peak={'frame':n,'excess':round(change,5),'values':[round(v,5) for v in (a,b,c)]}
        peaks.append(peak)
        if min(abs(n-cue) for cue in cues)>4: outside.append(peak)
    record=dict(file=str(path),means=values,cues=cues,halfWidth=4,peaks=peaks,unexpected=outside)
    output.parent.mkdir(exist_ok=True,parents=True)
    output.write_text(json.dumps(record,indent=2)+'\n')
    print('BRIGHTNESS',len(values),'PEAKS',len(peaks),'UNEXPECTED',len(outside),
          '571-576',[round(v,2) for v in values[571:577]])
    if outside: raise RuntimeError('Isolated brightness peaks at '+str([p['frame'] for p in outside]))

if '--levels' in sys.argv:
    brightness(Path(sys.argv[-2]),Path(sys.argv[-1]))
    sys.exit(0)

root=Path(__file__).resolve().parents[1]
work=root/'out/scene2b-work'
preview='--preview' in sys.argv
base=root/'out'
prefix='proof' if preview else 'master'
movie=work/'play.mp4' if preview else base/'film-so-far.mp4'
report={}

def validate(path,count):
    """Check all timestamps and hash every decoded picture for a lossless join comparison."""
    info=json.loads(subprocess.check_output(['ffprobe','-v','error','-show_streams','-show_format','-show_frames',
        '-show_entries','frame=best_effort_timestamp_time:stream=codec_name,pix_fmt,avg_frame_rate,nb_frames,width,height:format=duration','-of','json',path]))
    v=info['streams'][0]
    assert len(info['streams'])==1 and v['codec_name']=='h264' and v['pix_fmt']=='yuv420p'
    assert v['avg_frame_rate']=='30/1' and int(v['nb_frames'])==count
    assert float(info['format']['duration'])==count/30
    if not preview: assert (v['width'],v['height'])==(1920,1080)
    pts=[float(i['best_effort_timestamp_time']) for i in info['frames']]
    assert len(pts)==count and all(abs(stamp-i/30)<.00001 for i,stamp in enumerate(pts))
    report[path.stem]=dict(width=v['width'],height=v['height'],seconds=count/30,decoded=len(pts),
        codec=v['codec_name'],format=v['pix_fmt'],fps=30,bytes=path.stat().st_size)
    hashes=subprocess.check_output(['ffmpeg','-xerror','-v','error','-i',path,'-f','framemd5','-'],text=True)
    return [s.split(',')[-1].strip() for s in hashes.splitlines() if not s.startswith('#')]

combined=validate(movie,630)
assert len(combined)==630
if not preview:
    assert validate(base/'hero.mp4',330)+validate(base/'scene2.mp4',300)==combined
    report['matchesBothParts']=True
cmd=['ffmpeg','-nostdin','-v','error','-y','-xerror','-i',movie]

def contact(select,tile,filename):
    """Write 400 × 225 cells in presentation order, with no interpolation in time."""
    vf="select='"+select+"',scale=400:225:flags=lanczos,tile="+tile+":padding=2:color=0x203042"
    subprocess.run(cmd+['-vf',vf,'-fps_mode','passthrough','-pix_fmt','yuvj444p','-q:v','2',str(work/(prefix+'-'+filename))],check=True)

contact('eq(mod(n,15),0)+eq(mod(n,15),8)','3x4','phone-%02d.jpg')
contact('between(n,324,335)','3x4','seam-%02d.jpg')
raw=subprocess.check_output(cmd+['-vf','scale=160:90:flags=area,format=gray','-pix_fmt','gray','-f','rawvideo','-'])
stride=160*90
frames=[raw[i:i+stride] for i in range(0,len(raw),stride)]
assert len(frames)==630
changes=[sum(abs(x-y) for x,y in zip(prev,nxt))/stride for prev,nxt in zip(frames,frames[1:])]
bright=[sum(p>55 for p in frame) for frame in frames]
assert min(bright)>4, ('Dark frame',bright.index(min(bright)))
report.update(darkest=bright.index(min(bright)),minLitIn160x90=min(bright),
              seamChanges={i:round(changes[i-1],4) for i in range(325,336)},
              duplicatePairs=[i+1 for i,(a,b) in enumerate(zip(combined,combined[1:])) if a==b],
              nearlyStill=[i+1 for i,c in enumerate(changes) if c<.002])
if not preview:
    rows=re.findall(r'^FRAME (\d+) ([\d.]+)s',(root/'out/scene2-work/final.log').read_text()+(work/'final.log').read_text(),flags=re.M)
    times={int(f):float(s) for f,s in rows}
    for name,start,end in [('hero',0,330),('scene2',330,630),('film-so-far',0,630)]:
        actual=[times[i] for i in range(start,end) if i in times]
        if actual:
            report[name].update(timedFrames=len(actual),mean=round(statistics.mean(actual),3),
                                maxTime=max(actual),sumTime=round(sum(actual),2))
    report['overTen']=[i for i,t in times.items() if t>10]
print(json.dumps(report,indent=2))
(work/(prefix+'-check.json')).write_text(json.dumps(report,indent=2)+'\n')

if not preview:
    brightness(movie,work/'flicker/brightness.json')
