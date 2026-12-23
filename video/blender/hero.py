"""glance, a 1290-frame paper sculpture in Cycles. Run via render.sh."""
import bpy, sys, json, math, time, random, argparse, os, subprocess
import numpy as np
from pathlib import Path
from math import sin, cos, pi, exp, radians, atan2, sqrt
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT / 'out'
WORK = OUT / 'scene2b-work'
WORK.mkdir(parents=True,exist_ok=True)
TEX = OUT / 'hero-work/textures'
meta = json.loads((TEX / 'print.json').read_text())
parser = argparse.ArgumentParser()
parser.add_argument('mode', choices=['look','stills','proof','measure','bands','panels','audit','final'])
parser.add_argument('frames',nargs='*')
parser.add_argument('--samples', type=int, default=13)
parser.add_argument('--percent', type=int, default=100)
args = parser.parse_args(sys.argv[sys.argv.index('--')+1:])
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.frame_start,scene.frame_end = 0,1289
scene.render.fps=30
scene.render.engine='CYCLES'
if args.mode!='audit':
    prefs=bpy.context.preferences.addons['cycles'].preferences
    prefs.compute_device_type='METAL'
    prefs.refresh_devices()
    for dev in prefs.devices:
        dev.use=dev.type=='METAL'
    assert any(dev.use for dev in prefs.devices), 'Metal unavailable'
    print('Device', [d.name for d in prefs.devices if d.use], flush=True)
    cy=scene.cycles
    cy.device='GPU'
else:
    cy=scene.cycles
cy.samples=args.samples
if args.mode!='look':
    # Reserve time for scene sync, OIDN and lossless file output.
    cy.time_limit=6.1
    cy.denoising_use_gpu=True
    cy.denoising_prefilter='FAST'
    cy.denoising_quality='BALANCED'
cy.use_denoising=True
cy.denoiser='OPENIMAGEDENOISE'
cy.denoising_input_passes='RGB_ALBEDO_NORMAL'
cy.max_bounces=3
cy.diffuse_bounces=2
cy.glossy_bounces=1
cy.transparent_max_bounces=3
cy.sample_clamp_indirect=3.0
cy.use_adaptive_sampling=True
cy.adaptive_threshold=.036
cy.adaptive_min_samples=min(args.samples,9)
cy.seed=347
r=scene.render
r.resolution_x,r.resolution_y,r.resolution_percentage=1920,1080,args.percent
r.use_persistent_data=True
r.use_motion_blur=True
r.motion_blur_shutter=.61
r.image_settings.file_format='PNG'
r.image_settings.color_mode='RGB'
r.image_settings.color_depth='8'
r.image_settings.compression=15
scene.view_settings.view_transform='AgX'
scene.view_settings.look='AgX - Medium High Contrast'
scene.world=bpy.data.worlds.new('Midnight')
scene.world.color=(.014,.028,.052)
rng=random.Random(275)

def ease(a,b,t):
    """Saturating quintic ease with a continuous acceleration."""
    u=np.clip((t-a)/(b-a),0,1) if isinstance(t,np.ndarray) else min(1,max(0,(t-a)/(b-a)))
    return u**3*(10+u*(-15+6*u))

def add(name,data):
    """Link an object directly without changing selection."""
    ob=bpy.data.objects.new(name,data)
    scene.collection.objects.link(ob)
    return ob

def load(path):
    """Share file textures across all sheets."""
    return bpy.data.images.load(str(path),check_existing=True)

def pixels(path):
    """Return a bottom-up array of RGBA samples in Blender's own pixel space."""
    im=load(path)
    buf=np.empty(im.size[0]*im.size[1]*4,dtype=np.float32)
    im.pixels.foreach_get(buf)
    return buf.reshape((im.size[1],im.size[0],4))

def rgb(s):
    """Convert palette swatches to linear colour."""
    return tuple(((int(s[i:i+2],16)/255+.055)/1.055)**2.4 for i in [0,2,4])+(1,)

def stock(name,col='f3ede2',image=None,thin=.14,bump=.18):
    """Two-sided cotton rag, with shared fine fibres and a soft transmitted lobe."""
    mat=bpy.data.materials.new(name)
    mat.use_nodes=True
    nd=mat.node_tree.nodes
    wire=mat.node_tree.links.new
    out=nd.get('Material Output')
    face=nd.get('Principled BSDF')
    face.inputs['Base Color'].default_value=rgb(col)
    face.inputs['Roughness'].default_value=.76
    face.inputs['Specular IOR Level'].default_value=.19
    tr=nd.new('ShaderNodeBsdfTranslucent')
    tr.inputs['Color'].default_value=rgb(col)
    mix=nd.new('ShaderNodeMixShader')
    mix.inputs[0].default_value=thin
    wire(face.outputs[0],mix.inputs[1])
    wire(tr.outputs[0],mix.inputs[2])
    wire(mix.outputs[0],out.inputs[0])
    uv=nd.new('ShaderNodeTexCoord')
    if image:
        ink=nd.new('ShaderNodeTexImage')
        ink.image=load(TEX/(image+'.png'))
        ink.extension='EXTEND'
        wire(uv.outputs['UV'],ink.inputs[0])
        source=ink.outputs[0]
        if image.startswith('page'):
            shade=nd.new('ShaderNodeMixRGB')
            shade.name='Falloff'
            shade.blend_type='MULTIPLY'
            shade.inputs[0].default_value=1
            shade.inputs[2].default_value=(.092,.126,.163,1)
            wire(source,shade.inputs[1])
            source=shade.outputs[0]
            face.inputs['Specular IOR Level'].default_value=.05
        if image=='question':
            split=nd.new('ShaderNodeSeparateXYZ')
            wire(uv.outputs['UV'],split.inputs[0])
            mask=nd.new('ShaderNodeMath')
            mask.operation='LESS_THAN'
            mask.name='Typewriter'
            wire(split.outputs[0],mask.inputs[0])
            show=nd.new('ShaderNodeMixRGB')
            show.inputs[1].default_value=rgb('f3ede2')
            wire(mask.outputs[0],show.inputs[0])
            wire(source,show.inputs[2])
            source=show.outputs[0]
        for shader in [tr,face]:
            wire(source,shader.inputs[0])
    fibres=nd.new('ShaderNodeTexImage')
    fibres.image=load(TEX/'pulp.png')
    fibres.image.colorspace_settings.name='Non-Color'
    fibres.projection='BOX'
    fibres.projection_blend=.3
    wire(uv.outputs['Object'],fibres.inputs[0])
    relief=nd.new('ShaderNodeBump')
    relief.inputs['Strength'].default_value=bump
    relief.inputs['Distance'].default_value=.003
    wire(fibres.outputs[0],relief.inputs['Height'])
    wire(relief.outputs[0],face.inputs['Normal'])
    return mat

def grid(name,xyz,mat,thick=.012):
    """Build a UV sheet with real edge walls and continuous normals."""
    ny,nx,_=xyz.shape
    mesh=bpy.data.meshes.new(name)
    faces=[(i,i+1,i+nx+1,i+nx) for j in range(ny-1) for i in range(j*nx,j*nx+nx-1)]
    mesh.from_pydata(xyz.reshape(-1,3).tolist(),[],faces)
    mesh.update()
    uv=mesh.uv_layers.new()
    for loop in mesh.loops:
        j,i=divmod(loop.vertex_index,nx)
        uv.data[loop.index].uv=(i/(nx-1),j/(ny-1))
    mesh.polygons.foreach_set('use_smooth',[True]*len(faces))
    ob=add(name,mesh)
    ob.data.materials.append(mat)
    if thick:
        wall=ob.modifiers.new('Deckle','SOLIDIFY')
        wall.thickness=thick
        wall.offset=-1
    return ob

def page(name,w,h,mat,roll=.1,twist=.03,phase=0,detail=14):
    """Bow each page across the grain with one shallow diagonal crease."""
    u,v=np.meshgrid(np.linspace(-.5,.5,detail+1),np.linspace(-.5,.5,detail+1))
    z=roll*(u*u*3.2+.22*np.sin(6*v+phase+u*3))+twist*u*v*4+.004*w*np.abs(v-.43*u+.15)
    return grid(name,np.stack((w*u,h*v,z),axis=-1),mat)

def bevel(ob,amount,steps):
    """Round exposed edges for a narrow specular catch."""
    mod=ob.modifiers.new('Rolled rim','BEVEL')
    mod.width=amount
    mod.segments=steps
    mod.limit_method='ANGLE'

def outline(mask):
    """Walk directed pixel boundaries, preserving counters and clockwise holes."""
    y,x=np.nonzero(mask)
    edges={}
    for dx,dy,ax,ay,bx,by in [(0,-1,0,0,1,0),(1,0,1,0,1,1),(0,1,1,1,0,1),(-1,0,0,1,0,0)]:
        ys,xs=np.nonzero(mask & ~np.roll(mask,(-dy,-dx),axis=(0,1)))
        for i,j in zip(xs.tolist(),ys.tolist()):
            edges.setdefault((i+ax,j+ay),[]).append((i+bx,j+by))
    while edges:
        start=p=next(iter(edges))
        points=[]
        while True:
            points.append(p)
            nxt=edges[p].pop()
            if not edges[p]: del edges[p]
            p=nxt
            if p==start: break
        if len(points)>14:
            pts=np.array(points,dtype=float)
            yield sum(np.roll(pts,i,0) for i in range(-3,4))[::3]/7

def lettering(name,width,material,depth):
    """Extrude the actual bundled Fraunces outlines, keeping the inside of each letter open."""
    mask=pixels(TEX/(name+'.png'))[:,:,3]>.5
    y,x=np.nonzero(mask)
    center=np.array([(x.min()+x.max())*.5,(y.min()+y.max())*.5])
    curve=bpy.data.curves.new(name,'CURVE')
    curve.dimensions='2D'
    curve.fill_mode='BOTH'
    curve.extrude=depth
    curve.bevel_depth=depth*.065
    curve.bevel_resolution=1
    for pt in outline(mask):
        spline=curve.splines.new('POLY')
        spline.points.add(len(pt)-1)
        vals=np.ones((len(pt),4))
        vals[:,:2]=(pt-center)*width/(x.max()-x.min())
        vals[:,2]=0
        spline.points.foreach_set('co',vals.ravel())
        spline.use_cyclic_u=True
    curve.materials.append(material)
    return add(name,curve)

def area(name,loc,at,power,size,col,side=None):
    """Aim a rectangular photographic softbox at a point in the set."""
    lamp=bpy.data.lights.new(name,'AREA')
    lamp.shape='RECTANGLE'
    lamp.energy=power
    lamp.color=rgb(col)[:3]
    lamp.size=size
    lamp.size_y=side or size
    ob=add(name,lamp)
    ob.location=loc
    ob.rotation_euler=(Vector(at)-Vector(loc)).to_track_quat('-Z','Y').to_euler()
    return ob

def point(name,loc,energy,radius):
    """A practical light emitted from the mint insert."""
    light=bpy.data.lights.new(name,'POINT')
    light.energy=energy
    light.shadow_soft_size=radius
    light.color=rgb('66ffcd')[:3]
    ob=add(name,light)
    ob.location=loc
    return ob

lid_relief={}

def ribbon(sign):
    """Sample both silhouettes from the mark, and route the mesh through the folded tip."""
    raw=subprocess.check_output(['magick',str(ROOT/'public/logo.png'),'-background','black','-alpha','remove','-depth','8','rgb:-'])
    im=np.frombuffer(raw,dtype=np.uint8).reshape((1254,1254,3)).astype(float)
    yy,xx=np.indices(im.shape[:2])
    white=(im[:,:,0]>150)&(im[:,:,0]>.94*im[:,:,1])
    mask=white & (xx>=209) & (xx<=1045) & ((yy>=312)&(yy<610) if sign>0 else (yy>=622)&(yy<=909))
    ix=np.nonzero(mask.any(axis=0))[0]
    upper=mask[:,ix].argmax(axis=0)
    lower=1253-mask[::-1,ix].argmax(axis=0)
    assert 830<=len(ix)<=837 and max(lower-upper)<160, (ix[0],ix[-1],len(ix),max(lower-upper))
    # The lower fold returns towards the left. Reverse the sheet in both axes.
    if sign<0:
        ix,upper,lower=1254-ix[::-1],1254-lower[::-1],1254-upper[::-1]
    v,u=np.meshgrid(np.linspace(0,1,29),np.linspace(0,1,221),indexing='ij')
    # The tuck bends along the S-shaped line between the two intersections.
    seam=(871 if sign>0 else 859)+102*v+13*np.sin(2*pi*v)
    x=np.where(u<=.8,ix[0]+(seam-ix[0])*u/.8,seam+(ix[-1]-seam)*(u-.8)/.2)
    def smooth(a):
        return np.convolve(np.pad(a.astype(float),2,mode='edge'),[1,2,3,2,1],'valid')/9
    y=(1-v)*np.interp(x,ix,smooth(upper))+v*np.interp(x,ix,smooth(lower))
    # Tuck behind the front skin. The projection preserves the source contour at the hero lens.
    dx=x-seam
    curl=.29*np.sin((x-280)*.009)+.16*np.cos(v*pi+.55)
    z=curl+.09*np.exp(-abs(dx)/27)-.31*(1-np.exp(-np.maximum(dx,0)/34))
    # Run the cross-grain depth to zero at both ends. This keeps the lip single in profile.
    end=ease(0,42,np.minimum(x-ix[0],ix[-1]-x))
    crease=np.zeros_like(x)
    for k,j in [(339,.68),(466,-.34),(757,-.65),(928,.53)]:
        d=x-k+54*j*(v-.5)
        crease+=(.017*np.exp(-(d/9)**2)-.009*np.exp(-((d-9)/15)**2))*(.33+.67*v)
    z=z.mean(axis=0)+(z-z.mean(axis=0)+crease)*end
    x=sign*(x-627)*6.32/836*(1-z/25.78)
    y=(610-(y if sign>0 else 1254-y))*6.32/836
    y=(y+1.42)*(1-z/25.78)-1.42
    front=np.stack((x,y,z),axis=-1)[::-1 if sign>0 else 1]
    lid_relief[sign]=(crease*end)[::-1 if sign>0 else 1].copy()
    ob=grid('Upper lid' if sign>0 else 'Lower lid',front,rag,.013)
    ob.data.materials.append(tuck)
    for poly in ob.data.polygons:
        if poly.index%220>=176: poly.material_index=1
    bevel(ob,.008,2)
    return ob,front

def module(name):
    """Execute one set-building module in the shared Blender scene."""
    script=ROOT/'blender'/name
    exec(compile(script.read_text(),str(script),'exec'),globals())

module('brand.py')
rag=fresh_rag(stock('Ivory cotton',thin=.24,bump=.29))
titles=cut_type()
tuck=stock('Fold underside','ddd0b9',thin=.21)
blue=stock('Prussian blue','102639',thin=0,bump=.095)
pages=[stock('Vault %02d'%i,image='page%d'%i) for i in range(meta['pages'])]
background=page('Backing',110,80,blue,0,0,detail=3)
background.location.z=-8
cam=add('Macro',bpy.data.cameras.new('Prime'))
cam.data.lens=58
cam.data.dof.use_dof=True
cam.data.dof.aperture_fstop=.13
cam.data.dof.aperture_blades=9
cam.location=(0,0,25.78)
cam.data.dof.focus_distance=25.8
scene.camera=cam
keylight=area('Window',(-5,6,6),(0,0,0),1940,4.2,'ffedda',2.8)
rim=area('Skylight',(5,2,-1),(0,1,0),790,3.8,'b4daff',.85)
fill=area('Book light',(2,-4,5),(0,-2,0),366,5.3,'dae8ff')
pool=area('Pool',(-1,3,-4),(0,1,-8),212,4,'97c7eb')
lids=[ribbon(s) for s in (1,-1)]
for ob,xyz in lids: ob.location.y=1.42
word=lettering('name',4.68,titles,.047)
word.location=(0,-1.98,-.05)
promise=lettering('promise',6.54,titles,.019)
promise.location=(0,-3.39,-.07)
jade=stock('Mint glass','24b98d',thin=.04,bump=.035)
core=jade.node_tree.nodes.get('Principled BSDF')
core.inputs['Emission Color'].default_value=rgb('08f6bc')
core.inputs['Emission Strength'].default_value=.91
core.inputs['Roughness'].default_value=.27
brand_insert(jade)
bpy.ops.mesh.primitive_cube_add(size=1)
pupil=bpy.context.object
pupil.name='Cursor'
pupil.dimensions=(.657,1.45,.235)
bpy.ops.object.transform_apply(location=False,rotation=False,scale=True)
pupil.data.materials.append(jade)
bevel(pupil,.109,8)
pupil.location=(0,1.35,.04)
glow=point('Light inside the eye',(0,1.35,.68),43,.54)
edge=area('Page edge',(8,-3,.4),(6,-3,-4),600,3,'b3cde5',.43)
# Separate layers of paper in the wings provide depth cues all the way to the lens.
wings=[]
for i in range(56):
    a=2*pi*(i+.22*rng.random())/56
    z=rng.uniform(-6.6,-2.5) if i%4 else rng.uniform(2,8)
    perspective=1-z/25.78
    w=rng.uniform(2.4,4.7)*perspective
    obj=page('Leaf %02d'%i,w,w*1.371,pages[i%len(pages)],rng.uniform(.32,.89),rng.uniform(-.48,.48),i)
    x=(rng.uniform(7.5,10.7)*cos(a))*perspective
    y=(rng.uniform(5.05,7.8)*sin(a))*perspective
    if abs(x)<4.1*perspective: y+=math.copysign(1.7*perspective,y)
    obj.location=(x,y,z)
    obj.rotation_euler=(rng.uniform(-1.28,1.28),rng.uniform(-1.15,1.15),a+1.23+rng.uniform(-.75,.75))
    wings.append(obj)

indices=[]
for spec in args.frames or (['285'] if args.mode=='look' else ['0:630']):
    indices.extend(range(*map(int,spec.split(':'))) if ':' in spec else [int(spec)])
if args.mode!='look':
    module('motion.py')
    if max(indices)>=330:
        module('find.py')
    if max(indices)>=630:
        module('second.py')


def render(frame,folder,pending):
    """Write atomically so an interrupted frame can never pass the resume check."""
    target=folder/('%04d.png'%frame)
    if args.mode=='panels':
        target=folder/('%.1f.png'%(frame/30))
    if pending and pending[-1]==target:
        publish(pending)
        pending=None
    if target.exists() and args.mode in ('final','bands'): return pending
    if args.mode=='bands':
        assert 142<=frame<=166 or 172<=frame<=329
        assert not any(bpy.data.objects.get(n) for n in ('get','matters','only','ask'))
        rows=512 if frame<=166 else 320
        r.use_border=True
        r.use_crop_to_border=True
        r.border_min_x=0
        r.border_max_x=1
        r.border_min_y=(1080-rows+.1)/1080
        r.border_max_y=1
        print('BORDER',frame,rows,cy.seed,cy.samples,flush=True)
    start=time.monotonic()
    if args.mode in ('stills','panels','measure','final') and frame>=330:
        cy.time_limit=4.4
    scene.frame_set(frame)
    r.filepath=str(target.with_suffix('.partial.png'))
    bpy.ops.render.render(write_still=True)
    publish(pending)
    if args.mode=='proof':
        os.replace(r.filepath,target)
    else:
        pending=grade(r.filepath,target)
        if args.mode!='final':
            publish(pending)
            pending=None
    print('FRAME %04d %.3fs'%(frame,time.monotonic()-start),flush=True)
    return pending

lut=output_transform() if args.mode not in ('proof','audit') else None
folder=OUT/'film-frames' if args.mode=='final' else WORK/args.mode
if args.mode=='panels': folder=OUT/'stills2'
if args.mode!='audit':
    folder.mkdir(parents=True,exist_ok=True)
    pending=None
    for idx in indices:
        pending=render(idx,folder,pending)
    publish(pending)
