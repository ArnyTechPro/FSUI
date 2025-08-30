// FSUI implementation
#include "fsui.h"
#include <FS.h>
#include <time.h>

namespace {
  WebServer* G = nullptr;
  bool MOUNTED = false;
  String ROOT = "/";
  String AUTH_USER, AUTH_PASS, AUTH_REALM;

  // -------------------------------------------------------------------
  // requireAuth(): centralized auth gate for ALL /fsui/* routes.
  // Returns true if a 401 was sent (request must stop), false if allowed.
  // Uses BASIC auth to match WebServer::authenticate().
  // -------------------------------------------------------------------
  bool requireAuth(){
    if(AUTH_USER.length()==0) return false;                // auth disabled
    if(G->authenticate(AUTH_USER.c_str(), AUTH_PASS.c_str()))
      return false;                                        // credentials OK
#if defined(BASIC_AUTH)
    G->requestAuthentication(BASIC_AUTH, AUTH_REALM.c_str(), "FSUI authentication");
#else
    G->requestAuthentication();
#endif
    return true;
  }

// ---- Embedded UI (served from PROGMEM) ----
// Back/Forward navigation is now supported via History API.
// The current folder is encoded in the URL as ?p=/path, and updated with pushState/replaceState.
static const char APP_HTML[] PROGMEM = R"HTML(<!doctype html>
<!-- LittleFS Explorer UI Shell (served from PROGMEM) -->
<html>
<head>
  <meta charset="utf-8"/>
  <meta name="viewport" content="width=device-width,initial-scale=1"/>
  <title>LittleFS Explorer</title>
  <link rel="stylesheet" href="/fsui/app.css"/>
</head>
<body>
  <div class="card">
    <div class="headerbar">
      <h1 class="title">LittleFS Explorer</h1>
      <div class="actions">
        <button class="btn" id="refreshBtn" type="button">Refresh</button>
        <button class="btn subtle" id="logoutBtn" type="button">Logout</button>
      </div>
    </div>

    <div class="uploader-grid" id="uploader">
      <div class="section">
        <div class="label">Create folder</div>
        <div class="rowh tight">
          <input id="mkName" class="input" placeholder="Folder name" autocomplete="off"/>
          <button class="btn" id="mkBtn" type="button">Create</button>
        </div>
      </div>

      <div class="section">
        <div class="label">Upload</div>
        <div id="dropZone" class="drop" tabindex="0" role="button" aria-label="Choose or drop a file">
          <div class="drop-inner">
            <div class="drop-icon">⬆️</div>
            <div class="drop-title">Choose or drop a file</div>
            <div class="drop-sub">Drag &amp; drop anywhere in this box</div>
          </div>
        </div>
      </div>

      <div class="section full">
        <div class="rowh tight">
          <div class="progress" id="prog" hidden><div id="bar" class="bar"></div></div>
          <div id="fileTag" class="filetag"></div>
          <span class="flex"></span>
          <div id="status" class="muted"></div>
        </div>
      </div>
    </div>
  </div>

  <div class="card">
    <div class="breadcrumbs big" id="breadcrumbs"></div>
    <div id="list"><div class="muted">Loading…</div></div>
  </div>

  <script>window.__FSUI_ROOT__="%ROOT%";</script>
  <script src="/fsui/app.js"></script>
</body>
</html>)HTML";

static const char APP_CSS[] PROGMEM = R"CSS(
:root{
  --bg:#0f0f10; --panel:#12141a; --ink:#f5f5f7; --muted:#a1a1a6;
  --accent:#0aa2ff; --accent2:#6ea8fe; --border:rgba(255,255,255,.08)
}
*{box-sizing:border-box}
html,body{height:100%}
body{
  margin:0; padding:16px; background:var(--bg); color:var(--ink);
  font:-apple-system,system-ui,Segoe UI,Roboto,Helvetica,Arial,sans-serif
}
.card{
  max-width:1100px; margin:10px auto;
  background:linear-gradient(180deg,rgba(255,255,255,.02),rgba(255,255,255,.01));
  border:1px solid rgba(255,255,255,.06); border-radius:14px; padding:16px;
  backdrop-filter:saturate(120%) blur(2px)
}

/* Header: title centered, buttons on the right, space below */
.headerbar{position:relative; display:flex; align-items:center; margin-bottom:22px}
.headerbar .title{
  position:absolute; left:50%; transform:translateX(-50%);
  margin:0; text-align:center; font-size:30px; letter-spacing:.3px; opacity:.95
}
.actions{margin-left:auto; display:flex; gap:10px}

.rowh{display:flex; gap:10px; align-items:center}
.wrap{flex-wrap:wrap} .tight{gap:8px} .flex{flex:1} .mt8{margin-top:8px}
.label{font-weight:700; margin-bottom:6px; opacity:.9; letter-spacing:.2px}

/* Controls (same visual/height for input & buttons) */
.input{
  height:48px; padding:10px 14px; min-width:220px;
  border-radius:12px; border:1px solid var(--border);
  background:rgba(255,255,255,.03); color:var(--ink)
}
.btn{
  appearance:none; border:1px solid var(--border);
  background:linear-gradient(180deg,rgba(255,255,255,.06),rgba(255,255,255,.03));
  color:var(--ink); padding:11px 16px; border-radius:12px; cursor:pointer; font-weight:700;
  transition:transform .12s ease, box-shadow .12s ease, border-color .12s ease, filter .12s ease
}
.btn:hover{transform:translateY(-1px);box-shadow:0 8px 20px rgba(0,0,0,.35),0 0 0 1px rgba(255,255,255,.06) inset;border-color:rgba(255,255,255,.28);filter:brightness(1.05)}
.btn:active{transform:translateY(0);filter:brightness(.98)}
.btn:focus-visible{outline:none;box-shadow:0 0 0 3px rgba(10,162,255,.25)}
.btn.danger{color:#ff6b6b;border-color:rgba(255,107,107,.35);background:linear-gradient(180deg,rgba(255,0,0,.08),rgba(255,0,0,.04))}
.btn.subtle{opacity:.9} .btn.subtle:hover{opacity:1}

/* Upload/Create layout */
.section{min-width:280px}
.section.full{grid-column:1 / -1}
.uploader-grid{
  display:grid; grid-template-columns:1fr 1fr; gap:22px; align-items:start
}
@media (max-width:840px){ .uploader-grid{grid-template-columns:1fr} }

/* Beautiful drag & drop */
.drop{
  border:2px dashed rgba(158,196,255,.35);
  background:linear-gradient(180deg,rgba(255,255,255,.03),rgba(255,255,255,.02));
  border-radius:14px; min-height:120px; display:flex; align-items:center; justify-content:center;
  cursor:pointer; transition:border-color .2s ease, background .2s ease, transform .12s ease
}
.drop-inner{text-align:center}
.drop-icon{font-size:28px; margin-bottom:6px; opacity:.9}
.drop-title{font-weight:800; letter-spacing:.2px}
.drop-sub{color:#b8c7e6; font-size:12px; margin-top:2px}
.drop:hover{transform:translateY(-1px); border-color:#8ec1ff; background:rgba(40,120,255,.08)}
.drop.is-over{border-color:#6ea8fe; background:rgba(40,120,255,.12)}
.drop:focus{outline:none;box-shadow:0 0 0 3px rgba(10,162,255,.25); border-color:var(--accent)}

/* Progress + table */
.progress{height:8px; background:rgba(255,255,255,.08); border-radius:6px; overflow:hidden; min-width:160px}
.bar{height:100%; width:0%; background:linear-gradient(90deg,var(--accent),var(--accent2)); transition:width .2s ease}
.filetag{max-width:260px; white-space:nowrap; overflow:hidden; text-overflow:ellipsis}
.muted{color:var(--muted); font-size:13px}

.breadcrumbs{color:#9fb6d6; font-weight:700; font-size:13px}
.breadcrumbs.big{font-size:16px}
.breadcrumbs a{color:#9fb6d6; text-decoration:none}
.breadcrumbs a:hover{text-decoration:underline}

.table .row{
  display:grid; grid-template-columns:1fr 180px 200px; gap:14px; align-items:center;
  padding:12px; border-radius:12px; background:rgba(255,255,255,.02); margin:8px 0;
  transition:background .12s ease, transform .12s ease
}
.table .row:hover{background:rgba(255,255,255,.03); transform:translateY(-1px)}
.name a{color:inherit; text-decoration:none; display:block; overflow:hidden; text-overflow:ellipsis}
.meta{color:var(--muted); font-size:12px; margin-top:4px}
.size{color:var(--muted); text-align:right}
.icon{margin-right:6px}
)CSS";

static const char APP_JS[] PROGMEM = R"JS(
(function(){
"use strict";

/* =========================================================
   Back/Forward support
   - The current folder is encoded in the URL as ?p=/path
   - Navigations pushState; popstate restores previous path
   ========================================================= */

// --- Small DOM/UX helpers ---
var U={
  id:function(s){return document.getElementById(s)},
  esc:function(s){if(s==null)return"";return String(s).replace(/&/g,"&amp;").replace(/</g,"&lt;").replace(/>/g,"&gt;").replace(/"/g,"&quot;")},
  set:function(id,t){var e=U.id(id);if(e)e.textContent=t||""},
  human:function(s){U.set("status",s||"")}
};

// Root (sandbox) injected from server
var ROOT=(typeof window.__FSUI_ROOT__==="string" && window.__FSUI_ROOT__) ? window.__FSUI_ROOT__ : "/";

// App state (current working dir)
var state={cwd:ROOT};

// ------- URL helpers (use ?p=/path) -------
function getUrlCwd(){
  try{
    var p=new URLSearchParams(location.search).get("p");
    if(!p) return ROOT;
    if(p[0]!=="/") p="/"+p;
    return p.replace(/\/+/g,"/");
  }catch(_){ return ROOT; }
}

function setUrlCwd(p, push){
  try{
    var url=new URL(location.href);
    if(p===ROOT) url.searchParams.delete("p");
    else url.searchParams.set("p", p);
    var s={cwd:p};
    if(push) history.pushState(s, "", url.toString());
    else     history.replaceState(s, "", url.toString());
  }catch(_){}
}

// ------- path & format helpers -------
function join(a,b){if(a==="/")return a+b.replace(/^\/+/,"");if(b==="/")return a;return a.replace(/\/+$/,"")+"/"+b.replace(/^\/+/,"")}
function norm(p){if(!p)return ROOT; if(p[0]!=="/")p="/"+p; return p.replace(/\/+/g,"/")}
function fmtBytes(n){if(n===0)return"0 B";if(n==null)return"";if(n<1024)return n+" B";if(n<1024*1024)return(n/1024).toFixed(1)+" KB";return(n/1024/1024).toFixed(2)+" MB"}

// human-friendly meta (timestamp)
function fmtMeta(m){
  if(!m) return "";
  try{
    var s=m.replace(" GMT","Z").replace(/(\\d{4}-\\d{2}-\\d{2})\\s(\\d{2}:\\d{2}:\\d{2})Z/,"$1T$2Z");
    var d=new Date(s); if(!isNaN(d)) return "<div class='meta'>Uploaded: "+d.toLocaleString()+"</div>";
  }catch(_){}
  return "<div class='meta'>Uploaded: "+U.esc(m)+"</div>";
}

// ------- UI: breadcrumbs -------
function crumbs(path){
  var el=U.id("breadcrumbs"); if(!el) return;
  var html="<a href='#' data-p='"+U.esc(ROOT)+"'>"+U.esc(ROOT)+"</a>";
  if(path!==ROOT){
    var base=path.replace(new RegExp("^"+ROOT),"")||"";
    var segs=base.split("/").filter(Boolean);
    var acc=ROOT.replace(/\/+$/,"");
    for(var i=0;i<segs.length;i++){ acc=join(acc,segs[i]); html+=" <span>›</span> <a href='#' data-p='"+U.esc(acc)+"'>"+U.esc(segs[i])+"</a>"; }
  }
  el.innerHTML=html;
  el.onclick=function(e){
    var a=e.target.closest("a[data-p]"); if(!a) return;
    e.preventDefault();
    var p=a.getAttribute("data-p");
    if(p) goTo(p,true); // pushState
  };
}

// ------- API -------
function apiList(p){
  return fetch("/fsui/api/list?path="+encodeURIComponent(p),{cache:"no-store"})
    .then(function(r){return r.json()})
    .catch(function(e){return {error:String(e)}});
}

// ------- rows -------
function row(e){
  var name=U.esc(e.name||""); var path=e.path||""; var isDir=!!e.isDir;
  var left=isDir ? "<a href='#' class='nav' data-path='"+U.esc(path)+"'><span class='icon'>📁</span>"+name+"</a>"
                 : "<a href='"+U.esc(path)+"' target='_blank'>"+name+"</a>";
  var c=(typeof e.count==="number")?e.count:parseInt(e.count,10); if(!isFinite(c)) c=0;
  var info=isDir ? (c+" "+(c<=1?"item":"items")) : fmtBytes(e.size||0);
  var meta=e.meta ? fmtMeta(e.meta) : "";
  return "<div class='row' data-path='"+U.esc(path)+"' data-dir='"+(isDir?"1":"0")+"'>"
        +"<div class='name'>"+left+meta+"</div>"
        +"<div class='size'>"+info+"</div>"
        +"<div class='ops' style='justify-self:end;display:flex;gap:8px'>"
        +"<button class='btn' data-rename='"+U.esc(path)+"'>Rename</button>"
        +"<button class='btn danger' data-del='"+U.esc(path)+"'>Delete</button>"
        +"</div></div>";
}

// ------- render & navigation -------
function render(){
  var list=U.id("list"); if(!list) return;

  // clear transient UI
  U.set("status",""); var ft=U.id("fileTag"); if(ft){ ft.textContent=""; ft.removeAttribute("title"); }
  var pb=U.id("bar"); if(pb) pb.style.width="0%";

  list.innerHTML="<div class='muted'>Loading…</div>";
  crumbs(state.cwd);

  apiList(state.cwd).then(function(res){
    if(res && res.error){ list.innerHTML="<div class='muted'>Error: "+U.esc(res.error)+"</div>"; return; }
    var entries=(res && res.entries)||[];
    var folders=entries.filter(function(x){return x.isDir}).sort(function(a,b){return (a.name||"").localeCompare(b.name||"")});
    var files=entries.filter(function(x){return !x.isDir}).sort(function(a,b){return (a.name||"").localeCompare(b.name||"")});
    if(!folders.length && !files.length){ list.innerHTML="<div class='muted'><em>Empty</em></div>"; return; }
    var html="<div class='table'>"; folders.forEach(function(e){html+=row(e)}); files.forEach(function(e){html+=row(e)});
    list.innerHTML=html+"</div>";
  });
}

// navigate to p; if push==true, pushState (for Back/Forward)
function goTo(p, push){
  var np = norm(p||ROOT);
  state.cwd = np;
  setUrlCwd(np, !!push);
  render();
}

// ------- POST helper -------
function post(url,body){
  return fetch(url,{method:"POST",headers:{"Content-Type":"application/x-www-form-urlencoded","X-FSUI":"1"},body:body})
    .then(function(r){ return r.json().catch(function(){ return {ok:r.ok}; }); });
}

// ------- upload -------
function initUpload(){
  var dz=U.id("dropZone"), bar=U.id("bar"), wrap=U.id("prog"), tag=U.id("fileTag");
  function start(f){
    if(!f){ U.human("Select a file"); return; }
    var rel=state.cwd.replace(new RegExp("^"+ROOT), "").replace(/^\/+/,"");
    var fname=rel ? (rel+"/"+f.name) : f.name;
    var fd=new FormData(); fd.append("file",f,fname);

    var xhr=new XMLHttpRequest();
    wrap.hidden=false; if(bar) bar.style.width="0%"; U.human("Uploading…");
    xhr.open("POST","/fsui/api/upload",true);
    xhr.upload.onprogress=function(e){ if(e.lengthComputable && bar){ bar.style.width=Math.round(e.loaded/e.total*100)+"%"; } };
    xhr.onload=function(){
      try{ /* consume response */ } finally {
        U.set("status",""); if(tag){ tag.textContent=""; tag.removeAttribute("title"); }
        if(bar) bar.style.width="0%"; setTimeout(function(){ wrap.hidden=true; render(); }, 160);
      }
    };
    xhr.onerror=function(){ U.set("status",""); if(tag){ tag.textContent=""; tag.removeAttribute("title"); } if(bar) bar.style.width="0%"; wrap.hidden=true; render(); };
    xhr.send(fd);
    if(tag){ tag.textContent="Selected: "+f.name; tag.title=f.name; }
  }

  dz.addEventListener("click", function(){
    var i=document.createElement("input"); i.type="file"; i.style.position="absolute"; i.style.left="-9999px";
    i.addEventListener("change", function(){ var f=i.files&&i.files[0]; if(f) start(f); setTimeout(function(){ i.remove(); },200);});
    document.body.appendChild(i); i.click();
  });
  dz.addEventListener("dragover", function(e){ e.preventDefault(); dz.classList.add("is-over"); });
  dz.addEventListener("dragleave", function(){ dz.classList.remove("is-over"); });
  dz.addEventListener("drop", function(e){ e.preventDefault(); dz.classList.remove("is-over"); var dt=e.dataTransfer; if(!dt||!dt.files||!dt.files.length) return; start(dt.files[0]); });
}

// ------- mkdir -------
function initMk(){
  var btn=U.id("mkBtn"), name=U.id("mkName");
  if(!btn) return;

  function createFolder(){
    var n=(name&&name.value||"").trim(); if(!n){ if(name) name.focus(); return; }
    n=n.replace(/[\\/]+/g,"");
    var dir=state.cwd.replace(/\/+$/,"")+"/"+n;
    post("/fsui/api/mkdir","dir="+encodeURIComponent(dir)).then(function(res){
      if(name) name.value="";
      render();
    }).catch(function(){ U.human("Create failed"); });
  }

  btn.addEventListener("click", createFolder);
  if(name){
    name.addEventListener("keydown", function(e){
      if(e.key==="Enter"){ e.preventDefault(); createFolder(); }
    });
  }
}

// ------- list ops (rename/delete + folder nav) -------
function initListOps(){
  var root=U.id("list"); if(!root) return;
  root.addEventListener("click",function(e){
    var t=e.target, a=t.closest("a.nav");
    if(a){ e.preventDefault(); var p=a.getAttribute("data-path"); if(p) goTo(p,true); return; }
    var row=t.closest(".row"); if(!row) return;
    if(t.closest("[data-rename]")){
      e.preventDefault();
      var orig=row.getAttribute("data-path"), base=(orig||"").replace(/^.*\//,"");
      var nn=prompt("New name",base); if(!nn) return;
      post("/fsui/api/rename","orig="+encodeURIComponent(orig)+"&dest="+encodeURIComponent(nn))
        .then(function(res){ if(res && res.result==="ok") render(); else alert("Rename failed"); });
      return;
    }
    if(t.closest("[data-del]")){
      e.preventDefault();
      var p=row.getAttribute("data-path");
      if(!confirm("Delete "+p+" ?")) return;
      post("/fsui/api/delete","path="+encodeURIComponent(p))
        .then(function(res){ if(res && res.result==="ok") render(); else alert("Delete failed"); });
    }
  });
}

// ------- init & history wiring -------
function init(){
  // Initial path from URL (?p=/path) or ROOT
  var startCwd = norm(getUrlCwd() || ROOT);
  state.cwd = startCwd;
  setUrlCwd(startCwd, false); // replaceState to seed history

  U.id("refreshBtn").addEventListener("click",function(){ render(); });

  var lb=U.id("logoutBtn");
  if(lb){ lb.addEventListener("click", function(){ fetch("/fsui/logout").then(function(){ location.reload(true); }); }); }

  initUpload(); initMk(); initListOps();

  // Handle Back/Forward: restore state.cwd and render
  window.addEventListener("popstate", function(ev){
    var p = (ev && ev.state && ev.state.cwd) ? ev.state.cwd : getUrlCwd();
    state.cwd = norm(p || ROOT);
    render();
  });

  crumbs(state.cwd);
  render();
}

if(document.readyState==="loading") document.addEventListener("DOMContentLoaded", init);
else init();

})();
)JS";


// ==============================
// FSUI – Utilities & Route Setup
// ==============================

// ---- util ----
// The following helpers are intentionally small and documented for maintainers.
// They keep the server code tidy and make behavior obvious:
//
//  * configNtp()       : optional NTP bootstrap (UTC) for reliable timestamps
//  * jsonEscape()      : safe JSON string emission (avoids breaking JSON payloads)
//  * htmlWithRoot()    : injects the active FS root into the UI shell (%ROOT% placeholder)
//  * relFromRoot()     : compute path relative to the sandbox root
//  * metaPathFor()     : mirrors file metadata under /.meta/<relative>.meta
//  * metaFolderFor()   : mirrors a folder’s metadata subtree under /.meta/<relative>/...
//  * ensureParents()   : mkdir -p (creates all parent segments)
//  * withinRoot()      : prevents escaping the sandboxed root directory
//  * rmRecursive()     : best-effort recursive delete (depth-first, files → dir)
//  * rmRecursiveMeta() : recursive delete for /.meta trees
//  * moveMetaTree()    : recursively move/rename a meta subtree
//  * onUpload()        : streamed multipart upload; creates parents; writes meta timestamp

void configNtp() {
  // Use UTC (offset 0) and two pools for redundancy.
  configTime(0, 0, "pool.ntp.org", "time.google.com");
}

String jsonEscape(const String& s) {
  String o; o.reserve(s.length() * 2);
  for (size_t i = 0; i < s.length(); ++i) {
    char c = s[i];
    if      (c == '\"') o += "\\\"";
    else if (c == '\\') o += "\\\\";
    else if (c == '\b') o += "\\b";
    else if (c == '\f') o += "\\f";
    else if (c == '\n') o += "\\n";
    else if (c == '\r') o += "\\r";
    else if (c == '\t') o += "\\t";
    else if ((unsigned char)c < 0x20) { char b[7]; snprintf(b,sizeof(b),"\\u%04x",(unsigned char)c); o += b; }
    else o += c;
  }
  return o;
}

String htmlWithRoot(const String& root) {
  // Inject the active FS root into the HTML shell.
  String h(reinterpret_cast<const __FlashStringHelper*>(APP_HTML));
  h.replace("%ROOT%", root);
  return h;
}

String relFromRoot(const String& abs) {
  // Compute a path relative to ROOT. ROOT may be "/" or a subfolder.
  if (ROOT == "/") {
    String r = abs; if (r.startsWith("/")) r.remove(0, 1); return r;
  }
  String r = abs;
  if (r.startsWith(ROOT)) r.remove(0, ROOT.length());
  if (r.startsWith("/"))  r.remove(0, 1);
  return r;
}

String metaPathFor(const String& abs) {
  // Mirror metadata for a *file* under /.meta/<relative>.meta
  String rel = relFromRoot(abs);
  String mp  = String("/.meta/") + rel + ".meta";
  mp.replace("//","/");
  return mp;
}

String metaFolderFor(const String& abs) {
  // Mirror *folder* metadata subtree under /.meta/<relative>/
  String rel = relFromRoot(abs);
  String mp  = String("/.meta/") + rel;
  mp.replace("//","/");
  // Ensure trailing slash consistency is handled by callers; LittleFS ignores it.
  return mp;
}

static inline void ensureParents(const String& abs) {
  // mkdir -p for an absolute path's parents
  int i = 1;
  while ((i = abs.indexOf('/', i)) > 0) {
    String sub = abs.substring(0, i);
    if (sub.length() && !LittleFS.exists(sub)) LittleFS.mkdir(sub);
    i++;
  }
}

bool withinRoot(const String& p) {
  if (!p.startsWith("/")) return false;
  if (ROOT == "/")        return true;
  return p == ROOT || p.startsWith(ROOT.endsWith("/") ? ROOT : (ROOT + "/"));
}

bool rmRecursive(const String& abs) {
  // Depth-first deletion. Removes files first, then rmdir() for the directory.
  if (!LittleFS.exists(abs)) return false;

  File f = LittleFS.open(abs, "r");
  if (!f) return false;

  bool isDir = f.isDirectory();
  f.close();

  if (!isDir) return LittleFS.remove(abs);

  // Directory: iterate entries and remove them recursively.
  File d = LittleFS.open(abs);
  if (!d) return false;

  File e = d.openNextFile();
  while (e) {
    String ep = e.name();
    if (!ep.startsWith("/")) {
      String base = abs; if (!base.endsWith("/")) base += "/";
      ep = base + ep;
    }
    e.close();
    (void)rmRecursive(ep);
    e = d.openNextFile();
  }
  d.close();

  // Finally remove the (now empty) directory.
  return LittleFS.rmdir(abs);
}

bool rmRecursiveMeta(const String& metaAbs) {
  // Same as rmRecursive but for /.meta trees (kept separate for clarity).
  return rmRecursive(metaAbs);
}

bool moveMetaTree(const String& srcMetaDir, const String& dstMetaDir) {
  // Recursively "rename" a meta subtree:
  //  - Create destination dirs
  //  - Move files one by one preserving structure
  //  - Remove empty source dirs
  if (srcMetaDir == dstMetaDir) return true;
  if (!LittleFS.exists(srcMetaDir)) return true; // nothing to move

  // Ensure destination base exists
  if (!LittleFS.exists(dstMetaDir)) {
    ensureParents(dstMetaDir);
    LittleFS.mkdir(dstMetaDir);
  }

  File dir = LittleFS.open(srcMetaDir);
  if (!dir) return false;

  File e = dir.openNextFile();
  while (e) {
    String en = e.name(); // typically absolute
    bool isDir = e.isDirectory();
    e.close();

    // Normalize child source absolute path
    String childSrc = en.startsWith("/") ? en : (String(srcMetaDir) + (srcMetaDir.endsWith("/")?"":"/") + en);
    childSrc.replace("//","/");

    // Compute relative name with respect to srcMetaDir
    String rel = childSrc;
    if (rel.startsWith(srcMetaDir)) rel.remove(0, srcMetaDir.length());
    if (rel.startsWith("/")) rel.remove(0,1);

    String childDst = String(dstMetaDir) + (dstMetaDir.endsWith("/")?"":"/") + rel;
    childDst.replace("//","/");

    if (isDir) {
      // Recurse into subfolder
      if (!LittleFS.exists(childDst)) { ensureParents(childDst); LittleFS.mkdir(childDst); }
      (void)moveMetaTree(childSrc, childDst);
      // Remove now-empty source dir
      LittleFS.rmdir(childSrc);
    } else {
      // File: ensure parents and rename
      ensureParents(childDst);
      LittleFS.rename(childSrc, childDst);
    }

    e = dir.openNextFile();
  }
  dir.close();

  // Remove the base source dir if empty
  LittleFS.rmdir(srcMetaDir);
  return true;
}

// --- Upload stream (multipart) ---
// Tracks last path written (sLast) and whether a write error occurred (sErr).
// Auth is re-checked here to avoid partial writes from unauthenticated requests.
String sLast;
bool   sErr = false;

void onUpload() {
  if (requireAuth()) return;

  HTTPUpload& up = G->upload();

  if (up.status == UPLOAD_FILE_START) {
    if (!MOUNTED && LittleFS.begin()) MOUNTED = true;
    if (!MOUNTED) { sLast = ""; return; }

    // Normalize the requested target path (relative to ROOT).
    String rel = up.filename; if (rel.startsWith("/")) rel.remove(0, 1);
    String abs = (ROOT == "/") ? ("/" + rel) : (ROOT + "/" + rel);
    abs.replace("//","/");

    // Ensure parent directories exist.
    ensureParents(abs);

    // Create the file (truncate).
    File f = LittleFS.open(abs, "w");
    if (!f) { sErr = true; sLast = ""; return; }
    f.close();
    sLast = abs;
  }
  else if (up.status == UPLOAD_FILE_WRITE) {
    if (sLast.isEmpty()) return;
    File f = LittleFS.open(sLast, "a");
    if (!f) { sErr = true; return; }
    size_t w = f.write(up.buf, up.currentSize);
    f.close();
    if (w != up.currentSize) sErr = true;
  }
  else if (up.status == UPLOAD_FILE_END) {
    // Stamp the upload time in /.meta (UTC). Ignore if clock not set.
    time_t now = time(nullptr);
    if (now > 1609459200L && !sLast.isEmpty()) {
      String mp = metaPathFor(sLast);
      ensureParents(mp);
      File mf = LittleFS.open(mp, "w");
      if (mf) {
        struct tm t; gmtime_r(&now, &t);
        char buf[64];
        strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S GMT", &t);
        mf.print(buf);
        mf.close();
      }
    }
  }
} // onUpload

} // anon namespace


// ==============================
// Public API
// ==============================
namespace fsui {

void Ui::begin(WebServer& server, const Options& opt) {
  G    = &server;
  ROOT = opt.root.length() ? opt.root : "/";
  if (ROOT[0] != '/') ROOT = "/" + ROOT;

  AUTH_USER  = opt.auth_user;
  AUTH_PASS  = opt.auth_pass;
  AUTH_REALM = opt.auth_realm.length() ? opt.auth_realm : "FSUI";

  if (opt.mount_on_begin) MOUNTED = LittleFS.begin();
  if (opt.ntp_timestamp)  configNtp();

  registerRoutes(server);
}

bool Ui::isMounted() { return MOUNTED; }

void Ui::setRoot(const String& root) {
  ROOT = root.length() ? root : "/";
  if (ROOT[0] != '/') ROOT = "/" + ROOT;
}

const String& Ui::getRoot() { return ROOT; }

// Stream a file if it exists. Returns true if served.
bool Ui::streamIfExists(WebServer& server, const String& abs) {
  if (!LittleFS.begin())     return false;
  if (!LittleFS.exists(abs)) return false;

  File f = LittleFS.open(abs, "r");
  if (!f) return false;

  String ct = "application/octet-stream";
  if      (abs.endsWith(".svg")) ct = "image/svg+xml";
  else if (abs.endsWith(".json")) ct = "application/json; charset=utf-8";
  else if (abs.endsWith(".css"))  ct = "text/css; charset=utf-8";
  else if (abs.endsWith(".js"))   ct = "application/javascript; charset=utf-8";

  server.streamFile(f, ct);
  f.close();
  return true;
}

// Try to serve a LittleFS file on 404 if it's inside ROOT.
bool Ui::tryServeOnNotFound(WebServer& server, const String& uri) {
  if (!withinRoot(uri)) { return false; }

  if (!LittleFS.begin()) {
    server.send(503, "text/plain", "FS not mounted");
    return true;
  }

  if (!LittleFS.exists(uri)) {
    server.send(404, "text/plain", "Not Found");
    return true;
  }

  File f = LittleFS.open(uri, "r");
  if (!f) {
    server.send(500, "text/plain", "Open failed");
    return true;
  }

  String ct = "application/octet-stream";
  if      (uri.endsWith(".svg")) ct = "image/svg+xml";
  else if (uri.endsWith(".json")) ct = "application/json; charset=utf-8";
  else if (uri.endsWith(".css"))  ct = "text/css; charset=utf-8";
  else if (uri.endsWith(".js"))   ct = "application/javascript; charset=utf-8";

  server.streamFile(f, ct);
  f.close();
  return true;
}

void Ui::registerRoutes(WebServer& server) {
  // NOTE: No redirect from "/" → "/fsui/". Navigate to /fsui/ explicitly.

  // Only register /fsui/logout if Basic Auth is configured; otherwise the
  // button is stripped from the UI and the route is unnecessary.
  const bool AUTH_ENABLED = !AUTH_USER.isEmpty() && !AUTH_PASS.isEmpty();
  if (AUTH_ENABLED) {
    server.on("/fsui/logout", HTTP_GET, [](){
      // Force browser to drop cached credentials.
      G->requestAuthentication();
    });
  }

  // -------- UI assets (all require auth) --------
  server.on("/fsui/", HTTP_GET, [AUTH_ENABLED](){
    if (requireAuth()) return;
    String html = htmlWithRoot(ROOT);
    if (!AUTH_ENABLED) {
      html.replace("<button class=\"btn subtle\" id=\"logoutBtn\" type=\"button\">Logout</button>", "");
      html.replace("<button class=\"btn\" id=\"logoutBtn\" type=\"button\">Logout</button>", "");
      html.replace("<div class=\"actions\"></div>", "");
    }
    G->send(200,"text/html; charset=utf-8", html);
  });

  server.on("/fsui/app.css", HTTP_GET, [](){
    if (requireAuth()) return;
    G->send_P(200,"text/css; charset=utf-8", APP_CSS, strlen_P(APP_CSS));
  });

  server.on("/fsui/app.js", HTTP_GET, [](){
    if (requireAuth()) return;
    G->send_P(200,"application/javascript; charset=utf-8", APP_JS, strlen_P(APP_JS));
  });

  // -------- API (all require auth) --------

  // List directory contents as JSON.
  server.on("/fsui/api/list", HTTP_GET, [](){
    if (requireAuth()) return;

    if (!LittleFS.begin()) { G->send(503,"application/json","{\"error\":\"fs not mounted\"}"); return; }

    String req = G->arg("path");
    if (!req.length()) req = ROOT;
    if (req[0] != '/')  req = "/" + req;
    req.replace("//","/");

    if (!withinRoot(req)) { G->send(403,"application/json","{\"error\":\"outside root\"}"); return; }

    String out = String("{\"path\":\"")+jsonEscape(req)+"\",\"entries\":[";
    bool first=true;

    if (LittleFS.exists(req)) {
      File dir=LittleFS.open(req);
      if (dir) {
        File f=dir.openNextFile();
        while (f) {
          String name=f.name(); String full;
          if (name.startsWith("/")) full=name;
          else { String p=req; if (!p.endsWith("/")) p+="/"; full=p+name; }

          bool   isDir = f.isDirectory();
          size_t sz    = isDir?0:f.size();

          String base = full; int ls = base.lastIndexOf('/'); if (ls>=0) base=base.substring(ls+1);

          // Count children for folders (shallow count)
          int count=-1;
          if (isDir) {
            count=0; File s=LittleFS.open(full);
            if (s){ File sf=s.openNextFile(); while (sf){ ++count; sf.close(); sf=s.openNextFile(); } s.close(); }
          }

          // Meta timestamp if present
          String meta="";
          { String mp = metaPathFor(full);
            if (LittleFS.exists(mp)) { File mf=LittleFS.open(mp,"r"); if(mf){ meta=mf.readString(); mf.close(); } }
          }

          if (!first) out+=','; first=false;
          out += String("{\"name\":\"")+jsonEscape(base)+"\",\"path\":\""+jsonEscape(full)+"\",\"isDir\":"+(isDir?"true":"false")
               +",\"count\":"+String(count)+",\"size\":"+String((unsigned long)sz)+",\"meta\":\""+jsonEscape(meta)+"\"}";
          f.close(); f=dir.openNextFile();
        }
        dir.close();
      }
    }

    out += "]}";
    G->send(200,"application/json; charset=utf-8", out);
  });

  // Create directory (parents created on demand).
  server.on("/fsui/api/mkdir", HTTP_POST, [](){
    if (requireAuth()) return;

    if (!LittleFS.begin()) { G->send(503,"application/json","{\"result\":\"failed\",\"error\":\"fs not mounted\"}"); return; }

    String dir = G->arg("dir");
    if (!dir.length()) { G->send(400,"application/json","{\"result\":\"failed\",\"error\":\"missing dir\"}"); return; }

    if (dir[0]!='/') dir="/"+dir; dir.replace("//","/");
    if (!withinRoot(dir)) { G->send(403,"application/json","{\"result\":\"failed\",\"error\":\"outside root\"}"); return; }

    // mkdir -p
    ensureParents(dir);
    if (!LittleFS.exists(dir) && !LittleFS.mkdir(dir)) { G->send(500,"application/json","{\"result\":\"failed\"}"); return; }

    G->send(200,"application/json","{\"result\":\"ok\"}");
  });

  // Rename (basename only; no cross-dir move). Moves mirrored meta (file or folder subtree).
  server.on("/fsui/api/rename", HTTP_POST, [](){
    if (requireAuth()) return;

    if (!LittleFS.begin()) { G->send(503,"application/json","{\"result\":\"failed\",\"error\":\"fs not mounted\"}"); return; }

    String orig = G->arg("orig");
    String dest = G->arg("dest");
    if (!orig.length() || !dest.length()) { G->send(400,"application/json","{\"result\":\"failed\",\"error\":\"missing params\"}"); return; }

    if (orig[0] != '/') orig = "/" + orig;
    orig.replace("//","/");
    if (!withinRoot(orig)) { G->send(403,"application/json","{\"result\":\"failed\",\"error\":\"outside root\"}"); return; }

    // Determine original type before modifying FS
    bool wasDir = false;
    if (LittleFS.exists(orig)) { File tf = LittleFS.open(orig,"r"); if (tf){ wasDir = tf.isDirectory(); tf.close(); } }

    // Restrict to basename rename (stay in same directory)
    String baseDir = orig.substring(0, orig.lastIndexOf('/') + 1);

    // Sanitize destination to basename
    String newBase = dest;
    { int i = newBase.lastIndexOf('/'); if (i >= 0) newBase = newBase.substring(i + 1); newBase.replace("\\",""); newBase.replace("/",""); }
    if (!newBase.length()) { G->send(400,"application/json","{\"result\":\"failed\",\"error\":\"bad dest\"}"); return; }

    String destPath = baseDir + newBase; destPath.replace("//","/");
    if (LittleFS.exists(destPath)) { G->send(409,"application/json","{\"result\":\"failed\",\"error\":\"exists\"}"); return; }

    // Content rename (with fallback copy-remove)
    bool ok = LittleFS.rename(orig, destPath);
    if (!ok) {
      File in=LittleFS.open(orig,"r");
      if (in) {
        File out=LittleFS.open(destPath,"w");
        if (out) {
          uint8_t b[512]; size_t r;
          while ((r=in.read(b,sizeof(b)))>0) out.write(b,r);
          out.close(); in.close();
          LittleFS.remove(orig);
          ok = true;
        } else {
          in.close();
        }
      }
    }

    // Move mirrored meta:
    if (ok) {
      if (wasDir) {
        // Move entire meta subtree
        String oldMetaRoot = metaFolderFor(orig);
        String newMetaRoot = metaFolderFor(destPath);
        if (LittleFS.exists(oldMetaRoot)) {
          ensureParents(newMetaRoot);
          (void)moveMetaTree(oldMetaRoot, newMetaRoot);
        }
      } else {
        // Single meta file
        String mpOld = metaPathFor(orig);
        String mpNew = metaPathFor(destPath);
        if (LittleFS.exists(mpOld)) {
          ensureParents(mpNew);
          LittleFS.rename(mpOld, mpNew);
        }
      }
    }

    G->send(ok?200:500,"application/json", ok?"{\"result\":\"ok\"}":"{\"result\":\"failed\"}");
  });

  // Delete (files or directories). Also cleans mirrored meta (file or folder subtree).
  server.on("/fsui/api/delete", HTTP_POST, [](){
    if (requireAuth()) return;

    if (!LittleFS.begin()) { G->send(503,"application/json","{\"result\":\"failed\",\"error\":\"fs not mounted\"}"); return; }

    String p = G->arg("path");
    if (!p.length()) { G->send(400,"application/json","{\"result\":\"failed\",\"error\":\"missing path\"}"); return; }
    if (p[0] != '/') p = "/" + p; p.replace("//","/");
    if (!withinRoot(p)) { G->send(403,"application/json","{\"result\":\"failed\",\"error\":\"outside root\"}"); return; }

    // Determine type BEFORE deletion
    bool isDir = false;
    if (LittleFS.exists(p)) { File tf = LittleFS.open(p,"r"); if (tf){ isDir = tf.isDirectory(); tf.close(); } }

    // Delete main content
    bool ok = rmRecursive(p);

    // Clean mirrored meta
    if (isDir) {
      String metaRoot = metaFolderFor(p);
      if (LittleFS.exists(metaRoot)) (void)rmRecursiveMeta(metaRoot);
    } else {
      String mp = metaPathFor(p);
      if (LittleFS.exists(mp)) (void)LittleFS.remove(mp);
    }

    G->send(ok?200:500,"application/json", ok?"{\"result\":\"ok\"}":"{\"result\":\"failed\"}");
  });

  // Upload completion (JSON). The body is constructed from onUpload() side-effects.
  server.on("/fsui/api/upload", HTTP_POST, [](){
    if (requireAuth()) return;

    String body = String("{\"result\":\"")
                + ((sLast.length() && LittleFS.exists(sLast) && !sErr) ? "ok" : "failed")
                + (sLast.length()? String("\",\"file\":\"")+sLast+"\"}":"\"}");
    G->send(200,"application/json; charset=utf-8", body);

    // Reset upload state.
    sLast=""; sErr=false;
  }, onUpload);
}

} // namespace fsui
