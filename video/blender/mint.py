"""Find the scene-linear emission that renders to the brand swatch through the film view."""
from pathlib import Path
import bpy, subprocess
import numpy as np

def match_mint(scene,work):
    """Sample Blender's active AgX transform and refine around the closest sRGB colour."""
    side=32
    test=bpy.data.images.new('AgX calibration',width=side*side,height=side,float_buffer=True)
    test.colorspace_settings.name='Linear Rec.709'
    target=np.array([125,220,192],dtype=float)
    centre=np.ones(3)*.95
    offsets=np.indices((side,side,side)).reshape(3,-1).T/(side-1)*2-1
    table=np.ones((side**3,4),dtype='f')
    path=work/'swatch.png'
    for distance in [.95,.1,.012]:
        table[:,:3]=np.maximum(0,centre+distance*offsets)
        test.pixels.foreach_set(table.ravel())
        test.update()
        test.save_render(str(path),scene=scene)
        raw=subprocess.check_output(['magick',str(path),'-depth','8','rgb:-'])
        samples=np.frombuffer(raw,dtype='uint8').reshape((side,-1,3))[::-1].reshape(-1,3)
        best=np.argmin(((samples-target)**2).sum(axis=1))
        centre=table[best,:3].copy()
    print('AgX mint',centre,samples[best],flush=True)
    bpy.data.images.remove(test)
    return tuple(map(float,centre))+(1.,)

if __name__=='__main__':
    scene=bpy.context.scene
    scene.render.image_settings.file_format='PNG'
    scene.render.image_settings.color_mode='RGB'
    scene.view_settings.view_transform='AgX'
    scene.view_settings.look='AgX - Medium High Contrast'
    work=Path(__file__).resolve().parents[1]/'out/scene2-work'
    work.mkdir(parents=True,exist_ok=True)
    match_mint(scene,work)
