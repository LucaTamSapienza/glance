import {quotes} from './quotes.mjs';
import {inChrome,root} from '../chrome.mjs';
import {writeFile} from 'node:fs/promises';
import {join} from 'node:path';

const dir=join(root,'out/hero-work/textures');
await inChrome(async (page,check)=>{
  const data=await page.evaluate(async quotes=>{
    const {drawing,type,ivory,random}=await import('/src/studio.js');
    const images={};
    const lines=[];
    /* Print real text into a full-bleed paper texture. */
    function paper(id,w,h,scale=2) {
      const c=drawing(w,h,scale);
      c.fillStyle=ivory;
      c.fillRect(0,0,w,h);
      images[id]=c.canvas;
      return c;
    }
    for(const [id,title] of [['ask','Ask a question.'],['only','Get only what matters.']]){
      const c=drawing(2260,218,2);
      type(c,title,1130,164,154,645,'Fraunces','center','#fff');
      images[id]=c.canvas;
    }
    const search=paper('through',1400,1060);
    const points=quotes[1].passage.split('\n');
    /* Preserve source lines and indent continuations underneath their item text. */
    function printBlock(ctx,source,x,first,limit,columns,size,leading,colour='#283942'){
      let baseline=first;
      for(const line of source.split('\n')){
        if(!line.trim()) continue;
        const heading=line.startsWith('## ');
        const prefix=line.match(/^(?:\d+\.|[-*])\s+/)?.[0]??'';
        const rows=wrap(line.slice(prefix.length),columns-prefix.length);
        if(heading){
          baseline+=leading*.54;
          if(baseline+leading*rows.length>limit) break;
        }
        for(const [j,row] of rows.entries()){
          if(baseline>limit) return false;
          const pad=j?' '.repeat(prefix.length):prefix;
          type(ctx,pad+row,x,baseline,size,heading?700:400,'Plex','left',colour);
          baseline+=leading;
        }
        if(heading) baseline+=leading*.21;
      }
      return true;
    }
    for(const [group,base,limit] of [[points.slice(0,2),96,308],[points.slice(2),764,1010]]){
      if(!printBlock(search,group.join('\n'),110,base,limit,51,35,46,'#435059'))
        throw Error('Reflow search leaf');
    }
    type(search,'glance searches',700,480,134,655,'Fraunces','center');
    type(search,'your notes.',700,646,145,655,'Fraunces','center');
    const strip=paper('askPaper',1420,360);
    type(strip,'why do we release',710,153,95,600,'Plex','center');
    type(strip,'only on Tuesdays?',710,268,95,600,'Plex','center');
    /* Break at spaces without rephrasing and elide only after the last printed word. */
    function wrap(text,max){
      const out=[];
      let s='';
      for(const token of text.trim().split(/\s+/)){
        const longer=s?s+' '+token:token;
        if(longer.length>max){out.push(s);s=token;} else s=longer;
      }
      return [...out,s];
    }
    quotes.forEach(({file,title,passage,runs,rows,after,more,header},i)=>{
      const main=i===0;
      const card=paper('pull'+i,1200,main?342:313);
      type(card,file,600,main?77:i===1?52:62,main?41:46,500,'Plex','center','#283942');
      rows.forEach((s,j)=>type(card,s,600,(main?175:i===1?118:132)+j*(main?99:i===1?64:69),
                               main?73:59,600,'Plex','center'));
      lines.push({file,title,header,rows,runs});
      const top=paper('above'+i,960,494);
      type(top,file,64,76,45,600,'Plex');
      top.fillStyle='#84919a'; top.fillRect(64,109,829,3);
      const before=passage.slice(0,runs[0].start).replace(/(?:^|\n)\d+\.\s*$/,'').trim();
      const label=wrap('## '+title,24);
      label.forEach((s,j)=>type(top,s,64,185+60*j,51,700,'Plex'));
      if(!printBlock(top,before,64,202+60*label.length,469,main?52:45,main?26:30,37))
        throw Error('Reflow above '+file);
      const under=paper('below'+i,960,667);
      printBlock(under,after+'\n\n'+more,64,57,627,main?52:45,main?26:30,39);
    });
    const pulp=paper('sunlit',1800,390,1), rnd=random(2301);
    const pixels=pulp.getImageData(0,0,1800,390);
    for(let i=0;i<pixels.data.length;i+=4){
      const noise=(rnd()+rnd()-1)*43-9;
      for(let j=0;j<3;j++)pixels.data[i+j]+=noise;
    }
    pulp.putImageData(pixels,0,0);
    for(let i=0;i<32000;i++){
      const x=rnd()*1800,y=rnd()*390;
      pulp.beginPath();pulp.moveTo(x,y);
      pulp.quadraticCurveTo(x+10*rnd(),y+10*rnd()-5,x+18*rnd(),y+15*rnd()-7);
      pulp.lineWidth=.55+rnd()*1.9;
      pulp.strokeStyle=rnd()>.43?'#fff9e963':'#50301c3c';pulp.stroke();
    }
    window.prints=images;
    return {lines,assets:Object.keys(images)};
  },quotes);
  for (const id of data.assets){
    const src=await page.evaluate(id=>window.prints[id].toDataURL().split(',')[1],id);
    check();
    await writeFile(join(dir,id+'.png'),Buffer.from(src,'base64'));
  }
  await writeFile(join(dir,'extracts.json'),JSON.stringify(data,null,2));
},{printOnly:true});
