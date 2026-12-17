#pragma once
namespace webui {
// Kaikki selaimen tarvitsemat resurssit toimitetaan kellosta.
static const char page[] = R"VBTHTML(<!doctype html>
<html lang="fi">
<head>
<meta charset="UTF-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<meta name="theme-color" content="#101413">
<link rel="icon" href="data:,">
<title>VBT 1.4 | Nostosarja</title>
<style>
:root{color-scheme:dark;--bg:#0e1212;--panel:#181e1e;--line:#303938;--ink:#f3f7f6;--muted:#a9b9b6;--green:#c0f966;--sky:#7edbd1;--amber:#ffc779}
*{box-sizing:border-box}
body{margin:0 auto;padding:24px 18px 42px;max-width:820px;background:var(--bg);color:var(--ink);font:16px/1.45 system-ui,sans-serif;font-variant-numeric:tabular-nums}
header,.row,.actions,.charthead,footer,.brand{display:flex;align-items:center;justify-content:space-between;gap:12px}
.brand{font-size:23px;font-weight:800;letter-spacing:-.7px;gap:9px}
header{margin-bottom:26px}header span{font-size:13px;color:var(--muted)}
#link::before{content:"";display:inline-block;width:8px;height:8px;border-radius:50%;background:var(--amber);margin-right:7px}
#link.on::before{background:var(--green)}
h1,h2,p{margin:0}h1{font-size:clamp(22px,4vw,31px);letter-spacing:-.8px;line-height:1.15}
h2{font-size:17px;font-weight:650}p,.muted,small{color:var(--muted)}
#hint{margin:6px 0 16px;font-size:14px;min-height:21px}
.metrics{border:1px solid var(--line);background:var(--panel);border-radius:20px;overflow:hidden}
.hero{padding:18px 22px 10px;display:grid;grid-template-columns:1fr 1.5fr;gap:10px}
.hero strong{display:block;font-size:clamp(48px,10vw,76px);letter-spacing:-3px;line-height:1.18}
.hero>div+div{border-left:1px solid var(--line);padding-left:22px}.hero>div+div strong{color:var(--green)}
.metrics span{font-size:14px;color:var(--muted)}
.trio{display:grid;grid-template-columns:repeat(3,1fr);padding:14px 22px 18px;gap:10px;border-top:1px solid var(--line)}
.trio b{display:block;font-size:clamp(20px,4vw,26px);font-weight:650}
.actions{margin:16px 0 26px;gap:10px}button{border:1px solid var(--line);background:var(--panel);border-radius:14px;min-height:49px;flex:1;font:inherit;font-weight:640;color:var(--ink);cursor:pointer;padding:7px 12px}
button:disabled{opacity:.42;cursor:default}button:active:not(:disabled){filter:brightness(.85)}
button:focus-visible{outline:2px solid var(--sky);outline-offset:3px}
#toggle{color:#121813;background:var(--green);border-color:transparent;flex:1.2}
#csv{flex:none;padding:6px 12px;min-height:40px;font-size:14px;color:var(--sky)}
.charthead{margin-bottom:9px}.charthead small{font-size:13px}
#chart{display:flex;gap:7px;overflow-x:auto;min-height:150px;align-items:end;padding:14px 0 6px}
.bar{flex:1;min-width:42px;max-width:68px;text-align:center;font-size:12px;color:var(--muted)}
.bar i{display:block;width:78%;margin:5px auto;border-radius:5px 5px 2px 2px;background:var(--sky)}
.bar.best i{background:var(--green)}.bar.best{color:var(--green);font-weight:bold}
#chart:empty{border:1px dashed var(--line);border-radius:14px;align-items:center;justify-content:center}
#chart:empty::before{content:"Ensimmäinen toisto näkyy tässä";color:var(--muted);font-size:14px}
.legend{font-size:13px;margin:6px 0 25px}.legend b{color:var(--green)}
table{width:100%;border-collapse:collapse;font-size:14px;text-align:right}
td,th{padding:10px 4px;white-space:nowrap}th{font-size:12px;font-weight:500;color:var(--muted)}
td:first-child,th:first-child{text-align:left}td{border-top:1px solid var(--line)}
td:nth-child(2){font-weight:680}tr.best td:first-child{color:var(--green)}
footer{margin-top:24px;font-size:13px;color:var(--muted)}
a{color:var(--sky)}
#notice{color:var(--amber);margin-bottom:12px;font-size:14px}
@media(max-width:450px){body{padding:18px 13px 32px}.hero,.trio{padding:14px}.hero>div+div{padding-left:15px}.metrics span{font-size:12px}.trio{gap:4px}button{font-size:15px;padding:8px}td,th{padding:9px 2px}th{font-size:11px}}
</style>
</head>
<body>
<header><div class="brand"><svg aria-hidden="true" width="31" height="27" viewBox="0 0 31 27"><path d="M4 23V16M15 23V10M26 23V4" stroke="#c0f966" stroke-width="7" stroke-linecap="round"/></svg> VBT</div><span id="link" role="status">Yhdistetään</span></header>
<h1 id="state">Nostosarja</h1>
<p id="hint">Odotetaan kellon tietoja.</p>
<div id="notice" role="alert" hidden></div>
<section class="metrics" aria-label="Sarjan tulokset">
<div class="hero"><div><span>Toistoja</span><strong id="count">0</strong></div><div><span>Viimeisin · m/s</span><strong id="last">–</strong></div></div>
<div class="trio"><div><span>Keskiarvo</span><b id="avg">–</b></div><div><span>Nopein</span><b id="fast">–</b></div><div><span>Hävikki</span><b id="loss">–</b></div></div>
</section>
<div class="actions"><button id="toggle" disabled>Aloita</button><button id="clear" disabled>Uusi sarja</button></div>
<div class="charthead"><h2>Nostonopeus <small>m/s</small></h2><button id="csv" disabled>Lataa CSV</button></div>
<div id="chart" aria-label="Nostovaiheen keskinopeudet toistoittain"></div>
<p class="legend"><b>Vihreä</b> merkitsee nopeinta toistoa. Hävikki kertoo, kuinka paljon viimeisin toisto jäi nopeimmasta.</p>
<p id="range" class="legend" hidden></p>
<table id="series" hidden><thead><tr><th>Toisto</th><th>Keski m/s</th><th>Huippu m/s</th><th>Matka cm</th><th>Aika s</th></tr></thead><tbody id="rows"></tbody></table>
<footer>Tallenna CSV ennen uutta sarjaa tai kellon sammuttamista. Mittaus perustuu liikeanturin arvioon.</footer>
<p class="legend" style="margin-top:16px">VBT 1.4 · <a href="/diag" target="_blank" rel="noopener">Mittauksen ja yhteyden diagnostiikka</a></p>
<script>
'use strict';
const el=id=>document.getElementById(id);
const fmt=(n,d=2)=>n.toFixed(d).replace('.',',');
const labels={
 idle:['Valmis aloittamaan','Paina Aloita ja pidä anturi hetken paikallaan.'],
 calibrating:['Kalibroidaan','Pidä anturi liikkumatta noin kaksi sekuntia.'],
 running:['Mittaus käynnissä','Tee nostot. Tulokset päivittyvät jokaisen toiston jälkeen.'],
 paused:['Mittaus tauolla','Jatka samalla kalibroinnilla tai tallenna tulokset.'],
 full:['Sarja täynnä','100 toistoa tallessa. Lataa CSV ennen uutta sarjaa.'],
 missing:['Anturia odotetaan','Kello yrittää muodostaa yhteyden QMI8658-anturiin.']
};
let data=null,online=false,busy=false,polling=false,epoch=0;
const running=()=>data && ['running','calibrating'].includes(data.status);
function controls(){
 el('toggle').textContent=({calibrating:'Peru',running:'Tauko',paused:'Jatka'})[data?.status]||'Aloita';
 el('toggle').disabled=busy||!online||!data||['missing','full'].includes(data.status);
 el('clear').disabled=busy||!online||!data?.calibrated;
 el('csv').disabled=!data?.reps.length;
 el('link').textContent=online?'Kello yhdistetty':'Ei yhteyttä';
 el('link').className=online?'on':'';
}
function render(next) {
 online=true;
 const unchanged=data && next.tag===data.tag;
 data=next;
 el('state').textContent=labels[data.status][0];
 el('hint').textContent=labels[data.status][1];
 controls();
 if(unchanged)return;
 const list=data.reps, n=list.length, last=list[n-1];
 const mean=list.map(r=>r[0]), best=n?Math.max(...mean):0, fast=mean.indexOf(best);
 el('count').textContent=n;
 el('last').textContent=n?fmt(last[0]):'–';
 el('avg').textContent=n?fmt(mean.reduce((a,b)=>a+b,0)/n):'–';
 el('loss').textContent=best?fmt(100*(best-last[0])/best,0)+' %':'–';
 el('fast').textContent=n?fmt(best):'–';
 el('range').hidden=!n;
 if(n){
   const slow=Math.min(...mean);
   el('range').textContent='Nopein #'+(fast+1)+' · Hitain #'+(mean.indexOf(slow)+1)+' ('+fmt(slow)+' m/s) · Ero nopeimmasta '+fmt(100*(best-slow)/best,0)+' %';
 }
 const chart=el('chart'), rows=el('rows');
 chart.replaceChildren();rows.replaceChildren();el('series').hidden=!n;
 list.forEach(([m,p,l,t],i)=>{
   const bar=document.createElement('div'),stick=document.createElement('i');
   bar.className=i===fast?'bar best':'bar';stick.style.height=Math.max(2,115*m/Math.max(.5,best))+'px';
   bar.append(fmt(m),stick,String(i+1));chart.append(bar);
   const tr=document.createElement('tr');if(i===fast)tr.className='best';
   [i+1,fmt(m),fmt(p),fmt(l*100,1),fmt(t)].forEach(v=>{const td=document.createElement('td');td.textContent=v;tr.append(td)});
   rows.prepend(tr);
 });
 chart.scrollLeft=chart.scrollWidth;
}
function disconnected(){
 online=false;controls();
 el('state').textContent='Yhteys katkesi';
 el('hint').textContent='Näet viimeksi saadut tiedot. Yritetään uudelleen…';
}
async function request(path,opt={}){
 const controller=new AbortController(), timer=setTimeout(()=>controller.abort(),3500);
 try {
   const r=await fetch(path,{...opt,signal:controller.signal,cache:'no-store'});
   if(!r.ok&&r.status!==409)throw Error('HTTP '+r.status);
   return {ok:r.ok,value:await r.json()};
 } finally {clearTimeout(timer)}
}
async function poll(){
 if(busy||polling)return;
 const id=epoch;polling=true;
 try {const r=await request('/api/status'); if(id===epoch)render(r.value)}
 catch(e){if(id===epoch)disconnected()}
 finally{polling=false}
}
async function command(what) {
 if(busy||!online||!data)return;
 const tag=data.tag;
 if(what==='clear'&&!confirm(data.reps.length?'Poistetaanko kaikki tämän sarjan toistot kellosta?':'Nollataanko kalibrointi?'))return;
 ++epoch;busy=true;controls();el('notice').hidden=true;
 try{
  const r=await request('/api/'+what,{method:'POST',headers:{'X-VBT-State':tag}});
  render(r.value);
  if(!r.ok){el('notice').textContent='Sarja ehti muuttua. Tarkista tiedot ja yritä uudelleen.';el('notice').hidden=false}
 }catch(e){disconnected()}finally{busy=false;controls()}
}
el('toggle').onclick=()=>command(running()?'pause':'start');
el('clear').onclick=()=>command('clear');
el('csv').onclick=()=>{
 if(!data?.reps.length)return;
 const lines=['Toisto;Keskinopeus_m_s;Huippunopeus_m_s;Nostomatka_cm;Nostoaika_s'];
 data.reps.forEach(([m,p,l,t],i)=>lines.push([i+1,fmt(m,3),fmt(p,3),fmt(l*100,1),fmt(t,3)].join(';')));
 const file=new Blob(['\uFEFF'+lines.join('\r\n')+'\r\n'],{type:'text/csv;charset=utf-8'});
 const a=document.createElement('a');a.href=URL.createObjectURL(file);
 a.download='VBT_'+new Date().toISOString().slice(0,19).replace(/:/g,'-')+'Z.csv';
 document.body.append(a);a.click();a.remove();setTimeout(()=>URL.revokeObjectURL(a.href),3000);
};
poll();setInterval(poll,700);document.addEventListener('visibilitychange',()=>{if(!document.hidden)poll()});
</script>
</body></html>)VBTHTML";
} // namespace webui
