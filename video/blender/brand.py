"""Materials shared by both shots."""
def brand_insert(material):
    """Keep the insert's camera colour independent of the lights it casts on paper."""
    nd=material.node_tree.nodes
    wire=material.node_tree.links.new
    out=nd.get('Material Output')
    old=out.inputs[0].links[0].from_socket
    front=nd.new('ShaderNodeEmission')
    front.inputs[0].default_value=(0,.9522581,.67187095,1)
    front.name='Mint negative'
    lightpath=nd.new('ShaderNodeLightPath')
    mix=nd.new('ShaderNodeMixShader')
    wire(lightpath.outputs['Is Camera Ray'],mix.inputs[0])
    wire(old,mix.inputs[1])
    wire(front.outputs[0],mix.inputs[2])
    wire(mix.outputs[0],out.inputs[0])

def fresh_rag(material):
    """Put the pulp into the denoiser's albedo as well as the normal pass."""
    nd=material.node_tree.nodes
    wire=material.node_tree.links.new
    uv=nd.new('ShaderNodeTexCoord')
    fibre=nd.new('ShaderNodeTexImage')
    fibre.image=load(TEX/'cotton.png')
    wire(uv.outputs['UV'],fibre.inputs[0])
    face=nd.get('Principled BSDF')
    wire(fibre.outputs[0],face.inputs['Base Color'])
    bump=nd.get('Bump')
    wire(fibre.outputs[0],bump.inputs['Height'])
    bump.inputs['Strength'].default_value=.31
    bump.inputs['Distance'].default_value=.013
    face.inputs['Roughness'].default_value=.91
    face.inputs['Specular IOR Level'].default_value=.08
    return material

def cut_type():
    """Warm the printed cutouts using a low self-fill on the front and rim."""
    m=stock('Freshly cut type','fff4d8',thin=.055)
    front=m.node_tree.nodes.get('Principled BSDF')
    front.inputs['Emission Color'].default_value=rgb('fff1d2')
    front.inputs['Emission Strength'].default_value=1.19
    return m

def output_transform():
    """Correct the narrow mint range after the AgX highlight rolloff, leaving ivory and navy alone."""
    path=WORK/'mint.cube'
    axis=np.linspace(0,1,65)
    b,g,r=np.meshgrid(axis,axis,axis,indexing='ij')
    samples=np.stack((r,g,b),axis=-1).reshape(-1,3)
    source=np.array([132,207,191])
    distance=np.linalg.norm(samples*255-source,axis=1)
    weight=(1-ease(6,42,distance))[:,None]
    target=np.array([125,220,192])
    with path.open('w') as stream:
        stream.write('LUT_3D_SIZE 65\n')
        np.savetxt(stream,samples+weight*(target-source)/255,fmt='%.7f')
    return path

def grade(src,target):
    """Run the RGB grade outside Blender, overlapping it with the next Cycles frame."""
    graded=target.with_suffix('.colour.png')
    proc=subprocess.Popen(['ffmpeg','-nostdin','-v','error','-y','-i',src,
                           '-vf','format=gbrp,lut3d=file='+str(lut)+',format=rgb24',
                           '-compression_level','2','-frames:v','1',str(graded)])
    return proc,Path(src),graded,target

def publish(pending):
    """Only expose complete, successfully graded PNGs to the resumable render."""
    if pending is None: return
    proc,src,graded,target=pending
    if proc.wait():
        raise subprocess.CalledProcessError(proc.returncode,proc.args)
    os.replace(graded,target)
    src.unlink()
