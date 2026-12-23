import http from 'node:http';
import { readFile, readdir, mkdir, mkdtemp, rm } from 'node:fs/promises';
import { resolve, extname, join } from 'node:path';
import { fileURLToPath } from 'node:url';
import puppeteer from 'puppeteer-core';

export const root = fileURLToPath(new URL('.', import.meta.url));
const brief = await readFile(join(root,'BRIEF.md'),'utf8');
const timing = brief.match(/median of [\d,]+ full runs of the command, ([\d.]+) ms/);
const vault = join(root,'vault');
const notes = [];
for (const name of (await readdir(vault,{recursive:true})).sort()) {
  if(name.endsWith('.md')) notes.push({name, text:await readFile(join(vault,name),'utf8')});
}
const inputs = JSON.stringify({notes,medianMs:timing ? Number(timing[1]) : null});
const mime = { '.js':'text/javascript', '.woff2':'font/woff2', '.json':'application/json' };

/* Serve only the renderer, local type, demo and the public Markdown corpus on loopback. */
const server = http.createServer(async (req, res) => {
  const path = new URL(req.url, 'http://localhost').pathname;
  if (path === '/') {
    res.setHeader('Content-Type', 'text/html');
    return res.end('<!doctype html><meta charset="utf-8"><link rel="icon" href="data:,"><script type="importmap">{"imports":{"three":"/node_modules/three/build/three.module.js","three/addons/":"/node_modules/three/examples/jsm/"}}</script>');
  }
  try {
    if(path==='/data.json') {
      res.setHeader('Content-Type','application/json');
      return res.end(inputs);
    }
    if (!/^\/(src|public|node_modules\/three)\//.test(path)) throw Error();
    const data = await readFile(resolve(root, '.' + path));
    res.setHeader('Content-Type', mime[extname(path)] || 'text/plain; charset=utf-8');
    res.end(data);
  } catch {
    res.writeHead(404).end();
  }
});
/* Run a sequence in one local tab and always close its temporary profile. */
export async function inChrome(work,{printOnly=false}={}) {
if (!timing && !printOnly) throw Error('Missing median time in BRIEF.md');
await mkdir(join(root,'out'),{recursive:true});
const profile=await mkdtemp(join(root,'out/chrome-'));
await new Promise(done => server.listen(0, '127.0.0.1', done));
let chrome;
try {
  chrome = await puppeteer.launch({
    executablePath: process.env.CHROME_PATH || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome',
    userDataDir: profile, headless: true, protocolTimeout: 300000,
    args: ['--use-angle=swiftshader', '--enable-unsafe-swiftshader', '--disable-background-networking',
      '--disable-accelerated-2d-canvas', '--force-color-profile=srgb']
  });
  const page=await chrome.newPage();
  const errors=[];
  page.on('pageerror', e=>errors.push(e.message));
  page.on('console', m=>{ if(m.type()==='error') errors.push(m.text()); });
  await page.goto('http://127.0.0.1:'+server.address().port);
  await work(page,()=>{ if(errors.length) throw Error(errors.join('\n')); });
} finally {
  await chrome?.close();
  server.close();
  await rm(profile, { recursive: true, force: true });
}
}
