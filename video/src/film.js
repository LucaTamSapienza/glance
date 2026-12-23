import {W,H,drawing,ivory,mint,documents,type} from './studio.js';
import {at} from './timeline.js';
import {stage,paint,ease,opening,line,cursor,shade,space,leaf} from './motion.js';
import {search} from './search.js';
import {receiptSet} from './receipt.js';
import {numbersSet,numberTitle} from './numbers.js';
import {terminal} from './terminal.js';
import {citySet,cityTitle} from './city.js';

const output=drawing(W,H,.5);

/* Preserve the printed texture as it moves through the fixed curved feed. */
function roll() {
  const set=receiptSet(40,true);
  const shader=set.receipt.material;
  shader.uniforms.feed={value:1};
  shader.fragmentShader='uniform float feed;\n'+shader.fragmentShader
    .replace('vec3 albedo=texture2D(printMap,U).rgb;',`
      if(1.-U.y>feed) discard;
      vec3 albedo=texture2D(printMap,vec2(U.x,U.y+feed-1.)).rgb;`);
  return set;
}

/* Match the paper to the slot, feed the total, then push onto the dark savings band. */
function receipt(c,t) {
  const set=stage(roll);
  const feed=.18+.82*ease(36,37.5,t);
  set.receipt.material.uniforms.feed.value=feed;
  set.shade.scale.y=feed;
  set.shade.position.y=-26+670*(1-feed);
  const move=ease(37.5,40.5,t), punch=ease(40.5,41,t);
  set.camera.zoom=.94+.09*move+.50*punch;
  set.camera.position.y=110*(1-feed)-53*move-142*punch;
  set.camera.updateProjectionMatrix();
  paint(c,set,1.3);
}

/* Fan the cutouts into place and hold the read through the next two bars. */
const figures=()=>numbersSet(43,true);
function numbers(c,t) {
  const set=stage(figures);
  const enter=ease(41,41.5,t), leave=ease(45.5,46,t);
  set.figure.scale.setScalar(1+.056*(1-enter)-.08*leave);
  set.figure.rotation.x=-.37*(1-enter);
  set.figure.position.y=leave*425;
  set.camera.position.z=set.focal-52*(1-enter)+70*leave;
  paint(c,set,1.7);
  c.save();
  c.translate(0,565*leave+59*(1-enter));
  if(t>=42) numberTitle(c,set.support);
  else line(c,'fewer tokens',713,113,ivory,821,655);
  c.restore();
}

/* Match the clients to the central page and pull back until the skyline is in view. */
const skyline=()=>citySet(68,true);
function city(c,t) {
  const set=stage(skyline);
  const travel=ease(62,71.5,t), beam=ease(64.5,65.5,t);
  const center=ease(72.5,73,t);
  set.camera.position.z=1100+745*travel;
  set.camera.position.y=-131*(1-travel);
  set.camera.position.x=-48*(1-travel);
  set.camera.zoom=1.48-.48*ease(62,66.5,t);
  set.camera.updateProjectionMatrix();
  set.hero.material.uniforms.beam.value=beam;
  set.shaft.material.uniforms.beam.value=beam;
  paint(c,set,2.1);
  if(t<62) {
    shade(c,500,1100,850,.99);
    line(c,'Works with',382,78);
    const word=t<58.5?'Claude Code':t<60?'Cursor':'any MCP client';
    const beat=t<58.5?57:t<60?58.5:60;
    line(c,word,626,164+28*(1-ease(beat,beat+.25,t)),mint);
  } else if(t>=66) {
    c.save(); c.translate(0,-308*(1-ease(66,66.5,t)));cityTitle(c);c.restore();
  }
  if(t>=72.5) cursor(c,960,540,center*138);
}

/* Type the name from a single cursor and keep the sign-off on screen. */
function end(c,t) {
  c.fillStyle='#000'; c.fillRect(0,0,W,H);
  const count=Math.max(0,Math.min(6,Math.floor((t-74)*4)+1));
  const name='glance'.slice(0,count);
  const rise=ease(75.5,76,t);
  c.font='650 191px Fraunces'; c.letterSpacing='0px';
  const w=c.measureText(name).width;
  const start=960-c.measureText('glance').width/2-26;
  const y=600-66*rise;
  if(count) type(c,name,start,y,191,650,'Fraunces','left',ivory);
  cursor(c,960+(start+40-960)*ease(73.5,74,t)+w,y-60,138);
  if(t>=76) line(c,'Give your agent a memory.',696,72);
}

/* Carry a real folded sheet across both sides of the match cuts at the reader. */
function turn() {
  const set=space();
  set.page=leaf(set,documents()[0],2470,1990,190,1.1);
  return set;
}

/* Render this foreground pass over the outgoing and incoming camera views. */
function pageTurn(c,t,cut) {
  const phase=ease(cut-.32,cut+.32,t);
  if(phase<=0 || phase>=1) return;
  const set=stage(turn);
  const x=(phase-.5)*6750;
  set.page.position.set(x,0,210);
  set.page.rotation.set(.13,-.37+.65*phase,.093);
  c.save();
  c.beginPath();
  const edge=x*1.14;
  c.moveTo(960+edge-1140,0); c.lineTo(960+edge+1050,0);
  c.lineTo(960+edge+1120,H); c.lineTo(960+edge-1040,H); c.closePath();
  c.clip();
  paint(c,set,3.8);
  c.restore();
}

/* Select a deterministic frame by absolute frame number. No playback clock is involved. */
export function frame(index) {
  const {name,t}=at(index);
  output.save();
  output.clearRect(0,0,W,H);
  switch(name) {
    case 'storm': case 'counter': case 'freeze': opening(output,t); break;
    case 'search': search(output,t); break;
    case 'receipt': receipt(output,t); break;
    case 'numbers': numbers(output,t); break;
    case 'terminal': terminal(output,t); break;
    case 'clients': case 'city': city(output,t); break;
    case 'end': end(output,t); break;
  }
  for(const time of [46,57]) pageTurn(output,t,time);
  output.restore();
  return output.canvas;
}
