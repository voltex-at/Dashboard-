// Real browser smoke test, deliberately uses only a mocked BLE/ESP API.
const {chromium}=require('playwright');
const fs=require('fs');const assert=require('assert');const path=require('path');
(async()=>{
 const options={headless:true,args:['--no-sandbox']};
 if(process.env.CHROMIUM_PATH)options.executablePath=process.env.CHROMIUM_PATH;
 const b=await chromium.launch(options);
 const source=fs.readFileSync('include/gateway_page.h','utf8').split('R"HTML(')[1].split(')HTML"')[0];
 const token='test-fixture-token-not-a-real-secret',out=process.argv[2]||'/tmp';
 fs.mkdirSync(out,{recursive:true});
 const svc='0000f1f0-0000-1000-8000-00805f9b34fb';
 const lines=[
 'BLE SCAN started',
 'BLE DEVICE address=02:00:00:00:00:01 addr_type=0 rssi=-48 name=PURE DEMO (simulated)',
 'BLE DEVICE address=02:00:00:00:00:02 addr_type=1 rssi=-77 name=<img src=x onerror=alert(1)>',
 'BLE CONNECT 02:00:00:00:00:01',
 'BLE CHAR service='+svc+' uuid=0000f1f1-0000-1000-8000-00805f9b34fb handle=3 read=1 notify=0 indicate=0 write=0 write_nr=0',
 'BLE CHAR service='+svc+' uuid=0000f1f2-0000-1000-8000-00805f9b34fb handle=6 read=1 notify=1 indicate=0 write=1 write_nr=0',
 'BLE CHAR service='+svc+' uuid=0000f1f3-0000-1000-8000-00805f9b34fb handle=9 read=0 notify=1 indicate=0 write=0 write_nr=0',
 'USER MARK TEST FIXTURE ONLY - not captured from a real scooter',
 'BLE RX sample bytes=00 01 02 03 04 05 (simulated)'
 ];const records=lines.map((line,i)=>({seq:i+1,ms:1002+i*525,line}));
 let cmds=[],errs=[],dialogs=[], liveConnected=true, liveData={mode:2,left:true,right:false,headlight:true,cruise_enabled:true,speed_test:3,battery_test:79,motion_raw:79};
 async function setup(w,h){
 const p=await b.newPage({viewport:{width:w,height:h},acceptDownloads:true});
 p.on('pageerror',e=>errs.push(e.message));p.on('dialog',d=>{dialogs.push(d.message());d.accept()});
 await p.route('http://dashboardy.test/**',async route=>{
 const req=route.request(),u=new URL(req.url());
 if(u.pathname==='/')return route.fulfill({contentType:'text/html',body:source});
 if(req.headers()['x-dashboard-token']!==token)return route.fulfill({status:401,body:'Invalid token'});
 if(u.pathname==='/api/status')return route.fulfill({json:{version:'0.2.6',session:'simulated',connected:liveConnected,live:liveData,latest:records.length,ip:'192.168.4.1',nfc:'disabled',ota:{state:0,progress:0,available:'',message:'Trusted CA/public key not provisioned (test fixture)'}}})
 if(u.pathname==='/api/logs')return route.fulfill({json:{available:true,latest:records.length,first:1,gap:false,records:records.filter(r=>r.seq>Number(u.searchParams.get('after')))}});
 if(u.pathname==='/api/command'){cmds.push(req.postData());return route.fulfill({status:202,json:{queued:true}})}
 if(u.pathname==='/api/clear')return route.fulfill({json:{latest:records.length}});
 return route.fulfill({json:{ok:true}});
 });
 await p.goto('http://dashboardy.test/');return p;
 }
 async function login(p){await p.locator('#token').fill(token);await p.locator('#login').click();await p.locator('#devices tr').first().waitFor();await p.locator('#chars tr').first().waitFor();}
 let p=await setup(1280,950);
 await p.locator('#token').fill('bad');await p.locator('#login').click();await p.waitForTimeout(100);
 assert(await p.locator('#auth').isVisible());assert(dialogs.some(x=>x.includes('Invalid token')));
 await login(p);
 assert.equal(await p.locator('#live-mode').textContent(),'SPORT');assert.equal(await p.locator('#live-left').textContent(),'ON');assert.equal(await p.locator('#live-right').textContent(),'OFF');assert.equal(await p.locator('#live-motion').textContent(),'79');assert.equal(await p.locator('#live-speed').textContent(),'3 km/h');assert.equal(await p.locator('#live-battery').textContent(),'79%');assert.equal(await p.locator('#live-cruise').textContent(),'ON');
 liveData.cruise_enabled=false;await p.waitForFunction(()=>document.querySelector('#live-cruise').textContent==='OFF');
 await p.screenshot({path:path.join(out,'gateway-en.png'),fullPage:true});
 assert.equal(await p.locator('#devices tr').count(),2);assert.equal(await p.locator('#chars tr').count(),3);
 assert.equal(await p.locator('#devices img').count(),0);
 await p.locator('#devices button').first().click();await p.getByRole('button',{name:'Read',exact:true}).first().click();await p.getByRole('button',{name:'Subscribe',exact:true}).first().click();await p.waitForTimeout(100);
 assert(cmds.includes('ble target 02:00:00:00:00:01 public'));assert(cmds.some(x=>x.startsWith('ble read ')));assert(cmds.some(x=>x.startsWith('ble subscribe ')));
 await p.locator('#lang').selectOption('de');assert.equal(await p.locator('html').getAttribute('lang'),'de');assert.equal(await p.locator('[data-i18n="gatt"]').textContent(),'GATT-Explorer');assert(await p.getByRole('button',{name:'Lesen',exact:true}).first().isVisible());
 await p.screenshot({path:path.join(out,'gateway-de.png'),fullPage:true});
 await p.locator('#lang').selectOption('pl');assert.equal(await p.locator('[data-i18n="gatt"]').textContent(),'Eksplorator GATT');assert.equal(await p.locator('#ota').textContent(),'OTA: Wyłączone');assert(await p.getByRole('button',{name:'Odczytaj',exact:true}).first().isVisible());
 let dl=p.waitForEvent('download');await p.locator('#export').click();let file=await dl;let data=JSON.parse(fs.readFileSync(await file.path(),'utf8'));assert(!data.records.some(x=>x.line.startsWith('BLE DEVICE')));assert(!JSON.stringify(data).includes('02:00:00:00:00:01'));assert.equal(data.records.length,7);assert.equal(data.firmware,'0.2.6');
 await p.locator('#clear').click();await p.waitForTimeout(100);assert.equal(await p.locator('#devices tr').count(),0);
 await p.reload();assert.equal(await p.locator('#lang').inputValue(),'pl');assert(await p.locator('#auth').isVisible());assert.equal(await p.locator('#token').inputValue(),'');
 await login(p);await p.screenshot({path:path.join(out,'gateway-pl.png'),fullPage:true});
 let m=await setup(390,844);await m.locator('#lang').selectOption('pl');await login(m);await m.screenshot({path:path.join(out,'gateway-mobile-pl.png'),fullPage:true});
 for(const l of ['en','de','pl']){await m.locator('#lang').selectOption(l);assert.equal(await m.evaluate(()=>document.documentElement.scrollWidth>innerWidth),false);assert(await m.locator('#chars button').first().isVisible());}
 liveConnected=false;await m.waitForFunction(()=>document.querySelector('#live-left').textContent==='—');assert.equal(await m.locator('#live-motion').textContent(),'—');assert.equal(await m.locator('#live-battery').textContent(),'—');assert.equal(await m.locator('#live-cruise').textContent(),'—');
 assert.deepEqual(errs,[]);await b.close();
 console.log('PASS real Chromium: three languages, saved language, desktop/mobile, invalid token, escaped device name, GATT listing, target/read/subscribe actions, redacted export and clear. Mock API, not hardware.');
})().catch(e=>{console.error(e);process.exit(1);});
