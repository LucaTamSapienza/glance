import * as T from 'three';
export { T };
export const W = 1920, H = 1080;
export const ink = '#10212f', ivory = '#f3ede2', mint = '#7ddcc0';
export const demo = await (await fetch('/public/demo.json')).json();
export const {notes,medianMs} = await (await fetch('/data.json')).json();
await Promise.all([
  ['Fraunces','fraunces','wght','100 900'],['Plex','ibm-plex-mono','400','400'],
  ['Plex','ibm-plex-mono','600','600']].map(async ([family, file, variant, weight]) => {
  const font = new FontFace(family, 'url(/public/fonts/' + file + '-latin-' + variant + '-normal.woff2)', {weight});
  document.fonts.add(await font.load());
}));

/* Restart a private pseudo-random sequence on every frame. */
export function random(seed) {
  return () => {
    seed = (Math.imul(seed,1664525) + 1013904223) >>> 0;
    return seed / 4294967296;
  };
}

/* Make a canvas whose coordinates are in design units. */
export function drawing(w,h,scale=1) {
  const canvas = document.createElement('canvas');
  canvas.width = Math.round(w*scale);
  canvas.height = Math.round(h*scale);
  const c = canvas.getContext('2d',{willReadFrequently:true});
  c.scale(scale,scale);
  return c;
}

/* Set type with explicit optical tracking, anchoring and ink. */
export function type(c,str,x,y,size,weight=600,family='Fraunces',align='left',color=ink,tracking=0) {
  c.font = weight+' '+size+'px '+family;
  c.textAlign = align;
  c.fillStyle = color;
  c.letterSpacing = tracking+'px';
  c.fillText(str,x,y);
}

/* Upload print at native density, keeping mipmaps for oblique and distant views. */
export function texture(c) {
  const map = new T.CanvasTexture(c.canvas);
  map.anisotropy = 4;
  return map;
}

/* Wrap an actual note, recording the selected section's exact print bounds in UV space. */
function printNote(note,selected=false) {
  const c=drawing(680,932,1.5);
  c.fillStyle=ivory;
  c.fillRect(0,0,680,932);
  let y=64;
  let start=0,end=0;
  const paragraphs=note.replaceAll('\r','').trim().split(/\n\s*\n/);
  paragraphs: for (const p of paragraphs) {
    const head=p.startsWith('#');
    if(selected && p==='## '+demo.chunks[0].anchor) start=y-38;
    else if(head && start && !end) end=y-36;
    const emphasis=start&&!end;
    const size=head?(emphasis?34:27):18;
    const limit=Math.floor(596/(size*.6));
    let line='';
    for(const word of p.split(/\s+/)) {
      if(y>890) break paragraphs;
      if(line && line.length+word.length+1>limit) {
        type(c,line,42,y,size,head?600:400,'Plex');
        y+=size*1.32; line='';
      }
      line+=(line?' ':'')+word;
    }
    if(y>890) break;
    type(c,line,42,y,size,head?600:400,'Plex');
    y+=size*1.32+22;
  }
  const map=texture(c);
  if(selected && !(end>start && start>0)) throw Error('Selected section must fit on the page');
  map.userData.bounds=new T.Vector2(1-end/932,1-start/932);
  return map;
}

let stock;

/* Keep the same set of textures resident across the whole cut. */
export function documents() {
  if(stock) return stock;
  const pages=demo.chunks.map((chunk,i)=>{
    const source=notes.find(n=>n.name===chunk.note).text;
    if(!source.includes(chunk.text.trim())) throw Error('Refresh demo.json for '+chunk.note);
    const sections=source.trim().split(/\n(?=## )/);
    const content=[sections[0],chunk.text,...sections.slice(1).filter(p=>!p.includes(chunk.anchor))];
    return printNote(content.join('\n\n'),i===0);
  });
  for(let i=0;i<12;i++) pages.push(printNote(notes[(i*13+3)%notes.length].text));
  stock=pages;
  return pages;
}

/* Fine pulp and occasional long fibres in the sheet's own coordinates. */
function fibre() {
  const c=drawing(1024,1024), r=random(124);
  const d=c.createImageData(1024,1024);
  for(let i=0;i<d.data.length;i+=4) {
    d.data[i]=d.data[i+1]=d.data[i+2]=128+110*(r()+r()-1);
    d.data[i+3]=255;
  }
  c.putImageData(d,0,0);
  for(let i=0;i<42000;i++) {
    const x=r()*1024,y=r()*1024;
    c.strokeStyle=r()<.5?'#ffffff44':'#24170638';
    c.beginPath(); c.moveTo(x,y); c.lineTo(x+r()*12-6,y+r()*12-6); c.stroke();
  }
  const map=texture(c);
  map.wrapS=map.wrapT=T.RepeatWrapping;
  return map;
}
const grain=fibre();

/* Sample a bent sheet and close its four exposed edges with narrow side walls. */
export function sheet(w,h,warp,nx=24,ny=32,thickness=.85) {
  const geo=new T.PlaneGeometry(w,h,nx,ny);
  const p=geo.attributes.position;
  for(let i=0;i<p.count;i++) {
    const x=p.getX(i), y=p.getY(i);
    p.setXYZ(i,...warp(x/w,y/h,x,y));
  }
  geo.computeVertexNormals();
  if(!thickness) return geo;
  const pos=Array.from(p.array), uv=Array.from(geo.attributes.uv.array);
  const normal=Array.from(geo.attributes.normal.array), indices=Array.from(geo.index.array);
  const cycle=[];
  for(let i=0;i<nx;i++) cycle.push(i);
  for(let i=0;i<ny;i++) cycle.push(nx+i*(nx+1));
  for(let i=0;i<nx;i++) cycle.push(p.count-1-i);
  for(let i=0;i<ny;i++) cycle.push((ny-i)*(nx+1));
  const start=p.count;
  for(let i=0;i<cycle.length;i++) {
    const j=cycle[i], k=cycle[(i+1)%cycle.length];
    const n=new T.Vector3().fromArray(normal,j*3);
    const side=new T.Vector3().fromBufferAttribute(p,k).sub(new T.Vector3().fromBufferAttribute(p,j)).cross(n).normalize();
    for(const d of [0,thickness]) {
      pos.push(p.getX(j)-d*n.x,p.getY(j)-d*n.y,p.getZ(j)-d*n.z);
      normal.push(...side); uv.push(0,0);
    }
    const a=start+2*i, b=start+2*((i+1)%cycle.length);
    indices.push(a,b,a+1,b,b+1,a+1);
  }
  for(const [name,data,size] of [['position',pos,3],['normal',normal,3],['uv',uv,2]])
    geo.setAttribute(name,new T.Float32BufferAttribute(data,size));
  geo.setIndex(indices);
  return geo;
}

/* Warm key, cool bounce, transmitted light on the verso and scene-specific occlusion. */
export function paper(map,{power=1,kind=0,phase=0}={}) {
  return new T.ShaderMaterial({
    side:T.DoubleSide,
    uniforms:{printMap:{value:map},fibre:{value:grain},power:{value:power},kind:{value:kind},phase:{value:phase},
      bounds:{value:map.userData.bounds || new T.Vector2()},sweep:{value:0},beam:{value:1},shade:{value:null},toKey:{value:new T.Matrix4()}},
    vertexShader:`
      varying vec3 N,P; varying vec2 U;
      void main(){
        U=uv; N=normalize(normalMatrix*normal);
        P=(modelMatrix*vec4(position,1.)).xyz;
        gl_Position=projectionMatrix*viewMatrix*vec4(P,1.);
      }`,
    fragmentShader:`
      uniform sampler2D printMap,fibre,shade;
      uniform mat4 toKey;
      float visibility(vec3 pos) {
        vec3 uvz=(toKey*vec4(pos,1.)).xyz*.5+.5;
        float outside=max(abs(uvz.x-.5),abs(uvz.y-.5));
        if(outside>.5 || uvz.z<.0 || uvz.z>1.) return 1.;
        float lit=0.;
        vec2 dir=vec2(1.,0.);
        for(int i=1;i<=16;i++) {
          dir=mat2(-.73737,-.67549,.67549,-.73737)*dir;
          float d=texture2D(shade,uvz.xy+dir*sqrt(float(i))*.00056).r;
          lit+=smoothstep(-.0025,-.00015,d-uvz.z);
        }
        return mix(lit/16.,1.,smoothstep(.41,.5,outside));
      }
      uniform float power,kind,phase,sweep,beam;
      uniform vec2 bounds;
      varying vec3 N,P; varying vec2 U;
      void main(){
        vec3 n=normalize(N)*(gl_FrontFacing?1.:-1.);
        vec3 albedo=texture2D(printMap,U).rgb;
        if(!gl_FrontFacing) albedo=mix(vec3(.948,.93,.89),albedo,.105);
        float pulp=texture2D(fibre,U*vec2(1.7,2.1)).r-.5;
        float diffuse=dot(n,normalize(vec3(-.48,.78,.62)));
        float rim=pow(1.-abs(n.z),3.);
        vec3 light=vec3(.35,.42,.49)+vec3(.72,.65,.56)*max(diffuse,0.)
          +.24*max(-diffuse,0.)+rim*.16;
        vec3 fog=vec3(.055,.108,.15);
        float density=0.;
        float receiveShaft=1.;
        if(kind<.5) {
          density=1.-exp(-.00048*max(0.,-P.z));
          light*=power;
          light*=.84+.16*smoothstep(-.8,.7,sin(phase+U.x*3.+U.y*3.));
        } else if(kind<1.5) {
          light=vec3(.51,.57,.63)+vec3(.673,.59,.51)*diffuse;
          light*=.45+.55*smoothstep(.0,.072,1.-U.y);
          light*=1.-.065*pow(abs(U.x-.38)*1.55,2.);
        } else if(kind<2.5) {
          float top=smoothstep(-500.,-28.,P.y);
          float occlusion=.22+.78*smoothstep(.0,.94,U.y);
          light*=power*occlusion*(.74+.75*top)*vec3(.83,.94,1.04);
          density=1.-exp(-.00039*max(0.,-P.z));
          fog=vec3(.11,.205,.28);
        } else {
          vec2 offset=(U-vec2(.59,(bounds.x+bounds.y)*.5))/vec2(.58,(bounds.y-bounds.x)*.59);
          float d=length(vec2(offset.x,offset.y-.13*offset.x));
          float mask=(1.-smoothstep(.28,1.14,d+.047*pulp))*beam;
          vec3 stock=vec3(.68,.70,.72)*(.74+.31*diffuse)*(.42+.64*smoothstep(-615.,-135.,P.y));
          vec3 pool=vec3(.57,.915,.785)*(.89+.15*diffuse+pulp*.22);
          light=mix(stock,pool,mask);
          receiveShaft=mask;
        }
        if(sweep>0.) {
          float front=1.-smoothstep(.012,.19,abs(U.x-sweep+.24));
          light+=vec3(.19,.57,.45)*front;
        }
        #ifndef DRAFT
        if(kind==0. || kind==2. || kind==-.5) light*=mix(vec3(.54,.65,.76),vec3(1.),visibility(P));
        #endif
        vec3 rgb=albedo*(light+pulp*.115);
        gl_FragColor=vec4(mix(rgb,fog,density),receiveShaft);
      }`
  });
}

/* Perspective calibrated to pixel coordinates at z = 0. */
export function studio(focal=1650) {
  const scene=new T.Scene();
  const camera=new T.PerspectiveCamera(2*Math.atan(H/(2*focal))*180/Math.PI,W/H,25,32000);
  camera.position.z=focal;
  scene.background=new T.Color('#0e1b26');
  return {scene,camera,focal};
}

/* A distant cyclorama, with a soft pool of bounced light. */
export function sky(scene,paint) {
  const c=drawing(W,H);
  paint(c);
  const map=texture(c);
  scene.background=map;
}

/* Project the key through the bent paper, sampling the blocker depth for soft shadows. */
function shadows(renderer,scene) {
  const size=3072;
  const target=new T.WebGLRenderTarget(size,size,{depthTexture:new T.DepthTexture(size,size)});
  const key=new T.OrthographicCamera(-1850,1850,1850,-1850,100,11000);
  key.position.set(-3100,5100,3600);
  key.lookAt(0,0,0);
  const hidden=[];
  scene.traverse(m=>{
    if(m.isMesh && m.material.transparent) {
      hidden.push(m);
      m.visible=false;
    }
  });
  const background=scene.background;
  scene.background=null;
  scene.overrideMaterial=new T.MeshDepthMaterial({side:T.DoubleSide});
  renderer.setRenderTarget(target);
  renderer.render(scene,key);
  scene.overrideMaterial.dispose();
  scene.overrideMaterial=null;
  scene.background=background;
  for(const m of hidden) m.visible=true;
  const projection=new T.Matrix4().multiplyMatrices(key.projectionMatrix,key.matrixWorldInverse);
  scene.traverse(m=>{
    const uniforms=m.material?.uniforms;
    if(uniforms?.shade) {
      uniforms.shade.value=target.depthTexture;
      uniforms.toKey.value=projection;
    }
  });
  return target;
}

/* Gather a depth-dependent disc at double resolution, then resolve type and film grain. */
export function finish({scene,camera,focal},aperture,overlay=()=>{}) {
  const renderer=new T.WebGLRenderer({preserveDrawingBuffer:true});
  renderer.setSize(W*2,H*2,false);
  const gl=renderer.getContext();
  gl.disable(gl.DITHER);
  const target=new T.WebGLRenderTarget(W*2,H*2,{depthTexture:new T.DepthTexture(2*W,2*H)});
  const key=shadows(renderer,scene);
  renderer.setRenderTarget(target);
  renderer.render(scene,camera);
  renderer.setRenderTarget(null);
  const post=new T.Scene();
  post.add(new T.Mesh(new T.PlaneGeometry(2,2),new T.ShaderMaterial({
    uniforms:{frame:{value:target.texture},depth:{value:target.depthTexture},
      lens:{value:new T.Vector4(camera.near,camera.far,focal,aperture)}},
    vertexShader:`
      varying vec2 U;
      void main(){ U=uv; gl_Position=vec4(position.xy,0.,1.); }`,
    fragmentShader:`
      varying vec2 U;
      uniform sampler2D frame,depth;
      uniform vec4 lens;
      void main(){
        float z=texture2D(depth,U).x;
        float dist=lens.x*lens.y/(lens.y-z*(lens.y-lens.x));
        float blur=min(26.,abs(lens.z/dist-1.)*lens.w);
        vec2 v=U*2.-1.;
        float grain=fract(52.982*fract(dot(gl_FragCoord.xy,vec2(.06711056,.00583715))));
        vec3 col=texture2D(frame,U).rgb;
        if(blur>.5 && z<1.){
          float angle=6.283*grain;
          vec2 dir=vec2(cos(angle),sin(angle));
          for(int i=1;i<=32;i++) {
            dir=mat2(-.73737,-.67549,.67549,-.73737)*dir;
            vec2 tap=U+dir*sqrt(float(i)/32.)*blur/vec2(1920.,1080.);
            col+=texture2D(frame,tap).rgb;
          }
          col/=33.;
        }
        col*=1.-.112*dot(v,v);
        gl_FragColor=vec4(col+(grain-.5)*.032,1.);
      }`
  })));
  renderer.render(post,camera);
  const composite=drawing(W,H,2);
  composite.drawImage(renderer.domElement,0,0,W,H);
  overlay(composite);
  const output=drawing(W,H);
  output.imageSmoothingQuality='high';
  output.drawImage(composite.canvas,0,0,W,H);
  key.dispose();
  target.dispose();
  for(const s of [scene,post]) s.traverse(m=>{
    if(!m.isMesh) return;
    m.geometry.dispose();
    m.material.uniforms?.printMap?.value.dispose();
    m.material.map?.dispose();
    m.material.dispose();
  });
  grain.dispose();
  scene.background.dispose();
  renderer.dispose();
  renderer.forceContextLoss();
  return output.canvas;
}
