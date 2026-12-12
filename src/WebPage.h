#pragma once
#include <Arduino.h>

// 网页控制台，单文件塞进 PROGMEM，不依赖 LittleFS
const char INDEX_HTML[] PROGMEM = R"HTML(
<!DOCTYPE html>
<html lang="zh-CN">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>ESP32 蓝牙音频坞</title>
<style>
  :root{
    --bg:#0d1117; --panel:#161b22; --line:#232a35; --text:#e6edf3;
    --sub:#8b98a8; --accent:#2dd4bf; --accent2:#a3e635; --warn:#f59e0b;
  }
  *{box-sizing:border-box}
  body{margin:0;background:var(--bg);color:var(--text);
    font-family:-apple-system,"Segoe UI","Microsoft YaHei",sans-serif;
    display:flex;justify-content:center;padding:16px}
  .wrap{width:100%;max-width:520px}
  .head{display:flex;align-items:center;justify-content:space-between;margin-bottom:14px}
  .head h1{font-size:19px;margin:0;font-weight:600;letter-spacing:.5px}
  .pill{font-size:12px;padding:4px 10px;border-radius:99px;background:#1f2630;color:var(--sub)}
  .pill.on{background:rgba(45,212,191,.14);color:var(--accent)}
  .card{background:var(--panel);border:1px solid var(--line);border-radius:14px;padding:14px 16px;margin-bottom:12px}
  .label{font-size:12px;color:var(--sub);margin-bottom:6px}
  .title{font-size:17px;font-weight:600;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
  .artist{font-size:13px;color:var(--sub);margin-top:4px}
  #spec{width:100%;height:110px;display:block}
  .row{display:flex;align-items:center;gap:12px;margin:10px 0}
  .row .name{width:46px;font-size:13px;color:var(--sub);flex:none}
  .val{width:42px;text-align:right;font-size:12px;color:var(--accent);flex:none}
  input[type=range]{-webkit-appearance:none;flex:1;height:4px;border-radius:2px;
    background:#2a3340;outline:none}
  input[type=range]::-webkit-slider-thumb{-webkit-appearance:none;width:16px;height:16px;
    border-radius:50%;background:var(--accent);box-shadow:0 0 0 4px rgba(45,212,191,.15)}
  .seg{display:flex;gap:8px}
  .seg button,.btn{flex:1;border:1px solid var(--line);background:#1b2029;color:var(--text);
    padding:9px 0;border-radius:10px;font-size:13px;cursor:pointer}
  .seg button.active{border-color:var(--accent);color:var(--accent);background:rgba(45,212,191,.08)}
  .btn.play{background:var(--accent);color:#06201d;font-weight:600;border:none}
  .hint{font-size:11px;color:#5b6675;line-height:1.7}
  .flex{display:flex;justify-content:space-between;font-size:12px;color:var(--sub)}
</style>
</head>
<body>
<div class="wrap">
  <div class="head">
    <h1>ESP32 蓝牙音频坞</h1>
    <span class="pill" id="conn">未连接</span>
  </div>

  <div class="card">
    <div class="label">正在播放</div>
    <div class="title" id="title">-</div>
    <div class="artist" id="artist">-</div>
  </div>

  <div class="card">
    <div class="label">实时频谱</div>
    <canvas id="spec"></canvas>
  </div>

  <div class="card">
    <div class="row">
      <span class="name">音量</span>
      <input type="range" id="vol" min="0" max="100" value="60">
      <span class="val" id="volV">60</span>
    </div>
    <div class="label" style="margin-top:14px">三段均衡（dB）</div>
    <div class="row">
      <span class="name">低频</span>
      <input type="range" id="low" min="-12" max="12" value="0">
      <span class="val" id="lowV">0</span>
    </div>
    <div class="row">
      <span class="name">中频</span>
      <input type="range" id="mid" min="-12" max="12" value="0">
      <span class="val" id="midV">0</span>
    </div>
    <div class="row">
      <span class="name">高频</span>
      <input type="range" id="high" min="-12" max="12" value="0">
      <span class="val" id="highV">0</span>
    </div>
    <div class="seg" style="margin-top:6px">
      <button id="eqOn" class="active">均衡器开</button>
      <button id="eqOff">旁路</button>
    </div>
  </div>

  <div class="card">
    <div class="seg">
      <button id="prev">上一首</button>
      <button id="pp" class="play">播放/暂停</button>
      <button id="next">下一首</button>
    </div>
  </div>

  <div class="card">
    <div class="label">灯效模式</div>
    <div class="seg">
      <button data-led="0">关闭</button>
      <button data-led="1" class="active">频谱</button>
      <button data-led="2">VU</button>
    </div>
  </div>

  <div class="card">
    <div class="flex"><span>IP</span><span id="ip">-</span></div>
    <div class="flex"><span>采样率</span><span id="sr">-</span></div>
    <div class="flex"><span>运行时间</span><span id="up">-</span></div>
    <div class="flex"><span>音频丢包</span><span id="drop">-</span></div>
    <div class="flex"><span>空闲内存</span><span id="heap">-</span></div>
    <p class="hint">提示：手机连上 AudioDock-XXXX 这个热点后打开本页；蓝牙放歌和 WiFi 同时工作会有射频共存，属正常现象。</p>
  </div>
</div>

<script>
const $ = s => document.querySelector(s);
const canvas = $('#spec'), ctx = canvas.getContext('2d');
let bands = new Array(16).fill(0);
let eqEnabled = true;
let playing = false;

function fitCanvas(){
  const dpr = window.devicePixelRatio || 1;
  canvas.width = canvas.clientWidth * dpr;
  canvas.height = canvas.clientHeight * dpr;
  ctx.setTransform(dpr,0,0,dpr,0,0);
}
window.addEventListener('resize', fitCanvas);

function draw(){
  const w = canvas.clientWidth, h = canvas.clientHeight;
  ctx.clearRect(0,0,w,h);
  const n = bands.length, gap = 4, bw = (w - gap*(n-1)) / n;
  for(let i=0;i<n;i++){
    const v = bands[i]/255;
    const bh = Math.max(2, v*h);
    const x = i*(bw+gap), y = h-bh;
    const g = ctx.createLinearGradient(0,y,0,h);
    g.addColorStop(0,'#a3e635'); g.addColorStop(1,'#2dd4bf');
    ctx.fillStyle = g;
    ctx.beginPath();
    if (ctx.roundRect) { ctx.roundRect(x,y,bw,bh,3); ctx.fill(); }
    else { ctx.fillRect(x,y,bw,bh); }
  }
}

async function tickStatus(){
  try{
    const j = await (await fetch('/api/status')).json();
    $('#conn').textContent = j.conn ? '已连接' : '未连接';
    $('#conn').className = 'pill' + (j.conn ? ' on' : '');
    $('#title').textContent = j.title || '-';
    $('#artist').textContent = j.artist || '-';
    playing = !!j.playing;
    if(document.activeElement !== $('#vol')) { $('#vol').value = j.vol; $('#volV').textContent = j.vol; }
    ['low','mid','high'].forEach(k=>{
      if(document.activeElement !== $('#'+k)) { $('#'+k).value = j[k]; $('#'+k+'V').textContent = j[k]; }
    });
    eqEnabled = !!j.eq;
    $('#eqOn').classList.toggle('active', eqEnabled);
    $('#eqOff').classList.toggle('active', !eqEnabled);
    document.querySelectorAll('[data-led]').forEach(b=>{
      b.classList.toggle('active', +b.dataset.led === j.led);
    });
    $('#ip').textContent = j.ip || '-';
    $('#sr').textContent = (j.sr/1000).toFixed(1) + ' kHz';
    $('#up').textContent = Math.floor(j.uptime/60) + ' 分 ' + (j.uptime%60) + ' 秒';
    $('#drop').textContent = (j.drop/1024).toFixed(1) + ' KB';
    $('#heap').textContent = (j.heap/1024).toFixed(0) + ' KB';
  }catch(e){}
}

async function tickSpec(){
  try{
    const j = await (await fetch('/api/spectrum')).json();
    bands = j.bands;
    draw();
  }catch(e){}
}

let eqTimer = null;
function pushEq(){
  const low=$('#low').value, mid=$('#mid').value, high=$('#high').value;
  clearTimeout(eqTimer);
  eqTimer = setTimeout(()=>{
    fetch(`/api/eq?low=${low}&mid=${mid}&high=${high}&enabled=${eqEnabled?1:0}`);
  }, 200);
}

$('#vol').oninput = e => { $('#volV').textContent = e.target.value; };
$('#vol').onchange = e => { fetch('/api/volume?value=' + e.target.value); };
['low','mid','high'].forEach(k=>{
  const el = $('#'+k);
  el.oninput = e => { $('#'+k+'V').textContent = e.target.value; pushEq(); };
});
$('#eqOn').onclick = ()=>{ eqEnabled=true; pushEq(); };
$('#eqOff').onclick = ()=>{ eqEnabled=false; pushEq(); };
$('#prev').onclick = ()=> fetch('/api/player?cmd=PREV');
$('#next').onclick = ()=> fetch('/api/player?cmd=NEXT');
$('#pp').onclick = ()=>{ fetch('/api/player?cmd=' + (playing ? 'PAUSE' : 'PLAY')); };
document.querySelectorAll('[data-led]').forEach(b=>{
  b.onclick = ()=> fetch('/api/led?mode=' + b.dataset.led);
});

fitCanvas();
setInterval(tickStatus, 1000);
setInterval(tickSpec, 120);
tickStatus(); tickSpec();
</script>
</body>
</html>
)HTML";
