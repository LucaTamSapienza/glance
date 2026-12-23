import { mkdir, writeFile } from 'node:fs/promises';
import { join } from 'node:path';
import { inChrome, root } from './chrome.mjs';

const times={storm:2,receipt:40,numbers:43,city:68};
const names=process.argv.length>2 ? process.argv.slice(2) : Object.keys(times);
const output=join(root,'out/stills');
await mkdir(output,{recursive:true});
await inChrome(async (page,check)=>{
  for (const name of names) {
    if(!Object.hasOwn(times,name)) throw Error('Expected storm, receipt, numbers or city');
    const start=performance.now();
    const png=await page.evaluate(async (name,time)=>{
      const scene=await import('/src/'+name+'.js');
      return scene.render(time).toDataURL('image/png').split(',')[1];
    }, name,times[name]);
    check();
    if(!png) throw Error('No frame');
    await writeFile(join(output,name+'.png'),Buffer.from(png,'base64'));
    console.log(name,Math.round(performance.now()-start),'ms');
  }
});
