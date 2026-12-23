"""Film the original terminal cells in a physical rim. Its reverse is the raw Markdown."""
capture=edition['record']
edit_frames=json.loads((ROOT/'audio.json').read_text())['edit']['frames']
times=[799,833,837,841,845,855,883,886,890,*edit_frames,984,987,990]
assert [f for f,grid in zip(times,capture) if grid['label']=='fix']==edit_frames
assert len(capture)==len(times)
assert capture[5]['label']=='agent' and capture[-1]['label']=='save'

def pane_pose(f):
    """Turn about the edited line, keeping it on the focal plane throughout the push."""
    arrive=ease(809,833,f)
    push=ease(875,916,f)*(1-ease(977,1006,f))
    flip=ease(996,1020,f)
    row=14+ease(886,892,f)-ease(981,987,f)
    width=(10.05+30.37*push)*(.38+.62*arrive)
    column=11.15+5.73*peak(f,882,914,956)
    z=-15*(1-arrive)
    angles=(.022*(1-push)+.365*push,.215-.28*push+.019*sin(.076*f)+flip*2.86,
            -.016-.17*(1-arrive)+.053*push)
    basis=view(f)[1].to_matrix()@Euler(angles).to_matrix()
    pivot=plane(f,(-2.43-1.11*(1-arrive))*(1-push),.72*(1-push)-.32*push,z)
    scale=mag(f,z)*width
    offset=Vector(((column-27)/56,(8.5-row)*76/(56*42),.003))
    return pivot-basis@offset*scale*push,basis,scale

def surface_point(f,u,v,d=0):
    """Map a captured cell into the inset frame with one cell of surround on all sides."""
    origin,basis,scale=pane_pose(f)
    return origin+basis@Vector(((u-27)/56,(9-v)*76/(56*42),.003+d))*scale

def attach(ob,f):
    """Apply exactly the same motion to the bezel and to every exposed grid."""
    origin,basis,scale=pane_pose(f)
    pose(ob,f,origin,basis.to_euler(),(scale,)*3)

def emissive_grid(i):
    """Use a soft falloff around the edited glyphs, preserving foreground and ground elsewhere."""
    mat=bpy.data.materials.new('Actual screen %02d'%i)
    mat.use_nodes=True
    nd=mat.node_tree.nodes
    wire=mat.node_tree.links.new
    ink=nd.new('ShaderNodeTexImage')
    ink.image=load(TEX/('edition/capture%02d.png'%i))
    ink.extension='EXTEND'
    lamp=nd.new('ShaderNodeEmission')
    lamp.inputs[1].default_value=1.19
    wire(ink.outputs[0],lamp.inputs[0])
    def pool_mask(x,y,sx,sy):
        """Use an elliptical light pool with a continuously differentiable edge."""
        uv=nd.new('ShaderNodeTexCoord')
        offset=nd.new('ShaderNodeVectorMath')
        offset.operation='SUBTRACT'
        wire(uv.outputs['UV'],offset.inputs[0])
        offset.inputs[1].default_value=((1+x)/56,1-(y+1)/20,0)
        stretch=nd.new('ShaderNodeVectorMath')
        stretch.operation='MULTIPLY'
        wire(offset.outputs[0],stretch.inputs[0])
        stretch.inputs[1].default_value=(56/sx,20/sy,0)
        squared=nd.new('ShaderNodeVectorMath')
        squared.operation='DOT_PRODUCT'
        for socket in squared.inputs[:2]: wire(stretch.outputs[0],socket)
        weight=nd.new('ShaderNodeMath')
        weight.operation='POWER'
        weight.inputs[0].default_value=.31
        wire(squared.outputs['Value'],weight.inputs[1])
        return weight.outputs[0]
    if i==5:
        light=pool_mask(18.5,14.5,13.2,1.08)
        tint=nd.new('ShaderNodeMixRGB')
        tint.blend_type='MULTIPLY'
        wire(light,tint.inputs[0])
        wire(ink.outputs[0],tint.inputs[1])
        key(tint.inputs[2],'default_value',(.38,1.72,1.85,1),855)
        key(tint.inputs[2],'default_value',(1,1,1,1),880)
        halo=nd.new('ShaderNodeMixRGB')
        halo.blend_type='ADD'
        wire(light,halo.inputs[0])
        wire(tint.outputs[0],halo.inputs[1])
        key(halo.inputs[2],'default_value',(.028,.114,.092,1),855)
        key(halo.inputs[2],'default_value',(0,0,0,1),880)
        wire(halo.outputs[0],lamp.inputs[0])
    if 8<=i<=18:
        row=pool_mask(18,15.5,85,.86)
        strength=nd.new('ShaderNodeMath')
        strength.operation='MULTIPLY_ADD'
        wire(row,strength.inputs[0])
        strength.inputs[1].default_value=1.22
        strength.inputs[2].default_value=.214
        wire(strength.outputs[0],lamp.inputs[1])
        warm=nd.new('ShaderNodeMixRGB')
        warm.blend_type='ADD'
        wire(pool_mask(capture[i]['cursor'][0],15.5,1.08,.67),warm.inputs[0])
        wire(ink.outputs[0],warm.inputs[1])
        warm.inputs[2].default_value=(.102,.060,.024,1)
        wire(warm.outputs[0],lamp.inputs[0])
    wire(lamp.outputs[0],nd.get('Material Output').inputs[0])
    return mat

def pane():
    """Aim each successive still of the real session through the same framing and depth."""
    h=20*76/(56*42)
    edge_mat=stock('Thin pane','4e6471',thin=.038)
    bezel=np.array([[(u*1.012,v*(h+.012),0.) for u in (-.5,.5)] for v in (-.5,.5)])
    rim_plate=span(grid('Pane edge',bezel,edge_mat,.012),799,1008)
    bevel(rim_plate,.0028,2)
    rim_plate.shape_key_add(name='Reader bezel')
    lip=rim_plate.shape_key_add(name='Inset edge')
    for vertex in lip.data:
        if vertex.co.y<-.1: vertex.co.y+=h/10
    for f in range(798,1010):
        key(lip,'value',ease(884,891,f)*(1-ease(983,984,f)),f)
        attach(rim_plate,f)
    for i,(start,stop) in enumerate(zip(times,times[1:]+[1008])):
        # Crop the bottom lip outside the macro lens. Do not reflow the grid.
        top=1
        bottom=2/20 if 8<=i<=18 else 0
        xyz=np.array([[(u-.5,(v-.5)*h,.003) for u in (0,1)] for v in (bottom,top)])
        ob=span(grid('Session %02d'%i,xyz,emissive_grid(i),0),start,stop)
        for uv in ob.data.uv_layers.active.data:
            uv.uv.y=bottom+uv.uv.y*(1-bottom)
        for f in range(start-1,stop+2):
            attach(ob,f)
    # The person places the warm cursor over, then through, the corrected substring.
    mat=stock('Insertion white','fff1d2',thin=0)
    face=mat.node_tree.nodes.get('Principled BSDF')
    face.inputs['Emission Color'].default_value=rgb('fff1d2')
    face.inputs['Emission Strength'].default_value=1.24
    cursor=span(page('Person',.185,1.59,mat,0,0,detail=2),893,984)
    for f in range(892,986):
        i=max(i for i,t in enumerate(times) if t<=f)
        x,y=capture[i]['cursor']
        drop=1-ease(893,911,f)
        pos=surface_point(f,x+.056,y+.5-6*drop,.0015)
        _,rot,scale=pane_pose(f)
        w=scale/56
        pose(cursor,f,pos,rot.to_euler(),(w,w,w))
    headline('agent',9.01,808,831,882,896,0,-3.56)
    headline('last',11.24,887,908,975,987,0,-3.55,.29)
    headline('plain',10.43,990,1011,1043,1059,0,-3.5)

def flash():
    """Send a short pulse from the paper eye to the newly appended line."""
    shaft,level=light_volume(839,885)
    spark=point('Insertion spark',(0,0,0),0,.41)
    spark.data.color=rgb('7ddcc0')[:3]
    for f in range(837,888):
        x,y,_,z=iris(f)
        start=plane(f,x-.32,y-.16,z)
        line=surface_point(f,18.5,14.48,.001)
        ray=line-start
        intensity=ease(840,854,f)*(1-ease(857,884,f))
        pose(shaft,f,start,axial_rotation(ray),(1.47,1.47,ray.length))
        key(level,'default_value',.84*intensity,f)
        pose(spark,f,start.lerp(line,ease(841,855,f)))
        key(spark.data,'energy',7*intensity*(1-ease(842,855,f)),f)

def reverse():
    """Carry the printed insert-mode note around the edge and onto the leading rooftop."""
    mat=stock2('Saved file','paper',thin=.083)
    # A border keeps both hash marks and the saved line clear of the curl.
    ob=span(page('decisions.md',9.23,6.41,mat,.186,.088,1,48),1008,1086)
    for uv in ob.data.uv_layers.active.data:
        uv.uv.x=(uv.uv.x-.5)*1.103*54/56+.5
        uv.uv.y=(uv.uv.y-.5)*1.112*18/20+.498
    for node in mat.node_tree.nodes:
        if node.type=='TEX_IMAGE' and node.image.name.startswith('paper'):
            node.extension='CLIP'
            edge=node
    # Composite the cropped texture over unprinted stock outside the source grid.
    wire=mat.node_tree.links.new
    mix=mat.node_tree.nodes.new('ShaderNodeMixRGB')
    mix.inputs[1].default_value=rgb('f3ede2')
    wire(edge.outputs['Alpha'],mix.inputs[0])
    wire(edge.outputs[0],mix.inputs[2])
    for node in mat.node_tree.nodes:
        if node.type in ('BSDF_PRINCIPLED','BSDF_TRANSLUCENT'): wire(mix.outputs[0],node.inputs[0])
    for f in range(1006,1089):
        # Cross the local horizon with the same angular speed on both sides.
        u=max(0,min(1,(f-1008)/13))
        turn=1-(1-u)**2.32
        lay=ease(1035,1071,f)
        loc=plane(f,-2.43+.77*turn,.72+.11*turn,.3)
        dest=Vector((-1.37,3.8,1.9))
        angle=Euler((-.021,-1.477+1.247*turn,-.016+.05*turn))
        k=mag(f,.3)*(1-.86*lay)
        pose(ob,f,loc.lerp(dest,lay),blend(angle,(-pi/2,0,0),lay),(k,k,k))

pane()
flash()
reverse()
