/* All cuts and musical cues use zero-based beats. End frames are exclusive. */
export const fps=30, bpm=120, stride=fps*60/bpm;
const scenes=[
  ['storm',0,'Question surrounded by pages'],
  ['counter',8,'Question leaves, pages run through the counter'],
  ['freeze',26,'Stop the pages, light the cursor'],
  ['search',38,'Follow the cursor to the question'],
  ['receipt',72,'Match the three strips to the printed lines'],
  ['numbers',82,'Match the receipt total to a stack of figures'],
  ['terminal',92,'Enter the same papers around a live reader'],
  ['clients',114,'Cut on the saved note'],
  ['city',124,'Follow the central page into the city'],
  ['end',146,'Carry the cursor onto black']
];
export const cuts=scenes.map(([name,beat,action],i)=>{
  const endBeat=scenes[i+1]?.[1]??160;
  return {name,action,beat,endBeat,start:beat*stride/fps,end:endBeat*stride/fps,
    frame:beat*stride,endFrame:endBeat*stride};
});
export const length=cuts.at(-1).endFrame;
export const cues=[
  [16,'Counter reaches the midpoint in time'],[24,'Hold the full cost'],[27,'Reveal glance'],
  [28,'Explain the memory layer'],[45,'Set a budget'],[46,'Enter the limit'],[52,'Sweep the vault'],
  [58,'Lift decisions'],[59,'Lift the first call excerpt'],[60,'Lift the second call excerpt'],
  [64,'Hold the three sections against the budget'],[70,'Stack the paper'],[75,'Settle the roll'],[81,'Push onto savings'],
  [84,'Show the measurements'],[96,'Agent edit and reload'],[100,'Find the number'],
  [103,'Enter insert mode'],[104,'Replace the count'],[106,'Read the new value'],
  [110,'Return to reader'],[111,'Write to disk'],[117,'Cursor'],[120,'Any MCP client'],
  [129,'Illuminate the answer'],[132,'Hold the city headline'],[145,'Match the mint cursor'],
  [147,'Position the cursor'],[148,'Type the name'],[152,'Hold the tagline']
].map(([beat,action])=>({beat,frame:beat*stride,time:beat*stride/fps,action}));

/* Find the shot at any film frame without replaying earlier shots. */
export function at(frame) {
  const shot=cuts.find(c=>frame>=c.frame && frame<c.endFrame);
  if(!shot) throw RangeError('Outside the film at frame '+frame);
  return {...shot,t:frame/fps,local:(frame-shot.frame)/fps};
}
