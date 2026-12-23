import {T,W,H,drawing,studio,sky,sheet,paper,documents,type,finish,ivory,random} from './studio.js';

/* A block of sheets, with independently offset deckle lines, sky fill and contact falloff. */
function stack(w,h,d,phase) {
  return new T.Mesh(new T.BoxGeometry(w,h,d),new T.ShaderMaterial({
    uniforms:{phase:{value:phase}},
    vertexShader:`
      varying vec3 P,N; varying vec2 U;
      void main(){
        U=uv; N=normalMatrix*normal;
        P=(modelMatrix*vec4(position,1.)).xyz;
        gl_Position=projectionMatrix*viewMatrix*vec4(P,1.);
      }`,
    fragmentShader:`
      varying vec3 P,N; varying vec2 U; uniform float phase;
      void main(){
        float y=(P.y+sin(P.x*.041+phase)*1.3+sin(P.z*.051)*1.2)/3.7;
        float strata=fract(sin(floor(y)*2.851+phase)*134.87);
        float fringe=(.43*strata+.3*smoothstep(0.,.35,fract(y))-.41)*max(0.,1.-fwidth(y));
        float top=smoothstep(-680.,-160.,P.y);
        float key=max(0.,dot(N,normalize(vec3(-.69,.67,.2))));
        vec3 col=vec3(.23,.29,.34)*(.34+.68*top)*(.56+key+fringe);
        if(N.y>.8) col=vec3(.41,.48,.53)*(.5+.5*top);
        vec3 fog=vec3(.11,.205,.28);
        gl_FragColor=vec4(mix(col,fog,1.-exp(-.00039*max(0.,-P.z))),1.);
      }`
  }));
}

/* Build avenues of paper in perspective, leaving a gap for one selected page. */
export function citySet(t,draft=false) {
  const set=studio(1580),{scene,camera}=set;
  camera.rotation.x=-.109;
  camera.position.z+=32*(t-68);
  const pages=documents(), r=random(716);
  sky(scene,c=>{
    const g=c.createLinearGradient(0,0,0,H);
    g.addColorStop(0,'#09131e'); g.addColorStop(.24,'#142839');
    g.addColorStop(.43,'#35566b'); g.addColorStop(.52,'#172d40'); g.addColorStop(1,'#08141e');
    c.fillStyle=g; c.fillRect(0,0,W,H);
    const haze=c.createRadialGradient(960,480,5,960,480,648);
    haze.addColorStop(0,'#8ca8b629'); haze.addColorStop(1,'#6ac9c000');
    c.fillStyle=haze; c.fillRect(0,0,W,H);
  });
  const street=-677;
  const ground=new T.Mesh(new T.PlaneGeometry(20000,20000),new T.MeshBasicMaterial({color:'#293849'}));
  ground.rotation.x=-Math.PI/2;
  ground.position.y=street;
  scene.add(ground);
  /* Give each tower its own bow, tilt and printed face. */
  function upright(x,z,w,h,angle,hero=false) {
    const bow=hero ? .44 : .08+r()*.62, twist=hero ? .11 : r()*.37-.185;
    const geo=sheet(w,h,(u,v,x,y)=>[x+twist*w*(v+.5)**2,
      y+bow*w*(.065*Math.sin(u*5)+.28*u*u)*(v+.5),
      w*(bow*(u*u-.16)+twist*u*v+.12*Math.sin(v*4+1))],hero?44:9,hero?42:9,z>=-1600?1.4:0);
    const tower=new T.Mesh(geo,paper(pages[hero?0:Math.floor(pages.length*r())],{
      kind:hero?3:2,power:hero?1.23:.36+r()*.46}));
    tower.position.set(x,street+h/2,z);
    tower.rotation.y=angle;
    scene.add(tower);
    if(hero) set.hero=tower;
  }
  /* Curl the loose top leaf away from a layered stack. */
  function pile(x,z,w,h,angle) {
    const g=new T.Group(), d=w*1.36;
    const block=stack(w,h,d,r()*10);
    block.position.y=h/2;
    g.add(block);
    for(let i=0;i<(z>-900?4:1);i++) {
      const curl=r()*.14;
      const leaf=new T.Mesh(sheet(w,d,(u,v,x,y)=>[x,y,
        w*curl*(u+v)**4+1.6*Math.sin(5*u)],10,10,.95),
        paper(pages[Math.floor(12*r())],{kind:-.5,power:.31+i*.053}));
      leaf.rotation.x=-Math.PI/2;
      leaf.position.set(r()*9,h+3+i*4,r()*8);
      leaf.rotation.z=(r()-.5)*.11;
      g.add(leaf);
    }
    g.position.set(x,street,z); g.rotation.y=angle;
    scene.add(g);
  }
  for(let row=0;row<(draft?13:32);row++) {
    const z=-row*257-263;
    const edge=(1580-z)*.67;
    for(let x=-edge;x<edge;x+=165+r()*136) {
      const px=x+r()*78,pz=z+r()*115;
      const w=83+r()*166;
      const h=125+Math.pow(r(),2.8)*(460+105*Math.cos(x*.004));
      const angle=(r()-.5)*2.72;
      if(r()<.22) pile(px,pz,w,h*.64,angle);
      else upright(px,pz,w,h,angle);
    }
  }
  for(let j=0;j<3;j++) {
    const z=j*308;
    for(let x=-1080;x<1150;x+=182+r()*81) {
      if(x>-246&&x<295 || j===1&&x>-580&&x<-104)continue;
      const w=138+r()*142, h=195+r()*272, angle=(r()-.5)*2.34;
      if(r()<.47) pile(x,z,w,h*.81,angle);
      else upright(x,z,w,h,angle);
    }
  }
  upright(-1380,-1670,235,729,.45);
  upright(-1020,-1510,242,683,-1.03);
  upright(1840,-1770,296,785,-.73);
  pile(-830,-462,359,486,.53);
  upright(-29,0,453,660,-.24,true);
  pile(292,412,264,218,-.42);
  pile(-335,563,346,322,.36);
  upright(-618,705,381,558,1.08);
  upright(717,591,333,464,-.95);
  pile(518,650,222,246,-.83);
  pile(-54,801,278,215,.48);
  pile(51,507,205,212,.67);
  /* The shaft converges on the printed face from the right and above the lens. */
  const shaft=new T.Mesh(new T.PlaneGeometry(2500,1550),new T.ShaderMaterial({
    uniforms:{beam:{value:1}},transparent:true,depthWrite:false,blending:T.CustomBlending,
    // The plate stores the printed section mask in destination alpha.
    blendSrc:T.DstAlphaFactor,blendDst:T.OneFactor,
    vertexShader:`
      varying vec3 P;
      void main(){
        P=(modelMatrix*vec4(position,1.)).xyz;
        gl_Position=projectionMatrix*viewMatrix*vec4(P,1.);
      }`,
    fragmentShader:`
      varying vec3 P; uniform float beam;
      void main(){
        float y=P.y+239.;
        float s=(P.x-2.46*y)/(159.-y*.1);
        float ray=1.-smoothstep(.42,1.12,abs(s));
        float mist=(.057*exp(-s*s*.72)+ray*(.174+.014*cos(10.*s)+.01*sin(19.*s)))*
          smoothstep(-22.,49.,y)*(1.-.6*smoothstep(50.,570.,y));
        gl_FragColor=vec4(vec3(.48,.86,.75)*mist*beam,0.);
      }`
  }));
  shaft.position.set(424,0,177); scene.add(shaft);
  set.shaft=shaft;
  return set;
}

/* Hang the final stops outside the optical centre of the printed page. */
export function cityTitle(c) {
  const lines=['Your notes grow.','Your budget doesn’t.'];
  c.font='620 76px Fraunces';
  c.textAlign='left';
  c.letterSpacing='0px';
  lines.forEach((line,i)=>{
    const box=c.measureText(line.slice(0,-1));
    type(c,line,960+(box.actualBoundingBoxLeft-box.actualBoundingBoxRight)/2,
      166+i*88,76,620,'Fraunces','left',ivory);
  });
}

/* Render the city keyframe at full quality. */
export function render(t) {
  return finish(citySet(t),7.5,cityTitle);
}
