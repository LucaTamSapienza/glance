import {T,drawing,texture,documents} from './studio.js';
import {space,leaf,stage,paint,ease,line,mix,shade} from './motion.js';

const session=await (await fetch('/public/terminal.json')).json();
const [cols,rows]=session.size;
const times=[46,46.6,46.76,46.92,47.08,47.24,47.4,47.56,47.72,48,
  50,50.2,51.5,52,52.16,52.33,52.5,52.8,53,55,55.3,55.5];
const cw=35,ch=62;
if(session.frames.length!==times.length) throw Error('Retime the terminal capture');

/* Rasterise each original cell without reflow, restoring terminal defaults for null colours. */
function grid(ctx,frame,first=0,last=rows) {
  ctx.textAlign='left';
  ctx.textBaseline='alphabetic';
  ctx.font='400 58px Plex';
  for(let y=first;y<last;y++) {
    for(let x=0;x<cols;x++) {
      const [,,bg]=frame.grid[y][x];
      ctx.fillStyle=bg??'#1c272e';
      ctx.fillRect(x*cw,y*ch,cw,ch);
    }
    for(let x=0;x<cols;x++) {
      const [char,fg]=frame.grid[y][x];
      if(!char || char===' ') continue;
      ctx.fillStyle=fg??'#d3c6aa';
      ctx.fillText(char,x*cw,y*ch+50);
    }
  }
}

/* Make a reader plane on a bent stack. Its texture window is the camera crop. */
function reader() {
  const set=space(),pages=documents();
  for(let i=0;i<8;i++) {
    const m=leaf(set,pages[i],622,870,54,.85);
    m.position.set((i%2?1:-1)*(800+i*30),-153,-80-i*38);
    m.rotation.z=(i%2?1:-1)*(.18+.09*i);
  }
  set.ctx=drawing(cols*cw,rows*ch);
  set.map=texture(set.ctx);
  set.map.anisotropy=1;
  set.detail=drawing(12*cw,3*ch,2);
  set.detail.translate(0,-18*ch);
  set.close=texture(set.detail);
  set.close.anisotropy=1;
  const w=1480,h=w*rows*ch/(cols*cw);
  set.screen=new T.Mesh(new T.PlaneGeometry(w,h),new T.MeshBasicMaterial({map:set.map}));
  const surround=new T.Mesh(new T.PlaneGeometry(w+114,h+106),new T.MeshBasicMaterial({color:new T.Color().setRGB(.11,.153,.18)}));
  set.screen.add(surround);
  surround.position.z=-1;
  set.scene.add(set.screen);
  return set;
}

/* Track the captured edit row in both reader and insert mode, then pull back for the save. */
export function terminal(c,t) {
  const set=stage(reader);
  const i=times.findLastIndex(time=>time<=t);
  if(set.lastFrame!==i) {
    grid(set.ctx,session.frames[i]);
    set.map.needsUpdate=true;
    grid(set.detail,session.frames[i],18,21);
    set.close.needsUpdate=true;
    set.lastFrame=i;
  }
  const inwards=ease(46,47,t);
  const travel=ease(47.5,49,t), focus=ease(49,50.5,t), save=ease(54.5,55.5,t);
  const fraction=1-(1-43/cols)*travel-(31/cols)*focus+(31/cols)*save;
  const height=fraction*(1-.23*focus*(1-save));
  const top=mix(0,Math.min(1-height,19.5/rows-height*.5),travel);
  set.map.repeat.set(fraction,height);
  set.screen.material.map=(focus===1 && save===0)?set.close:set.map;
  set.close.repeat.set(1,height*rows/3);
  set.close.offset.set(0,(1-height*rows/3)/2);
  set.screen.scale.y=height/fraction;
  set.map.offset.set(0,1-height-top);
  set.screen.position.set(0,-95,-174*(1-inwards));
  set.screen.rotation.set(.04*(1-travel),-.08*(1-travel),-.016*(1-travel));
  paint(c,set,0);
  shade(c,122,1050,182,.88);
  const copy=t<48?'Plain Markdown.':t<50?'Your agent edits.':t<52?'Read it.':t<55.5?'Fix it.':'Saved.';
  line(c,copy,164,88);

}
