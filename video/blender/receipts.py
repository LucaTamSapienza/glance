"""The length of each hanging receipt represents its complete session token count."""

def headline(name,width,start,land,release,stop,x,y,z=2.8,depth=.033):
    """Raise a cut line on its own plane and carry it out before the next scene."""
    ob=span(cut(name,width,depth),start,stop)
    for f in range(start-1,stop+2):
        enter=ease(start,land,f)
        leave=ease(release,stop,f)
        setmark(ob,f,x,y-4*(1-enter)-5*leave+.026*sin(f*.078),z,
                (1.13*(1-enter)-1.4*leave,.03*sin(f*.072),.007*sin(f*.09)))
    return ob

def receipt(i):
    """Wrap the undeployed part into a roll, preserving length along the centre line."""
    ratio=edition['copy']['ratio'] if i else 1
    length=8.02*ratio
    width=8.02*900/2500
    side=2*i-1
    u,v=np.meshgrid(np.linspace(-.5,.5,105),np.linspace(1,0,131))
    rng=random.Random(632+i)
    tooth=np.array([rng.uniform(-.021,.021) for _ in u[0]])
    tooth[len(tooth)//2]=0
    def surface(f):
        """Integrate the curled tangent along the hanging thermal paper."""
        down=ease(635+2*i,671 if i else 684,f)
        free=ease(664 if i else 677,677 if i else 692,f)
        tangent=np.maximum(0,(v-down)*length)
        angle=-tangent/(.322+.009*tangent)+(.82+.07*side)*v**12*free
        angle+=.227*np.sin(v*8.15+f*.084+.41*i)+.092*u*np.cos(v*10+f*.053)
        ds=length/(v.shape[0]-1)
        def integrate(a):
            """Integrate from the top edge to the scalloped lower margin."""
            return np.vstack((np.cumsum(((a[1:]+a[:-1])*.5*ds)[::-1],axis=0)[::-1],np.zeros(a.shape[1])))
        y=-integrate(np.cos(angle))+tooth*ease(.977,1,v)
        z=integrate(np.sin(angle))+.56*u*u+.16*side*u*v+.046*np.sin(u*6)*np.cos(v*4)
        return np.stack((width*u,y,z),axis=-1)
    roll=span(grid('Measured receipt %d'%i,surface(629),stock2('Printed roll %d'%i,'roll%d'%i),.013),630,738)
    roll.shape_key_add(name='Coiled')
    samples=list(range(630,714,2))+[717,725,738]
    for j,f in enumerate(samples):
        shape=roll.shape_key_add(name='Unroll %d'%f,from_mix=False)
        shape.data.foreach_set('co',surface(f).astype('f').ravel())
        key(shape,'value',0,samples[j-1] if j else 629)
        key(shape,'value',1,f)
        if j+1<len(samples): key(shape,'value',0,samples[j+1])
    for curve in roll.data.shape_keys.animation_data.action.fcurves:
        for pt in curve.keyframe_points: pt.interpolation='LINEAR'
    for f in range(629,741):
        hang=ease(632+2*i,652+2*i,f)
        ride=peak(f,644,673,694)
        turn=ease(724,738,f)
        fold=ease(730,738,f)
        size=1+.52*ride+.35*turn
        x=-4.76+i*3.54+(.92+1.75*i)*ride+turn*(.81+1.12*i)
        y=4.04+4.3*(1-hang)+3.63*ride+turn*(1.9 if i==0 else -3.72)
        y+=(3.3-y if i==0 else -.10-y)*fold
        yaw=side*(.037+.23*(1-hang)+.033*sin(.096*f)+turn*1.52)
        setmark(roll,f,x,y,1,(.011*side,yaw,side*(.017*sin(f*.061)+.16*(1-hang))),size)
        # Match the leading and trailing edges through the folded profile.
        if fold:
            k=mag(f,1)*size
            key(roll,'scale',(k,k*(1-fold)+mag(f,1)*4.41/length*fold,k*(1-.83*fold)),f)

def stamped_card(i):
    """Turn a folded end face-on and drive the same impression into both fibrous sheets."""
    side=2*i-1
    paper=stock2('Statement %d'%i,'bill%d'%i,thin=.113,bump=.28)
    nd=paper.node_tree.nodes
    wire=paper.node_tree.links.new
    face=nd.get('Principled BSDF')
    ink=nd.new('ShaderNodeTexImage')
    ink.image=load(TEX/('edition/stamped%d.png'%i))
    mix=nd.new('ShaderNodeMixRGB')
    wire(face.inputs[0].links[0].from_socket,mix.inputs[1])
    wire(ink.outputs[0],mix.inputs[2])
    wire(mix.outputs[0],face.inputs[0])
    wire(mix.outputs[0],next(n for n in nd if n.type=='BSDF_TRANSLUCENT').inputs[0])
    key(mix.inputs[0],'default_value',0,749)
    key(mix.inputs[0],'default_value',1,750)
    card=span(page('Receipt returned %d'%i,5.48,5.57,paper,.24,side*.091,i,42),738,829)
    for f in range(736,831):
        turn=ease(737,750,f)
        impact=peak(f,748,750,756)
        pitch=sin(max(0,f-750)*.37)*exp(-.108*max(0,f-750))
        away=ease(797,827,f)
        x=side*(3.99+12*away)-(.02 if i==0 else 3.22)*(1-turn)
        y=1.09+.055*cos(f*.091+i)-.073*impact+side*away*1.8-3.38*i*(1-ease(742,750,f))
        z=2.37+.15*side-.18*impact+7*away
        setmark(card,f,x,y,z,(.017*side+.093*pitch+.029*(1-turn),
                  side*(1.57-1.29*turn+.021*sin(f*.116)+.93*away),
                  side*(-.028+.01*cos(f*.08))+.041*pitch+side*.54*away),.79+.21*turn+.61*away)

def savings():
    """Illuminate the negative space and carry the full test attribution between shots."""
    glance_light=area('Total in focus',(4.6,4.4,8.2),(3.8,.85,2.4),0,3.8,'ffefd7',4)
    for f in range(733,819):
        show=ease(735,750,f)*(1-ease(790,811,f))
        glance=ease(748,764,f)
        key(glance_light.data,'energy',show*(65+826*glance),f)
    halo=point('Saving',(1.2,-2,-14),0,3.8)
    halo.data.color=rgb('7ddcc0')[:3]
    for f in range(661,749):
        key(halo.data,'energy',7150*ease(667,691,f)*(1-ease(724,744,f)),f)
    for j,(name,w) in enumerate([('halfThe',6.82),('tokens',6.33)]):
        ob=span(cut(name,w,.062),668,740)
        for f in range(667,742):
            enter=ease(668+3*j,687+3*j,f)
            leave=ease(724,733,f)
            setmark(ob,f,1.44+.09*sin(f*.088)+11*(1-enter)+12*leave,-.72-j*1.64+.81*(1-enter),
                    1.65+j*.37,(.29*(1-enter),.49*(1-enter)-.036-.77*leave,.024-.26*leave))
    credit=span(page('Benchmark note',6.42,.854,stock2('Provenance','credit'),.054,.015,1,25),668,747)
    for f in range(667,749):
        enter=ease(668,683,f)
        slide=ease(726,741,f)
        setmark(credit,f,1.49+11*(1-enter)+11*slide,-3.78+.04*sin(.067*f),.3,(.034,.07+.64*slide,.012-.24*slide))
    # Raise and lower both lines as a pair so the attribution cannot cross the headline.
    marks=(741,752,799,814)
    headline('same',13.49,*marks,0,-2.91)
    headline('fine',12.23,*marks,0,-4.00,1.7,.012)

for i in range(2):
    receipt(i)
    stamped_card(i)
savings()
