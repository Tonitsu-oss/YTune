// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
static const char *const PAGE = R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="referrer" content="no-referrer"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>YTune</title><link rel="icon" href="/logo.png">
<style>
*{box-sizing:border-box}
body{margin:0;background:linear-gradient(180deg,#2a0d12,#0d0d0f 420px) #0d0d0f;color:#f2f2f2;font:17px system-ui,sans-serif;padding:0 4vw 170px;min-height:100vh}
button,input{font:inherit;color:inherit;border:0;cursor:pointer}
button{background:#ffffff14;border-radius:999px;padding:10px 20px}
button:hover,button:focus{background:#ffffff2e;outline:3px solid #ff3d52;outline-offset:1px}
header{display:flex;gap:18px;align-items:center;flex-wrap:wrap;padding:24px 0 8px}
h1{margin:0;font-size:30px}h1 img{width:72px;height:72px;border-radius:50%;vertical-align:middle;margin-right:12px}
input{flex:1;min-width:220px;border-radius:999px;background:#ffffff17;padding:12px 20px;cursor:text}
nav{display:flex;gap:10px;flex-wrap:wrap;padding:8px 0 20px}
nav button.on{background:#f2f2f2;color:#111}
#acc{display:flex;gap:10px;align-items:center;flex-wrap:wrap}
#err{color:#ffb74d;min-height:22px}
.grid{display:grid;grid-template-columns:repeat(auto-fill,minmax(180px,1fr));gap:18px}
.card{background:#ffffff0a;border-radius:16px;padding:14px;text-align:left;display:flex;flex-direction:column;gap:6px}
.card .art{width:100%;aspect-ratio:1;border-radius:10px;background:#ffffff12 center/cover;margin-bottom:4px}
.round .card{text-align:center}.round .art{border-radius:50%}
.card{min-width:0}.card>div:last-child,.line>div:last-child{width:100%;min-width:0}
.card b,.line b,#what b{white-space:nowrap;overflow:hidden;text-overflow:ellipsis;display:block}
small{color:#a8a8ad;display:block;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
.line{display:flex;gap:14px;align-items:center;width:100%;border-radius:12px;background:none;text-align:left;padding:8px 12px}
.line .art{width:52px;height:52px;border-radius:8px;background:#ffffff12 center/cover;flex:none}
.line div:last-child{min-width:0}.line.now{background:#ff3d5226}.line.now b{color:#ff6b7b}
h2{margin:6px 0 14px}.grid+h2{margin-top:30px}
#bar{position:fixed;left:0;right:0;bottom:0;background:#17171af2;padding:14px 4vw;display:flex;gap:16px;align-items:center;flex-wrap:wrap;border-top:1px solid #ffffff14}
#cover{width:64px;height:64px;border-radius:10px;background:#ffffff12 center/cover}
#what{flex:1 1 0;min-width:180px}
#bar svg{width:26px;height:26px;fill:currentColor;display:block}
#bar [data-c],#pp{width:50px;height:50px;padding:12px;border-radius:50%}
#pp{background:#f2f2f2;color:#111;width:60px;height:60px;padding:17px}#pp:hover,#pp:focus{background:#fff}
#pp .stop,#pp.on .play{display:none}#pp.on .stop{display:block}
/* the console's browser ignores accent-color and paints the bar blue, so it is drawn here: red up to --v */
#vol{-webkit-appearance:none;appearance:none;flex:0 0 180px;min-width:0;height:8px;margin:0;padding:0;cursor:pointer;background:linear-gradient(90deg,#8c0f1c,#ff3d52) 0/var(--v,0%) 100% no-repeat #ffffff2e}
#vol:focus{outline:3px solid #ff3d52;outline-offset:6px}
#vol::-webkit-slider-thumb{-webkit-appearance:none;width:18px;height:18px;border-radius:50%;background:#fff}
#vol::-moz-range-thumb{width:18px;height:18px;border:0;border-radius:50%;background:#fff}
</style>
<header><h1><img src="/logo-small.png" alt="">YTune</h1><input id="q" type="search" placeholder="Search music or paste a playlist link"><div id="acc"></div></header>
<nav><button data-tab="playlists">Playlists</button><button data-tab="artists">Artists</button><button data-tab="albums">Albums</button><button data-tab="queue">Now playing</button></nav>
<div id="err"></div>
<main id="main"></main>
<div id="bar">
 <div id="cover"></div><div id="what"><b id="title">Nothing playing</b><small id="artist"></small></div>
 <button data-c="shuffle" aria-label="Shuffle"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M10.6 9.2 5.4 4 4 5.4l5.2 5.2zM14.5 4l2 2L4 18.6 5.4 20 18 7.5l2 2V4zm.3 9.4-1.4 1.4 3.1 3.1-2 2.1H20v-5.5l-2 2z"/></svg></button><button data-c="prev" aria-label="Previous"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 6h2v12H6zm3.5 6L18 18V6z"/></svg></button><button id="pp" aria-label="Play or pause"><svg class="play" viewBox="0 0 24 24" aria-hidden="true"><path d="M8 5v14l11-7z"/></svg><svg class="stop" viewBox="0 0 24 24" aria-hidden="true"><path d="M6 5h4v14H6zm8 0h4v14h-4z"/></svg></button><button data-c="next" aria-label="Next"><svg viewBox="0 0 24 24" aria-hidden="true"><path d="M6 18l8.5-6L6 6zM16 6v12h2V6z"/></svg></button>
 <input id="vol" type="range" min="0" max="100" aria-label="Volume"><button id="quit">Turn off</button>
</div>
<script>
var $=function(id){return document.getElementById(id)},st={queue:[]},tab="playlists",turn=0,e=encodeURIComponent;
var thumb=function(id){return "https://i.ytimg.com/vi/"+id+"/mqdefault.jpg"};
function api(p){return fetch("/api/"+p,{headers:{"X-YTM":"1"}}).then(function(r){return r.json()})}
// curl's one-word failures mean nothing to a reader; the word stays, for bug reports
function why(x){var m=/^(resolve|connect|timeout|tls)$|answered 0\b/.exec(x||"");return m?"The PS5 could not reach YouTube or Google"+(m[1]?" ("+m[1]+")":"")+". Check its internet connection and DNS.":x||""}
function el(tag,cls,text){var d=document.createElement(tag);if(cls)d.className=cls;if(text)d.textContent=text;return d}
// no-referrer above: Google answers 429 to covers asked for by a page at 127.0.0.1, which is where the console opens this
function art(url){var a=el("div","art");if(url)a.style.backgroundImage='url("'+encodeURI(decodeURI(url)).replace(/=w\d+-h\d+/,"=w300-h300")+'")';return a}
function entry(cls,img,title,sub,go){var b=el("button",cls),t=el("div");t.append(el("b","",title),el("small","",sub));b.append(art(img),t);b.onclick=go;return b}
function mark(name){tab=name;turn++;$("err").textContent="";[].forEach.call(document.querySelectorAll("[data-tab]"),function(b){b.className=b.dataset.tab==name?"on":""})}
function load(path,draw){var mine=turn;$("main").replaceChildren(el("p","","Loading…"));
 api(path).then(function(r){if(mine!=turn)return;$("err").textContent=why(r.error);$("main").replaceChildren();draw(r)})
 .catch(function(){if(mine==turn)$("main").replaceChildren(el("p","","Failed. Press the tab again."))})}
function grid(items,round,open){var g=el("div",round?"grid round":"grid");items.forEach(function(x){g.append(entry("card",x.thumb,x.title,x.sub,function(){open(x)}))});$("main").append(g)}
function songs(items,play,now){items.forEach(function(t,i){$("main").append(entry("line"+(i===now?" now":""),t.cover||t.thumb||thumb(t.id),t.title||t.id,t.artist||t.sub,function(){play(t,i)}))})}
function open(x,back){turn++;load("list?v="+e(x.id),function(r){if(back){var b=el("button","","‹ "+back.name);b.onclick=back.go;$("main").append(b)}$("main").append(el("h2","",r.name||x.title));
 songs(r.items,function(t,i){cmd("playat?v="+e(x.id)+"&id="+e(t.id)+"&i="+i)})})}
// an artist without albums or singles opens as a list of songs
function artist(x){turn++;load("artist?v="+e(x.id),function(r){if(!r.sections.length)return open(x);
 var name=r.name||x.title;function draw(){turn++;$("err").textContent="";$("main").replaceChildren(el("h1","",name));
  r.sections.forEach(function(s){$("main").append(el("h2","",s.title));grid(s.items,false,function(y){open(y,{name:name,go:draw})})})}
 draw()})}
function queue(){$("main").replaceChildren();songs(st.queue,function(t,i){cmd("jump?i="+i)},st.index);if(!st.queue.length)$("main").append(el("p","","The queue is empty."))}
function go(name){mark(name);if(name=="queue")return queue();
 load(name=="playlists"?"playlists":"library?k="+name,function(r){name=="artists"?grid(r.items,true,artist):grid(r.items,false,function(x){open(x)})})}
var drawn="";
function show(s){st=s;var t=s.queue[s.index];
 $("pp").className=t&&!s.paused?"on":"";
 $("title").textContent=t?(t.title||t.id):"Nothing playing";
 $("artist").textContent=(t?t.artist:"")+(s.paused?" · paused":"")+(s.loading?" · loading…":"");
 $("cover").style.backgroundImage=t?'url("'+encodeURI(decodeURI(t.cover||thumb(t.id)))+'")':"";
 if(s.error)$("err").textContent=why(s.error);if(document.activeElement!=$("vol"))$("vol").value=s.volume;red();
 var a=s.account,box=$("acc"),key=JSON.stringify([a,s.history]);
 if(box.dataset.k!=key){var was=box.dataset.k&&box.dataset.in!=String(a.signed_in);box.dataset.in=a.signed_in;box.dataset.k=key;box.replaceChildren();var b=el("button","",a.signed_in?"Sign out":"Sign in to YouTube");
  b.onclick=function(){cmd(a.signed_in?"logout":"login")};box.append(b);
  if(a.signed_in){var h=el("button","","Save to YouTube history: "+(s.history?"on":"off"));h.onclick=function(){cmd("history?on="+(s.history?0:1))};box.append(h)}
  if(!a.signed_in&&a.code)box.append(el("div","","Open "+a.url+" and type the code "+a.code));
  if(!a.signed_in&&a.error)box.append(el("div","",why(a.error)));
  if(was&&a.signed_in&&tab!="queue")go(tab)}
 var now=s.index+":"+s.queue.map(function(x){return x.id}).join();
 if(tab=="queue"&&now!=drawn)queue();drawn=now}
function cmd(c){api(c).then(function(s){if($("err").textContent=="No connection to the PS5")$("err").textContent="";show(s)}).catch(function(){$("err").textContent="No connection to the PS5"})}
function search(){var q=$("q").value.trim();if(!q)return;
 if(q.indexOf("://")>0){cmd("load?v="+e(q));return go("queue")}
 mark("search");load("search?q="+e(q),function(r){songs(r.items,function(t){cmd("play?id="+t.id+"&title="+e(t.title)+"&artist="+e(t.sub))})})}
$("q").onchange=search;
[].forEach.call(document.querySelectorAll("[data-tab]"),function(b){b.onclick=function(){go(b.dataset.tab)}});
$("pp").onclick=function(){cmd(st.paused?"resume":"pause")};
[].forEach.call(document.querySelectorAll("[data-c]"),function(b){b.onclick=function(){cmd(b.dataset.c)}});
function red(){$("vol").style.setProperty("--v",$("vol").value+"%")}
$("vol").oninput=red;
$("vol").onchange=function(){cmd("volume?v="+$("vol").value)};
$("quit").onclick=function(){if(confirm("Turn off YTune on the PS5?"))api("quit")};
setInterval(function(){cmd("status")},2000);cmd("status");go("playlists");
</script></html>)HTML";
