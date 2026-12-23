/* Validate the camera copy against both the reader response and the source vault. */
import {readFile} from 'node:fs/promises';
import {fileURLToPath} from 'node:url';
import {join} from 'node:path';
import assert from 'node:assert/strict';

const root=fileURLToPath(new URL('../',import.meta.url));
const response=await readFile(join(root,'public/answer.txt'),'utf8');
const parts=response.split('\n\nAlso,')[0].trim().split(/\n\n(?=== )/);
const shots=[
  {file:'decisions.md',title:'We moved to one weekly release',
   rows:['Tuesday is the quietest','day in the shops.']},
  {file:'engineering.md',title:'Weekly release',
   rows:['On Tuesday at seven,','release to ten shops that','agreed to go first.']},
  {file:'months/2026-05.md',title:'What happened',
   rows:['The first month with one','release a week. …','Nothing went wrong…']}
];
export const quotes=[];
for (const [i,shot] of shots.entries()){
  const {file,title,rows}=shot;
  const [header,...lines]=parts[i].split('\n');
  const [,name,first,last,anchor]=/^== (.+):(\d+)-(\d+) > (.+)$/.exec(header);
  assert.deepEqual([name,anchor],[file,title]);
  const source=(await readFile(join(root,'vault',file),'utf8')).split('\n');
  const section=source.slice(Number(first)-1,Number(last)).join('\n');
  const passage=lines.join('\n');
  assert.equal(section,'## '+title+'\n\n'+passage,header);
  // A line break in a wrapped paragraph typesets as a space. Keep punctuation and spelling literal.
  const text=passage.replaceAll('\n',' ');
  let offset=0;
  const runs=rows.join(' ').split('…').map(x=>x.trim()).filter(Boolean).map(run=>{
    const from=text.indexOf(run,offset);
    assert.ok(from>=0,'Quotation missing from '+header+' — '+run);
    const original=passage.slice(from,from+run.length);
    assert.equal(original.replaceAll('\n',' '),run);
    assert.ok(section.includes(original));
    offset=from+run.length;
    return {start:from,original};
  });
  quotes.push({...shot,header,passage,runs,after:passage.slice(offset).replace(/^[ ,.]+/,''),
      more:source.slice(Number(last)).join('\n').trim()});
  console.log(header,rows.join(' '));
}
