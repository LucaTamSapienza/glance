import {T,W,H,studio,sky,sheet,paper,demo,drawing,texture,type,finish,ink,ivory,mint,random} from './studio.js';
import {RoundedBoxGeometry} from 'three/addons/geometries/RoundedBoxGeometry.js';

/* Set a thermal roll using the same numeric fields as the CLI receipt. */
function ticket() {
  const c=drawing(940,1000,3);
  c.fillStyle=ivory;
  c.fillRect(0,0,940,1000);
  const number=n=>n.toLocaleString('en-US');
  const {used_tokens,raw_tokens,saved_pct}=demo.receipt;

  /* Set a monospaced line to a maximum column width. */
  function row(str,x,y,size,weight=400,align='left',width=702) {
    c.font=weight+' '+size+'px Plex';
    c.letterSpacing='0px';
    type(c,str,x,y,Math.min(1,width/c.measureText(str).width)*size,weight,'Plex',align);
  }
  /* Simulate a perforated rule. */
  function rule(y) {
    c.fillStyle=ink;
    for(let i=58;i<880;i+=20)c.fillRect(i,y,12,3);
  }
  row('glance',100,112,43,600);
  row('TOKEN RECEIPT',801,112,26,600,'right');
  rule(135);
  demo.chunks.forEach(({note,anchor,tokens},i)=>{
    const y=179+i*80;
    row(note,90,y,32,600);
    row(anchor,90,y+32,27);
    row(number(tokens),811,y+20,50,600,'right');
  });
  const overhead=used_tokens-demo.chunks.reduce((sum,c)=>sum+c.tokens,0);
  row('question, citations, what was left out',90,439,25,400,'left',590);
  row(number(overhead),811,439,43,600,'right');
  rule(467);
  row(number(used_tokens),117,591,135,600);
  row('tokens used',821,582,57,600,'right');
  row(number(raw_tokens),117,692,83,600);
  row('to read every note',821,686,38,600,'right');
  c.fillStyle=ink;
  c.fillRect(94,730,752,152);
  type(c,saved_pct+'%',139,853,141,600,'Plex','left',mint);
  type(c,'saved',811,841,91,600,'Plex','right',ivory);
  row('example notes, estimated tokens',495,925,34,400,'center');
  const r=random(907);
  for(let i=0;i<190000;i++) {
    c.fillStyle=r()<.5?'#381e101b':'#f9f2de42';
    c.fillRect(r()*940,r()*1000,r()*1.55,r()*.9);
  }
  return texture(c);
}

/* Fold the feed over the lip and let the torn free end turn back towards the lens. */
export function receiptSet(t,draft=false) {
  const set=studio(1770), {scene}=set;
  sky(scene,c=>{
    c.fillStyle='#0e1b26'; c.fillRect(0,0,W,H);
  });
  const rig=new T.Group();
  scene.add(rig);
  rig.rotation.set(.035,-.278,-.079);
  rig.position.set(35,13,-159);
  const key=new T.DirectionalLight('#fff1dc',2.65);
  key.position.set(-5,9,5); scene.add(key);
  const bounce=new T.DirectionalLight('#a2cde7',1.25);
  bounce.position.set(6,4,-2); scene.add(bounce);
  scene.add(new T.HemisphereLight('#cfebff','#25364b',1.2));
  /* Mould the navy printer fascia and the recessed channel. */
  function block(w,h,d,rad,y,z,color,roughness=.65) {
    const m=new T.Mesh(new RoundedBoxGeometry(w,h,d,6,rad),
      new T.MeshStandardMaterial({color,roughness}));
    m.position.set(0,y,z); rig.add(m);
    return m;
  }
  block(3900,2600,100,38,0,-103,'#526c83',.36);
  const wash=new T.PointLight('#dbedfa',136000,2200,1.75);
  wash.position.set(-773,390,690);
  rig.add(wash);
  block(3540,366,125,47,736,-104,'#658099',.36);
  block(3540,270,125,27,-842,-99,'#4d6376',.4);
  block(1240,148,62,31,448,-27,'#7897b6');
  block(1180,94,34,17,448,1,'#35485b');
  block(1110,49,12,6,448,16,'#02080e');
  block(1090,8,7,3,424,23,'#95b2ca');
  const shadow=drawing(1500,1400);
  shadow.fillStyle='#000';
  shadow.filter='blur(87px)';
  shadow.fillRect(397,278,909,1105);
  shadow.filter='blur(15px)';
  shadow.fillRect(283,210,944,172);
  const shade=new T.Mesh(new T.PlaneGeometry(1500,1400),new T.MeshBasicMaterial({
    transparent:true,opacity:.72,map:texture(shadow),depthWrite:false}));
  shade.position.set(0,-26,-51);
  rig.add(shade);
  const path=[];
  let y=448,z=21;
  for(let i=0;i<=1000;i++) {
    path.push([y,z]);
    const a=1.38*Math.exp(-i/67)+.43*Math.sin(i*.0078+.65)+
      .23+1.39*Math.exp((i-1000)/68);
    y-=Math.cos(a); z+=Math.sin(a);
  }
  const geo=sheet(940,1000,(u,v,x)=>{
    const s=Math.round(500-1000*v);
    const [y,z]=path[s];
    const tooth=s===1000 ? 6*(Math.round((u+.5)*188)%2) : 0;
    return [x,y+tooth+5*u*Math.sin(s*.01),z+14*u*u+u*13*Math.sin(.017*s+t-41)];
  },188,draft?64:200,1.35);
  const receipt=new T.Mesh(geo,paper(ticket(),{kind:1}));
  rig.add(receipt);
  return {...set,rig,receipt,shade};
}

/* Print the complete roll for the full-quality still. */
export function render(t) {
  return finish(receiptSet(t),15);
}
