/* Kaarne Design Bridge. No network access or credentials in the Penpot worker. */
(() => {
const P=penpot, NS="kaarne-bridge", VERSION=4;
let busy=false, pending=null;
const fail=m=>{throw Error(m)};
const clean=v=>JSON.parse(JSON.stringify(v));
const eq=(a,b)=>JSON.stringify(a)===JSON.stringify(b);
const finite=(v,min=-100000,max=100000)=>typeof v==="number"&&Number.isFinite(v)&&v>=min&&v<=max;
function get(s,k){try{return s[k]}catch(e){return undefined}}
function put(s,k,v){s[k]=v}
function page(){return P.currentPage||fail("Open a Penpot page first")}
function id(s){return s&&s.id||null}
function tag(s,key,val){
 const value=String(val);
 if(typeof s.setSharedPluginData==="function")s.setSharedPluginData(NS,key,value);
 else s.setPluginData(NS+"-"+key,value);
}
function read(s,key){
 return (typeof s.getSharedPluginData==="function"?s.getSharedPluginData(NS,key):"")||s.getPluginData(NS+"-"+key)||"";
}
function roots(){return Array.from(page().root.children||[])}
function walk(shapes,fn){for(const s of shapes){fn(s);if(s.children)walk(s.children,fn)}}
function component(s){try{const c=s.component();return c?{id:c.id,name:c.name,path:c.path,main:!!s.isComponentMainInstance?.(),source:read(c,"source"),reference:id(s.componentRefShape?.())}:null}catch(e){return null}}
function action(a){if(!a)return null;const r={};for(const k of ["type","url","closeWhenClickOutside","addBackgroundOverlay","overlayPosition","relativeTo","position","animation","preserveScrollPosition"])if(get(a,k)!==undefined)r[k]=clean(get(a,k));if(a.destination)r.destination=id(a.destination);return r}
const PROPS=["name","type","x","y","parentX","parentY","width","height","rotation","opacity","hidden","blocked","borderRadius","borderRadiusTopLeft","borderRadiusTopRight","borderRadiusBottomLeft","borderRadiusBottomRight","fills","strokes","flipX","flipY","constraintsHorizontal","constraintsVertical","blendMode","shadows","blur","backgroundBlur","clipContent","showInViewMode","characters","fontFamily","fontId","fontVariantId","fontSize","fontWeight","fontStyle","growType","align","verticalAlign","lineHeight","letterSpacing","textDecoration","textTransform","direction","d","content","tokens"];
function snapshot(){
 const p=page(), nodes=[];
 walk(roots(),s=>{const n={id:s.id,parent:id(s.parent)===id(p.root)?null:id(s.parent),index:s.parentIndex,source:read(s,"source"),route:read(s,"route"),component:component(s),interactions:(s.interactions||[]).map(i=>({trigger:i.trigger,delay:i.delay??null,action:action(i.action)}))};
 for(const k of PROPS){const v=get(s,k);if(v!==undefined&&typeof v!=="function")n[k]=clean(v)}
 if(s.type==="board"){n.layout=s.flex?{kind:"flex",data:readLayout(s.flex)}:s.grid?{kind:"grid",data:readLayout(s.grid)}:null}
 nodes.push(n)});
 return {schema:"kaarne-penpot-page/1",fileId:P.currentFile.id,pageId:p.id,pageName:p.name,nodes,flows:(p.flows||[]).map(f=>({name:f.name,startingBoard:id(f.startingBoard)}))};
}
function readLayout(l){const o={};for(const k of ["dir","direction","alignItems","justifyContent","alignContent","wrap","rowGap","columnGap","paddingTop","paddingLeft","paddingRight","paddingBottom","horizontalSizing","verticalSizing"])if(get(l,k)!==undefined)o[k]=clean(get(l,k));return o}
const color=n=>"#"+Math.max(0,Math.min(255,Math.round(n))).toString(16).padStart(2,"0").repeat(3);
const fill=(n,opacity=1)=>[{fillColor:color(n),fillOpacity:opacity}];
function appendPaint(parent,s){parent.appendChild(s);s.bringToFront();return s}
function attach(s,parent,x,y,w,h){
 if(!s)fail("Penpot did not create a shape");
 if(parent)appendPaint(parent,s);
 if(w>0&&h>0&&(Math.abs(s.width-w)>0.001||Math.abs(s.height-h)>0.001))s.resize(w,h);
 // x/y are canvas coordinates; parentX/Y are relative coordinates.
 if(parent){s.parentX=x;s.parentY=y}else{s.x=x;s.y=y}
 return s;
}
function board(parent,x,y,w,h,name){const s=attach(P.createBoard(),parent,x,y,w,h);s.name=name;s.fills=[];s.clipContent=true;return s}
function rect(parent,x,y,w,h,r,c,name="Surface",alpha=1){if(w<=0||h<=0)return null;const s=attach(P.createRectangle(),parent,x,y,w,h);s.name=name;s.fills=fill(c,alpha);s.strokes=[];s.borderRadius=Math.min(r,w/2,h/2);return s}
function path(parent,points,c,sw,closed){
 if(points.length<2)return null;const x=Math.min(...points.map(p=>p[0])),y=Math.min(...points.map(p=>p[1]));
 const w=Math.max(1,...points.map(p=>p[0]-x)),h=Math.max(1,...points.map(p=>p[1]-y));
 const d=points.map((p,i)=>(i?"L":"M")+(p[0]-x)+" "+(p[1]-y)).join(" ")+(closed?" Z":"");
 const s=P.createPath();s.d=d;s.fills=closed?fill(c):[];s.strokes=closed?[]:[{strokeColor:color(c),strokeWidth:sw,strokeStyle:"solid",strokeAlignment:"center",strokeOpacity:1}];s.name="Native path";appendPaint(parent,s);s.parentX=x;s.parentY=y;return s
}
function exactFont(family,bold){
 const font=P.fonts.findByName(family);
 if(!font||(font.name!==family&&font.fontFamily!==family))fail("Missing exact font: "+family+"; upload to Penpot team Fonts");
 const weight=bold?"700":"400";
 const variant=(font.variants||[]).find(v=>String(v.weight??v.fontWeight)===weight||(weight==="400"&&/^(regular|normal|book)$/i.test(v.name||""))||(weight==="700"&&/^bold$/i.test(v.name||"")));
 if(!variant)fail("Missing exact font variant: "+family+" "+weight);
 return {font,variant};
}
function modelInventory(model){
 if(!model||!model.screens||!Array.isArray(model.components))fail("Expected Kaarne model.json");
 const screens=Object.values(model.screens).flat(),components=model.components,byId=new Map(components.map(c=>[c.id,c]));
 if(byId.size!==components.length||new Set(screens.map(s=>s.id)).size!==screens.length)fail("Duplicate source IDs");
 const visited=new Set(),active=new Set(),fonts=new Map(),missing=new Set();let targets=0,unresolved=0;
 function checkOps(ops){
  if(!Array.isArray(ops))fail("Missing source ops");
  for(const o of ops){
   if(!Array.isArray(o)||!["r","t","e","p","f","m","c","u","i","svg"].includes(o[0]))fail("Unsupported source op");
   if(o[0]==="u"){const c=byId.get(o[5]);if(!c||c.w!==o[3]||c.h!==o[4])fail("Invalid source component: "+o[5]);check(c)}
   if(o[0]==="i"&&!model.backdrops?.[o[5]])missing.add(o[5]);
   if(o[0]==="svg"&&(!model.iconAssets?.[o[5]]||typeof P.createShapeFromSvg!=="function"))fail("Missing SVG asset or SVG import API: "+o[5]);
   if(o[0]==="t"&&o[10])fonts.set(o[9]+":"+o[8],[o[9],o[8]]);
  }
 }
 function check(c){if(visited.has(c.id))return;if(active.has(c.id))fail("Cyclic component "+c.id);active.add(c.id);checkOps(c.ops);active.delete(c.id);visited.add(c.id)}
 for(const c of components){if(!(c.w>0&&c.h>0))fail("Invalid component geometry");check(c)}
 for(const s of screens){if(!(s.w>0&&s.h>0)||!Array.isArray(s.targets)||!Array.isArray(s.routes)||s.targets.length!==s.routes.length)fail("Invalid screen "+s.id);checkOps(s.ops);targets+=s.targets.length;unresolved+=s.routes.filter(r=>r?.mode==="unresolved"&&r.enabled).length}
 if(missing.size)fail("Missing raster assets: "+[...missing].join(", "));
 for(const [family,bold] of fonts.values())exactFont(family,bold);
 return {screens:screens.length,components:components.length,catalog:model.catalog?.length||0,targets,unresolved,fonts:[...fonts.keys()],rasterOnly:screens.filter(s=>s.rasterOnly).map(s=>s.id)};
}
function text(parent,v,labels,idx){
 const [x,y,w,h,size,c,center,bold,family,original]=v;
 const label=labels?labels[idx]??original:original;if(!label||w<=0||h<=0)return null;
 const s=P.createText(label);if(!s)fail("createText failed");
 const {font,variant}=exactFont(family,bold);
 attach(s,parent,x,y,w,h);
 font.applyToText(s,variant);
 s.fontSize=String(size);s.growType="fixed";s.align=center?"center":"left";s.verticalAlign="center";s.lineHeight="1";s.letterSpacing="0";s.fills=fill(c);s.name="Label";
 s.parentX=x;s.parentY=y;
 return s;
}
function mask(parent,v){const [x,y,c,first,...rows]=v;let d="";for(let j=0;j<rows.length;j++){const n=parseInt(rows[j],16);for(let k=0;k<40;){if(Math.floor(n/2**(39-k))%2===0){k++;continue}const start=k++;while(k<40&&Math.floor(n/2**(39-k))%2)k++;d+="M"+start+" "+(first+j)+"h"+(k-start)+"v1h-"+(k-start)+"Z "}}if(!d)return null;const s=P.createPath();s.d=d;s.fills=fill(c);s.strokes=[];s.name="Native mask";appendPaint(parent,s);const points=[...d.matchAll(/M(\d+) (\d+)/g)].map(m=>[Number(m[1]),Number(m[2])]);s.parentX=x+Math.min(...points.map(p=>p[0]));s.parentY=y+Math.min(...points.map(p=>p[1]));return s}
const decode=s=>{const tab="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";let a=0,bits=0;const out=[];for(const c of s){if(c==="=")break;const n=tab.indexOf(c);if(n<0)continue;a=(a<<6)|n;bits+=6;if(bits>=8){bits-=8;out.push((a>>bits)&255)}}return Uint8Array.from(out)};
function sourceMasters(modelKey){
 const masters=new Map();
 for(const lib of P.library.local.components||[]){
  const source=read(lib,"source");if(!source)continue;
  if(read(lib,"model")!==modelKey||read(lib,"importRevision")!==String(VERSION))fail("Existing Kaarne components were imported by an earlier renderer or another model. Use a new blank file.");
  if(masters.has(source))fail("Duplicate imported source component "+source);
  masters.set(source,lib);
 }
 return masters;
}
function importStatus(modelKey){
 const masters=sourceMasters(modelKey),pages=[],screens=[];
 for(const p of P.currentFile.pages||[]){
  if(read(p,"model")!==modelKey||read(p,"batchState")!=="complete")continue;
  const ids=JSON.parse(read(p,"screenIds")||"[]");screens.push(...ids);pages.push({id:p.id,name:p.name,batch:read(p,"batch"),screens:ids});
 }
 return {components:[...masters.keys()],screens,pages};
}
async function importBatch(model,ids,options){
 if(options.fileId!==P.currentFile.id)fail("Open the same Penpot file");
 const status=importStatus(options.modelKey),done=new Set(options.mode==="library"?status.components:status.screens);
 if(ids.every(id=>done.has(id)))return {skipped:true,completed:ids.length};
 if(options.mode!=="library"&&ids.some(id=>done.has(id)))fail("Partial screen batch already exists; inspect before retrying");
 if(!P.createPage||!P.openPage)fail("Current Penpot version does not support automatic page creation");
 let p=(P.currentFile.pages||[]).find(p=>p.name===options.name);
 if(p){
  if(read(p,"model")!==options.modelKey||read(p,"batch")!==options.name||read(p,"batchState")!=="pending")fail("Page already exists: "+options.name+"; inspect before retrying");
 }else{
  p=P.createPage();p.name=options.name;tag(p,"model",options.modelKey);tag(p,"batch",options.name);tag(p,"batchState","pending");
 }
 if(page().id!==p.id)await P.openPage(p);
 if(page().id!==p.id)fail("Penpot did not activate new page; reopen plugin on that page");
 if(roots().length)fail("Incomplete nonempty page: inspect/undo before retrying; no overwrite");
 const result=await importModel(model,ids.filter(id=>!done.has(id)),options);
 tag(p,"model",options.modelKey);tag(p,"batch",options.name);tag(p,"screenIds",JSON.stringify(options.mode==="library"?[]:ids));tag(p,"batchState","complete");
 return {...result,pageId:p.id,pageName:p.name};
}
async function importModel(model,ids,options={}){
 if(!model||!model.screens||!Array.isArray(model.components))fail("Expected Kaarne wireframe v2 model.json");
 const modelKey=options.modelKey||"legacy",library=options.mode==="library";
 const screens=library?[]:Object.values(model.screens).flat().filter(f=>ids.includes(f.id));
 if(!ids.length||new Set(ids).size!==ids.length||(!library&&(screens.length!==ids.length||screens.length>12))||(library&&ids.length>48))fail("Invalid batch size/IDs");
 const p=page();if(roots().length)fail("Import requires an EMPTY Penpot page. Existing pages are never overwritten.");
 const byId=new Map(model.components.map(c=>[c.id,c])), masters=sourceMasters(modelKey), frames=new Map(), visiting=new Set(),media=new Map();let created=0,count=0,linked=0,omitted=0;
 const selected=ids.map(id=>byId.get(id)).filter(Boolean),maxW=Math.max(1,...selected.map(c=>c.w)),maxH=Math.max(1,...selected.map(c=>c.h)),cols=options.qualification?2:Math.max(2,Math.min(4,Math.floor(1300/(maxW+64))));
 if(P.flags)P.flags.naturalChildOrdering=true;
 const block=P.history.undoBlockBegin();
 async function master(cid){
  if(masters.has(cid))return masters.get(cid);
  if(visiting.has(cid))fail("Cyclic component "+cid);
  const c=byId.get(cid);if(!c)fail("Missing component "+cid);
  visiting.add(cid);
  if(!library&&options.requireLibrary)fail("Import library first: "+cid);
  const i=created++,name=c.variant+(c.kind==="trace"?" / "+cid.slice(-8):"");
  const root=board(null,library?(i%cols)*(maxW+64):-c.w-200,Math.floor(i/cols)*(maxH+64),c.w,c.h,c.family+" / "+name);
  root.clipContent=false;
  await draw(root,c.ops,c.labels);const lib=P.library.local.createComponent([root]);
  if(!lib)fail("Component creation failed");
  lib.path=(c.kind==="catalog"?"Kaarne / Controls / ":c.kind==="icon"?"Kaarne / SVG icons / ":"Kaarne / Source instances / ")+c.family;lib.name=name;
  tag(lib,"source",cid);tag(lib,"model",modelKey);tag(lib,"importRevision",VERSION);tag(lib.mainInstance(),"source",cid);
  masters.set(cid,lib);visiting.delete(cid);return lib;
 }
 async function draw(parent,ops,labels){let index=0;for(const o of ops){
  const [type,...v]=o;
  if(type==="r"){const [x,y,w,h,r,c,b,s]=v;if(s){rect(parent,x,y,w,h,r,b,"Border");rect(parent,x+s,y+s,w-2*s,h-2*s,Math.max(0,r-s),c)}else rect(parent,x,y,w,h,r,c)}
  else if(type==="t"){text(parent,v,labels,index++);}
  else if(type==="e"){const [x,y,w,h,c]=v;const e=attach(P.createEllipse(),parent,x,y,w,h);e.fills=fill(c);e.strokes=[]}
  else if(type==="p")path(parent,v.slice(2),v[0],v[1],false);
  else if(type==="f")path(parent,v.slice(1),v[0],1,true);
  else if(type==="m")mask(parent,v);
  else if(type==="c"){const [x,y,w,h,r,c,cx,cy,cw,ch]=v;const b=board(parent,cx,cy,cw,ch,"Native clip");rect(b,x-cx,y-cy,w,h,r,c)}
  else if(type==="u"){const [x,y,w,h,cid,ls]=v;const lib=await master(cid);const n=attach(lib.instance(),parent,x,y,w,h);tag(n,"source",cid);let j=0;walk([n],s=>{if(s.type==="text"&&j<ls.length){const a=ls[j++];if(s.characters!==a)s.characters=a}});count++}
  else if(type==="svg"){
   const [x,y,w,h,key]=v,original=model.iconAssets?.[key];if(!original)fail("Missing SVG "+key);
   // The invisible viewport anchor preserves the original icon coordinate system.
   const svg=original.replace(/<svg\b[^>]*>/,m=>m+'<rect x="0" y="0" width="'+w+'" height="'+h+'" fill="#000000" fill-opacity="0" stroke="none"/>');
   const n=P.createShapeFromSvg(svg);if(!n)fail("SVG import failed: "+key);
   if(Math.abs(n.width-w)>0.05||Math.abs(n.height-h)>0.05)fail("SVG viewport mismatch: "+key);
   appendPaint(parent,n);n.parentX=x;n.parentY=y;n.name=key;
  }
  else if(type==="i"){const [x,y,w,h,key]=v;if(!model.backdrops?.[key])fail("Missing raster asset "+key);const n=rect(parent,x,y,w,h,0,238,"Source raster");if(!media.has(key))media.set(key,await P.uploadMediaData(key,decode(model.backdrops[key]),"image/png"));n.fills=[{fillImage:media.get(key),fillOpacity:1}]}
  else fail("Unsupported trace op "+type);
 }}
 try{
  if(library){
   for(const cid of ids)await master(cid);
   if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();
   const samples=ids.map(cid=>masters.get(cid)?.mainInstance()).filter(Boolean);
   if(options.qualification){P.selection=samples;if(P.viewport?.zoomToFitAll)P.viewport.zoomToFitAll();}
   const textAudit=[];for(const root of samples)walk([root],s=>{if(s.type==="text"&&textAudit.length<16)textAudit.push({characters:s.characters,fontFamily:s.fontFamily,fontId:s.fontId,fontSize:s.fontSize,fontWeight:s.fontWeight,bounds:s.textBounds});});
   return {screens:0,masters:created,totalMasters:masters.size,instances:count,textAudit};
  }
  for(let i=0;i<screens.length;i++){const f=screens[i],b=board(null,(i%4)*(Math.max(...screens.map(s=>s.w))+100),Math.floor(i/4)*(Math.max(...screens.map(s=>s.h))+100),f.w,f.h,f.id+" · "+f.n);b.fills=fill(model.palette?.[f.meta?.shell?.[2]||f.meta?.picker?.[2]||0]?.[0]??255);tag(b,"source",f.id);tag(b,"reference",f.reference||"");tag(b,"meta",JSON.stringify(f.meta||{}));frames.set(f.id,b);await draw(b,f.ops,null)}
  for(const f of screens){const b=frames.get(f.id);for(let i=0;i<f.targets.length;i++){const [x,y,w,h,a,arg,enabled,surface]=f.targets[i],r=f.routes[i];if(w<=0||h<=0)continue;const hshape=rect(b,x,y,w,h,0,0,"Hit / "+(r?.label||a)+" / "+surface,0);tag(hshape,"source",f.id+":hit:"+i);tag(hshape,"route",JSON.stringify(r||{}));if(enabled&&r?.to&&frames.has(r.to)){hshape.addInteraction("click",{type:"navigate-to",destination:frames.get(r.to)});linked++}else if(enabled&&r?.mode==="back"){hshape.addInteraction("click",{type:"previous-screen"});linked++}else if(enabled)omitted++}}
  if(screens.length>0&&!p.flows?.some(flow=>id(flow.startingBoard)===id(frames.get(screens[0].id))))p.createFlow("Kaarne pilot",frames.get(screens[0].id));
  P.selection=[frames.get(screens[0].id)];if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();return {screens:frames.size,masters:created,totalMasters:masters.size,instances:count,linked,omitted};
 }finally{P.history.undoBlockFinish(block)}
}
const EDIT=new Set(["name","x","y","parentX","parentY","width","height","rotation","opacity","hidden","blocked","borderRadius","borderRadiusTopLeft","borderRadiusTopRight","borderRadiusBottomLeft","borderRadiusBottomRight","fills","strokes","characters","fontSize","fontWeight","align","verticalAlign","lineHeight","letterSpacing","clipContent","d"]);
const NEW=new Set(["rectangle","ellipse","text","board","path"]);
function validateValue(k,v){if(["x","y","parentX","parentY","rotation","letterSpacing"].includes(k))return finite(v)||typeof v==="string"&&k==="letterSpacing";
 if(["width","height"].includes(k))return finite(v,1,20000);if(k==="opacity")return finite(v,0,1);if(k.startsWith("borderRadius"))return finite(v,0,10000);
 if(["hidden","blocked","clipContent"].includes(k))return typeof v==="boolean";
 if(["fills","strokes"].includes(k))return Array.isArray(v)&&v.length<=16&&v.every(a=>a&&typeof a==="object"&&!a.fillImage&&!a.strokeImage);
 return typeof v==="string"&&v.length<=65536;
}
function plan(base,patch){
 if(!base||base.schema!=="kaarne-penpot-page/1"||!patch||patch.schema!=="kaarne-penpot-patch/1")fail("Invalid schema");
 if(base.fileId!==P.currentFile.id||base.pageId!==page().id||patch.fileId!==base.fileId||patch.pageId!==base.pageId)fail("Wrong Penpot file or page");
 const live=snapshot();if(!eq(base,live))fail("Conflict: Penpot changed since the GitHub snapshot. Publish your latest edits first.");
 const nodes=new Map(live.nodes.map(n=>[n.id,n]));const ops=patch.ops;if(!Array.isArray(ops)||!ops.length||ops.length>1000)fail("Invalid operation count");
 const touched=new Set();
 for(const o of ops){if(!o||!["set","add","move","remove","navigate"].includes(o.op))fail("Unsupported operation");
  if(o.op==="add"){if(typeof o.key!=="string"||touched.has(o.key)||nodes.has(o.key)||!NEW.has(o.type)||!o.parent||nodes.get(o.parent)?.type!=="board")fail("Invalid add");touched.add(o.key);if(!o.props||!finite(o.props.width,1,20000)||!finite(o.props.height,1,20000))fail("New shape needs size");}
  else{const n=nodes.get(o.id);if(!n)fail("Unknown shape "+o.id);if(touched.has(o.id))fail("One operation per shape per patch");touched.add(o.id);
   if(o.op==="move"&&(!nodes.has(o.parent)||nodes.get(o.parent).type!=="board"||o.parent===o.id||!finite(o.x)||!finite(o.y)))fail("Invalid parent/position");
   if(o.op==="move"){for(let n=nodes.get(o.parent);n;n=nodes.get(n.parent))if(n.id===o.id)fail("Parent cycle")}
   if(o.op==="remove"&&n.component)fail("Refusing component removal; use editor manually");
   if(o.op==="navigate"&&nodes.get(o.destination)?.type!=="board")fail("Invalid destination");
  }
  if(o.op==="set"||o.op==="add"){if(!o.props||typeof o.props!=="object")fail("Missing props");for(const [k,v] of Object.entries(o.props))if(!EDIT.has(k)||!validateValue(k,v))fail("Invalid property "+k)}
 }
 // Prevent removal of a parent that is also referenced by another operation.
 const removed=new Set(ops.filter(o=>o.op==="remove").map(o=>o.id));for(const o of ops){for(let n=nodes.get(o.parent||o.id);n;n=nodes.get(n.parent)){if(removed.has(n.id)&&!(o.op==="remove"&&o.id===n.id))fail("Patch references removed ancestor")}}
 return {ops,summary:ops.map(o=>({op:o.op,id:o.id||o.key,name:nodes.get(o.id)?.name||o.props?.name||"",properties:Object.keys(o.props||{})})),removals:removed.size};
}
function setProps(s,props){const w=props.width??s.width,h=props.height??s.height;if(props.width!==undefined||props.height!==undefined)s.resize(w,h);for(const [k,v] of Object.entries(props))if(k!=="width"&&k!=="height")put(s,k,v)}
async function apply(base,patch,allowRemove){
 const p=plan(base,patch);if(p.removals&&!allowRemove)fail("Deletion requires explicit confirmation");
 const pg=page(),block=P.history.undoBlockBegin();const made={};
 try{for(const o of p.ops){
   const s=o.id?pg.getShapeById(o.id):null;
   if(o.op==="set")setProps(s,o.props);
   else if(o.op==="remove")s.remove();
   else if(o.op==="move"){pg.getShapeById(o.parent).appendChild(s);s.parentX=o.x;s.parentY=o.y;if(Number.isInteger(o.index))s.setParentIndex(o.index)}
   else if(o.op==="navigate"){for(const i of s.interactions||[])if(i.trigger==="click")s.removeInteraction(i);s.addInteraction("click",{type:"navigate-to",destination:pg.getShapeById(o.destination)})}
   else{const n=o.type==="text"?P.createText(o.props.characters||"Text"):o.type==="rectangle"?P.createRectangle():o.type==="ellipse"?P.createEllipse():o.type==="path"?P.createPath():P.createBoard();if(!n)fail("Creation failed");pg.getShapeById(o.parent).appendChild(n);setProps(n,o.props);tag(n,"source",o.key);made[o.key]=n.id}
  }
 }finally{P.history.undoBlockFinish(block)}
 if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();
 return {created:made,snapshot:snapshot()};
}
const api={snapshot,plan,apply,importModel,importBatch,modelInventory,importStatus,appendPaint,eq};
if(typeof module!=="undefined"&&module.exports){module.exports=api;return}
P.ui.open("Kaarne Source Importer","http://localhost:8765/import.html",{width:420,height:680});
P.ui.onMessage(async m=>{if(!m||m.ns!==NS||!Number.isInteger(m.seq))return;if(busy){P.ui.sendMessage({ns:NS,seq:m.seq,error:"Plugin is busy"});return}busy=true;try{let value;
 if(m.cmd==="snapshot"){if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();value=snapshot();}
 else if(m.cmd==="info")value={fileId:P.currentFile.id,pageId:page().id,pageName:page().name,lastSha:read(page(),"sha")};
 else if(m.cmd==="mark"){if(m.pageId!==page().id||!/^([a-f0-9]{40})$/.test(m.sha))fail("Wrong page/SHA");tag(page(),"sha",m.sha);value=true}
 else if(m.cmd==="inventory")value=modelInventory(m.model);
 else if(m.cmd==="importStatus")value=importStatus(m.modelKey);
 else if(m.cmd==="importBatch")value=await importBatch(m.model,m.ids,m.options);
 else if(m.cmd==="openImportedPage"){if(m.fileId!==P.currentFile.id||!importStatus(m.modelKey).pages.some(p=>p.id===m.pageId))fail("Not an imported page");await P.openPage(m.pageId);if(page().id!==m.pageId)fail("Page did not activate");value=page().id}
 else if(m.cmd==="import")value=await importModel(m.model,m.ids,m.options);
 else if(m.cmd==="plan"){pending=null;if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();value=plan(m.base,m.patch);pending={base:m.base,patch:m.patch}}
 else if(m.cmd==="apply"){if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();if(!pending)fail("Preview patch first");const q=pending;pending=null;value=await apply(q.base,q.patch,m.allowRemove===true)}
 else fail("Unknown command");
 P.ui.sendMessage({ns:NS,seq:m.seq,value});
 }catch(e){P.ui.sendMessage({ns:NS,seq:m.seq,error:String(e.message||e)})}finally{busy=false}});
})();