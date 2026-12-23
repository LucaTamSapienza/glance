import {inChrome,root} from '../chrome.mjs';
import {writeFile,mkdir,readFile} from 'node:fs/promises';
import {join} from 'node:path';

const dir=join(root,'out/hero-work/textures');
await mkdir(dir,{recursive:true});
const src=await readFile(join(root,'src/studio.js'),'utf8');
await inChrome(async (page,check)=>{
  // Use the original local typesetter at double density without changing the web renderer.
  await page.setRequestInterception(true);
  page.on('request',req=>req.url().endsWith('/src/studio.js') ?
    req.respond({contentType:'text/javascript',body:src.replace('680,932,1.5','680,932,3')+'\nexport {grain};'}) :
    req.continue());
  const info=await page.evaluate(async ()=>{
    const {drawing,documents,grain,type,demo,ivory}=await import('/src/studio.js');
    const pages=documents();
    const images={pulp:grain.image};
    pages.forEach(({image},i)=>images['page'+i]=image);
    const mask=(name,word,w,h,size,base,weight)=>{
      const ctx=drawing(w,h,3);
      type(ctx,word,w/2,base,size,weight,'Fraunces','center','#fff');
      images[name]=ctx.canvas;
    };
    mask('name','glance',1000,400,304,285,660);
    mask('promise','A memory layer for AI agents',1640,155,108,114,535);
    const text=demo.query;
    if(text!=='why do we release only on Tuesdays?') throw Error('Check demo question');
    const slip=drawing(1600,216,2);
    slip.fillStyle=ivory;
    slip.fillRect(0,0,1600,216);
    type(slip,text,90,132,66,600,'Plex');
    images.question=slip.canvas;
    for(const [i,t] of ['Your AI agent','reads too much.'].entries()){
      const span=i?1280:1440;
      const c=drawing(span,260,2);
      c.fillStyle=ivory;
      c.fillRect(0,0,span,260);
      type(c,t,span/2,178,i?148:178,660,'Fraunces','center');
      images['line'+i]=c.canvas;
    }
    window.prints=images;
    return {text,start:90/1600,step:slip.measureText(text).width/text.length/1600,
      pages:pages.length,assets:Object.keys(images)};
  });
  for (const id of info.assets) {
    const png=await page.evaluate(id=>window.prints[id].toDataURL().split(',')[1],id);
    await writeFile(join(dir,id+'.png'),Buffer.from(png,'base64'));
    check();
  }
  await writeFile(join(dir,'print.json'),JSON.stringify(info,null,2));
  console.log(info);
},{printOnly:true});
