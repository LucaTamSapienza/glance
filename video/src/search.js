import {T,documents,demo,texture,drawing,type,ivory,mint,ink,random} from './studio.js';
import {stage,space,paint,slip,leaf,line,ease,mix,shade,cursor,format} from './motion.js';

/* Set the heading and opening lines of the exact extract, with a folded bottom edge. */
function excerpt(chunk) {
  const c=drawing(820,185,1.25);
  c.fillStyle=ivory;
  c.fillRect(0,0,820,185);
  type(c,chunk.note,28,34,25,400,'Plex');
  line(c,chunk.anchor,87,42,ink,763,600,'Plex',410);
  const words=chunk.text.split('\n').slice(1).join(' ').trim().split(/\s+/);
  for(let i=0;i<2 && words.length;i++) {
    let str='';
    while(words.length && (str+words[0]).length<54) str+=(str?' ':'')+words.shift();
    type(c,str+(i===1&&words.length?'…':''),27,128+i*30,23,400,'Plex');
  }
  return texture(c);
}

/* Stack the chosen printed strips on their source sheets before lifting them. */
function desk() {
  const set=space(),pages=documents(),r=random(127);
  set.loose=Array.from({length:29},(_,i)=>{
    const m=leaf(set,pages[(i+3)%pages.length],468,643,121,.7);
    const x=(r()-.5)*3130,y=(r()-.5)*1460;
    m.rotation.set((r()-.5)*.8,(r()-.5)*.91,r()*2-1);
    return {m,x,y,z:-685-r()*840};
  });
  set.cards=demo.chunks.map((chunk,i)=>{
    const source=leaf(set,pages[i],598,811,44,1.13);
    source.material.uniforms.cut={value:0};
    source.material.fragmentShader='uniform float cut;\n'+source.material.fragmentShader
      .replace('vec3 albedo=texture2D(printMap,U).rgb;',`
        if(U.y>.585 && U.y<.764 && cut>0.) discard;
        vec3 albedo=texture2D(printMap,U).rgb;`);
    const strip=leaf(set,excerpt(chunk),820,185,18,1.34);
    strip.material.uniforms.reveal={value:0};
    strip.material.fragmentShader='uniform float reveal;\n'+strip.material.fragmentShader
      .replace('vec3 albedo=texture2D(printMap,U).rgb;',`
        if(U.x>reveal) discard;
        vec3 albedo=texture2D(printMap,U).rgb;`);
    return {source,strip};
  });
  set.slip=slip(set);
  return set;
}

/* Follow one question from the prompt to a limit, the moving light and three lifted answers. */
export function search(c,t) {
  const set=stage(desk);
  const arrive=ease(19,19.5,t),limit=ease(22.5,23,t),read=ease(25.5,26.5,t);
  const sweep=ease(26,29.5,t), drop=ease(29,32,t), stack=ease(35,36,t);
  const q=set.slip;
  q.position.set(-1770*ease(25.5,26,t),mix(-6,162,limit),138);
  q.scale.setScalar(.912);
  q.rotation.y=(1-arrive)*1.57;
  q.visible=t<26;
  for(const {m,x,y,z} of set.loose) {
    m.position.set(x+Math.sin(t*.57+z)*53,y-2380*drop,z-2100*drop);
    m.material.uniforms.power.value=.32+.41*read-.58*drop;
    m.material.uniforms.sweep.value=t>=26 && t<29.5 ? (1.7*sweep-x/2500) : 0;
  }
  set.cards.forEach(({source,strip},i)=>{
    const lift=ease(29+i*.5,30.5+i*.5,t);
    source.material.uniforms.cut.value=lift;
    const side=i-1;
    const x=side*614, y=-121+side*14;
    const z=-338;
    const fall=lift*lift;
    source.position.set(x,y-1150*(1-read)-1690*fall,z-1680*fall);
    source.rotation.set(-.14-.78*fall,-.25*side,-.087*side);
    source.material.uniforms.power.value=1.09-.76*lift;
    source.material.uniforms.sweep.value=t>=26 && t<30?(sweep*3.5-i)*1.25:0;
    const emerge=ease(26.5+i,27+i,t);
    strip.visible=t>=26.5+i;
    strip.material.uniforms.reveal.value=emerge;
    const zoom=mix(.674,.848,lift)+.023*ease(31.5,35,t);
    strip.scale.set(zoom,zoom*(1-.45*stack),zoom);
    strip.position.set(x*(1-lift),mix(y+141,-98-side*183,lift)+side*183*stack+stack*423,
      mix(z+102,206,lift)+stack*(14-i*8));
    strip.rotation.set(-.13*(1-lift),-.25*side*(1-lift),-.087*side*(1-lift)+.018*side*lift);
    strip.material.uniforms.sweep.value=emerge*1.52;
    strip.material.uniforms.power.value=1.05+.28*emerge;
  });
  paint(c,set,2.4);
  if(t<26) {
    shade(c,154,924,140,.9);
    line(c,t<22.5?'Ask a question.':'Set a token budget.',225,85);
    if(t<19.5) cursor(c,960+arrive*395,546);
    if(t>=23) {
      shade(c,715,846,250);
      line(c,format(Math.round(demo.budget_tokens*ease(23,23.5,t))),734,229,mint);
      line(c,'tokens',835,63,ivory,720,600,'Plex');
    }
  } else if(t<35) {
    shade(c,132,900,222);
    line(c,t<29?'Search your notes.':'Get only what matters.',164,78);
    if(t>=29 && t<32) line(c,demo.query,263,39,ivory,793,600,'Plex');
    if(t>=32) line(c,format(demo.receipt.used_tokens)+' of '+format(demo.budget_tokens)+' tokens',263,51,mint,804,600,'Plex');
    if(t<29.5)cursor(c,170+1580*sweep,279,80);
  }
}
