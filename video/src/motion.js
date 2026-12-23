import {T,W,H,studio,sky,drawing,type,ivory,mint,ink,sheet,paper,texture,documents,random,demo} from './studio.js';

export const ease=(a,b,t)=>T.MathUtils.smoothstep(t,a,b);
export const mix=T.MathUtils.lerp;
export const format=n=>n.toLocaleString('en-US');
const renderer=new T.WebGLRenderer({preserveDrawingBuffer:true,alpha:false});
renderer.setSize(W/2,H/2,false);
renderer.getContext().disable(renderer.getContext().DITHER);
const target=new T.WebGLRenderTarget(W/2,H/2,{depthTexture:new T.DepthTexture(W/2,H/2)});
const post=new T.Scene();
const lens=new T.Vector2();
post.add(new T.Mesh(new T.PlaneGeometry(2,2),new T.ShaderMaterial({
  uniforms:{image:{value:target.texture},depth:{value:target.depthTexture},lens:{value:lens}},
  vertexShader:`
    varying vec2 U;
    void main(){ U=uv; gl_Position=vec4(position.xy,0.,1.); }`,
  fragmentShader:`
    uniform sampler2D image,depth;
    uniform vec2 lens;
    varying vec2 U;
    void main(){
      float z=texture2D(depth,U).r;
      float coc=min(3.,abs(lens.x*(32000.-31975.*z)/800000.-1.)*lens.y);
      vec2 d=coc/vec2(960.,540.);
      vec3 rgb=texture2D(image,U).rgb;
      if(coc>.45 && z<1.) {
        rgb=(rgb+texture2D(image,U+d).rgb+texture2D(image,U-d).rgb+
          texture2D(image,U+vec2(d.x,-d.y)).rgb+texture2D(image,U+vec2(-d.x,d.y)).rgb)*.2;
      }
      vec2 v=U*2.-1.;
      gl_FragColor=vec4(rgb*(1.-.09*dot(v,v)),1.);
    }`
})));
const cache=new Map();

/* Prepare each stage once. Motion functions assign complete transforms at every sample. */
export function stage(make) {
  if(!cache.has(make)) {
    const set=make();
    set.scene.traverse(m=>{
      if(!m.material?.uniforms?.shade) return;
      m.material.defines={DRAFT:1};
      m.material.uniforms.printMap.value.anisotropy=1;
    });
    cache.set(make,set);
  }
  return cache.get(make);
}

/* Resolve a half-size frame directly with four depth taps and no shadow pass. */
export function paint(c,set,blur=2) {
  lens.set(set.focal,blur);
  renderer.setRenderTarget(target);
  renderer.render(set.scene,set.camera);
  renderer.setRenderTarget(null);
  renderer.render(post,set.camera);
  c.drawImage(renderer.domElement,0,0,W,H);
}

/* Create the shared navy paper stage. */
export function space() {
  const set=studio();
  sky(set.scene,c=>{
    const g=c.createRadialGradient(840,360,0,960,540,1190);
    g.addColorStop(0,'#1b3345'); g.addColorStop(.6,'#102231'); g.addColorStop(1,'#08121c');
    c.fillStyle=g; c.fillRect(0,0,W,H);
  });
  return set;
}

/* Place a bent sheet by its dimensions at the focus distance. */
export function leaf(set,map,w,h,bend=60,light=1) {
  const geo=sheet(w,h,(u,v,x,y)=>[x,y+bend*.09*Math.sin(5*u),bend*(u*u+v*v+.42*Math.sin(5*v+u))],10,14,0);
  const m=new T.Mesh(geo,paper(map,{power:light,kind:-1,phase:1.55}));
  set.scene.add(m);
  return m;
}

/* Centre an optical line and shrink long copy to the protected width. */
export function line(c,str,y,pt=88,color=ivory,width=814,weight=630,font='Fraunces',x=960) {
  c.letterSpacing='0px';
  c.font=weight+' '+pt+'px '+font;
  const size=pt*Math.min(1,width/c.measureText(str).width);
  type(c,str,x,y,size,weight,font,'center',color);
}

/* A travelling paper cursor, reused at the reveal, the search and the signature. */
export function cursor(c,x,y,h=92) {
  c.fillStyle=mint;
  c.beginPath(); c.roundRect(x-h*.18,y-h/2,h*.36,h,h*.062); c.fill();
}

/* Keep lettering clear over moving ink and paper. */
export function shade(c,y,rx,ry,opacity=.96) {
  c.save();
  c.translate(960,y); c.scale(rx,ry);
  const g=c.createRadialGradient(0,0,0,0,0,1);
  g.addColorStop(0,'#081520'); g.addColorStop(.52,'#0b1a26fa'); g.addColorStop(1,'#0b1a2600');
  c.globalAlpha=opacity; c.fillStyle=g; c.fillRect(-1,-1,2,2);c.restore();
}

/* Print the question once on a slip that can travel between stages. */
export function slip(set) {
  const q=drawing(856,130);
  q.fillStyle=ivory; q.fillRect(0,0,856,130);
  line(q,demo.query,81,41,ink,770,600,'Plex',424);
  return leaf(set,texture(q),856,130,32,1.34);
}

/* Two lanes of loose paper feed through the same depth planes before the freeze. */
function wind() {
  const set=space(),pages=documents(),r=random(542);
  set.flock=Array.from({length:104},(_,i)=>{
    const foreground=i>=96, near=i>=78;
    const w=foreground?594:near?370:132+r()*130;
    const m=leaf(set,pages[i%pages.length],w,w*1.36,w*(.19+.44*r()),.74+r()*.44);
    const z=foreground?367+440*r():near?-320*r():-330-1960*r();
    const scale=1-z/set.focal;
    m.scale.setScalar(scale);
    return {m,z,scale,phase:r(),sign:i%2?1:-1,speed:.14+r()*.17,
      offset:foreground?538+128*r():near?350*r()+216:(r()-.5)*1220,
      spin:r()*5,near,foreground};
  });
  set.slip=slip(set);
  return set;
}

/* Accelerate the same sheets through the counter, then arrest their motion on beat 26. */
export function opening(c,t) {
  const set=stage(wind), stop=Math.min(13,t);
  const travel=stop+.058*Math.max(0,stop-4)**2;
  for(const p of set.flock) {
    const {m,z,scale,sign,spin,near,foreground}=p;
    const f=(p.phase+p.speed*travel)%1;
    const x=(f-.5)*3500*sign;
    const drift=near?sign*p.offset:p.offset;
    const y=drift+(.16*x+85*Math.sin(f*6+spin))*(foreground?.32:1);
    m.position.set(x*scale,y*scale,z);
    m.rotation.set(.46*Math.sin(travel*1.4+spin),.7*Math.cos(f*5+spin),spin+travel*.54,'ZXY');
    const falloff=ease(260,805,Math.hypot(x,y*1.32));
    m.material.uniforms.power.value=(.29+.79*falloff)*(near?1.12:.9);
  }
  const exit=ease(3.5,4,t);
  set.slip.position.set(0,-95-950*exit,64+380*exit);
  set.slip.scale.setScalar(.966);
  set.slip.rotation.z=.028-.28*exit;
  set.slip.visible=t<4;
  paint(c,set,t<4?3.5:4.4);
  if(t<4) {
    shade(c,331,837,267);
    ['Your AI agent reads','everything to answer','one question.'].forEach((s,i)=>line(c,s,282+i*84,72));
  } else if(t<13) {
    shade(c,505,885,547);
    line(c,'You pay for every page.',345,78);
    const v=Math.min(1,(t-4)/8);
    const cost=Math.round(demo.receipt.raw_tokens*(.45*v+.55*v*v));
    line(c,format(cost),665,304,ivory,821,700);
    line(c,'tokens',782,66,ivory,780,600,'Plex');
  } else {
    shade(c,524,899,548);
    const settle=ease(13,13.5,t);
    const depart=ease(18.5,19,t);
    if(t>=13.5 && t<18.5) {
      line(c,'glance',520,193);
      if(t>=14) {
        line(c,'a memory layer',674,76);
        line(c,'for AI agents',759,76);
      }
    }
    cursor(c,960+355*settle*(1-depart),mix(450,546,depart),124-38*depart);
  }
}
