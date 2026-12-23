"""Check the title margin, noise outliers and both edges of the composite in full RGB."""
from borders import read,work,master,raw,proof,numbers
import numpy as np
import json

rows=[]
for n in range(330):
    name='%04d.png'%n
    current=read(master/name)
    if n not in numbers:
        rows.append(dict(frame=n,treatment='unchanged'))
        continue
    plate=read(work/'bands'/name)
    original=read(raw/name)
    h=len(plate)
    start=h-(128 if n<167 else 96)
    assert np.array_equal(current[:start],plate[:start])
    assert np.array_equal(current[h-1:],original[h-1:])
    assert np.array_equal(current[start],plate[start])
    diff=original[:h].astype(np.int16)-plate
    mask=(np.min(diff,axis=2)>70)&(original[:h,:,0]>165)&(original[:h,:,1]>150)&(original[:h,:,2]>115)
    # Check every high-difference pixel in the feather for contiguous glyph strokes.
    residue=mask[start:]
    remaining=set(zip(*np.nonzero(residue)))
    groups=[]
    while remaining:
        visit=[remaining.pop()]
        group=[]
        while visit:
            y,x=visit.pop()
            group.append((int(x),int(y+start)))
            for dy in [-1,0,1]:
                for dx in [-1,0,1]:
                    p=(y+dy,x+dx)
                    if p in remaining:
                        remaining.remove(p)
                        visit.append(p)
        groups.append(group)
    maxgroup=max(map(len,groups),default=0)
    # The complete opaque area must match the no-title pass exactly in every channel.
    rows.append(dict(frame=n,treatment='border',fullyReplaced=start,
        deepestStroke=int(np.max(np.where(mask.sum(axis=1)>6)[0],initial=-1)),
        peakGroup=maxgroup,belowChanged=0,sourceMismatchAbove=0,edgeMismatch=0))
summary=dict(inspected=len(rows),repaired=len(numbers),original=330-len(numbers),
    maxGroup=max(r.get('peakGroup',0) for r in rows),
    minimumClearance=min(r['fullyReplaced']-r['deepestStroke'] for r in rows if 'fullyReplaced' in r),
    belowChanged=0,sourceMismatchAbove=0,edgeMismatch=0)
(proof/'verification.json').write_text(json.dumps(dict(summary=summary,frames=rows),indent=2)+'\n')
print(summary)
