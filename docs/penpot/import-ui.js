"use strict";
const $=id=>document.getElementById(id),NS="kaarne-bridge";let seq=0,pending=new Map(),model=null,review=null,modelKey=null;
const log=v=>{$("log").textContent=typeof v==="string"?v:JSON.stringify(v,null,2)};
window.addEventListener("message",e=>{if(e.source!==window.parent||e.data?.ns!==NS)return;const m=e.data,p=pending.get(m.seq);if(!p)return;pending.delete(m.seq);clearTimeout(p.timer);m.error?p.reject(Error(m.error)):p.resolve(m.value)});
function rpc(cmd,args={}){return new Promise((resolve,reject)=>{const n=++seq;const timer=setTimeout(()=>{pending.delete(n);reject(Error("Penpot did not respond; inspect canvas before retrying"))},300000);pending.set(n,{resolve,reject,timer});parent.postMessage({ns:NS,seq:n,cmd,...args},"*")})}
const to64=s=>{const a=new TextEncoder().encode(s);let str="";for(let i=0;i<a.length;i+=8192)str+=String.fromCharCode(...a.subarray(i,i+8192));return btoa(str)};
const from64=s=>new TextDecoder().decode(Uint8Array.from(atob(s.replace(/\s/g,"")),x=>x.charCodeAt(0)));
function config(){const repo=$("repo").value.trim(),branch=$("branch").value.trim();if(!/^[\w.-]+\/[\w.-]+$/.test(repo)||!branch||branch.includes(".."))throw Error("Неверный репозиторий/ветка");return {repo,branch,token:$("token").value.trim()}}
function path(info,kind){if(!/^[\w-]+$/.test(info.fileId)||!/^[\w-]+$/.test(info.pageId))throw Error("Invalid page ID");return "design/"+info.fileId+"/"+info.pageId+"/"+kind+".json"}
async function gh(c,p,method="GET",body=null){const headers={Accept:"application/vnd.github+json","X-GitHub-Api-Version":"2022-11-28"};if(c.token)headers.Authorization="Bearer "+c.token;if(body)headers["Content-Type"]="application/json";const u="https://api.github.com/repos/"+c.repo+"/contents/"+p.split("/").map(encodeURIComponent).join("/")+(method==="GET"?"?ref="+encodeURIComponent(c.branch):"");const res=await fetch(u,{method,headers,body:body?JSON.stringify(body):undefined,cache:"no-store",redirect:"error"});if(method==="GET"&&res.status===404)return null;if(!res.ok)throw Error("GitHub HTTP "+res.status+"; check access and branch");const data=await res.json();if(method==="GET"&&data.encoding!=="base64"&&data.sha&&data.size<=8000000){const blob=await fetch("https://api.github.com/repos/"+c.repo+"/git/blobs/"+data.sha,{headers,cache:"no-store",redirect:"error"});if(!blob.ok)throw Error("GitHub blob HTTP "+blob.status);const b=await blob.json();data.content=b.content;data.encoding=b.encoding;}return data}
function parse(f){if(!f||f.encoding!=="base64"||!f.content)throw Error("Missing or too large GitHub JSON");return JSON.parse(from64(f.content))}
function size(s){return new TextEncoder().encode(s).length}
function download(s,name){const a=document.createElement("a");a.href=URL.createObjectURL(new Blob([s],{type:"application/json"}));a.download=name;a.click();setTimeout(()=>URL.revokeObjectURL(a.href),1000)}
async function info(){const p=await rpc("info");$("page").textContent=p.pageName+" · "+p.pageId;return p}
function invalidate(){review=null;$("apply").disabled=true;$("delete").checked=false}
function wrap(id,fn){$(id).onclick=async()=>{const buttons=[...document.querySelectorAll("button")];buttons.forEach(b=>b.disabled=true);try{await fn()}catch(e){log(String(e.message||e))}finally{buttons.forEach(b=>b.disabled=false);$("apply").disabled=!review}}}
$("model").onchange=async()=>{try{const bytes=await $("model").files[0].arrayBuffer();model=JSON.parse(new TextDecoder().decode(bytes));modelKey=Array.from(new Uint8Array(await crypto.subtle.digest("SHA-256",bytes)),x=>x.toString(16).padStart(2,"0")).join("");const el=$("screens");el.replaceChildren();for(const f of Object.values(model.screens).flat()){const opt=document.createElement("option");opt.value=f.id;opt.textContent=f.id+" · "+f.n;el.append(opt)}for(const o of el.options)if(["P-shell-001","P-shell-004","P-shell-092","P-shell-012"].includes(o.value))o.selected=true;log({message:"Модель загружена. Нажми проверку модели перед импортом.",screens:Object.values(model.screens).flat().length,components:model.components.length,catalog:model.catalog?.length||0})}catch(e){model=null;modelKey=null;log(e.message)}};
wrap("import",async()=>{invalidate();if(!model)throw Error("Выбери model.json из архива v2");const ids=[...$("screens").selectedOptions].map(o=>o.value);log("Импорт…");await rpc("inventory",{model});log(await rpc("import",{model,ids,options:{modelKey}}))});
function requireModel(){if(!model||!modelKey)throw Error("Выбери model.json")}
function batches(){
 const out=[],chunk=(xs,n)=>Array.from({length:Math.ceil(xs.length/n)},(_,i)=>xs.slice(i*n,(i+1)*n));
 const catalog=model.components.filter(c=>c.kind==="catalog"),byId=new Map(model.components.map(c=>[c.id,c]));
 const wanted=[["Button","Kind=Primary, State=Normal"],["Button","Kind=Secondary, State=Normal"],["Button","Kind=Primary, State=Focused"],["Checkbox","Value=Off, State=Normal"],["Checkbox","Value=On, State=Normal"],["Switch","Value=On, State=Normal"],["Field","State=Normal"],["Row","Value=Off, State=Normal"]];
 const sample=[];for(const [family,variant] of wanted){const c=catalog.find(c=>c.family===family&&c.variant.startsWith(variant)&&c.variant.includes("Theme=Light"));const child=c?.ops.find(o=>o[0]==="u");if(child&&byId.has(child[5])&&!sample.includes(child[5]))sample.push(child[5]);}
 if(sample.length)out.push({mode:"library",ids:sample,name:"Kaarne / 00 — Visual check",qualification:true});
 for(const [kind,label] of [["trace","Source controls"],["catalog","Control catalogue"],["icon","Symbolic SVG icons"]]){
  const list=model.components.filter(c=>(c.kind||"trace")===kind&&!sample.includes(c.id));
  // Dependency order of the source trace is retained.
  for(const [i,part] of chunk(list,40).entries())out.push({mode:"library",ids:part.map(c=>c.id),name:"Kaarne / "+label+" / "+String(i+1).padStart(2,"0")});
 }
 for(const [group,screens] of Object.entries(model.screens)){
  for(const [i,part] of chunk(screens,8).entries())out.push({mode:"screens",ids:part.map(s=>s.id),name:"Kaarne / "+group+" / "+String(i+1).padStart(2,"0")});
 }
 return out;
}
wrap("inventory",async()=>{requireModel();log({...await rpc("inventory",{model}),...await rpc("importStatus",{modelKey}),batches:batches().length})});
async function runBatches(all){
 requireModel();invalidate();await rpc("inventory",{model});const fileId=(await info()).fileId,plan=batches();let status=await rpc("importStatus",{modelKey}),n=0;
 for(const b of plan){
  const done=new Set(b.mode==="library"?status.components:status.screens);
  if(b.ids.every(id=>done.has(id)))continue;
  log({batch:b.name,remaining:plan.length-n,completedScreens:status.screens.length,completedComponents:status.components.length});
  const result=await rpc("importBatch",{model,ids:b.ids,options:{...b,fileId,modelKey,requireLibrary:true}});
  status=await rpc("importStatus",{modelKey});n++;
  log({result,completedScreens:status.screens.length,completedComponents:status.components.length,expectedScreens:Object.values(model.screens).flat().length,expectedComponents:model.components.length});
  if(!all||b.qualification||$("pause").checked)break;
 }
 if(!n)log({message:"Все партии уже импортированы.",screens:status.screens.length,components:status.components.length});
}
wrap("next",()=>runBatches(false));
wrap("all",()=>runBatches(true));
wrap("export",async()=>{const s=await rpc("snapshot");download(JSON.stringify(s,null,2),s.pageId+".json");log({nodes:s.nodes.length,page:s.pageName})});
async function publishPage(c){if(!c.token)throw Error("Введи токен с доступом Contents: read/write к репозиторию");const i=await info(),s=await rpc("snapshot");if(s.pageId!==i.pageId)throw Error("Page changed");const p=path(i,"snapshot"),old=await gh(c,p),str=JSON.stringify(s,null,2)+"\n";if(size(str)>8000000)throw Error("Снимок >8 MB: разбей дизайн на отдельные страницы. Ничего не записано.");
 if(old&&old.sha!==i.lastSha){if(JSON.stringify(parse(old))===JSON.stringify(s)){await rpc("mark",{pageId:i.pageId,sha:old.sha});log("Снимок уже совпадает; база обновлена.");return}throw Error("Конфликт GitHub: сохранён другой снимок. Не перезаписываю. Скачай локальный JSON для сравнения.")}
 const result=await gh(c,p,"PUT",{message:"Penpot: "+s.pageName,branch:c.branch,content:to64(str),...(old?{sha:old.sha}:{})});await rpc("mark",{pageId:i.pageId,sha:result.content.sha});const summary={commit:result.commit.sha,path:p,nodes:s.nodes.length};log(summary);return summary}
wrap("push",async()=>{invalidate();await publishPage(config())});
wrap("pushall",async()=>{requireModel();invalidate();const c=config(),fileId=(await info()).fileId,status=await rpc("importStatus",{modelKey});let published=0;for(const p of status.pages){await rpc("openImportedPage",{modelKey,fileId,pageId:p.id});await publishPage(c);published++;log({published,total:status.pages.length,page:p.name});if($("pause").checked)break;}log({published,total:status.pages.length});});
wrap("review",async()=>{invalidate();const c=config(),i=await info(),b=await gh(c,path(i,"snapshot")),p=await gh(c,path(i,"patch"));if(!b||!p)throw Error("Нет опубликованного снимка или патча");const patch=parse(p),base=parse(b);if(patch.baseSha!==b.sha)throw Error("Патч относится к другому SHA снимка");const plan=await rpc("plan",{base,patch});review={c,i,baseSha:b.sha,patchSha:p.sha,plan};log(plan)});
wrap("apply",async()=>{const r=review;if(!r)throw Error("Сначала проверь патч");const i=await info();if(i.pageId!==r.i.pageId||i.fileId!==r.i.fileId)throw Error("Открыта другая страница");const b=await gh(r.c,path(i,"snapshot")),p=await gh(r.c,path(i,"patch"));if(b?.sha!==r.baseSha||p?.sha!==r.patchSha)throw Error("GitHub изменился. Проверь патч повторно.");const result=await rpc("apply",{allowRemove:$("delete").checked});invalidate();log({created:result.created,nodes:result.snapshot.nodes.length,next:"Проверь макет, затем опубликуй новый снимок."})});
for(const id of ["repo","branch","token"])$(id).addEventListener("input",invalidate);
info().catch(e=>log(e.message));