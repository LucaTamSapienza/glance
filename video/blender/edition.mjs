/* Print the back half of the film into a separate tray, preserving both earlier print runs. */
import {readFile,mkdir,writeFile} from 'node:fs/promises';
import {join} from 'node:path';
import assert from 'node:assert/strict';
import {root,inChrome} from '../chrome.mjs';

const tray=join(root,'out/hero-work/textures/edition');
await mkdir(tray,{recursive:true});
const brief=await readFile(join(root,'BRIEF.md'),'utf8');
const table=brief.split('\n').filter(s=>s.startsWith('| ')).map(line=>line.slice(1,-1).split('|').map(s=>s.trim()));
const pair=field=>table.find(row=>row[0]===field).slice(1).map(s=>s.split(' (')[0]);
const labels=table.find(row=>row[0].startsWith('Claude Fable'));
const totals=pair('Tokens'),costs=pair('Cost'),answers=pair('Fully right');
const source=brief.match(/"(Claude Fable [^"]*two real vaults\.)"/)[1];
const ratios=totals.map(s=>Number(s.replaceAll(',','')));
const ratio=ratios[1]/ratios[0];
assert.equal(ratio,.48);
const copy={labels,totals,costs,answers,source,ratio};
const session=JSON.parse(await readFile(join(root,'public/terminal.json'),'utf8'));
assert.deepEqual(session.size,[54,18]);
const record=session.frames.map(({label,cursor,grid},i)=>{
  const row=grid.map(line=>line.map(cell=>cell[0]).join('').trimEnd()).find(s=>s.startsWith('Next release:'))??'';
  return {i,label,cursor,row};
});
assert.equal(record[5].row,'Next release: Wednesday at seven.');
assert.equal(record.at(-1).row,'Next release: Tuesday at seven.');
assert.equal(record.filter(f=>f.label==='fix').length,10);

await inChrome(async (page,check)=>{
  const names=await page.evaluate(async copy=>{
    const {drawing,type,ink,ivory}=await import('/src/studio.js');
    const capture=await (await fetch('/public/terminal.json')).json();
    const [cols,rows]=capture.size;
    const sheets={};
    const lines={half:'Half the tokens.',halfThe:'Half the',tokens:'tokens.',same:'Just as many right answers.',
      agent:'Your agent writes.',last:'You have the last word.',plain:'All in plain Markdown.',
      thousands:'Thousands of notes.',one:'One',dot:'.',memory:'Give your agent a memory.'};
    for(const [name,line] of Object.entries(lines)){
      const ctx=drawing(2600,214,1);
      type(ctx,line,1300,157,154, name==='memory'?535:655,'Fraunces','center','#fff');
      if(ctx.measureText(line).width>=2592) throw Error(line);
      sheets[name]=ctx.canvas;
    }
    /* Real note lines on two rolls, the same point size and paper width throughout. */
    const {notes,random}=await import('/src/studio.js');
    const words=await (await fetch('/public/answer.txt')).text();
    const text=words.split('\n\nAlso,')[0].split(/\n\n(?=== )/).map(s=>s.split('\n').slice(1).join('\n'));
    const full=['decisions.md','engineering.md','months/2026-05.md'].map(n=>notes.find(v=>v.name===n).text);
    function sheet(id,w,h){
      const ctx=drawing(w,h,2);
      ctx.fillStyle=ivory;
      ctx.fillRect(0,0,w,h);
      sheets[id]=ctx.canvas;
      return ctx;
    }
    function rule(ctx,y,w){
      ctx.fillStyle=ink;
      ctx.fillRect(60,y,w-120,3);
    }
    for(let i=0;i<2;i++){
      const label=copy.labels[i+1].toLowerCase();
      const h=i?1200:2500;
      const ctx=sheet('roll'+i,900,h);
      type(ctx,label,450,148,85,600,'Plex','center');
      rule(ctx,196,900);
      let y=249;
      // Join soft line breaks inside a paragraph. Preserve headings and item boundaries.
      const paragraphs=[];
      for(const line of (i?text:full).join('\n\n').split('\n')){
        if(!line.trim()||/^(?:#|\d+\. |[-*] )/.test(line)||!paragraphs.at(-1)||paragraphs.at(-1).startsWith('#'))
          paragraphs.push(line.trim());
        else paragraphs[paragraphs.length-1]+=' '+line.trim();
      }
      printRows: for(const row of paragraphs){
        if(!row.trim())continue;
        const heading=row.startsWith('#');
        const prefix=row.match(/^\d+\. /)?.[0]??'';
        let line='';
        for(const word of row.split(' ')){
          if(y>h-407)break printRows;
          if(line.length+word.length>44){
            type(ctx,line,60,y,28,heading?600:400,'Plex');
            y+=35;
            line=' '.repeat(prefix.length);
          }
          line+=(line.trim()?' ':'')+word;
        }
        if(y>h-407)break;
        type(ctx,line,60,y,28,heading?600:400,'Plex');
        y+=35;
        if(y>h-490)break;
      }
      rule(ctx,h-369,900);
      type(ctx,copy.totals[i],450,h-168,184,600,'Plex','center');
      type(ctx,'tokens',450,h-40,72,400,'Plex','center');
      for(const stamped of [false,true]){
        const card=sheet((stamped?'stamped':'bill')+i,1150,1150);
        type(card,label,575,131,84,600,'Plex','center');
        rule(card,185,1150);
        for(const [j,key] of ['tokens','cost'].entries()){
          type(card,key,64,337+157*j,73,400,'Plex');
          type(card,[copy.totals[i],copy.costs[i]][j],1086,337+157*j,102,600,'Plex','right');
        }
        rule(card,558,1150);
        type(card,'right answers',575,682,74,400,'Plex','center');
        if(!stamped) continue;
        card.save();card.translate(575,891);card.rotate(i?.067:-.045);
        card.strokeStyle='#105749';card.lineWidth=17;
        card.beginPath();card.roundRect(-439,-146,878,292,35);card.stroke();
        type(card,copy.answers[i],0,48,150,600,'Plex','center','#0c584c');
        card.restore();
        const rng=random(914+i);
        const dye=card.getImageData(0,1436,2300,864);
        for(let p=0;p<dye.data.length;p+=4){
          if(dye.data[p]>180) continue;
          const x=(p/4)%2300,y=Math.floor(p/9200);
          const edge=i?x:2300-x;
          const corner=Math.max(0,1-Math.hypot(edge-255,y-170)/359);
          const press=.08+.054*Math.sin(x*.023+y*.013)+.04*Math.sin(y*.171-x*.026);
          const fade=Math.min(.96,press+(rng()**6)*.51+corner*(.18+rng()*.82));
          for(let j=0;j<3;j++) dye.data[p+j]+=(239-dye.data[p+j])*fade;
        }
        card.putImageData(dye,0,1436);
      }
    }
    const note=sheet('credit',1640,218);
    const pivot=copy.source.indexOf('64 hard');
    for(const [i,s] of [copy.source.slice(0,pivot).trim(),copy.source.slice(pivot)].entries())
      type(note,s,820,87+84*i,67,500,'Plex','center');
    const foot=drawing(3600,108,1);
    type(foot,copy.source,1800,79,86,400,'Plex','center','#fff');
    sheets.fine=foot.canvas;
    // A large-print excerpt from the same note, sized for the tiny illuminated roof.
    const selected=sheet('window',960,690);
    const quote='Tuesday is the quietest day in the shops.';
    if(!full[0].replace(/\s+/g,' ').includes(quote)) throw Error('Missing rooftop quote');
    type(selected,'# Decisions',66,135,105,600,'Plex');
    rule(selected,193,960);
    for(const [j,row] of ['Tuesday is the','quietest day in','the shops.'].entries())
      type(selected,row,66,330+j*134,85,600,'Plex');
    const edges=sheet('edges',720,1200);
    const rand=random(2312);
    for(let y=0;y<1200;){
      const h=1+rand()*5;
      const v=Math.floor(110+rand()*115);
      edges.fillStyle='rgb('+v+','+(v-3)+','+(v-12)+')';
      edges.fillRect(0,y,720,h);
      y+=h;
    }
    /* Use the captured grid verbatim. Each cell has its original foreground and background. */
    function terminal(index,paper){
      const ctx=drawing((cols+2)*42,(rows+2)*76);
      ctx.fillStyle=paper?ivory:'#1c272e';
      ctx.fillRect(0,0,(cols+2)*42,(rows+2)*76);
      ctx.translate(42,76);
      const frame=capture.frames[index];
      if(paper){ ctx.fillStyle=ivory;ctx.fillRect(0,0,cols*42,rows*76); }
      ctx.font='400 70px Plex, Menlo, Apple Symbols, monospace';
      for(let y=0;y<rows;y++){
        if(paper&&y>=17) continue;
        for(let x=0;x<cols;x++){
          const bg=frame.grid[y][x][2];
          ctx.fillStyle=paper?ivory:(bg??'#1c272e');
          ctx.fillRect(x*42,y*76,42,76);
        }
        for(let x=0;x<cols;x++){
          const [ch,fg]=frame.grid[y][x];
          ctx.fillStyle=paper?ink:(fg??'#d3c6aa');
          if(ch==='◌'){
            ctx.save();
            ctx.font='400 54px "Apple Symbols", "Arial Unicode MS", Menlo, monospace';
            ctx.fillText(ch,x*42,y*76+56,41);
            ctx.restore();
          } else {
            if(paper) ctx.font=(y===0||y===5||y===15?'600':'400')+' 67px Plex';
            ctx.fillText(ch,x*42,y*76+60);
          }
        }
      }
      return ctx.canvas;
    }
    window.printEdition=id=>{
      const sheet=id.startsWith('capture')?terminal(Number(id.slice(7)),false):
        id==='paper'?terminal(18,true):sheets[id];
      return sheet.toDataURL().split(',')[1];
    };
    return [...Object.keys(sheets),'paper',...capture.frames.map((_,i)=>'capture'+String(i).padStart(2,'0'))];
  },copy);
  for(const id of names){
    const png=await page.evaluate(id=>window.printEdition(id),id);
    check();
    await writeFile(join(tray,id+'.png'),Buffer.from(png,'base64'));
  }
},{printOnly:true});
await writeFile(join(tray,'edition.json'),JSON.stringify({copy,record},null,2));
console.log(copy,record[5],record[18],record[21]);
