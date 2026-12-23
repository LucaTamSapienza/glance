import {T,W,H,studio,sky,random,documents,demo,sheet,paper,drawing,texture,type,
  finish,ivory,mint,notes,medianMs} from './studio.js';

/* Die-cut a raised stack of paper from the exact headline glyphs. */
function cutout(scene,text,draft) {
  const face=drawing(850,430,3);
  face.font='840 500px Fraunces';
  face.letterSpacing='0px';
  const size=500*Math.min(.94,745/face.measureText(text).width);
  type(face,text,416,388,size,840,'Fraunces','center',ivory,0);
  const pulp=random(67);
  face.globalCompositeOperation='source-atop';
  for(let i=0;i<86000;i++) {
    face.fillStyle=pulp()<.5?'#69543b24':'#ffffff65';
    face.fillRect(850*pulp(),430*pulp(),.52+1.63*pulp(),.6);
  }
  const map=texture(face);
  const geo=sheet(850,430,(u,v,x,y)=>[x,y,28*u*u+8*Math.sin(v*4+u*3)],60,36,0);
  for(let i=draft?3:0;i<48;i+=draft?4:1) {
    const m=new T.Mesh(geo,new T.ShaderMaterial({
      uniforms:{printMap:{value:map},tint:{value:new T.Vector3(...(i===47?[1.08,1.08,1.07]:
        [.32+i*.006,.4+i*.005,.42+i*.005]).map(v=>v*(i%3===0?.81:1)))}},
      vertexShader:`
        varying vec2 U; varying vec3 N;
        void main(){
          U=uv; N=normalMatrix*normal;
          gl_Position=projectionMatrix*modelViewMatrix*vec4(position,1.);
        }`,
      fragmentShader:`
        varying vec2 U; varying vec3 N;
        uniform sampler2D printMap;
        uniform vec3 tint;
        void main(){
          vec4 texel=texture2D(printMap,U);
          if(texel.a<.5) discard;
          float key=dot(normalize(N),normalize(vec3(-.6,.6,.75)));
          gl_FragColor=vec4(texel.rgb*tint*(.57+.59*key-.047*pow(abs(U.x-U.y),2.)),1.);
        }`
    }));
    m.position.set((47-i)*.42,164-(47-i)*.65,i-47);
    scene.add(m);
  }
}

/* Put a single typographic object between two banks of loose leaves. */
export function numbersSet(t,draft=false) {
  const set=studio(), {scene}=set, r=random(84), pages=documents();
  const {raw_tokens,used_tokens}=demo.receipt;
  const ratio=Math.round(raw_tokens/used_tokens)+'x';
  const support=notes.length+' notes  /  '+(medianMs/1000).toFixed(2)+' seconds  /  no index';
  sky(scene,c=>{
    const g=c.createRadialGradient(789,311,23,960,484,1013);
    g.addColorStop(0,'#274256'); g.addColorStop(.79,'#101e29');g.addColorStop(1,'#08101b');
    c.fillStyle=g; c.fillRect(0,0,W,H);
    if(!draft) {
      c.filter='blur(34px)';
      type(c,ratio,998,616,476,840,'Fraunces','center','#030911c9',0);
    }
  });
  for(const side of [-1,1]) {
    for(let i=0;i<27;i++) {
      const w=535+r()*86, h=1.38*w;
      const bend=67+120*r();
      const mesh=new T.Mesh(sheet(w,h,(u,v,x,y)=>[x,y,bend*(u+v)**2+15*Math.sin(6*v+2*u)],24,32),
        paper(pages[i%pages.length],{power:.69+.38*r(),phase:2*r()}));
      const z=-432+32*i, scale=1-z/set.focal;
      mesh.position.set(side*(904+132*r())*scale,(i%2===0?364:-419)*scale,z);
      mesh.scale.setScalar(scale);
      mesh.rotation.set(.16+r()*.26,-side*(.21+r()*.37),side*(.32+r()*.41),'ZXY');
      scene.add(mesh);
    }
  }
  const figure=new T.Group();
  scene.add(figure);
  cutout(figure,ratio,draft);
  return {...set,figure,support};
}

/* Hold the unit, measurement and qualifier beneath the die-cut figure. */
export function numberTitle(c,support) {
  type(c,'fewer tokens',960,713,113,655,'Fraunces','center',ivory);
  type(c,support,960,827,42,600,'Fraunces','center',mint);
  type(c,'example notes, estimated tokens',960,908,32,400,'Plex','center',ivory);
}

/* Resolve the full paper stack. */
export function render(t) {
  const set=numbersSet(t);
  return finish(set,12,c=>numberTitle(c,set.support));
}
