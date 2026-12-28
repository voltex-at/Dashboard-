#pragma once
const char GATEWAY_PAGE[] PROGMEM=R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Dashboardy · BLE Research Gateway</title>
<style>
:root{color-scheme:dark;--bg:#091321;--panel:#132237;--line:#304861;--accent:#69d7ff;--muted:#a9bdd1}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:#eaf3ff;font:15px system-ui,sans-serif}
main{max-width:1100px;margin:auto;padding:20px}h1{font-size:24px;margin:0 0 6px}h2{font-size:17px;margin:0 0 12px}
p{color:var(--muted);line-height:1.55}.header{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
.panel{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:14px;margin:12px 0}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:12px}.grid .panel{margin:0}
input,select,button{font:inherit;border:1px solid var(--line);border-radius:7px;padding:10px;background:#0b182a;color:inherit}
input{max-width:100%;width:100%}button{cursor:pointer}button:hover{border-color:var(--accent)}button.primary{background:#166a99;border-color:#288ac1}
.actions{display:flex;gap:8px;flex-wrap:wrap;margin:8px 0}.actions input{flex:1;min-width:130px}
small,.muted{color:var(--muted)}pre{height:300px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere;background:#08121f;border-radius:8px;padding:10px;font:12px/1.5 monospace}
table{width:100%;border-collapse:collapse;font-size:12px;overflow-wrap:anywhere}td,th{padding:7px;border-bottom:1px solid var(--line);text-align:left}td button{font-size:12px;padding:6px;margin:2px}
#state{color:var(--accent)}.warn{color:#ffcb83}.scroll{overflow:auto;max-height:300px}.stack{display:grid;gap:6px}#notice{min-height:1.5em}
</style>
<main><div class="header"><div><h1>Dashboardy · BLE Research Gateway</h1><small>Pure Air6 Ultra / 0.2.0 DEV · stationary bench diagnostics</small></div><b id="state">Not connected</b></div>
<div class="panel" id="auth"><h2>Local access</h2><p>Enter the session token displayed by the USB serial console. Use the private Dashboardy Wi-Fi access point or a trusted LAN; do not expose this service to the internet.</p><div class="actions"><input id="token" type="password" placeholder="Session token" autocomplete="off"><button class="primary" id="login">Connect</button></div></div>
<div id="workspace" hidden>
<div class="panel"><div class="header"><h2>BLE session</h2><span id="status" class="muted">—</span></div>
<div class="actions"><button data-cmd="ble scan" class="primary">Scan devices</button><button data-cmd="ble status">Status</button><button data-cmd="ble disconnect">Disconnect</button><button data-cmd="ble clear">Forget target</button></div>
<div class="scroll"><table><thead><tr><th>Name</th><th>Address / type</th><th>RSSI</th><th></th></tr></thead><tbody id="devices"></tbody></table></div>
<div class="actions"><input id="mac" placeholder="AA:BB:CC:DD:EE:FF"><select id="type"><option>public</option><option>random</option></select><button id="select">Select target</button><button data-cmd="ble connect" class="primary">Connect</button></div>
<small>Only select your own scooter. Close the original app if BLE allows only one client.</small></div>
<div class="grid"><section class="panel"><h2>GATT explorer</h2><div class="actions"><button data-cmd="ble gatt" class="primary">Discover</button><button id="readall">Read all readable</button></div><div class="scroll"><table><thead><tr><th>Service / characteristic</th><th>Flags</th><th>Action</th></tr></thead><tbody id="chars"></tbody></table></div><p>Write flags are informational. No proprietary command transmission.</p></section>
<section class="panel"><h2>Capture controls</h2><div class="actions"><button data-cmd="ble decode on">Candidate decoder on</button><button data-cmd="ble decode off">Off</button></div><div class="actions"><input id="mark" placeholder="e.g. original display battery 78%"><button id="markbtn">Add marker</button></div><div class="actions"><button id="export" class="primary">Export capture JSON</button><button id="clear">Clear capture</button></div><small>Browser retains up to 20,000 records while open; device retains the most recent 2,048. Capture may contain device identifiers or sensitive raw data. Review before sharing. Nearby scan records are excluded by default.</small><div class="actions"><label><input type="checkbox" id="scanexport" style="width:auto"> Include nearby scan records</label></div><p id="count">0 records</p><p id="nfc">NFC: —</p></section></div>
<section class="panel"><div class="header"><h2>Live diagnostic log</h2><small id="notice"></small></div><pre id="log"></pre></section></div>
</main><script>
"use strict";
let token="",timer=null,after=0,records=[],deviceMap=new Map(),charMap=new Map(),gaps=0,removed=0,session="",busy=false,generation=0;
const el=id=>document.getElementById(id);
function txt(id,s){el(id).textContent=s;}
function inform(s){txt("notice",s);}
async function api(path,method="GET",body){const options={method,headers:{"X-Dashboard-Token":token},cache:"no-store"};if(body!==undefined){options.body=body;options.headers["Content-Type"]="text/plain";}
 const resp=await fetch(path,options);if(!resp.ok)throw Error(await resp.text());return resp.json();}
async function cmd(s){try{await api("/api/command","POST",s);inform("Queued: "+s);}catch(e){inform(e.message);}}
function td(row,s){let cell=document.createElement("td");cell.textContent=s;row.append(cell);return cell;}
function btn(cell,label,fn){let b=document.createElement("button");b.textContent=label;b.onclick=fn;cell.append(b);}
function redrawDevices(){const tbody=el("devices");tbody.replaceChildren();for(const d of deviceMap.values()){let r=document.createElement("tr");td(r,d.name);td(r,d.address+" / "+d.type);td(r,d.rssi);btn(td(r,""),"Select",()=>{el("mac").value=d.address;el("type").value=d.type;cmd("ble target "+d.address+" "+d.type)});tbody.append(r);}}
function redrawChars(){const tbody=el("chars");tbody.replaceChildren();for(const c of charMap.values()){let r=document.createElement("tr");td(r,c.service+" / "+c.uuid+" (#"+c.handle+")");td(r,c.flags);let a=td(r,"");if(c.read)btn(a,"Read",()=>cmd("ble read "+c.service+" "+c.uuid));if(c.notify||c.indicate)btn(a,"Subscribe",()=>cmd("ble subscribe "+c.service+" "+c.uuid));tbody.append(r);}}
function ingest(r){records.push(r);if(records.length>20000){records.shift();removed++}let l=r.line;
 if(l.startsWith("BLE SCAN started"))deviceMap.clear();
 let m=l.match(/^BLE DEVICE address=(\S+) addr_type=(\d+) rssi=(-?\d+) name=(.*)$/);if(m){if(m[2]==="0"||m[2]==="1")deviceMap.set(m[1],{address:m[1],type:m[2]==="0"?"public":"random",rssi:m[3],name:m[4]});}
 if(l.startsWith("BLE CONNECT "))charMap.clear();
 m=l.match(/^BLE CHAR service=(\S+) uuid=(\S+) handle=(\d+) read=([01]) notify=([01]) indicate=([01]) write=([01]) write_nr=([01])/);
 if(m){let flags=["READ","NOTIFY","INDICATE","WRITE","WRITE_NR"].filter((x,i)=>m[4+i]==="1").join(" ");charMap.set(m[1]+"/"+m[2]+"/"+m[3],{service:m[1],uuid:m[2],handle:m[3],read:m[4]==="1",notify:m[5]==="1",indicate:m[6]==="1",flags});}}
function redraw(){redrawDevices();redrawChars();txt("count",records.length+" records | gaps "+gaps+" | browser discarded "+removed);
 const log=el("log"),follow=log.scrollHeight-log.scrollTop-log.clientHeight<50;log.textContent=records.slice(-180).map(r=>r.ms+"  "+r.line).join("\n");if(follow)log.scrollTop=log.scrollHeight;}
async function refresh(){if(busy)return;busy=true;const g=generation;try{
 const st=await api("/api/status");if(g!==generation)return;
 if(session&&session!==st.session){records=[];after=0;deviceMap.clear();charMap.clear();gaps++;inform("Device rebooted: new session");}session=st.session;
 txt("state",st.connected?"BLE connected":"BLE offline");txt("status","FW "+st.version+" · "+st.ip+" · latest record "+st.latest);txt("nfc","NFC: "+st.nfc+" (local recognition only)");
 for(let i=0;i<8;i++){const p=await api("/api/logs?after="+after);if(g!==generation)return;if(!p.available){inform("Capture unavailable");break;}if(p.gap)gaps++;if(!p.records.length)break;
 for(const r of p.records){ingest(r);after=r.seq;}if(after>=p.latest)break;}redraw();
 }catch(e){inform("Connection: "+e.message);}finally{busy=false;}}
el("login").onclick=async()=>{token=el("token").value.trim();try{await api("/api/status");el("token").value="";el("auth").hidden=true;el("workspace").hidden=false;if(timer)clearInterval(timer);await refresh();timer=setInterval(refresh,1100);}catch(e){alert("Invalid token or unavailable gateway");token="";}};
document.querySelectorAll("[data-cmd]").forEach(b=>b.onclick=()=>cmd(b.dataset.cmd));
el("select").onclick=()=>cmd("ble target "+el("mac").value.trim()+" "+el("type").value);
el("readall").onclick=()=>{if(confirm("Read every advertised READ characteristic on your selected scooter? Raw data may include identifiers or protected settings. Park the scooter first."))cmd("ble readall")};
el("markbtn").onclick=async()=>{try{await api("/api/mark","POST",el("mark").value);el("mark").value="";}catch(e){inform(e.message)}};
el("clear").onclick=async()=>{if(!confirm("Clear diagnostic records in device and browser?"))return;generation++;try{const cleared=await api("/api/clear","POST","clear");records=[];deviceMap.clear();charMap.clear();after=cleared.latest;gaps=0;removed=0;redraw();}catch(e){inform(e.message)}};
el("export").onclick=()=>{if(!confirm("Save your captured scooter data locally? Review the JSON before sharing; raw values may contain identifiers or authentication-related data."))return;
 const include=el("scanexport").checked;
 let result=records.filter(r=>include||!r.line.startsWith("BLE DEVICE ")).map(r=>({...r,line:include?r.line:r.line.replace(/(?:[0-9a-f]{2}:){5}[0-9a-f]{2}/gi,"[MAC REDACTED]")}));
 const blob=new Blob([JSON.stringify({schema:1,firmware:"0.2.0",session,exportedAt:new Date().toISOString(),gaps,browserDropped:removed,nearbyScanIncluded:include,records:result},null,2)],{type:"application/json"});
 const url=URL.createObjectURL(blob);let a=document.createElement("a");a.href=url;a.download="Dashboardy_Pure_capture_"+new Date().toISOString().replace(/[:.]/g,"-")+".json";a.click();setTimeout(()=>URL.revokeObjectURL(url),2000);};
</script></html>)HTML";
