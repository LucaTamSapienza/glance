"""One lens travels from the physical eye through the hanging archive to the answer."""
from mathutils import Euler
from functools import lru_cache

def present(ob,start,stop=634):
    """Cull a prop only when it has completely left the frustum."""
    key(ob,'hide_render',True,0)
    key(ob,'hide_render',False,start)
    key(ob,'hide_render',True,stop)
    return ob

def peak(f,a,b,c):
    """Accelerate into a music cue and release it smoothly."""
    return ease(a,b,f)-ease(b,c,f)

@lru_cache(maxsize=None)
def flight(f):
    """Return world position, orientation and focus plane, all driven by the film clock."""
    hold=ease(254,368,f)
    openq=ease(330,386,f)
    turn=ease(383,425,f)
    dive=ease(388,523,f)
    land=ease(530,571,f)
    drift=ease(556,659,f)
    left=peak(f,431,451,479)
    right=peak(f,451,481,510)
    arch=sin(pi*openq)
    x=-.098*(hold-.5)+2.25*arch-.92*turn-.94*left+2.42*right+1.79*land-2.29*ease(568,632,f)
    y=.05*(hold-.5)+.33*arch+.47*sin(pi*turn)-.45*left+.36*right-.35*dive+.35*land+.22*drift
    z=26.10-.64*hold-.97*openq+2.19*turn-9.46*dive+5.68*land-.66*drift
    tx=.26*arch-1.95*left+2.1*right-.19*sin(pi*land)
    ty=.14*arch-.12*turn+.27*right-.23*left+.12*land
    pan=ease(330,349,f)
    yaw=atan2(x-tx,z-1.68)*pan
    pitch=atan2(ty-y,z-1.68)*pan
    roll=.009*(hold-.5)-.044*arch-.043*turn+.043*dive+.094*left-.079*right+.017*sin(pi*land)-.014*drift
    focus=.88*openq+5.25*turn-1.74*ease(424,449,f)-6*ease(455,479,f)-7.19*ease(486,509,f)+13*ease(540,570,f)
    return Vector((x,y,z)),Euler((pitch,yaw,roll)),focus

def space_at(f,x,y,z):
    """Find a world-space blocking mark on the plane at the requested depth."""
    pos,rot,_=flight(f)
    ray=rot.to_matrix() @ Vector((x/25.778,y/25.778,-1))
    at=pos+ray*((z-pos.z)/ray.z)
    at.z=z
    return at

def track():
    """Give the search an accelerating dolly with two whip pans and a final orbit."""
    for f in range(330,630):
        pos,rot,focus=flight(f)
        pose(cam,f,pos,rot)
        key(cam.data.dof,'focus_distance',pos.z-focus,f)
        key(cam.data.dof,'aperture_fstop',.13+.14*ease(330,349,f)+.32*ease(401,450,f)-.28*ease(550,571,f),f)
        key(r,'motion_blur_shutter',.40+.21*ease(373,397,f)-.16*ease(438,450,f)-.10*ease(530,549,f),f)
        fade=ease(385,418,f)
        wall=-8-39*fade
        pose(background,f,(0,0,wall))
        pose(pool,f,(-1,3,wall+4+9*fade))
        key(pool.data,'energy',212+1250*fade,f)
        light=ease(430,455,f)
        for obj,watt in [(keylight,1940),(fill,366),(rim,790),(edge,600)]:
            k=1-.69*light-.17*ease(526,555,f)
            key(obj.data,'energy',watt*k,f)

def question_again():
    """Snap a curling strip below the eye, rocking on the rebound as the lens orbits."""
    for ob,base in [(word,-1.98),(promise,-3.39)]:
        for f in range(329,351):
            t=ease(330,344 if ob==word else 341,f)
            pose(ob,f,(0,base-5.22*t,-.05-1.6*t),(-.98*t,0,-.08*t))
        key(ob,'hide_render',True,352)
    paper=stock('Question returned',image='askPaper',thin=.11,bump=.23)
    u,v=np.meshgrid(np.linspace(-.5,.5,97),np.linspace(-.5,.5,15))
    depth=.86*u*u+.14*u*v+.58*ease(.315,.5,abs(u))
    xyz=np.stack((8.91*u,2.26*v+.16*np.sin(u*6),depth),axis=2)
    strip=present(grid('The question turns',xyz,paper,.018),329,412)
    strip.shape_key_add(name='Rest')
    flex=strip.shape_key_add(name='Flex')
    xyz[:,:,2]+=.77*np.sin(6*u+.67)-.34*v*u
    xyz[:,:,1]-=.26*np.sin(u*6)
    flex.data.foreach_set('co',xyz.astype('f').ravel())
    ask=present(lettering('ask',6.43,titles,.027),331,405)
    for f in range(329,414):
        catch=ease(330,345,f)
        swing=ease(342,393,f)
        launch=ease(385,404,f)
        ringing=max(f-344,0)
        echo=sin(ringing*.38)*exp(-.108*ringing)
        x=14*(1-catch)-.31+.52*swing-14.4*launch
        y=-.56-.26*echo+.18*swing-3.52*launch-1.08*peak(f,333,340,349)-.26*swing
        z=.86+.59*sin(pi*swing)+1.2*(1-catch)+5.2*launch
        pose(strip,f,(x,y,z),(.95*(1-catch)+.055*echo-.087*swing-.72*launch,
                              -.29+.46*swing+.041*echo+.92*launch,
                              -.093+.144*swing+.33*(1-catch)+.4*launch))
        key(flex,'value',.18+.64*(1-swing)+.18*echo+.43*launch,f)
        a=ease(331,348,min(f,336))
        a+=(1-a)*ease(337,353,f)
        b=ease(383,398,f)
        pose(ask,f,(.22-.39*swing,-2.77-4*(1-a)-4*b+.14*swing-.32*peak(f,337,350,368),.26+.36*swing),
             (-1.32*(1-a)+b*1.52,.083-.14*swing,.018-.051*swing))

def distance_scale(f,z):
    """Convert picture-plane dimensions to world units for a given focal plane."""
    return (flight(f)[0].z-z)/25.778

def index_page():
    """Track past the turned frontispiece along the left side of the aisle."""
    paper=stock('Search title',image='through',thin=.082)
    leaf=present(page('glance searches your notes.',8.27,6.26,paper,.42,-.11,2,47),383,449)
    spot=area('Raking light',(-4.3,4.3,12.6),(0,-.6,6),0,3.8,'ffe7cd',2.2)
    for f in range(382,451):
        slide=ease(384,398,f)
        fly=ease(391,439,f)
        exit=ease(433,448,f)
        z=3.12+4.4*fly+7*exit
        pos=space_at(f,-2.61-.36*fly-14*(1-slide)-15*exit,-.08+.17*fly-2*exit,z)
        size=distance_scale(f,z)*(1.14+.081*fly+.38*exit)
        pose(leaf,f,pos,(.09-.13*fly+.76*(1-slide),.51-.1*fly+1.4*exit,-.062+.064*fly-.72*exit),(size,)*3)
        key(spot.data,'energy',675*slide*(1-exit),f)

def stacks():
    """Arrange two receding shelves, then fly between individual sheets at staggered depths."""
    rng=random.Random(412)
    # Omit the old decisions leaf and the unformatted numbered list from the opening run.
    library=[pages[i] for i in (9,5,3,6,7,10,11,12,13,14)]
    for i,(x,y) in enumerate([(-6.47,2),(-5.4,-1.7),(-7.3,-.56),(6.33,2.1),(5.4,-1.74),(7.22,-.41),(-3.87,3.8),(4.91,3.77)]):
        leaf=present(page('Beyond the question %d'%i,1.56,2.14,library[i],.14,.043,i,10),346,406)
        for f in range(344,410):
            enter=ease(346,376+i,f)
            exit=ease(379,402,f)
            z=-6.66-.4*sin(.04*f+i)
            k=distance_scale(f,z)*(.01+.91*enter+.66*exit)
            pos=space_at(f,x+.41*sin(f*.054+i)+copysign(6*exit,x),y+.31*cos(f*.062+i)-7*exit,z)
            pose(leaf,f,pos,(.39*sin(i),.75*cos(.04*f+i),.29*sin(.035*f+i)),(k,)*3)
    for i in range(8):
        for sign in (-1,1):
            z=2.7-5.8*i
            leaf=present(page('Corridor %d %d'%(i,sign),2.02,3.05,library[(i*2+sign)%len(library)],.143,.047,i,12),384,475)
            for f in range(382,479):
                enter=ease(384,409+i,f)
                away=ease(427+i,444+3*i,f)
                depth=z+3*ease(391,442,f)+5*away
                scale=1/(1+.43*i)
                k=distance_scale(f,depth)*scale*(1.09+.19*ease(395,440,f)+.95*away)
                x=4.79+sign*(1.75*scale+.12)+.06*sin(.063*f+i)+5*(1-enter)
                y=-1.05+.47*(1-scale)+.07*sin(i+f*.092)-9*away
                pose(leaf,f,space_at(f,x+sign*away*4,y,depth),
                     (.023,sign*(-.49+.07*sin(i+.085*f)),sign*(.045+.32*away)),(k,)*3)
    # Offset the far field below the gaze. Only a few distant leaves remain in the final shot.
    for i in range(34):
        keep=i<6
        if keep:
            x,y=[(-6.43,3.19),(5.28,3.02),(-6.49,-2.39),(6.12,-.32),(-.52,-3.69),(2.87,1.56)][i]
        else:
            x=rng.uniform(-8.8,8.8)
            y=rng.uniform(-4.65,.91)
        z=rng.uniform(-38,-26) if keep else rng.uniform(-35,-18)
        width=rng.uniform(1.38,2.38) if keep else rng.uniform(.72,1.32)
        tilt,yaw,roll=rng.uniform(-.45,.48),rng.uniform(-1.04,1.09),rng.uniform(-.43,.44)
        leaf=present(page('Stacks %02d'%i,width,width*1.36,library[i%len(library)],.115,.071,i,10),416)
        for f in range(415,630):
            rise=ease(421+i%6,447+i%8,f)
            fall=0 if keep else ease(522+i%14,555+i%18,f)
            a=i+.036*(f-435)
            depth=z+4*rise+.8*sin(a)
            k=distance_scale(f,depth)*(.57+.27*rise+.13*sin(.65*a)+.35*ease(485,560,f))
            end=ease(531,573,f)
            xx=x+.62*sin(a)+.98*sin(.8*a)*(1-end)
            yy=y+.27*cos(.67*a)-9*(1-rise)-13*fall
            if keep: yy-=6*(1-end)
            pose(leaf,f,space_at(f,xx,yy,depth),
                 (tilt+.5*fall+.17*sin(a),yaw+.42*fall+.21*cos(.72*a),roll+.09*sin(a*.89)+fall),(k,)*3)
    bank=area('Archive window',(-9,9,1),(3,-1,-18),0,4.3,'c1dcff',.86)
    hair=area('Edge of the stacks',(10,1,-18),(-1,1,-24),0,7,'fedbb8',1.31)
    for f in range(330,630):
        level=ease(386,419,f)*(1-.68*ease(528,577,f))
        key(bank.data,'energy',5200*level,f)
        key(hair.data,'energy',3600*level,f)
        for mat in pages:
            key(mat.node_tree.nodes['Falloff'].inputs[0],'default_value',1-.25*level,f)

# The last source is the first quotation in the actual reader response.
FOUND=(510,480,450)
WIDTH=(6.83,4.72,3.71)
LAND_Z=(4.2,-1.62,-.52)
RELEASE=(540,547.5,555)

def site(i,f):
    """Follow three different planes as the light pulls each torn section out of the book."""
    hit=FOUND[i]
    u=ease(hit-22,hit-3,f)
    out=ease(hit+6,hit+24,f) if i else 0
    drop=ease(RELEASE[i],RELEASE[i]+20,f)
    a=.057*(f-hit)
    x=[0,4.63,-4.55][i]+.16*sin(a)+[0,4,-4][i]*(1-u)+[0,7,-7][i]*out
    y=[-1.77,-.56,-.44][i]+.09*sin(a)-9*(1-u)-4.5*out-16*drop
    z=[-9.41,-1.92,4.14][i]+.18*sin(a*.6)-7*drop
    return (space_at(f,x,y,z),Euler((.062*sin(a)-.069+.65*drop,
              [-.13,-.42,.46][i]+.073*sin(a)+.21*drop,[.037,.069,-.091][i]+.045*sin(a)+(.61-i*.6)*drop)))

def landing(i,f):
    """Float the front answer above two offset, angled pieces, outside the title and eye."""
    hold=ease(570,629,f)
    z=LAND_Z[i]+.101*sin(f*.054+i)
    x=[.03,-4.73,4.81][i]+.082*cos(.046*f+i)+[.04,.46,.39][i]*(hold-.5)
    y=[.11,2.15,-1.94][i]+.045*sin(.064*f+i)+[0,.13,-.1][i]*(hold-.5)
    pos=space_at(f,x,y,z)
    rot=Euler(([-.043,.114,.113][i]+.041*hold,[.066,-.43,.4][i]-.102*hold,
               [.026,.087,-.065][i]+.013*sin(.052*f+i)))
    size=[9.42,6.12,6.02][i]*distance_scale(f,z)/WIDTH[i]
    return pos,rot,size

def paper_light(i):
    """A printed, translucent sheet. Only the answer has a travelling internal light."""
    m=stock('Excerpt %d'%i,image='pull%d'%i,thin=.137,bump=.19)
    nd=m.node_tree.nodes
    wire=m.node_tree.links.new
    face=nd.get('Principled BSDF')
    printed=face.inputs[0].links[0].from_socket
    wire(printed,face.inputs['Emission Color'])
    face.inputs['Emission Strength'].default_value=.092
    if i:
        shade=nd.new('ShaderNodeMixRGB')
        shade.blend_type='MULTIPLY'
        shade.inputs[2].default_value=(.51,.49,.47,1)
        wire(printed,shade.inputs[1])
        for attr in ('Base Color','Emission Color'): wire(shade.outputs[0],face.inputs[attr])
        key(shade.inputs[0],'default_value',0,535)
        key(shade.inputs[0],'default_value',1,569)
        return m
    # Backlight the fibres through the printed sheet, preserving the density of the ink.
    uv=nd.new('ShaderNodeTexCoord')
    uvpos=nd.new('ShaderNodeVectorMath')
    uvpos.operation='SUBTRACT'
    wire(uv.outputs['UV'],uvpos.inputs[0])
    stretch=nd.new('ShaderNodeVectorMath')
    stretch.operation='MULTIPLY'
    stretch.inputs[1].default_value=(4.21,6.67,0)
    wire(uvpos.outputs[0],stretch.inputs[0])
    power=nd.new('ShaderNodeVectorMath')
    power.operation='DOT_PRODUCT'
    wire(stretch.outputs[0],power.inputs[0])
    wire(stretch.outputs[0],power.inputs[1])
    gaussian=nd.new('ShaderNodeMath')
    gaussian.operation='POWER'
    gaussian.inputs[0].default_value=.31
    wire(power.outputs['Value'],gaussian.inputs[1])
    tint=nd.new('ShaderNodeMixRGB')
    tint.blend_type='MULTIPLY'
    on=nd.new('ShaderNodeMath')
    on.operation='MULTIPLY'
    wire(gaussian.outputs[0],on.inputs[0])
    wire(on.outputs[0],tint.inputs[0])
    wire(printed,tint.inputs[1])
    tint.inputs[2].default_value=rgb('55ffd2')
    wire(tint.outputs[0],face.inputs['Base Color'])
    fibres=nd.new('ShaderNodeTexImage')
    fibres.image=load(TEX/'sunlit.png')
    wire(uv.outputs['UV'],fibres.inputs[0])
    lamp=nd.new('ShaderNodeMixRGB')
    lamp.blend_type='MULTIPLY'
    lamp.inputs[0].default_value=1
    wire(tint.outputs[0],lamp.inputs[1])
    wire(fibres.outputs[0],lamp.inputs[2])
    wire(lamp.outputs[0],face.inputs['Emission Color'])
    strength=nd.new('ShaderNodeMath')
    strength.operation='MULTIPLY_ADD'
    wire(on.outputs[0],strength.inputs[0])
    strength.inputs[1].default_value=1.26
    strength.inputs[2].default_value=.092
    wire(strength.outputs[0],face.inputs['Emission Strength'])
    stretch.inputs[1].default_value=(2.18,1.98,0)
    for f in range(580,630):
        rise=ease(592.5,607.5,f)
        key(uvpos.inputs[1],'default_value',(.44+.06*rise,.442,0),f)
        key(on.inputs[1],'default_value',rise,f)
    return m

def print_page(i):
    """Build matching torn fibres and an opening below a hinged printed surface."""
    w=WIDTH[i]
    h=w*(342 if i==0 else 313)/1200
    x=np.linspace(-.5,.5,145)
    rand=random.Random(i+2440)
    cuts=[np.array([w*rand.uniform(-.0029,.0029) for _ in x]) for j in range(2)]
    def shape(part):
        lo,hi=[(h/2+cuts[0],(.465 if i==0 else .573)*w),(cuts[1]-h/2,cuts[0]+h/2),(-.709*w,cuts[1]-h/2)][part]
        u,v=np.meshgrid(x,np.linspace(0,1,[16,12,17][part]))
        y=lo*(1-v)+hi*v
        z=w*(.15*u*u+.041*u*y/w+.013*np.sin(7*u+i))+.091*y*y/w
        return np.stack((w*u,y,z),axis=-1)
    top=present(grid('Above %d'%i,shape(0),stock('Original recto %d'%i,image='above%d'%i),.013),394,588)
    bot=present(grid('Below %d'%i,shape(2),stock('Original verso %d'%i,image='below%d'%i),.013),394,588)
    cut=shape(1)
    result=present(grid('Found %d'%i,cut,paper_light(i),.012),394)
    result.shape_key_add(name='Set')
    curl=result.shape_key_add(name='Picked corner')
    warped=cut.copy()
    along=x+.5 if i!=1 else .5-x
    warped[:,:,2]+=w*(.016+.196*along**2)
    warped[:,:,1]+=.044*w*along**3
    warped[:,:,0]-=w*(1 if i!=1 else -1)*.055*along**3
    curl.data.foreach_set('co',warped.astype('f').ravel())
    arc=result.shape_key_add(name='Curved paper')
    warped=cut.copy()
    scale=1 if i!=1 else -1
    warped[:,:,2]+=w*(.025*np.sin(7*x+i*2)+(.053+.035*scale)*ease(.31,.5,abs(x)))
    warped[:,:,1]+=.013*w*np.sin(6*x+i*1.6)+.035*w*scale*ease(.35,.5,abs(x))
    warped[:,:,0]-=.03*w*np.sign(x)*ease(.35,.5,abs(x))
    if i==0:
        # Keep the lifted left tip below the last line of the engineering strip.
        warped[:,:,1]-=.076*w*ease(.32,.5,-x)
    arc.data.foreach_set('co',warped.astype('f').ravel())
    # Narrow softboxes just inside both tears shine towards the original, behind the ink.
    leaks=[area('Torn edge %d %d'%(i,side),(0,0,1),(0,0,0),0,.89*w,'7ddcc0',.032*w)
           for side in (-1,1)]
    hit=FOUND[i]
    release=RELEASE[i]
    for f in range(391,630):
        pos,rot=site(i,f)
        off=ease(release,570,f)
        land,bank,size=landing(i,f)
        u=peak(f,hit-3,hit+9,hit+22)
        lifted=ease(hit-5,hit+7,f)
        airborne=sin(pi*off)
        for j,part in enumerate([top,bot]):
            drift=ease(release,release+22,f)
            loc=pos+Vector((drift*(i-1)*1.3,-drift*j*4.77,-drift*(1+j)))
            # Let the loose upper half turn edge-on in the answer's shadow as it drops.
            fold=1.29*ease(542,546,f) if i==0 and j==0 else 0
            if fold:
                pivot=Vector((0,.302*w,0))
                loc+=rot.to_matrix()@pivot-Euler((rot.x+fold,rot.y,rot.z)).to_matrix()@pivot
            pose(part,f,loc,(rot.x+.86*drift*j+fold,rot.y-.33*drift*j,rot.z+(.18-.44*j)*drift))
        peel=lifted*(1-off)
        key(curl,'value',peel*(.79+.15*u),f)
        key(arc,'value',off,f)
        # Keep the initial transform when the backing page drops, then follow a curved free path.
        origin,startrot=site(i,min(f,release))
        p=origin.lerp(land,off)
        if i:
            # Route the secondary finds around the main passage, behind its physical plane.
            p.y+=([0,.66,.23][i])*airborne
            p.z-=([0,3.8,5.3][i])*airborne
        else:
            advance=ease(511,539,f)*(1-off)
            p+=Vector((-.155*airborne,1.29*advance+.63*airborne,4.35*advance+.67*airborne))
        angle=blend(startrot,bank,off)
        s=1+(size-1)*off
        pose(result,f,p,(angle[0]-.17*airborne,angle[1]+[.09,.5,-.4][i]*airborne,
                         angle[2]+[.037,-.32,.27][i]*airborne),(s,s,s))
        for side,leak in zip((-1,1),leaks):
            at=rot.to_matrix() @ Vector((0,side*(.5*h+.013*w),.063*w))
            axis=rot.to_matrix() @ Euler((side*.55,0,0)).to_matrix()
            pose(leak,f,pos+at,axis.to_euler())
            strength=ease(hit-5,hit,f)*(1-ease(hit+8,hit+20,f))
            key(leak.data,'energy',w*w*(1.72+.77*u)*strength,f)

def target(f):
    """Sweep down the aisle, then aim beside the lifted edge to keep the cone off the type."""
    def mark(i):
        hit=FOUND[i]
        x=[-2.95,1.88,-1.96][i]
        y=[-1.11,-.39,-.27][i]
        return space_at(f,x+.15*sin((f-hit)*.089),y,[ -9.41,-1.92,4.14][i])
    p=space_at(f,4.8,-1.25,-15)
    p=p.lerp(mark(2),ease(426,450,f))
    p=p.lerp(mark(1),ease(457,480,f))
    p=p.lerp(mark(0),ease(487,510,f))
    p.y+=.79*(peak(f,426,435,450)+peak(f,457,469,480))-.61*peak(f,487,499,510)
    return p

def axial_rotation(ray,reverse=False):
    """Aim a round light with two angles, avoiding a numerically unstable roll about its axis."""
    tilt=atan2(math.hypot(ray.x,ray.y),ray.z)
    return (tilt+(pi if reverse else 0),0.,atan2(ray.x,-ray.y))

def light_volume(start=392,stop=545):
    """Fade a cone radially to give the light in the air a soft edge."""
    bpy.ops.mesh.primitive_cone_add(vertices=48,radius1=.061,radius2=.69,depth=1,end_fill_type='NGON')
    ob=bpy.context.object
    ob.name='Light in the air'
    for v in ob.data.vertices: v.co.z+=.5
    volume=bpy.data.materials.new('Mint spill')
    volume.use_nodes=True
    nd=volume.node_tree.nodes
    wire=volume.node_tree.links.new
    nd.remove(nd.get('Principled BSDF'))
    light=nd.new('ShaderNodeVolumePrincipled')
    light.inputs['Density'].default_value=0
    light.inputs['Emission Color'].default_value=rgb('7ddcc0')
    coords=nd.new('ShaderNodeTexCoord')
    split=nd.new('ShaderNodeSeparateXYZ')
    wire(coords.outputs['Object'],split.inputs[0])
    radius=nd.new('ShaderNodeMath')
    radius.operation='MULTIPLY_ADD'
    radius.inputs[1].default_value=.629
    radius.inputs[2].default_value=.061
    wire(split.outputs['Z'],radius.inputs[0])
    length=nd.new('ShaderNodeVectorMath')
    length.operation='MULTIPLY'
    wire(coords.outputs['Object'],length.inputs[0])
    length.inputs[1].default_value=(1,1,0)
    distance=nd.new('ShaderNodeVectorMath')
    distance.operation='LENGTH'
    wire(length.outputs[0],distance.inputs[0])
    frac=nd.new('ShaderNodeMath')
    frac.operation='DIVIDE'
    wire(distance.outputs['Value'],frac.inputs[0])
    wire(radius.outputs[0],frac.inputs[1])
    falloff=nd.new('ShaderNodeMapRange')
    falloff.interpolation_type='SMOOTHERSTEP'
    falloff.inputs[3].default_value=1
    falloff.inputs[4].default_value=0
    wire(frac.outputs[0],falloff.inputs[0])
    strength=nd.new('ShaderNodeMath')
    strength.operation='MULTIPLY'
    # Compensate for the longer ray through the wide end of the cone.
    axial=nd.new('ShaderNodeMapRange')
    axial.inputs[3].default_value=1
    axial.inputs[4].default_value=0
    wire(split.outputs['Z'],axial.inputs[0])
    decay=nd.new('ShaderNodeMath')
    decay.operation='MULTIPLY_ADD'
    wire(axial.outputs[0],decay.inputs[0])
    wire(axial.outputs[0],decay.inputs[1])
    decay.inputs[2].default_value=0
    envelope=nd.new('ShaderNodeMath')
    envelope.operation='MULTIPLY'
    wire(falloff.outputs[0],envelope.inputs[0])
    tail=nd.new('ShaderNodeMath')
    tail.operation='MULTIPLY'
    wire(axial.outputs[0],tail.inputs[0])
    wire(decay.outputs[0],tail.inputs[1])
    wire(tail.outputs[0],envelope.inputs[1])
    wire(envelope.outputs[0],strength.inputs[0])
    wire(strength.outputs[0],light.inputs['Emission Strength'])
    wire(light.outputs[0],nd.get('Material Output').inputs['Volume'])
    ob.data.materials.append(volume)
    return present(ob,start,stop),strength.inputs[1]

def eye():
    """Give the lids a shared gaze but independent narrowing, then reuse the sculpted blink."""
    shaft,intensity=light_volume()
    lamp=bpy.data.lights.new('Sight','SPOT')
    lamp.color=rgb('7ddcc0')[:3]
    lamp.spot_size=.49
    lamp.spot_blend=.98
    lamp.shadow_soft_size=.27
    beam=add('Sight',lamp)
    glint=point('Through the answer',(0,0,0),0,.38)
    reflected=[point('Answer reflection %d'%i,(0,0,0),0,.88) for i in (1,2)]
    for f in range(330,630):
        catch=ease(330,350,f)
        glance=peak(f,330,342,360)
        up=peak(f,382,391,409)
        dive=ease(385,426,f)
        p=target(f+2)
        searching=ease(394,412,f)*(1-ease(515,536,f))
        found=ease(513,560,f)
        blink=ease(605,610,f)*(1-ease(610,617,f))
        follow=peak(f,592,606,627)
        narrow=1-.195*glance-.13*peak(f,382,391,411)-.08*peak(f,445,452,459)
        move=ease(382,398,f)
        whip=ease(455,477,f)
        centre=ease(487,507,f)
        signx=glance*.91+.21*peak(f,347,373,390)+searching*(-.73*ease(422,444,f)+1.48*ease(454,468,f)-.86*ease(484,502,f))+.15*follow
        signy=-.321*catch+.79*up-.068*found+.049*sin(.106*f)*catch
        x=(.32*glance+.21*sin(.065*f)*catch)*(1-move)+4.82*move-9.17*whip+4.35*centre+.046*sin(f*.086)*move
        y=1.42+.962*catch+.35*peak(f,332,340,349)+.17*peak(f,341,368,396)+.5*move-.85*peak(f,463,481,500)+.31*centre+.086*sin(.081*f)*catch
        z=.09*catch+5.33*dive+3.1*peak(f,379,399,457)-2.87*found
        framing=ease(330,356,f)
        loc=Vector((0,1.42,0)).lerp(space_at(f,x,y,z),framing)
        camera,orientation,_=flight(f)
        s=(1-.38*catch-.164*move+.047*whip)*(1-framing+framing*(camera.z-z)/25.778)
        base=orientation.to_matrix()
        for sign,(ob,_) in zip((1,-1),lids):
            pose(ob,f,loc+base@Vector((0,sign*.028*catch*(1-blink),0)),
                 (orientation.x-.175*signy,orientation.y+.25*signx,orientation.z+.073*signx),
                 (s,s*narrow,s))
            key(ob.data.shape_keys.key_blocks['Bend 233'],'value',blink,f)
        point_pos=loc+base@Vector((s*signx,s*(signy-.07),.04))
        pose(pupil,f,point_pos,(orientation.x,orientation.y+.22*signx,orientation.z+.08*signx),
             (s*(1-.98*blink**6),s*(1-.14*catch)*(1-.997*blink),s))
        pose(glow,f,point_pos+base@Vector((0,0,.68*s)))
        key(glow.data,'energy',66*s*s*(1-.92*blink),f)
        direction=target(f)-point_pos
        strength=ease(395,412,f)*(1-ease(511,523,f))
        # Let the shaft continue through the focal plane and vanish before the mesh ends.
        pose(shaft,f,point_pos,axial_rotation(direction),(1.38,1.38,1.77*direction.length))
        key(intensity,'default_value',strength*(.22+.56*ease(425,448,f)-.39*centre),f)
        pose(beam,f,point_pos,axial_rotation(direction,True))
        key(lamp,'energy',strength*(4+.82*direction.length**2),f)
        key(lamp,'spot_size',2*atan2(1.68,direction.length),f)
        pos,rot,scale=landing(0,f)
        phase=ease(592.5,607.5,f)
        pose(glint,f,pos+rot.to_matrix()@Vector((-.52+.52*phase,.52,-.65)))
        key(glint.data,'energy',54*phase,f)
        for i,spill in enumerate(reflected,1):
            neighbour=landing(i,f)[0]
            pose(spill,f,neighbour+Vector((1.1 if i==1 else -1.1,0,1.42)))
            key(spill.data,'energy',24*phase,f)

def payoff():
    """Place one line of raised type in its own space below the three curled leaves."""
    line=present(lettering('only',8.55,titles,.025),541)
    for f in (0,539): pose(line,f,(0,-60,-10))
    sun=area('Aperture',(-5.3,7.36,8.1),(.1,-.8,2.1),0,1.66,'ffedda',.67)
    edge2=area('Fold kicker',(6,-2,5.4),(-1,0,3),0,1.7,'cce6ff',.47)
    eye_key=area('Catch light',(-2,6,12),(0,2,6),0,3.8,'ffefd9',2)
    for f in range(384,630):
        lift=ease(388,432,f)
        end=ease(540,570,f)
        wave=sin(pi*ease(562,583,f))
        key(sun.data,'energy',1020*end+144*wave,f)
        key(edge2.data,'energy',220*end,f)
        key(eye_key.data,'energy',875*lift*(1-.76*end),f)
        if f>=540:
            slide=ease(546,570,f)
            at=space_at(f,0,-3.48-4.35*(1-slide),2.29)
            size=distance_scale(f,2.29)*1.24
            pose(line,f,at,(1.27*(1-slide)+.022,-.033+.054*sin(.035*f),-.007+.007*sin(.067*f)),(size,)*3)

track()
question_again()
index_page()
stacks()
for index in range(3): print_page(index)
eye()
payoff()
