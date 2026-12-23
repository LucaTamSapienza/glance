"""Choreography in 30 fps film frames. All curves are sampled analytically."""
from math import copysign

def key(ob,attr,val,f):
    """Key one property with subframe interpolation for Cycles motion samples."""
    setattr(ob,attr,val)
    ob.keyframe_insert(data_path=attr,frame=f)

def pose(ob,f,pos,rot=None,scale=None):
    """Place one rigid object, optionally changing its rotation and size."""
    key(ob,'location',pos,f)
    if rot is not None: key(ob,'rotation_euler',rot,f)
    if scale is not None: key(ob,'scale',scale,f)

def blend(a,b,t):
    """Interpolate matching triples."""
    return tuple(i+(j-i)*t for i,j in zip(a,b))

def animate_wings():
    """Part the archive like a curtain and keep a little kinetic energy at the end."""
    for i,leaf in enumerate(wings):
        home=tuple(leaf.location)
        angles=tuple(leaf.rotation_euler)
        for f in range(0,636,4):
            crowd=ease(46,114,f)*(1-ease(135,193,f))
            drift=(f-285)*.004*(1-ease(116,122,f)+ease(135,169,f))
            kick=sin(pi*ease(210,266,f))
            depth=home[2]+.32*sin(i+drift)*drift+kick*.66
            scale=1-.33*crowd+.028*drift+.051*kick
            opening=ease(330,368,f)
            release=ease(531+i%12,572+i%12,f)
            depth-=10*ease(517+i%10,540+i%10,f) if home[2]>0 else 0
            scale+=.18*opening+3.1*ease(351,388,f)
            pose(leaf,f,(home[0]*scale,home[1]*scale-22*release,depth-6*release),
                 (angles[0]+.18*drift,angles[1]+.3*crowd+.12*kick,angles[2]+.14*drift*cos(i)))

def crash():
    """Pull flying leaves in from behind the lens, landing the first wave in a layered stack."""
    for i in range(61):
        pile=i<24
        a=i*2.39996
        side=1 if cos(a)>0 else -1
        high=1 if sin(a)>0 else -1
        start=37+(i%6)*1.19+i*.97 if pile else 45+(i-24)*1.58
        duration=rng.uniform(12,19) if pile else rng.uniform(14,24)
        w=rng.uniform(3.2,5.25)*(.74 if pile else .82)
        leaf=page('Landing %02d'%i,w,w*1.37,pages[(i*7)%len(pages)],.2 if pile else .54,.13 if pile else .5,i)
        origin=(side*rng.uniform(3.6,6),rng.uniform(-4,4),34.5)
        dest=(cos(a)*(1.3+i*.052),sin(a)*.99,5.58+i*.105) if pile else (
            cos(a)*rng.uniform(6.7,9),sin(a)*rng.uniform(4.5,6.6),rng.uniform(1,6))
        away=(side*rng.uniform(13,20),high*rng.uniform(7,14),rng.uniform(-4,3))
        angle=rng.uniform(-1.32,1.32)
        bank=rng.uniform(-.72,.72)
        drift=rng.uniform(-1.4,1.4)
        for f in range(int(start)-2,187,2):
            p=ease(start,start+duration,min(f,122))
            fly=ease(134+i%9,162+i%16,f)
            hit=sin(pi*p)
            x,y,z=blend(origin,dest,p)
            x+=side*hit*(2.85 if pile else 2.45)
            y+=(drift+high*1.25)*hit
            if not pile:
                x+=side*.45*hit+side*1.65*(1-p)
            bounce=.15*max(0,sin((min(f,122)-start-duration)*.71))*exp(-.26*max(0,min(f,122)-start-duration))
            if p==1: z+=bounce
            pos=blend((x,y,z),away,fly)
            rot=(bank*(1-p)+.82*hit+fly*1.32,side*(1-p)*1.76+fly*side*1.62,
                 angle+drift*(1-p)*1.9+fly*side*1.48)
            pose(leaf,f,pos,rot)
        # Park the page beyond the camera before its entrance.
        for f,hidden in [(0,True),(int(start)-2,False),(187,True)]:
            key(leaf,'hide_render',hidden,f)

def question():
    """Synchronise the physical cursor, its light and the ink mask on the strip."""
    paper=stock('Question','f3ede2','question')
    q=page('Typed strip',6.32,.853,paper,.037,.018,detail=40)
    q.location=(0,0,5)
    nib=pupil.copy()
    nib.name='Insertion point'
    scene.collection.objects.link(nib)
    glowtip=point('Insertion light',(0,0,0),2,.19)
    reveal=paper.node_tree.nodes['Typewriter'].inputs[1]
    for f in range(-1,66):
        # The last word has a slight anticipatory pause, then a firm stop.
        chars=round(len(meta['text'])*(.59*ease(1,21,f)+.41*ease(16,33,f)))
        edge=meta['start']+meta['step']*chars
        key(reveal,'default_value',edge,f)
        x=6.32*(edge-.5)+.058
        pose(nib,f,(x,.004,5.075),None,(.152,.184,.26))
        pose(glowtip,f,(x,-.016,5.19))
        key(glowtip.data,'energy',2.4*(1-ease(43,54,f)),f)
    for ob in [q,nib]:
        key(ob,'hide_render',False,0)
        key(ob,'hide_render',True,82)
    soft=area('Desk lamp',(-1.5,1.22,7.3),(0,0,5),0,3.8,'ffe2bd',.65)
    for f in range(0,62):
        key(soft.data,'energy',(6+95*ease(0,24,f))*(1-ease(43,55,f)),f)

def headlines():
    """Two printed broadsides catch on top of the pile then sling apart."""
    for i,side in enumerate([-1,1]):
        stockline=stock('Letterpress '+str(i),image='line'+str(i),thin=.09)
        w=8.67 if i==0 else 10.77*1280/1440
        leaf=page('Headline '+str(i),w,w*260/(1280 if i else 1440),stockline,.24,.055,2+i,detail=36)
        for f in range(0,167):
            come=ease(54+i*8,73+i*6,f)
            leave=ease(134+i*4,157+i*6,f)
            t=min(f,121)
            z=9.12+i*.44+.15*sin(.055*t+i)
            x=side*(15*(1-come)+.12+16*leave)
            y=-side*(.985+.034*sin(t*.09)+4*(1-come)+4*leave)
            wobble=sin((t-76-7*i)*.36)*exp(-.115*max(0,t-76-7*i))*.065*come
            pose(leaf,f,(x,y,z+1.6*(1-come)-3*leave),
                 (side*(1-come)*.91+wobble+leave*2,side*(1-come)*.72-leave,
                  -.037+side*.018+side*(1-come)*.68+leave*side*1.75))
        key(leaf,'hide_render',True,0)
        key(leaf,'hide_render',False,54)
        key(leaf,'hide_render',True,167)

def unroll():
    """Sweep opposite leading edges through the archive, curling the trailing paper behind."""
    for sign,(ob,final) in zip((1,-1),lids):
        # Keep identical vertex counts for every deformation sample, including the closed eye.
        ob.modifiers.remove(ob.modifiers['Rolled rim'])
        ob.shape_key_add(name='Rest')
        ob.cycles.use_deform_motion=True
        ob.cycles.motion_steps=2
        x,y,z=np.moveaxis(final,-1,0)
        u=(sign*x+3.16)/6.32
        # The front of the upper ribbon travels right, the opposing tip travels left.
        times=list(range(133,216,2))+list(range(227,245))
        for idx,f in enumerate(times):
            q=ease(130 if sign>0 else 135,194 if sign>0 else 199,f)
            rest=1-ease(155,201,f)
            lead=ease(131,194,f+14*(u-.5)-(0 if sign>0 else 5))
            theta=rest*(2.15*np.sin(4.6*u-5*q)+.67)
            x0=x-sign*9.65*(1-q)
            y0=y+(sign*1.11-y)*(1-lead)+sign*rest*(1.55*np.sin(5.4*u-5*q)-.75)
            z0=z+rest*(2.8+1.75*np.cos(5.4*u-5*q))+.3*sin(pi*q)
            dy=y-y.mean(axis=0)
            y0+=dy*(np.cos(theta)-lead)
            z0+=dy*np.sin(theta)
            # A rolling crease catches up to the far tip just after the main arc lands.
            y0+=sign*.15*np.sin(6*u-4*q)*sin(pi*ease(181,215,f))
            blink=ease(227,233,f)*(1-ease(233,242,f))
            y0=(1-blink)*y0+blink*(.15*(x/3.16)**2-.07+sign*.118*(y-y.min(axis=0) if sign>0 else y.max(axis=0)-y))
            z0+=.41*blink
            shape=ob.shape_key_add(name='Bend %d'%f,from_mix=False)
            shape.data.foreach_set('co',np.stack((x0,y0,z0),axis=-1).astype('f').ravel())
            if idx: key(shape,'value',0,times[idx-1])
            key(shape,'value',1,f)
            if idx+1<len(times): key(shape,'value',0,times[idx+1])
        for curve in ob.data.shape_keys.animation_data.action.fcurves:
            for k in curve.keyframe_points: k.interpolation='LINEAR'
        key(ob,'hide_render',True,0)
        key(ob,'hide_render',False,133)

def lock():
    """Let the insert fall and rebound. Carry a travelling reflected light across the paper."""
    tracer=area('Reflection',(-10,1,6),(0,0,0),0,1.8,'7ddcc0',6)
    for f in range(127,302):
        drop=ease(185,211,f)
        ring=max(0,f-210)
        rebound=-.23*sin(.37*ring)*exp(-.11*ring)
        blink=ease(227,233,f)*(1-ease(233,242,f))
        on=ease(208,214,f)
        pulse=sin(pi*ease(208,229,f))
        sweep=ease(234,271,f)
        x=.39*(1-drop)
        y=1.35+6.3*(1-drop)+rebound
        pose(pupil,f,(x,y,.04+2*(1-drop)),(.13*(1-drop),1.3*(1-drop),-.65*(1-drop)),(1-.988*blink**6,1-.996*blink,1))
        pose(glow,f,(x,y,.68))
        key(glow.data,'energy',(66*on+168*pulse)*(1-.88*blink),f)
        key(core.inputs['Emission Strength'],'default_value',.18+.73*on+1.3*pulse,f)
        pose(tracer,f,(-13+26*sweep,1,5.8),(.24,0,.24))
        key(tracer.data,'energy',1200*sin(pi*sweep)**2,f)
    key(core.inputs['Emission Strength'],'default_value',1.18,65)
    for obj in [pupil,word,promise]:
        key(obj,'hide_render',True,0)
        key(obj,'hide_render',False,182 if obj==pupil else 221)
    for obj,begin,end,ystop,zstop in [(word,227,256,-1.98,-.05),(promise,236,266,-3.39,-.07)]:
        for f in range(220,302):
            v=1-ease(begin,end,f)
            pose(obj,f,(0,ystop-5*v,zstop-3*v),(-1.45*v,0,.1*v))

def lens():
    """Use one moving lens from the pool of desk light to the final mark."""
    high=area('Impact window',(-4.3,4.1,17.4),(0,0,9),0,5.6,'fff1dd',3.3)
    broad=area('Impact bounce',(5,-1,15),(0,0,9),0,4.2,'cbe2f9')
    sources=[keylight,rim,fill,pool,edge]
    powers=[ob.data.energy for ob in sources]
    for f in range(-1,330):
        read=ease(0,36,f)
        crash=ease(42,78,f)
        floatback=ease(73,126,f)
        sweep=ease(133,201,f)
        settle=ease(218,273,f)
        hold=ease(254,368,f)
        shock=sin(pi*ease(42,65,f))
        tremor=.074*sin(f*.98)*shock
        x=-1.42*(1-read)+.53*sin(pi*crash)+tremor+.49*sin(pi*sweep)-.098*(hold-.5)*settle
        y=.11*(1-read)+.36*shock+1.42*(sweep-settle)+.05*settle*(hold-.5)
        z=17.7-2.27*read+13.7*crash+2*floatback-12.31*sweep+7.28*settle-.64*hold
        # Keep the lens creeping toward the finished sentence until the first impact.
        z-=.137*ease(32,46,f)*(1-ease(46,53,f))
        roll=.074*(1-read)-.118*shock+.058*sin(pi*floatback)+.136*sin(pi*sweep)+.009*(hold-.5)*settle
        pose(cam,f,(x,y,z),(0,0,roll))
        focus=5.03+4.4*ease(44,68,f)-9.4*ease(134,164,f)
        key(cam.data.dof,'focus_distance',z-focus,f)
        key(cam.data.dof,'aperture_fstop',.18-.05*read+.077*sin(pi*crash),f)
        key(r,'motion_blur_shutter',.36+.44*ease(39,51,f)-.22*ease(115,127,f)-.18*ease(230,260,f),f)
        dim=ease(116,122,f)*(1-ease(135,174,f))
        impact=ease(42,51,f)
        practical=sin(pi*ease(209,228,f))
        impact_key=ease(44,52,f)*(1-.88*dim)*(1-ease(134,157,f))
        key(high.data,'energy',2150*impact_key*(1+.29*shock),f)
        key(broad.data,'energy',495*impact_key,f)
        for j,ob in enumerate(sources):
            strength=(.004+.996*impact)*(1-.91*dim)
            if j<3: strength*=1-.31*sin(pi*ease(141,218,f))+.18*practical
            if j==0: strength*=1+.43*shock
            key(ob.data,'energy',powers[j]*strength,f)
        for mat in pages:
            exposure=.69*ease(42,58,f)*(1-ease(119,178,f))
            key(mat.node_tree.nodes['Falloff'].inputs[0],'default_value',1-exposure,f)

animate_wings()
crash()
question()
headlines()
unroll()
lock()
lens()
