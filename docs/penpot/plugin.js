/* Kaarne Design Bridge. No network access or credentials in the Penpot worker. */
(() => {
const P=penpot, NS="kaarne-bridge";
let busy=false;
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
const EDIT=new Set(["name","x","y","parentX","parentY","width","height","rotation","opacity","hidden","blocked","borderRadius","borderRadiusTopLeft","borderRadiusTopRight","borderRadiusBottomLeft","borderRadiusBottomRight","fills","strokes","characters","fontSize","fontWeight","align","verticalAlign","lineHeight","letterSpacing","clipContent","d"]);
const NEW=new Set(["rectangle","ellipse","text","board","path"]);
function validateValue(k,v){if(["x","y","parentX","parentY","rotation","letterSpacing"].includes(k))return finite(v)||typeof v==="string"&&k==="letterSpacing";
 if(["width","height"].includes(k))return finite(v,1,20000);if(k==="opacity")return finite(v,0,1);if(k.startsWith("borderRadius"))return finite(v,0,10000);
 if(["hidden","blocked","clipContent"].includes(k))return typeof v==="boolean";
 if(["fills","strokes"].includes(k))return Array.isArray(v)&&v.length<=16&&v.every(a=>a&&typeof a==="object"&&!a.fillImage&&!a.strokeImage);
 return typeof v==="string"&&v.length<=65536;
}
function plan(base,patch,force=false){
 if(!base||base.schema!=="kaarne-penpot-page/1"||!patch||patch.schema!=="kaarne-penpot-patch/1")fail("Invalid schema");
 if(base.fileId!==P.currentFile.id||base.pageId!==page().id||patch.fileId!==base.fileId||patch.pageId!==base.pageId)fail("Wrong Penpot file or page");
 const live=snapshot();if(!force&&!eq(base,live))fail("Conflict: Penpot changed since the GitHub snapshot. Enable force to overwrite properties targeted by this patch.");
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
async function apply(base,patch,allowRemove,force=false){
 const p=plan(base,patch,force);if(p.removals&&!allowRemove)fail("Deletion requires explicit confirmation");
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
const api={snapshot,plan,apply,eq};
if(typeof module!=="undefined"&&module.exports){module.exports=api;return}
P.ui.open("Kaarne Design Bridge","http://localhost:8765/index.html",{width:360,height:480});
P.ui.onMessage(async m=>{if(!m||m.ns!==NS||!Number.isInteger(m.seq))return;if(busy){P.ui.sendMessage({ns:NS,seq:m.seq,error:"Plugin is busy"});return}busy=true;try{let value;
 if(m.cmd==="snapshot"){if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();value=snapshot();}
 else if(m.cmd==="info")value={fileId:P.currentFile.id,pageId:page().id,pageName:page().name,lastSha:read(page(),"sha")};
 else if(m.cmd==="mark"){if(m.pageId!==page().id||!/^([a-f0-9]{40})$/.test(m.sha))fail("Wrong page/SHA");tag(page(),"sha",m.sha);value=true}
 else if(m.cmd==="receive"){
  if(P.waitForLayoutUpdate)await P.waitForLayoutUpdate();
  const p=page();if(m.fileId!==P.currentFile.id||m.pageId!==p.id||!/^([a-f0-9]{40})$/.test(m.patchSha)||typeof m.remote!=="string"||m.remote.length>500)fail("Wrong page or invalid patch identity");
  const appliedKey="applied-"+m.patchSha;
  if(read(p,appliedKey)===m.remote){value={skipped:true,reason:"Patch already applied"}}
  else{
   const result=await apply(m.base,m.patch,m.allowRemove===true,m.force===true);
   tag(p,appliedKey,m.remote);
   value={created:result.created,nodes:result.snapshot.nodes.length,forced:m.force===true};
  }
 }
 else fail("Unknown command");
 P.ui.sendMessage({ns:NS,seq:m.seq,value});
 }catch(e){P.ui.sendMessage({ns:NS,seq:m.seq,error:String(e.message||e)})}finally{busy=false}});
})();
