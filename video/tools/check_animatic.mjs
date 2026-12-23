import { execFileSync } from 'node:child_process';
import assert from 'node:assert/strict';
import { readFileSync, writeFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { join } from 'node:path';
import { fps, cuts, cues, stride, length } from '../src/timeline.js';

const dir=fileURLToPath(new URL('../out/',import.meta.url));
const file=join(dir,'animatic.mp4');
const run=(bin,args)=>execFileSync(bin,args,{encoding:'utf8',maxBuffer:32*1024*1024});
const info=JSON.parse(run('ffprobe',['-v','error','-show_streams','-show_format','-of','json',file]));
const [v]=info.streams;
assert.equal(info.streams.length,1);
assert.deepEqual([v.codec_name,v.pix_fmt,v.width,v.height,v.avg_frame_rate,Number(v.nb_frames),Number(info.format.duration)],
  ['h264','yuv420p',960,540,fps+'/1',length,length/fps]);
const beats=JSON.parse(readFileSync(join(dir,'beats.json'),'utf8'));
assert.deepEqual(beats.cuts,cuts);
assert.deepEqual(beats.cues,cues);
for(const event of [...cuts,...cues]) assert.equal(event.frame,event.beat*stride);
for(let i=1;i<cuts.length;i++) assert.equal(cuts[i].frame,cuts[i-1].endFrame);

/* Count actual bright pixels in every decoded frame, including the cursor alone on black. */
const raw=run('ffmpeg',['-v','error','-xerror','-i',file,'-vf',
  "lutyuv=y='if(gt(val,64),255,0)',signalstats,metadata=print:key=lavfi.signalstats.YAVG:file=-",
  '-an','-f','null','-']);
const values=[...raw.matchAll(/YAVG=([\d.]+)/g)].map(m=>Number(m[1]));
assert.equal(values.length,length);
const worst=Math.min(...values);
const pixels=Math.round(worst*v.width*v.height/255);
assert.ok(pixels>=200,'Nearly blank frame at '+values.indexOf(worst));
const result={width:v.width,height:v.height,codec:v.codec_name,pixelFormat:v.pix_fmt,fps,seconds:length/fps,
  decoded:values.length,audioStreams:0,beats:length/stride,leastBrightFrame:values.indexOf(worst),minPixelsAbove64:pixels};
writeFileSync(join(dir,'verification.json'),JSON.stringify(result,null,2)+'\n');
console.log(result);
