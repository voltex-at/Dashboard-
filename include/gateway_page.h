#pragma once
const char GATEWAY_PAGE[] PROGMEM=R"HTML(<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Dashboardy · BLE Research Gateway</title>
<style>
:root{color-scheme:dark;--bg:#091321;--panel:#132237;--line:#304861;--accent:#69d7ff;--muted:#a9bdd1}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:#eaf3ff;font:15px system-ui,sans-serif}
main{max-width:1180px;margin:auto;padding:20px}h1{font-size:24px;margin:0 0 6px}h2{font-size:17px;margin:0 0 12px}
p{color:var(--muted);line-height:1.55}.header{display:flex;align-items:center;justify-content:space-between;gap:12px;flex-wrap:wrap}
.panel{background:var(--panel);border:1px solid var(--line);border-radius:12px;padding:14px;margin:12px 0}
.grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(280px,1fr));gap:12px}.grid .panel{margin:0}
input,select,button{font:inherit;border:1px solid var(--line);border-radius:7px;padding:10px;background:#0b182a;color:inherit}
input:not([type=checkbox]){max-width:100%;width:100%}button{cursor:pointer}button:hover{border-color:var(--accent)}button.primary{background:#166a99;border-color:#288ac1}
.actions{display:flex;gap:8px;flex-wrap:wrap;margin:8px 0}.actions input:not([type=checkbox]){flex:1;min-width:130px}
small,.muted{color:var(--muted)}pre{height:300px;overflow:auto;white-space:pre-wrap;overflow-wrap:anywhere;background:#08121f;border-radius:8px;padding:10px;font:12px/1.5 monospace}
table{width:100%;border-collapse:collapse;font-size:12px;overflow-wrap:anywhere}td,th{padding:7px;border-bottom:1px solid var(--line);text-align:left}td button{font-size:12px;padding:7px;margin:2px;white-space:nowrap}button{min-height:40px}td button{min-height:30px}
.toolbar{display:flex;align-items:center;gap:12px;flex-wrap:wrap}.check{display:flex;gap:8px;align-items:flex-start}.check input{min-width:16px;margin:3px 0 0}.scroll{border:1px solid #293e53;border-radius:8px}.panel{min-width:0}.grid{grid-template-columns:repeat(2,minmax(0,1fr))}.header small{display:block}.tag{padding:6px 12px;border:1px solid #304861;border-radius:999px;background:#10273a}#state{color:var(--accent)}
@media(max-width:700px){main{padding:12px}h1{font-size:22px}.panel{padding:12px}.grid{grid-template-columns:minmax(0,1fr)}.toolbar{width:100%;justify-content:space-between}.actions button{flex:0 1 auto}.actions input:not([type=checkbox]){min-width:110px}.scroll{max-height:420px;overflow:auto}table,tbody{display:block;width:100%}thead{position:absolute;width:1px;height:1px;overflow:hidden;clip-path:inset(50%)}tbody tr{display:grid;grid-template-columns:minmax(0,1fr) auto;gap:4px 8px;padding:10px;border-bottom:1px solid var(--line)}tbody td{border:0;padding:2px;min-width:0;align-self:center}tbody td:first-child{grid-column:1/-1;font-weight:600;overflow-wrap:anywhere}#devices td:nth-child(2){grid-column:1/-1}#devices td:nth-child(3):before{content:"RSSI: "}#devices td:last-child,#chars td:last-child{text-align:right}#chars td:nth-child(2){overflow-wrap:normal;word-break:normal}td button{margin:2px 0 2px 4px;white-space:nowrap}#chars td:first-child{font-family:monospace;font-size:12px}pre{height:250px} }
.warn{color:#ffcb83}.scroll{overflow:auto;max-height:300px}.stack{display:grid;gap:6px}#notice{min-height:1.5em}
.live-grid{display:grid;grid-template-columns:repeat(auto-fit,minmax(115px,1fr));gap:10px;margin-bottom:12px}.live-grid div{padding:10px;border:1px solid var(--line);border-radius:8px;background:#0b182a}.live-grid b{display:block;font-size:20px;margin-top:5px;color:var(--accent)}
</style>
<main><div class="header"><div><h1>Dashboardy · BLE Research Gateway</h1><small data-i18n="subtitle">Pure Air6 Ultra / 0.2.6 DEV · stationary bench diagnostics</small></div><div class="toolbar"><b id="state" class="tag">Not connected</b><label><span data-i18n="language">Language</span> <select id="lang" aria-label="Language"><option value="en">English</option><option value="de">Deutsch</option><option value="pl">Polski</option></select></label></div></div>
<div class="panel" id="auth"><h2 data-i18n="local">Local access</h2><p data-i18n="authhelp">Enter the session token displayed on the device or USB serial console. Use the private Dashboardy Wi-Fi access point or a trusted LAN; do not expose this service to the internet.</p><div class="actions"><input id="token" type="password" placeholder="Session token" autocomplete="off"><button class="primary" id="login" data-i18n="connect">Connect</button></div></div>
<div id="workspace" hidden>
<div class="panel"><div class="header"><h2 data-i18n="session">BLE session</h2><span id="status" class="muted">—</span></div>
<div class="actions"><button data-cmd="ble scan" class="primary" data-i18n="scan">Scan devices</button><button data-cmd="ble status" data-i18n="status">Status</button><button data-cmd="ble disconnect" data-i18n="disconnect">Disconnect</button><button data-cmd="ble clear" data-i18n="forget">Forget target</button></div>
<div class="scroll"><table><thead><tr><th data-i18n="name">Name</th><th data-i18n="addr">Address / type</th><th>RSSI</th><th></th></tr></thead><tbody id="devices"></tbody></table></div>
<div class="actions"><input id="mac" placeholder="AA:BB:CC:DD:EE:FF"><select id="type"><option>public</option><option>random</option></select><button id="select" data-i18n="selectTarget">Select target</button><button data-cmd="ble connect" class="primary" data-i18n="connect">Connect</button></div>
<small data-i18n="selectHelp">Only select your own scooter. Close the original app if BLE allows only one client.</small></div>
<section class="panel"><h2 id="live-title">Live scooter state</h2><div class="live-grid">
<div><small id="live-mode-label">Mode</small><b id="live-mode">—</b></div>
<div><small id="live-left-label">Left indicator</small><b id="live-left">—</b></div>
<div><small id="live-right-label">Right indicator</small><b id="live-right">—</b></div>
<div><small id="live-light-label">Headlight</small><b id="live-light">—</b></div>
<div><small id="live-cruise-label">Cruise enabled</small><b id="live-cruise">—</b></div>
<div><small id="live-speed-label">Speed (test)</small><b id="live-speed">—</b></div>
<div><small id="live-battery-label">Battery (test)</small><b id="live-battery">—</b></div>
<div><small id="live-motion-label">Motion (raw)</small><b id="live-motion">—</b></div>
</div><small id="live-hint">Raw motion field is not a calibrated speed.</small></section>
<div class="grid"><section class="panel"><h2 data-i18n="gatt">GATT explorer</h2><div class="actions"><button data-cmd="ble gatt" class="primary" data-i18n="discover">Discover</button><button id="readall" data-i18n="readall">Read all readable</button></div><div class="scroll"><table><thead><tr><th data-i18n="service">Service / characteristic</th><th data-i18n="flags">Flags</th><th data-i18n="action">Action</th></tr></thead><tbody id="chars"></tbody></table></div><p data-i18n="readonly">Write flags are informational. No proprietary command transmission.</p></section>
<section class="panel"><h2 data-i18n="capture">Capture controls</h2><div class="actions"><button data-cmd="ble decode on" data-i18n="decode">Candidate decoder on</button><button data-cmd="ble decode off" data-i18n="off">Off</button></div><div class="actions"><input id="mark" placeholder="e.g. original display battery 78%"><button id="markbtn" data-i18n="mark">Add marker</button></div><div class="actions"><button id="export" class="primary" data-i18n="export">Export capture JSON</button><button id="clear" data-i18n="clear">Clear capture</button></div><small data-i18n="privacy">Browser retains up to 20,000 records while open; device retains the most recent 2,048. Capture may contain device identifiers or sensitive raw data. Review before sharing. Nearby scan records are excluded by default.</small><div class="actions"><label class="check"><input type="checkbox" id="scanexport"><span data-i18n="nearby">Include nearby scan records</span></label></div><p id="count">0 records</p><p id="nfc">NFC: —</p><p id="ota">OTA: —</p><small id="otamsg"></small></section></div>
<section class="panel"><div class="header"><h2 data-i18n="log">Live diagnostic log</h2><small id="notice"></small></div><pre id="log"></pre></section></div>
</main><script>
"use strict";
let token="",timer=null,after=0,records=[],deviceMap=new Map(),charMap=new Map(),gaps=0,removed=0,session="",busy=false,generation=0;
const el=id=>document.getElementById(id);
const words={"en":{"subtitle":"Pure Air6 Ultra / 0.2.6 DEV · stationary bench diagnostics","local":"Local access","authhelp":"Enter the session token displayed on the device or USB serial console. Use the private Dashboardy Wi-Fi access point or a trusted LAN; do not expose this service to the internet.","connect":"Connect","session":"BLE session","scan":"Scan devices","status":"Status","disconnect":"Disconnect","forget":"Forget target","name":"Name","addr":"Address / type","selectTarget":"Select target","selectHelp":"Only select your own scooter. Close the original app if BLE allows only one client.","gatt":"GATT explorer","discover":"Discover","readall":"Read all readable","service":"Service / characteristic","flags":"Flags","action":"Action","readonly":"Write flags are informational. No proprietary command transmission.","capture":"Capture controls","decode":"Candidate decoder on","off":"Off","mark":"Add marker","export":"Export capture JSON","clear":"Clear capture","privacy":"Browser retains up to 20,000 records while open; device retains the most recent 2,048. Capture may contain device identifiers or sensitive raw data. Review before sharing. Nearby scan records are excluded by default.","log":"Live diagnostic log","language":"Language","nearby":"Include nearby scan records","notConnected":"Not connected","bleConnected":"BLE connected","bleOffline":"BLE offline","token":"Session token","marker":"e.g. original display battery 78%","select":"Select","read":"Read","subscribe":"Subscribe","queued":"Queued: ","records":"records","gaps":"gaps","discarded":"browser discarded","latest":"latest record","localNfc":"local recognition only","reboot":"Device rebooted: new session","unavailable":"Capture unavailable","connection":"Connection: ","badtoken":"Invalid token or unavailable gateway","confirmRead":"Read every advertised READ characteristic on your selected scooter? Raw data may include identifiers or protected settings. Park the scooter first.","confirmClear":"Clear diagnostic records in device and browser?","confirmExport":"Save your captured scooter data locally? Review the JSON before sharing; raw values may contain identifiers or authentication-related data."},"de":{"subtitle":"Pure Air6 Ultra / 0.2.6 DEV · Diagnose im Stand","local":"Lokaler Zugriff","authhelp":"Gib den Sitzungstoken vom Display oder aus der USB-Konsole ein. Nutze das private Dashboardy-WLAN oder ein vertrauenswürdiges LAN. Nicht im Internet freigeben.","connect":"Verbinden","session":"BLE-Sitzung","scan":"Geräte suchen","status":"Status","disconnect":"Trennen","forget":"Ziel vergessen","name":"Name","addr":"Adresse / Typ","selectTarget":"Ziel auswählen","selectHelp":"Wähle nur deinen eigenen Roller. Schließe die Original-App, falls BLE nur einen Client zulässt.","gatt":"GATT-Explorer","discover":"Ermitteln","readall":"Alles Lesbare lesen","service":"Dienst / Merkmal","flags":"Eigenschaften","action":"Aktion","readonly":"Schreibmerkmale sind nur informativ. Keine Übertragung proprietärer Befehle.","capture":"Aufzeichnung","decode":"Testdecoder ein","off":"Aus","mark":"Markierung hinzufügen","export":"JSON exportieren","clear":"Aufzeichnung löschen","privacy":"Der Browser speichert bis zu 20.000 Datensätze, das Gerät die letzten 2.048. Rohdaten können Kennungen oder sensible Werte enthalten. Vor Weitergabe prüfen. Scan-Daten der Umgebung sind standardmäßig ausgeschlossen.","log":"Diagnoseprotokoll live","language":"Sprache","nearby":"Scan-Daten der Umgebung einschließen","notConnected":"Nicht verbunden","bleConnected":"BLE verbunden","bleOffline":"BLE offline","token":"Sitzungstoken","marker":"z.B. Originalanzeige Akku 78 %","select":"Auswählen","read":"Lesen","subscribe":"Abonnieren","queued":"In Warteschlange: ","records":"Datensätze","gaps":"Lücken","discarded":"Browser verworfen","latest":"letzter Datensatz","localNfc":"nur lokale Erkennung","reboot":"Gerät neu gestartet: neue Sitzung","unavailable":"Aufzeichnung nicht verfügbar","connection":"Verbindung: ","badtoken":"Ungültiger Token oder Gateway nicht verfügbar","confirmRead":"Alle lesbaren Merkmale des ausgewählten Rollers lesen? Rohdaten können Kennungen oder geschützte Einstellungen enthalten. Roller zuerst abstellen.","confirmClear":"Diagnosedaten im Gerät und Browser löschen?","confirmExport":"Aufzeichnung lokal speichern? JSON vor Weitergabe prüfen; Rohdaten können Kennungen oder Authentifizierungsdaten enthalten."},"pl":{"subtitle":"Pure Air6 Ultra / 0.2.6 DEV · diagnostyka na postoju","local":"Dostęp lokalny","authhelp":"Wpisz token sesji z ekranu urządzenia lub konsoli USB. Użyj prywatnej sieci Wi-Fi Dashboardy lub zaufanej sieci LAN. Nie udostępniaj panelu w internecie.","connect":"Połącz","session":"Sesja BLE","scan":"Skanuj urządzenia","status":"Status","disconnect":"Rozłącz","forget":"Zapomnij urządzenie","name":"Nazwa","addr":"Adres / typ","selectTarget":"Wybierz urządzenie","selectHelp":"Wybieraj wyłącznie własną hulajnogę. Zamknij oryginalną aplikację, jeśli BLE obsługuje tylko jednego klienta.","gatt":"Eksplorator GATT","discover":"Wykryj","readall":"Odczytaj dostępne","service":"Usługa / charakterystyka","flags":"Właściwości","action":"Akcja","readonly":"Flagi zapisu są informacyjne. Brak wysyłania nieznanych poleceń producenta.","capture":"Rejestracja danych","decode":"Dekoder testowy wł.","off":"Wył.","mark":"Dodaj znacznik","export":"Eksportuj JSON","clear":"Wyczyść zapis","privacy":"Przeglądarka przechowuje do 20 000 rekordów, urządzenie ostatnie 2 048. Dane mogą zawierać identyfikatory lub wrażliwe informacje. Sprawdź przed udostępnieniem. Skan pobliskich urządzeń jest domyślnie pomijany.","log":"Dziennik diagnostyczny na żywo","language":"Język","nearby":"Uwzględnij skan okolicy","notConnected":"Brak połączenia","bleConnected":"BLE połączone","bleOffline":"BLE offline","token":"Token sesji","marker":"np. oryginalny licznik: bateria 78%","select":"Wybierz","read":"Odczytaj","subscribe":"Subskrybuj","queued":"W kolejce: ","records":"rekordów","gaps":"luk","discarded":"pominięte","latest":"ostatni rekord","localNfc":"tylko rozpoznawanie lokalne","reboot":"Urządzenie zrestartowane: nowa sesja","unavailable":"Rejestracja niedostępna","connection":"Połączenie: ","badtoken":"Nieprawidłowy token lub niedostępna bramka","confirmRead":"Odczytać wszystkie dostępne charakterystyki READ? Dane mogą zawierać identyfikatory lub chronione ustawienia. Najpierw zatrzymaj hulajnogę.","confirmClear":"Wyczyścić zapisy diagnostyczne w urządzeniu i przeglądarce?","confirmExport":"Zapisać dane hulajnogi lokalnie? Sprawdź JSON przed udostępnieniem; wartości mogą zawierać identyfikatory lub dane uwierzytelniające."}};
const nfcWords={en:{disabled:"disabled",initializing:"initializing",reader_ready:"reader ready",fault:"fault"},de:{disabled:"deaktiviert",initializing:"Initialisierung",reader_ready:"Lesegerät bereit",fault:"Fehler"},pl:{disabled:"wyłączone",initializing:"inicjalizacja",reader_ready:"czytnik gotowy",fault:"błąd"}};
const otaWords={
 en:["Disabled","Ready","Checking","Up to date","Update available","Downloading","Ready to reboot","Error"],
 de:["Deaktiviert","Bereit","Prüfe","Aktuell","Update verfügbar","Download","Neustart bereit","Fehler"],
 pl:["Wyłączone","Gotowe","Sprawdzanie","Aktualne","Dostępna aktualizacja","Pobieranie","Gotowe do restartu","Błąd"]
};
let lang="en",lastStatus=null,firmwareVersion="0.2.6";
try{const saved=localStorage.getItem("dashboardy-language");if(Object.hasOwn(words,saved))lang=saved}catch(e){}
const tr=k=>words[lang][k]??words.en[k]??k;
const liveWords={
en:{title:"Live scooter state",mode:"Mode",left:"Left indicator",right:"Right indicator",light:"Headlight",cruise:"Cruise enabled",speed:"Speed (test)",battery:"Battery (test)",motion:"Motion (raw)",hint:"Speed checked against the original display at 0–3 km/h only. Raw motion is uncalibrated.",on:"ON",off:"OFF",modes:["ECO","NORMAL","SPORT"]},
de:{title:"Live-Fahrzeugstatus",mode:"Fahrmodus",left:"Blinker links",right:"Blinker rechts",light:"Licht",cruise:"Tempomat freigegeben",speed:"Tempo (Test)",battery:"Akku (Test)",motion:"Bewegung (Rohwert)",hint:"Tempo nur bei 0–3 km/h geprüft. Bewegungs-Rohwert nicht kalibriert.",on:"AN",off:"AUS",modes:["ECO","NORMAL","SPORT"]},
pl:{title:"Stan hulajnogi na żywo",mode:"Tryb jazdy",left:"Lewy migacz",right:"Prawy migacz",light:"Światła",cruise:"Tempomat (ustawienie)",speed:"Prędkość (test)",battery:"Bateria (test)",motion:"Ruch (surowy)",hint:"Prędkość sprawdzona tylko w zakresie 0–3 km/h. Surowy ruch nie jest skalibrowany.",on:"WŁ.",off:"WYŁ.",modes:["ECO","NORMALNY","SPORT"]}
};
function updateLive(st){
 const w=liveWords[lang],l=st?.connected?st.live:null;
 txt("live-title",w.title);for(const k of ["mode","left","right","light","cruise","speed","battery","motion"])txt("live-"+k+"-label",w[k]);txt("live-hint",w.hint);
 const flag=v=>v===true?w.on:v===false?w.off:"—";
 txt("live-mode",Number.isInteger(l?.mode)?w.modes[l.mode]??"—":"—");
 txt("live-left",flag(l?.left));txt("live-right",flag(l?.right));txt("live-light",flag(l?.headlight));txt("live-cruise",flag(l?.cruise_enabled));
 txt("live-speed",Number.isInteger(l?.speed_test)?String(l.speed_test)+" km/h":"—");
 txt("live-battery",Number.isInteger(l?.battery_test)?String(l.battery_test)+"%":"—");
 txt("live-motion",Number.isInteger(l?.motion_raw)?String(l.motion_raw):"—");
}
function updateStatus(st){
 updateLive(st);
 if(!st){txt("state",tr("notConnected"));txt("status","—");txt("nfc","NFC: —");txt("ota","OTA: —");txt("otamsg","");return;}
 txt("state",tr(st.connected?"bleConnected":"bleOffline"));
 txt("status","FW "+st.version+" · "+st.ip+" · "+tr("latest")+" "+st.latest);
 txt("nfc","NFC: "+(nfcWords[lang][st.nfc]??st.nfc)+" ("+tr("localNfc")+")");
 const o=st.ota;txt("ota","OTA: "+(o?(otaWords[lang][o.state]??"—")+(o.available?" · "+o.available:"")+(o.state===5?" · "+o.progress+"%":""):"—"));
 txt("otamsg",o?.message??"");
}
function setLanguage(next){
 if(!Object.hasOwn(words,next))return;
 lang=next;document.documentElement.lang=lang;el("lang").value=lang;
 document.querySelectorAll("[data-i18n]").forEach(n=>n.textContent=tr(n.dataset.i18n));
 el("token").placeholder=tr("token");el("mark").placeholder=tr("marker");
 updateStatus(lastStatus);redraw();
 try{localStorage.setItem("dashboardy-language",lang)}catch(e){}
}
el("lang").onchange=()=>setLanguage(el("lang").value);

function txt(id,s){el(id).textContent=s;}
function inform(s){txt("notice",s);}
async function api(path,method="GET",body){const options={method,headers:{"X-Dashboard-Token":token},cache:"no-store"};if(body!==undefined){options.body=body;options.headers["Content-Type"]="text/plain";}
 const resp=await fetch(path,options);if(!resp.ok)throw Error(await resp.text());return resp.json();}
async function cmd(s){try{await api("/api/command","POST",s);inform(tr("queued")+s);}catch(e){inform(e.message);}}
function td(row,s){let cell=document.createElement("td");cell.textContent=s;row.append(cell);return cell;}
function btn(cell,label,fn){let b=document.createElement("button");b.textContent=label;b.onclick=fn;cell.append(b);}
function redrawDevices(){const tbody=el("devices");tbody.replaceChildren();for(const d of deviceMap.values()){let r=document.createElement("tr");td(r,d.name);td(r,d.address+" / "+d.type);td(r,d.rssi);btn(td(r,""),tr("select"),()=>{el("mac").value=d.address;el("type").value=d.type;cmd("ble target "+d.address+" "+d.type)});tbody.append(r);}}
function redrawChars(){const tbody=el("chars");tbody.replaceChildren();for(const c of charMap.values()){let r=document.createElement("tr");td(r,c.service+" / "+c.uuid+" (#"+c.handle+")");td(r,c.flags);let a=td(r,"");if(c.read)btn(a,tr("read"),()=>cmd("ble read "+c.service+" "+c.uuid));if(c.notify||c.indicate)btn(a,tr("subscribe"),()=>cmd("ble subscribe "+c.service+" "+c.uuid));tbody.append(r);}}
function ingest(r){records.push(r);if(records.length>20000){records.shift();removed++}let l=r.line;
 if(l.startsWith("BLE SCAN started"))deviceMap.clear();
 let m=l.match(/^BLE DEVICE address=(\S+) addr_type=(\d+) rssi=(-?\d+) name=(.*)$/);if(m){if(m[2]==="0"||m[2]==="1")deviceMap.set(m[1],{address:m[1],type:m[2]==="0"?"public":"random",rssi:m[3],name:m[4]});}
 if(l.startsWith("BLE CONNECT "))charMap.clear();
 m=l.match(/^BLE CHAR service=(\S+) uuid=(\S+) handle=(\d+) read=([01]) notify=([01]) indicate=([01]) write=([01]) write_nr=([01])/);
 if(m){let flags=["READ","NOTIFY","INDICATE","WRITE","WRITE_NR"].filter((x,i)=>m[4+i]==="1").join(" ");charMap.set(m[1]+"/"+m[2]+"/"+m[3],{service:m[1],uuid:m[2],handle:m[3],read:m[4]==="1",notify:m[5]==="1",indicate:m[6]==="1",flags});}}
function redraw(){redrawDevices();redrawChars();txt("count",records.length+" "+tr("records")+" | "+tr("gaps")+" "+gaps+" | "+tr("discarded")+" "+removed);
 const log=el("log"),follow=log.scrollHeight-log.scrollTop-log.clientHeight<50;log.textContent=records.slice(-180).map(r=>r.ms+"  "+r.line).join("\n");if(follow)log.scrollTop=log.scrollHeight;}
async function refresh(){if(busy)return;busy=true;const g=generation;try{
 const st=await api("/api/status");if(g!==generation)return;
 if(session&&session!==st.session){records=[];after=0;deviceMap.clear();charMap.clear();gaps++;inform(tr("reboot"));}session=st.session;
 lastStatus=st;firmwareVersion=st.version;updateStatus(st);
 for(let i=0;i<8;i++){const p=await api("/api/logs?after="+after);if(g!==generation)return;if(!p.available){inform(tr("unavailable"));break;}if(p.gap)gaps++;if(!p.records.length)break;
 for(const r of p.records){ingest(r);after=r.seq;}if(after>=p.latest)break;}redraw();
 }catch(e){lastStatus=null;updateStatus(null);inform(tr("connection")+e.message);}finally{busy=false;}}
el("login").onclick=async()=>{token=el("token").value.trim();try{await api("/api/status");el("token").value="";el("auth").hidden=true;el("workspace").hidden=false;if(timer)clearInterval(timer);await refresh();timer=setInterval(refresh,1100);}catch(e){alert(tr("badtoken"));token="";}};
document.querySelectorAll("[data-cmd]").forEach(b=>b.onclick=()=>cmd(b.dataset.cmd));
el("select").onclick=()=>cmd("ble target "+el("mac").value.trim()+" "+el("type").value);
el("readall").onclick=()=>{if(confirm(tr("confirmRead")))cmd("ble readall")};
el("markbtn").onclick=async()=>{try{await api("/api/mark","POST",el("mark").value);el("mark").value="";}catch(e){inform(e.message)}};
el("clear").onclick=async()=>{if(!confirm(tr("confirmClear")))return;generation++;try{const cleared=await api("/api/clear","POST","clear");records=[];deviceMap.clear();charMap.clear();after=cleared.latest;gaps=0;removed=0;redraw();}catch(e){inform(e.message)}};
el("export").onclick=()=>{if(!confirm(tr("confirmExport")))return;
 const include=el("scanexport").checked;
 let result=records.filter(r=>include||!r.line.startsWith("BLE DEVICE ")).map(r=>({...r,line:include?r.line:r.line.replace(/(?:[0-9a-f]{2}:){5}[0-9a-f]{2}/gi,"[MAC REDACTED]")}));
 const blob=new Blob([JSON.stringify({schema:1,firmware:firmwareVersion,session,exportedAt:new Date().toISOString(),gaps,browserDropped:removed,nearbyScanIncluded:include,records:result},null,2)],{type:"application/json"});
 const url=URL.createObjectURL(blob);let a=document.createElement("a");a.href=url;a.download="Dashboardy_Pure_capture_"+new Date().toISOString().replace(/[:.]/g,"-")+".json";a.click();setTimeout(()=>URL.revokeObjectURL(url),2000);};
setLanguage(lang);
</script></html>)HTML";
