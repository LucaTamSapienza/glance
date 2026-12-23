import { mkdir, writeFile, rename } from 'node:fs/promises';
import { join } from 'node:path';
import { spawn, execFileSync } from 'node:child_process';
import { once } from 'node:events';
import { inChrome, root } from './chrome.mjs';
import { bpm,fps,stride,cuts,cues,length } from './src/timeline.js';

const args=process.argv.slice(2);
const review=args[0]==='--review';
const pass=review?args[1]:null;
if(review && !/^[a-zA-Z0-9_-]+$/.test(pass||'')) throw Error('Use --review pass-name');
const range=review?args.slice(2):args;
const from=Math.round(Number(range[0]??0)*fps), to=Math.round(Number(range[1]??length/fps)*fps);
if(!(0<=from && from<to && to<=length) || range.length>2)
  throw Error('Use npm run animatic -- [--review pass-name] [startSeconds endSeconds]');
const out=join(root,'out'), dir=review?join(out,'review',pass):out;
await mkdir(dir,{recursive:true});
await writeFile(join(out,'beats.json'),JSON.stringify({
  fps,bpm,framesPerBeat:stride,frames:length,seconds:length/fps,cuts,cues
},null,2)+'\n');
const frames=new Set();
for(let i=from;i<to;i+=review?stride:1)frames.add(i);
const edits=[...cuts.slice(1).map(s=>s.frame),...cues.map(c=>c.frame)].sort((a,b)=>a-b);
const transitions=edits.filter(f=>f>=from+2 && f<to-1).map(f=>[f-2,f-1,f,f+1]);
const samples=review?[...frames]:[];
if(review) {
  for(const f of transitions.flat()) frames.add(f);
  frames.add(to-1);
}
const base=range.length?'range-'+from+'-'+to:'animatic';
const file=join(dir,base+'.mp4'), temp=join(dir,base+'.partial.mp4');
const jpg=i=>join(dir,String(i).padStart(4,'0')+'.jpg');
const start=performance.now();
let ff,done;
try {
  if(!review) {
    ff=spawn('ffmpeg',['-hide_banner','-loglevel','error','-y','-f','image2pipe','-framerate',String(fps),
      '-vcodec','mjpeg','-i','pipe:0','-an','-c:v','libx264','-preset','veryfast','-crf','17',
      '-vf','scale=in_range=full:out_range=tv:out_color_matrix=bt709,format=yuv420p',
      '-colorspace','bt709','-color_primaries','bt709','-color_trc','bt709','-movflags','+faststart',temp],
      {stdio:['pipe','ignore','inherit']});
    done=once(ff,'close');
  }
  await inChrome(async (page,check)=>{
    await page.evaluate(async ()=>{window.frame=(await import('/src/film.js')).frame;});
    for(const i of [...frames].sort((a,b)=>a-b)) {
      const data=await page.evaluate(i=>window.frame(i).toDataURL('image/jpeg',.965).split(',')[1],i);
      check();
      if(!data) throw Error('Missing frame '+i);
      const bytes=Buffer.from(data,'base64');
      if(review) await writeFile(jpg(i),bytes);
      else if(!ff.stdin.write(bytes)) await once(ff.stdin,'drain');
      if(i%150===0) console.log(i+'/'+to,Math.round((performance.now()-start)/1000)+'s');
    }
  });
  if(ff) {
    ff.stdin.end();
    if((await done)[0]!==0) throw Error('ffmpeg failed');
    await rename(temp,file);
    console.log(file);
  }
} finally {
  if(ff && ff.exitCode===null) ff.kill();
}

/* Contact sheets share the same encoded frames as the range preview. */
function sheet(name,list,columns,width) {
  if(!list.length) return;
  execFileSync('magick',['montage',...list.map(jpg),'-tile',columns+'x','-geometry',width+'x'+(width*9/16)+'+1+1',
    '-background','#50616b','-quality','94',join(dir,name+'.jpg')]);
}
if(review) {
  for(const cut of cuts) {
    const list=samples.filter(i=>i>=cut.frame && i<cut.endFrame);
    sheet(cut.name,list,Math.min(5,list.length),cut.name==='terminal'?256:208);
  }
  for(let i=0;i<transitions.length;i+=10) sheet('edits-'+i,transitions.slice(i,i+10).flat(),4,192);
}
console.log(frames.size,'frames in',((performance.now()-start)/1000).toFixed(2),'s');
