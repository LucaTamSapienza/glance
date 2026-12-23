import {T,W,H,studio,sky,random,documents,demo,sheet,paper,drawing,texture,type,finish,ivory,ink} from './studio.js';

/* Layer crosswinds behind the headline and just in front of the query. */
export function render(t) {
  const set=studio(), {scene,focal}=set, r=random(817), dt=t-2;
  const pages=documents();
  sky(scene,c=>{
    const g=c.createRadialGradient(960,510,10,960,510,980);
    g.addColorStop(0,'#0c1823'); g.addColorStop(.52,'#142838'); g.addColorStop(1,'#335469');
    c.fillStyle=g; c.fillRect(0,0,W,H);
  });
  /* Place by the projected centre and projected unbent width at the reference time. */
  function fly(x,y,z,w,roll,pitch,yaw,curl,level,index) {
    const k=1-z/focal, phase=r()*6.28, twist=(r()-.5)*.87;
    const geo=sheet(w,w*1.37,(u,v,x,y)=>{
      const a=v*curl;
      return [x+w*.06*Math.sin(3*v+phase),
        (w*1.37/curl)*Math.sin(a),w*(1.37*(1-Math.cos(a))/curl+twist*u*v+.21*u*u+.035*Math.sin(6*u+phase))];
    },w>300?24:8,w>300?40:14,w>220?1.1:0);
    const m=new T.Mesh(geo,paper(pages[index%pages.length],{power:level,phase}));
    m.scale.setScalar(k);
    m.position.set(x*k,-y*k,z);
    m.rotation.set(pitch+dt*.43,yaw+dt*.47,roll+dt*.68,'ZXY');
    scene.add(m);
  }
  for(let i=0;i<490;i++) {
    const d=r(), x=(r()-.5)*2230, y=(r()-.5)*1360, z=-5200+4740*d;
    const fade=T.MathUtils.smoothstep(Math.max(Math.abs(x)/550,Math.abs(y+140)/320),.64,1.3);
    fly(x,y,z,42+167*d*d,.44+(r()-.5)*2.34,r()*3.14,r()*3.14,
      .6+2.35*r(),(.36+.85*r())*(.28+.72*fade),i);
  }
  for(const args of [
    [-699,-188,-157,501,.44,.33,-.25,2.4,1.23,1],
    [712,-122,-75,501,-.7,.1,.4,-1.84,1.13,0],
    [268,428,-101,403,.98,-.36,.41,2.59,1.21,4],
    [-231,277,-310,362,.55,.09,.38,1.68,.74,2],
    [-163,-487,-251,392,-.44,-.38,.55,2.69,.99,5],
    [-516,193,119,341,.67,.34,-.53,2.46,1.26,3],
    [584,211,272,310,1.11,-.26,.54,-1.93,1.03,7],
    [-776,385,692,533,-.71,.47,-.25,-2.16,1.1,9],
    [818,-472,778,625,-.96,-.41,.63,2.74,1.15,10],
    [-188,527,881,572,.98,.89,-.32,-2.27,.93,6],
    [547,516,958,569,1.04,-.7,.31,2.14,.91,4]
  ]) fly(...args);
  const c=drawing(856,130,3);
  c.fillStyle=ivory; c.fillRect(0,0,856,130);
  type(c,demo.query,417,82,41,600,'Plex','center',ink,0);
  c.fillRect(427+c.measureText(demo.query).width/2,40,5,51);
  const slip=new T.Mesh(sheet(856,130,(u,v,x,y)=>[x,y+15*Math.sin(5*u),35*Math.sin(6*u)+u*v*30],96,8,2),
    paper(texture(c),{kind:-1,power:1.32,phase:.3}));
  slip.position.y=-106;
  scene.add(slip);
  return finish(set,12,c=>{
    c.save(); c.translate(960,339); c.scale(1,.423);
    const g=c.createRadialGradient(0,0,12,0,0,671);
    g.addColorStop(0,'#0e1b26d6'); g.addColorStop(.52,'#0e1b26bf');g.addColorStop(1,'#0e1b2600');
    c.fillStyle=g; c.fillRect(-960,-850,W,1700); c.restore();
    ['Your AI agent reads','everything to answer','one question.'].forEach((line,i)=>
      type(c,line,960,296+i*84,70,650,'Fraunces','center',ivory));
  });
}
