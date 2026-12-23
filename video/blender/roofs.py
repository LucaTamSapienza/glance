"""Printed covers and layered page edges form a city whose street plan reaches the horizon."""

def aerial_perspective(mat):
    """Match the farthest street to the navy horizon by optical distance through the air."""
    # Haze is an optical effect. Keep its thousands of faces out of the light sampler.
    mat.cycles.emission_sampling='NONE'
    nd=mat.node_tree.nodes
    wire=mat.node_tree.links.new
    camera=nd.new('ShaderNodeCameraData')
    fog=nd.new('ShaderNodeMapRange')
    fog.interpolation_type='SMOOTHERSTEP'
    fog.inputs[1].default_value=26
    fog.inputs[2].default_value=94
    wire(camera.outputs['View Distance'],fog.inputs[0])
    sky=nd.new('ShaderNodeEmission')
    sky.inputs[0].default_value=rgb('24435b')
    sky.inputs[1].default_value=.51
    mix=nd.new('ShaderNodeMixShader')
    out=nd.get('Material Output').inputs[0]
    wire(out.links[0].from_socket,mix.inputs[1])
    wire(sky.outputs[0],mix.inputs[2])
    wire(fog.outputs[0],mix.inputs[0])
    wire(mix.outputs[0],out)

def terrace():
    """Stand the type on the last row of books with a dark shelf behind its cast shadow."""
    cap=stock('Top in shade','273541',thin=.014)
    edges=stock2('Spines in shade','edges',thin=.016)
    face=edges.node_tree.nodes.get('Principled BSDF')
    face.inputs[0].links[0].from_node.image=load(TEX/'edition/edges.png')
    tone=edges.node_tree.nodes.new('ShaderNodeMixRGB')
    tone.blend_type='MULTIPLY'
    tone.inputs[0].default_value=1
    tone.inputs[2].default_value=(.084,.103,.15,1)
    edges.node_tree.links.new(face.inputs[0].links[0].from_socket,tone.inputs[1])
    edges.node_tree.links.new(tone.outputs[0],face.inputs[0])
    shelf=add('Nearest row',None)
    for i in range(-4,5):
        bpy.ops.mesh.primitive_cube_add(size=1)
        ob=bpy.context.object
        ob.name='Front volume %d'%i
        ob.parent=shelf
        ob.scale=(1.61,4,2.4)
        ob.location=(i*1.636,-2,-.25)
        ob.data.materials.append(edges)
        ob.data.materials.append(cap)
        for poly in ob.data.polygons:
            if poly.normal.y>.98: poly.material_index=1
        bevel(ob,.009,2)
        span(ob,1048,1124)
    for f in range(1046,1126):
        show=ease(1048,1073,f)*(1-ease(1104,1123,f))
        k=mag(f,12.48)
        pos=plane(f,0,-3.39-5*(1-show),12.48)
        rot=view(f)[1]
        pose(shelf,f,pos,(0,rot.y,rot.z),(k,k,k))
    light=area('Letter shadows',(-3,10.8,16),(0,6,12),0,1.51,'ffe5cd',.75)
    for f in range(1046,1126):
        key(light.data,'energy',261*ease(1048,1072,f)*(1-ease(1104,1123,f)),f)

def lit_edges():
    """Let light run outwards along the exposed edges as decisions.md settles on its stack."""
    mat=stock('Light through the paper','eddab7',thin=.18,bump=.08)
    nd=mat.node_tree.nodes
    wire=mat.node_tree.links.new
    face=nd.get('Principled BSDF')
    face.inputs['Emission Color'].default_value=rgb('ffe8c7')
    # A single front travels from the landing page out into the streets.
    coord=nd.new('ShaderNodeTexCoord')
    distance=nd.new('ShaderNodeVectorMath')
    distance.operation='DISTANCE'
    wire(coord.outputs['Object'],distance.inputs[0])
    distance.inputs[1].default_value=(-1.37,3.8,1.9)
    offset=nd.new('ShaderNodeMath')
    offset.operation='SUBTRACT'
    wire(distance.outputs['Value'],offset.inputs[0])
    radius=nd.new('ShaderNodeMath')
    radius.operation='ABSOLUTE'
    wire(offset.outputs[0],radius.inputs[0])
    light=nd.new('ShaderNodeMapRange')
    light.interpolation_type='SMOOTHERSTEP'
    light.inputs[2].default_value=8.5
    wire(radius.outputs[0],light.inputs[0])
    wire(light.outputs[0],face.inputs['Emission Strength'])
    for f in range(1034,1226):
        show=ease(1046,1066,f)*(1-ease(1170,1210,f))
        reveal=ease(1100,1118,f)
        key(offset.inputs[1],'default_value',-3+72*ease(1051,1115,f),f)
        key(light.inputs[3],'default_value',1.44*show,f)
        key(light.inputs[4],'default_value',.22*show*(1-.83*reveal),f)
    return mat

def city_blocks():
    """Batch blocks, folios and exposed page corners into a single mesh with shared materials."""
    rng=random.Random(6328)
    gleams=random.Random(2081)
    vertices=[]
    faces=[]
    slots=[]
    edge_stock=stock2('Edges of the books','edges',thin=.014,bump=.18)
    nd=edge_stock.node_tree.nodes
    wire=edge_stock.node_tree.links.new
    face=nd.get('Principled BSDF')
    dye=nd.new('ShaderNodeMixRGB')
    dye.blend_type='MULTIPLY'
    dye.inputs[0].default_value=1
    dye.inputs[2].default_value=(.105,.157,.215,1)
    wire(face.inputs[0].links[0].from_socket,dye.inputs[1])
    wire(dye.outputs[0],face.inputs[0])
    face.inputs['Specular IOR Level'].default_value=.038
    covers=[stock('Roof %d'%i,image='page%d'%i,thin=.06) for i in [3,5,7,9,10,12]]
    for cover in covers:
        cover.node_tree.nodes['Falloff'].inputs[0].default_value=.33
    materials=[edge_stock,*covers,stock('Loose paper','536270',thin=.08),stock('Unlit margins','26394b',thin=.04)]
    loose,margin=len(materials)-2,len(materials)-1
    def quad(a,b,c,d,slot):
        """Append a face with its own print coordinates."""
        n=len(vertices)
        vertices.extend((a,b,c,d))
        faces.append((n,n+1,n+2,n+3))
        slots.append(slot)
    def block(x,y,z,w,l,heading,detail):
        """Keep longitudinal paper fibres level across all four exposed sides."""
        def corners(h,dx=0,dz=0,tilt=0):
            """Cut four corners, giving the last leaf a picked-up edge."""
            return [(x+dx+u*w*cos(heading)-v*l*sin(heading),h+tilt*(u+v),
                     z+dz+v*l*cos(heading)+u*w*sin(heading)) for u,v in
                     [(-.5,.5),(.5,.5),(.5,-.5),(-.5,-.5)]]
        above=corners(y)
        below=corners(-2.1)
        for j in range(4):
            k=(j+1)%4
            quad(below[j],below[k],above[k],above[j],0)
        quad(*above,1+rng.randrange(len(covers)))
        # Slivers of the same stock project past the binding, each at a different height.
        if gleams.random()<.54:
            for _ in range(1+int(gleams.random()<.29)):
                h=y-gleams.uniform(.055,min(2.4,y+1.5))
                thickness=gleams.uniform(.018,.056)
                dx,dz=gleams.uniform(-.031,.031),gleams.uniform(.012,.061)
                leaf=corners(h,dx,dz)
                underside=corners(h-thickness,dx,dz)
                for j in (0,1,3):
                    k=(j+1)%4
                    quad(underside[j],underside[k],leaf[k],leaf[j],len(materials)-1)
        if not detail: return
        for n in range(4 if z>-13 else 1):
            shift=rng.uniform(-.041,.041)
            cap=corners(y+.013+.013*n,shift,-shift,rng.uniform(-.032,.04))
            quad(*cap,1+rng.randrange(len(covers)) if n==3 else loose)
            quad(above[0],above[1],cap[1],cap[0],loose-n%2)
        for n in range(1,6 if z>-10 else 3):
            h=y-n*.23
            lip=corners(h,.023,.052)
            join=corners(h-.027,.022,.049)
            quad(join[0],join[1],lip[1],lip[0],margin if n%2 else 0)
    # A third of the original frontage, grouped by avenues into a grid of distinct blocks.
    ground=stock('Slate streets','081624',thin=0)
    materials.append(ground)
    materials.append(lit_edges())
    quad((-68,-1.92,16),(68,-1.92,16),(68,-1.92,-122),(-68,-1.92,-122),len(materials)-2)
    for row in range(104):
        z=10.4-row*.873-(row//6)*.52
        for col in range(-48,49):
            side=1 if col>=0 else -1
            x=(col+.5)*.903+side*(.139+abs(col)//5*.323)
            if abs(x)>(24-z)*.393+1.6: continue
            if row%7==3 and col%4==0: continue
            x+=rng.uniform(-.041,.041)
            depth=z+rng.uniform(-.053,.053)
            width=rng.uniform(.602,.802)
            length=rng.uniform(.498,.724)
            height=rng.uniform(1.7,4.52)+.71*sin(col*.62+row*.35)+.25*sin(row*1.41)
            if z<-16: height+=rng.uniform(-.4,.82)
            if z>0: height=min(height,4.52)
            if -5.8<x<-.95 and z>-6.7: height=min(height,4.17)
            if abs(x+3.89)<1.07 and abs(depth+6.6)<.96: continue
            if abs(x+1.37)<1.12 and abs(depth-1.9)<1.02: continue
            block(x,height,depth,width,length,rng.uniform(-.033,.033),z>-23)
    block(-1.37,3.69,1.9,1.52,1.1,0,True)
    block(-3.89,6.03,-6.6,1.45,1.03,.018,True)
    print('PAPER CITY',len(faces),'faces',flush=True)
    mesh=bpy.data.meshes.new('Paper streets')
    mesh.from_pydata(vertices,[],faces)
    mesh.update()
    uv=mesh.uv_layers.new()
    data=np.tile(np.array([[0,0],[1,0],[1,1],[0,1]],dtype='f'),(len(faces),1))
    uv.data.foreach_set('uv',data.ravel())
    obj=span(add('Every street',mesh),1036,1230)
    for mat in materials:
        aerial_perspective(mat)
        obj.data.materials.append(mat)
    mesh.polygons.foreach_set('material_index',np.asarray(slots,dtype=np.int32))
    for f in range(1035,1232):
        rise=ease(1040,1073,f)
        sink=ease(1176,1228,f)
        pose(obj,f,(0,-8*(1-rise)-22*(1-ease(1035,1057,f))-19*sink,0))
    return obj

def roof_light():
    """Use one luminous leaf and a cone of air with a long, vanishing tail."""
    horizon_light=area('Last light on the avenue',(1,16,-38),(0,2,-18),0,29,'c8e3ff',5)
    keybox=area('Sky reflected on the covers',(-6,21,5),(-1,2,-14),0,12,'fff2da',7)
    line=area('Paper at dusk',(17,10,-16),(-4,1,-17),0,9,'ffe1bd',2.1)
    skyglow=point('Moon',(0,12,-9),0,2.4)
    skyglow.data.color=rgb('7ddcc0')[:3]
    target=Vector((-3.89,6.29,-6.6))
    shaft,level=light_volume(1090,1188)
    search=point('Roof search',(0,0,0),0,.91)
    search.data.color=rgb('7ddcc0')[:3]
    paper=stock2('The one window','window',thin=.016)
    face=paper.node_tree.nodes.get('Principled BSDF')
    paper.node_tree.links.new(face.inputs[0].links[0].from_socket,face.inputs['Emission Color'])
    hit=span(page('One note',1.41,1.02,paper,.051,.011,2,24),1068,1203)
    halo=point('Through the window',target,0,.62)
    halo.data.color=rgb('7ddcc0')[:3]
    for f in range(1034,1226):
        show=ease(1042,1068,f)*(1-ease(1169,1212,f))
        found=ease(1101,1118,f)
        low=show*(1-.78*found)
        key(horizon_light.data,'energy',6890*low,f)
        key(keybox.data,'energy',3340*low,f)
        key(line.data,'energy',1160*low,f)
        key(skyglow.data,'energy',910*low,f)
        q=ease(1093,1113,f)
        end=ease(1163,1184,f)
        point_at=Vector((7.36,4.21,-25)).lerp(target,q)
        start=plane(f,-.11,iris(f)[1]-.19,iris(f)[3])
        ray=point_at-start
        pose(shaft,f,start,axial_rotation(ray),(1.65,1.65,ray.length*2.15))
        strength=ease(1092,1107,f)*(1-end)
        key(level,'default_value',strength*.306,f)
        pose(search,f,point_at+Vector((0,.91,.33)))
        key(search.data,'energy',22*strength,f)
        key(halo.data,'energy',(5.6+7.6*peak(f,1109,1118,1141))*strength,f)
        lift=ease(1105,1123,f)
        pose(hit,f,target+Vector((0,-.173*(1-lift)-9*end,0)),(-pi/2+.287*lift,.05,.024))
        key(face.inputs['Emission Strength'],'default_value', .69*lift*(1-end),f)

def roof_sign():
    """Let the measured wordmark be the same object before and after the punctuation falls."""
    first=headline('thousands',12.46,1049,1074,1103,1119,0,-2.84,12.48,.076)
    one=span(cut('one',2.94,.054),1103,1204)
    dot=span(cut('dot',.321,.042),1103,1202)
    key(word,'hide_render',True,1102)
    key(word,'hide_render',False,1103)
    for f in range(1101,1292):
        appear=ease(1103,1124,f)
        drop=ease(1161,1205,f)
        settle=ease(1170,1221,f)
        floatback=peak(f,1170,1193,1225)
        off=1-appear
        ledge=12.48*(1-settle)
        y=-2.89-4.1*off
        setmark(one,f,-2.67-3.46*drop,y+.165-1.05*drop-5.8*ease(1194,1206,f),12.48-12*drop,
                (.81*off+.395*drop,-.021+.37*drop,.54*drop))
        setmark(dot,f,4.1-.33*drop,y-.27-1.20*drop-4*ease(1193,1202,f),12.48-12*drop,(0,0,.4*drop))
        scale=1+.48*floatback
        z=ledge-.05*settle
        setmark(word,f,1.53*(1-ease(1170,1194,f)),y+.91*settle+.45*floatback,z,(.81*off,.03*(1-settle),0),scale)
    tagline=span(cut('memory',7.95,.024),1193,1289)
    for f in range(1190,1290):
        enter=ease(1195,1228,f)
        setmark(tagline,f,0,-3.39-4.22*(1-enter),-.07,(1.27*(1-enter),0,0))
    face=titles.node_tree.nodes.get('Principled BSDF')
    key(face.inputs['Emission Strength'],'default_value',1.19,1274)
    key(face.inputs['Emission Strength'],'default_value',0,1288)
    key(word,'hide_render',True,1289)

city_blocks()
terrace()
roof_light()
roof_sign()
