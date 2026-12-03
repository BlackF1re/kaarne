"use strict";
const $=id=>document.getElementById(id),NS="kaarne-bridge";let seq=0,pending=new Map();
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
async function info(){const p=await rpc("info");$("page").textContent=p.pageName;return p}
function wrap(id,fn){$(id).onclick=async()=>{
 const controls=[...document.querySelectorAll("input,button")],force=$("force").checked,allowRemove=$("delete").checked;
 controls.forEach(b=>b.disabled=true);
 try{const c=config();if(!c.token)throw Error("Введи GitHub PAT");await fn(c,force,allowRemove)}
 catch(e){log(String(e.message||e))}
 finally{controls.forEach(b=>b.disabled=false);$("force").checked=false;$("delete").checked=false}
}}
function checkIdentity(i,s){if(s.fileId!==i.fileId||s.pageId!==i.pageId)throw Error("Открыта другая страница")}
function publishDecision(old,lastSha,s,force){
 if(old&&JSON.stringify(parse(old))===JSON.stringify(s))return "same";
 if(!force&&((old&&old.sha!==lastSha)||(!old&&lastSha)))throw Error("Конфликт GitHub. Включи принудительную перезапись, если версия Penpot должна победить.");
 return "write";
}
async function send(c,force){
 const i=await info(),s=await rpc("snapshot");checkIdentity(i,s);
 const p=path(i,"snapshot"),old=await gh(c,p),str=JSON.stringify(s,null,2)+"\n";
 if(size(str)>8000000)throw Error("Снимок >8 MB. Разбей дизайн на страницы.");
 if(publishDecision(old,i.lastSha,s,force)==="same"){
  await rpc("mark",{pageId:i.pageId,sha:old.sha});log("GitHub уже содержит этот снимок.");return;
 }
 // Even in force mode use the currently observed SHA. A concurrent remote write causes
 // GitHub to reject the PUT; no automatic retry and no branch history rewrite.
 const current=await rpc("snapshot");checkIdentity(i,current);
 if(JSON.stringify(current)!==JSON.stringify(s))throw Error("Penpot изменился во время отправки. Повтори команду.");
 const result=await gh(c,p,"PUT",{message:(force?"Penpot force: ":"Penpot: ")+s.pageName,branch:c.branch,content:to64(str),...(old?{sha:old.sha}:{})});
 await rpc("mark",{pageId:i.pageId,sha:result.content.sha});log({status:"Отправлено",commit:result.commit.sha,path:p,nodes:s.nodes.length,forced:force});
}
async function receive(c,force,allowRemove){
 const i=await info(),bp=path(i,"snapshot"),pp=path(i,"patch"),b=await gh(c,bp),p=await gh(c,pp);
 if(!b||!p)throw Error("Нет снимка или патча в GitHub");
 const base=parse(b),patch=parse(p);
 checkIdentity(i,base);checkIdentity(i,patch);
 if(!force&&patch.baseSha!==b.sha)throw Error("Патч устарел. Включи принудительную перезапись, если изменения GitHub должны победить.");
 if(patch.ops?.some(o=>o.op==="remove")&&!allowRemove)throw Error("В патче есть удаления. Разреши удаления и повтори.");
 const b2=await gh(c,bp),p2=await gh(c,pp);
 if(b2?.sha!==b.sha||p2?.sha!==p.sha)throw Error("GitHub изменился во время чтения. Повтори команду.");
 const result=await rpc("receive",{fileId:i.fileId,pageId:i.pageId,base,patch,patchSha:p.sha,remote:c.repo+"@"+c.branch,force,allowRemove});
 log(result.skipped?"Этот патч уже применён.":{status:"Получено",...result,next:"Отправь изменения, чтобы обновить снимок GitHub."});
}
wrap("push",send);wrap("pull",receive);
info().catch(e=>log(e.message));
