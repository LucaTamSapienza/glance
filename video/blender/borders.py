"""Reassemble just the top of each affected plate. Run with Blender's bundled Python."""
from pathlib import Path
import numpy as np
import subprocess as sp
import os,json,sys,time

root=Path(__file__).resolve().parents[1]
master=root/'out/film-frames'
work=root/'out/scene2b-work'
raw=work/'before-border'
proof=work/'qa'
raw.mkdir(exist_ok=True)
proof.mkdir(exist_ok=True)
numbers=list(range(142,167))+list(range(172,330))

def read(path):
    """Read unassociated RGB without a display transform."""
    return np.frombuffer(sp.check_output(['magick',str(path),'-depth','8','rgb:-']),dtype=np.uint8).reshape((-1,1920,3))

def write(path,a):
    """Write the full RGB raster losslessly."""
    h,w=a.shape[:2]
    sp.run(['magick','-size',f'{w}x{h}','-depth','8','rgb:-','-define','png:compression-level=2','PNG24:'+str(path)],input=a.tobytes(),check=True)

def merge(n):
    """Quintic feather ending in a pixel-identical copy of the previous plate."""
    name='%04d.png'%n
    before=raw/name
    dest=master/name
    clean=work/'bands'/name
    if not before.exists(): os.link(dest,before)
    old=read(before)
    top=read(clean)
    h=len(top)
    assert h==(512 if n<=166 else 320),(n,h)
    start=h-(128 if n<=166 else 96)
    u=np.linspace(0,1,h-start)[:,None,None]
    a=u**3*(10+u*(6*u-15))
    merged=old.copy()
    merged[:start]=top[:start]
    merged[start:h]=np.rint((1-a)*top[start:h]+a*old[start:h]).astype(np.uint8)
    tmp=proof/('part-'+name)
    write(tmp,merged)
    test=read(tmp)
    assert np.array_equal(test[:start],top[:start])
    assert np.array_equal(test[h:],old[h:])
    assert np.array_equal(test[h-1:h+1],old[h-1:h+1])
    assert np.array_equal(test[start-1:start+1],top[start-1:start+1])
    os.replace(tmp,dest)
    delta=old[:h].astype(np.int16)-top
    # An uncorrected title pixel in the crossfade would have a large warm residual.
    warm=(old[:h,:,0]>165)&(old[:h,:,1]>150)&(old[:h,:,2]>115)
    bright=warm&(np.min(delta,axis=2)>70)
    mask=np.flatnonzero(bright.sum(axis=1)>6)
    if n in [150,156,162,165,172,184,199,210,233,259,310,329]:
        patches=[test[start-44:start+44,745:1175],test[h-44:h+44,745:1175]]
        write(proof/('x2-'+name),np.concatenate(patches,axis=1).repeat(2,0).repeat(2,1))
    return dict(n=n,rows=h,opaque=start,deepestBrightDifference=int(mask[-1]) if len(mask) else -1,
                changedBelow=0,edgeDelta=0,brightResidualPixels=int(bright[start:].sum()))

def proof_grid():
    """Inspect every upper margin and the full seam of representative 2× crops."""
    for k in range(0,330,55):
        frames=[str(master/('%04d.png'%i)) for i in range(k,min(k+55,330))]
        sp.run(['magick','montage',*frames,'-crop','1920x400+0+0','-tile','5x11','-geometry','318x+1+1',
            '-background','#121d28','-quality','96',str(proof/('all-%03d.jpg'%k))],check=True)
    sp.run(['magick','montage',*map(str,sorted(proof.glob('x2-*.png'))),'-tile','1x','-geometry','+0+3',
        '-background','#121d28',str(proof/'seams.png')],check=True)

if __name__=='__main__':
    rows=[]
    for n in numbers:
        path=work/'bands'/('%04d.png'%n)
        while not path.exists():
            if '--wait' not in sys.argv: raise RuntimeError(path)
            time.sleep(.8)
        row=merge(n)
        rows.append(row)
        if row['brightResidualPixels'] or n%20==0: print(row,flush=True)
    (proof/'border-check.json').write_text(json.dumps(rows,indent=2)+'\n')
    print('Composite',len(rows),'frames. Changed pixels below the border',sum(x['changedBelow'] for x in rows),flush=True)
    print('Bright residual candidates',sum(x['brightResidualPixels'] for x in rows),flush=True)
    sp.run([str(root/'blender/part.sh'),'hero'],check=True)
    print('Encoded 330-frame hero',flush=True)
    proof_grid()
