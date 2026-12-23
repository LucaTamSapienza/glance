"""The receipt, editing session, skyline and sign-off share a moving 58 mm lens."""
from mathutils import Matrix

edition=json.loads((TEX/'edition'/'edition.json').read_text())
ref=bpy.data.objects
scene.frame_set(629)
end_eye=Vector(pupil.location)

def cue(f,*marks):
    """Interpolate scalar blocking marks with continuous acceleration."""
    value=marks[0][1]
    for (a,start),(b,end) in zip(marks,marks[1:]):
        if f<=a: break
        value+=(end-start)*ease(a,b,f)
    return value

def span(ob,first,last=1291):
    """Bound a prop's lifetime, including visibility for secondary and shadow rays."""
    key(ob,'hide_render',True,first-1)
    key(ob,'hide_render',False,first)
    key(ob,'hide_render',False,last-1)
    key(ob,'hide_render',True,last)
    return ob

def stock2(name,texture,thin=.092,bump=.21):
    """Keep these textures in an independent print run."""
    return stock(name,image='edition/'+texture,thin=thin,bump=bump)

def cut(name,width,depth=.032,mat=None):
    """Extrude a cutout and set its display name separately from its texture path."""
    ob=lettering('edition/'+name,width,mat or titles,depth)
    ob.name='Cut '+name
    return ob

def dim(ob,start,stop):
    """Turn off a fixture before it is retired."""
    watt=ob.data.energy
    for f in range(start,stop+1):
        key(ob.data,'energy',watt*(1-ease(start,stop,f)),f)

def clear_archive():
    """Toss the results clear and remove the entire retired set from the light paths."""
    keep={cam,background,pupil,glow,keylight,rim,edge,fill,pool,word,*[ob for ob,_ in lids]}
    for ob in list(scene.objects):
        if ob in keep: continue
        if ob in wings:
            key(ob,'hide_render',True,630)
            continue
        key(ob,'hide_render',ob.hide_render,629)
        if ob.type=='LIGHT': dim(ob,630,649)
        if ob.name in ('Found 0','Found 1','Found 2','only'):
            loc=ob.location.copy()
            rot=ob.rotation_euler.copy()
            side={'Found 0':-1,'Found 1':-1,'Found 2':1,'only':0}[ob.name]
            start={'Found 0':637,'Found 1':630,'Found 2':636,'only':630}[ob.name]
            for f in range(630,654):
                t=ease(start,start+15,f)
                offset=Vector(((12.7 if side==1 else 9.7)*side*t,(-7 if side==0 else 10)*t,1.51*t))
                if ob.name=='Found 0': offset.x-=1.4*ease(630,639,f)
                pose(ob,f,loc+offset,(rot.x+.86*t,rot.y+side*.53*t,rot.z+side*.56*t))
            key(ob,'hide_render',False,634)
            key(ob,'hide_render',False,653)
        key(ob,'hide_render',True,654)

@lru_cache(maxsize=None)
def view(f):
    """Chase the unrolling ends, push through to the editor and rise above the stacks."""
    init,angles,_=flight(629)
    q=ease(629,669,f)
    drop=peak(f,639,673,694)
    stamp=peak(f,734,750,762)
    whip=peak(f,792,815,844)
    macro=peak(f,877,911,1010) if f<911 else 1-ease(977,1005,f)
    street=ease(1035,1078,f)
    lift=ease(1070,1157,f)
    home=ease(1170,1229,f)
    wobble=sin(.036*(f-629))*(1-home)
    x=init.x*(1-q)+.88*wobble-1.6*drop+.24*stamp+.56*whip+.07*ease(1211,1290,f)
    y=init.y*(1-q)+(.21*wobble-2.44*drop+.4*whip-.52*macro+(8.35+2.35*lift)*street)*(1-home)
    z=init.z+(25.78-init.z)*q-7.11*drop-1.76*stamp-5.9*whip-9.85*macro-3.1*street*(1-home)+.54*wobble-.35*ease(1215,1291,f)
    pitch=angles.x*(1-q)-.085*street*(1-home)+.029*drop+.041*whip
    yaw=angles.y*(1-q)+.033*wobble-.047*drop+.102*whip
    roll=angles.z*(1-q)-.04*drop+.014*wobble+.072*whip-.063*peak(f,1021,1055,1090)+.012*ease(1200,1290,f)
    return Vector((x,y,z)),Euler((pitch,yaw,roll))

def plane(f,x,y,z):
    """Intersect the chief ray of a composition mark with a world Z plane."""
    pos,rot=view(f)
    ray=rot.to_matrix()@Vector((x/25.778,y/25.778,-1))
    at=pos+ray*((z-pos.z)/ray.z)
    at.z=z
    return at

def mag(f,z):
    """Keep projected lengths proportional while following the lens."""
    return (view(f)[0].z-z)/25.778

def setmark(ob,f,x,y,z,angles=(0,0,0),size=1):
    """Place a rigid prop in world space with its orientation relative to the lens."""
    rot=view(f)[1].to_matrix()@Euler(angles).to_matrix()
    k=mag(f,z)*size
    pose(ob,f,plane(f,x,y,z),rot.to_euler(),(k,k,k))

def rig():
    """Balance the practicals, backlight and key across the matched camera moves."""
    for f in range(630,1291):
        pos,rot=view(f)
        pose(cam,f,pos,rot)
        focus=cue(f,(629,4.2),(651,1),(725,1),(754,2.4),(802,2.4),(838,0),(985,0),
                  (1029,.3),(1076,8.2),(1123,7.3),(1170,8.1),(1190,7.77),(1221,0))
        aperture=cue(f,(629,.31),(650,.38),(717,.37),(765,.31),(860,.39),(903,.16),(980,.16),
                     (1018,.41),(1075,1.33),(1122,2.38),(1141,2.36),(1194,.87),(1216,.22),(1240,.13))
        key(cam.data.dof,'focus_distance',pos.z-focus,f)
        key(cam.data.dof,'aperture_fstop',aperture,f)
        key(r,'motion_blur_shutter',.39+.22*peak(f,782,808,828)-.16*peak(f,883,935,991),f)
        city=ease(1040,1065,f)*(1-ease(1187,1231,f))
        black=1-ease(1275,1289,f)
        level=(1-.93*city)*black
        base=ease(630,659,f)
        for obj,watt in [(keylight,1940),(fill,366),(rim,790),(edge,600)]:
            follow_gaze=1-.69*ease(747,764,f)*(1-ease(785,809,f)) if obj==keylight else 1
            key(obj.data,'energy',watt*(.14+.86*base)*level*follow_gaze,f)
        wall=cue(f,(630,-47),(670,-19),(1027,-19),(1052,-146),(1195,-146),(1235,-8))
        pose(background,f,(0,0,wall),None,(1+city*3,1+city*3,1))
        pose(pool,f,(-1,3+14*city,wall+4+48*city+5*(1-ease(640,682,f))),None)
        key(pool.data,'energy',cue(f,(630,1462),(680,289),(1040,289),(1070,11400),(1180,9700),(1230,212))*black,f)
    blueface=blue.node_tree.nodes.get('Principled BSDF')
    # The reflected sky is brightest over the vanishing point of the central street.
    nd=blue.node_tree.nodes
    wire=blue.node_tree.links.new
    uv=nd.new('ShaderNodeTexCoord')
    radius=nd.new('ShaderNodeVectorMath')
    radius.operation='DISTANCE'
    wire(uv.outputs['UV'],radius.inputs[0])
    radius.inputs[1].default_value=(.5,.51,0)
    skyfade=nd.new('ShaderNodeValToRGB')
    ramp=skyfade.color_ramp
    ramp.interpolation='EASE'
    ramp.elements[0].color=rgb('38627d')
    ramp.elements[1].position=.153
    ramp.elements[1].color=rgb('0b2132')
    wire(radius.outputs['Value'],skyfade.inputs[0])
    wire(skyfade.outputs[0],blueface.inputs['Emission Color'])
    for f,value in [(1034,0),(1064,.51),(1185,.51),(1226,0)]:
        key(blueface.inputs['Emission Strength'],'default_value',value,f)
    scene.world.use_nodes=True
    sky=scene.world.node_tree.nodes.get('Background')
    sky.inputs[0].default_value=(.014,.028,.052,1)
    key(sky.inputs[1],'default_value',1,1275)
    key(sky.inputs[1],'default_value',0,1289)

def horizon():
    """Keep the periphery alive with differently focused leaves beyond the presentation plane."""
    rng=random.Random(3017)
    for i in range(15):
        side=1 if i%2 else -1
        z=rng.uniform(-17,-10)
        x=side*rng.uniform(5.41,8.35)
        y=rng.uniform(-4.18,3.8)
        w=rng.uniform(.8,2.03)
        ob=span(page('Far leaf %d'%i,w,w*1.38,pages[3+i%12],.16,.068,i,9),630,1060)
        for f in range(630,1063):
            time=i+.026*f
            entry=ease(632,666+i,f)
            exit=ease(1020+i,1051,f)
            xx=x+.57*sin(time)+side*7*(1-entry)
            yy=y+.56*cos(.86*time)-13*exit
            # Keep the entire halo around the travelling eye clear.
            if side==1: yy=min(yy,-1.03+.17*sin(time))
            else: yy=min(yy,2.22)
            yy-=.76*peak(f,746,798,828)
            setmark(ob,f,xx,yy,z,(.15*sin(time),.54*cos(time),.19*sin(i+time*.62)))
    for mat in pages:
        for f in range(630,1061):
            key(mat.node_tree.nodes['Falloff'].inputs[0],'default_value',.92+.069*ease(630,656,f),f)

def iris(f):
    """Block the same folded eye through the results, the edit and the night sky."""
    x=cue(f,(629,0),(636,5.51),(642,5.62),(653,4.19),(673,5.91),(703,4.37),(725,4.45),(744,0),(798,0),(822,5.08),(871,5.04),
          (885,12),(998,12),(1016,5.09),(1037,5.09),(1074,0))
    y=cue(f,(629,3.14),(638,3.24),(663,2.37),(673,2.54),(699,2.48),(743,3.19),(756,2.69),(795,2.68),(829,2.22),
          (1020,2.26),(1075,3.04),(1171,3.13),(1194,1.8),(1224,1.42))
    width=cue(f,(629,3.18),(639,2.93),(660,3.21),(721,3.42),(746,1.69),(795,1.74),(836,3.23),
              (1035,3.18),(1078,2.69),(1170,2.83),(1196,5.32),(1224,6.32))
    depth=cue(f,(629,2.55),(671,2.22),(798,2.22),(825,.69),(1045,.69),(1072,3.5),(1175,3.5),(1224,0))
    return x,y,width,depth

def follow():
    """Look from total to total, check the typing and return to the original mark."""
    for sign,(ob,xyz) in zip((1,-1),lids):
        smooth=ob.shape_key_add(name='Relax the creases',from_mix=False)
        flat=xyz.copy()
        delta=lid_relief[sign]
        factor=1+delta/(25.78-xyz[:,:,2])
        flat[:,:,2]-=delta
        flat[:,:,0]*=factor
        flat[:,:,1]=(xyz[:,:,1]+1.42)*factor-1.42
        smooth.data.foreach_set('co',flat.astype('f').ravel())
        key(smooth,'value',0,629)
        key(smooth,'value',1,643)
    moon=area('Moonlight on paper',(-4,14,9),(0,9,2),0,3.6,'fff2de',2.4)
    for f in range(630,1291):
        x,y,width,z=iris(f)
        blink=peak(f,1235,1245,1256)+ease(1275,1286,f)
        black=1-ease(1277,1289,f)
        narrow=1-.12*peak(f,845,855,870)-.12*peak(f,1110,1124,1146)
        dx=cue(f,(630,0),(661,-.71),(715,-.45),(747,-.66),(766,.66),(783,0),(830,-.41),
               (854,-.77),(882,-.13),(1024,-.36),(1061,0),(1104,.36),(1124,-.44),(1176,0))
        dy=cue(f,(629,-.4),(654,-.22),(747,-.23),(848,-.26),(1004,-.14),(1072,-.26),(1183,-.35),(1224,0))
        k=width/6.32*mag(f,z)*(1+.017*ease(1210,1283,f))
        loc=plane(f,x,y,z)
        basis=view(f)[1].to_matrix()
        for sign,(ob,_) in zip((1,-1),lids):
            pose(ob,f,loc+basis@Vector((0,.027*sign*(1-blink)*(1-ease(1180,1224,f)),0)),
                 (basis@Euler((-.17*dy,.28*dx,.075*dx)).to_matrix()).to_euler(),(k,k*narrow,k))
            key(ob.data.shape_keys.key_blocks['Bend 233'],'value',blink,f)
        center=loc+basis@Vector((k*dx,k*(dy-.07),.04))
        pose(pupil,f,center,(basis@Euler((0,.24*dx,.076*dx)).to_matrix()).to_euler(),
             (k*(1-.996*blink**6),k*(1-.998*blink),k))
        pose(glow,f,center+basis@Vector((0,0,.68*k)))
        key(glow.data,'energy',66*k*k*(1-.91*blink)*black,f)
        key(moon.data,'energy',1630*ease(1033,1075,f)*(1-ease(1185,1220,f)),f)
    key(pupil,'hide_render',False,1285)
    key(pupil,'hide_render',True,1286)
    for ob,_ in lids: key(ob,'hide_render',True,1289)

clear_archive()
rig()
horizon()
follow()
module('receipts.py')
module('editor.py')
module('roofs.py')

# Visibility is a cut. Interpolation can expose lettering or a future pane to secondary rays.
for ob in scene.objects:
    action=ob.animation_data and ob.animation_data.action
    if not action: continue
    for curve in action.fcurves:
        if curve.data_path=='hide_render':
            for pt in curve.keyframe_points: pt.interpolation='CONSTANT'
