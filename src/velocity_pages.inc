void nav(int x,int y,int w,int h,const char* s,NetPage target,bool hot=false){
    auto* b=action(net,x,y,w,h,s,net_open,(void*)intptr_t(target));if(hot)primary(b);
}
void radio(int x,int y,int w,int h,const char* s,UiNetKind k,bool hot=false,bool ok=true){
    auto* b=action(net,x,y,w,h,s,simple_net,(void*)intptr_t(k));if(hot)primary(b);enabled(b,ok);
}
void header(const char* title){
    lv_obj_add_event_cb(net,ribbon,LV_EVENT_DRAW_MAIN,nullptr);
    action(net,10,5,47,44,LV_SYMBOL_LEFT,net_back,nullptr,&lv_font_montserrat_22);
    label(net,80,13,230,&dash_v22,TEXT,title);
    if(netPage!=NetPage::WifiForm){
        if(demo_enabled)label(net,349,17,112,&dash_v16,cyan,"DEMO",LV_TEXT_ALIGN_RIGHT);
        else {auto* l=label(net,346,15,111,&dash_v16,cyan,"",LV_TEXT_ALIGN_RIGHT);
        std::time_t now=std::time(nullptr);std::tm tm{};char tmstr[12]="";
        if(now>1704067200&&localtime_r(&now,&tm))std::strftime(tmstr,12,"%H:%M",&tm);
        lv_label_set_text(l,tmstr);menuTime=l;}
    }
}
void hub(){
    const char* names[]={"BLE","WI-FI","NFC",tr("DISPLAY","DISPLAY","EKRAN"),tr("TELEMETRY","TELEMETRIE","TELEMETRIA"),tr("VEHICLE","FAHRZEUG","POJAZD")};
    const char* subs[]={tr("Scan · Pair","Suche · Koppeln","Skanuj · Połącz"),tr("Networks · OTA","Netze · OTA","Sieci · OTA"),tr("Reader · Tags","Leser · Karten","Czytnik · Karty"),tr("Theme · Language","Design · Sprache","Motyw · Język"),tr("LIVE · Sources","LIVE · Quellen","LIVE · Źródła"),tr("Mode · Limits","Modus · Limits","Tryb · Limity")};
    NetPage pages[]={NetPage::Ble,NetPage::Wifi,NetPage::Nfc,NetPage::Appearance,NetPage::Details,NetPage::Menu};
    for(int i=0;i<6;i++){
      auto* b=action(net,8+236*(i%2),68+82*(i/2),228,75,"",net_open,(void*)intptr_t(pages[i]),F16,true);
      emblem(b,16,21,i);divider(b,60,17,41);label(b,71,14,132,&dash_v16,TEXT,names[i]);label(b,71,37,137,F12,TEXT,subs[i]);
      sym(b,196,26,23,LV_SYMBOL_RIGHT,TEXT,F18);
    }
}
void scrollName(lv_obj_t* b,int x,int y,int w,const char* s,const lv_font_t* f,uint32_t c=TEXT){
    auto* name=label(b,x,y,w,f,c,s);lv_label_set_long_mode(name,LV_LABEL_LONG_SCROLL_CIRCULAR);
}
void step(lv_event_t* e){pageIndex+=intptr_t(lv_event_get_user_data(e));render_net();}
void pager(int count,int per,int x,int y){
    if(pageIndex)action(net,x,y,48,45,"<",step,(void*)intptr_t(-1));
    if((pageIndex+1)*per<count)action(net,x+53,y,48,45,">",step,(void*)1);
}
void bluetooth(){
    auto& b=bleState;
    const bool busy=b.phase==UiRadioPhase::Scanning||b.phase==UiRadioPhase::Connecting||b.restoring;
    if(wifiState.radio_on){label(net,16,100,448,F16,MUTED,tr("Turn off Wi-Fi first","WLAN zuerst ausschalten","Najpierw wyłącz Wi-Fi"));nav(12,203,456,58,"WI-FI",NetPage::Wifi);return;}
    if(b.connected){
        card_bg(8,63,464,61);
        label(net,22,71,114,&dash_v16,lime,phase_text(b.phase,true));
        bleTrace=label(net,134,74,144,F12,cyan,"",LV_TEXT_ALIGN_RIGHT);
        refresh_trace();
        const char* status=monitor_text();
        if(!b.basic&&(b.live||b.config)){
            switch(b.signal_trace){
              case SignalTrace::BeforeF1:status=tr("A0 stopped after F1","A0 nach F1 gestoppt","Brak A0 po starcie F1");break;
              case SignalTrace::Expired:status=tr("A0 stream stopped","A0 unterbrochen","Przerwano odbiór A0");break;
              case SignalTrace::A1Only:status=tr("A1 seen, no A0","A1 da, kein A0","Odebrano A1, bez A0");break;
              case SignalTrace::Packets:status=tr("FFF2 data, no valid A0","FFF2 ohne gültiges A0","FFF2 bez poprawnej A0");break;
              default:status=tr("No FFF2 packets","Keine FFF2-Pakete","Brak pakietów FFF2");break;
            }
        }
        if(b.basic&&b.block==WriteBlock::MissingA0)
            status=tr("A0 late · writes blocked","A0 zu alt · gesperrt","Stara ramka A0 · blokada zapisu");
        label(net,22,96,262,F12,TEXT,status);
        radio(290,70,173,46,b.restoring?tr("Retrying","Verbinde","Ponawianie"):tr("Retry LIVE","LIVE erneut","Ponów LIVE"),UiNetKind::BleMonitorRetry,!b.basic||!b.live||!b.config,!busy&&b.setting_result!=1);
        bool valid[]={b.basic&&b.block!=WriteBlock::MissingA0,b.live,b.config};
        const char* names[]={tr("FFF2 · Signals","FFF2 · Blinker","FFF2 · Migacze"),"F1F2 · LIVE","F1F2 · Config"};
        for(int i=0;i<3;i++){
            int x=8+i*156;card_bg(x,130,152,69);
            label(net,x+5,141,142,F12,MUTED,names[i],LV_TEXT_ALIGN_CENTER);
            label(net,x+5,163,142,&dash_v16,valid[i]?lime:orange,valid[i]?"OK":(tr("No data","Fehlt","Brak")),LV_TEXT_ALIGN_CENTER);
        }
        radio(8,253,244,56,tr("Refresh signals","Blinker prüfen","Odśwież migacze"),UiNetKind::BleSignals,false,!busy&&b.setting_result!=1);
        radio(260,253,212,56,tr("Disconnect","Trennen","Rozłącz"),UiNetKind::BleDisconnect,false,!busy);
    }else if(!busy&&b.count&&b.phase==UiRadioPhase::Ready&&!b.lost){
        constexpr int per=3;
        if(pageIndex*per>=b.count)pageIndex=0;
        uint8_t order[UI_NETWORK_MAX]{};
        int n=0;
        for(int priority=0;priority<3;++priority)for(int i=0;i<b.count;i++){
            const auto& d=b.devices[i];
            bool known=b.saved&&d.address_type==b.saved_type&&!strcmp(b.saved_addr,d.address);
            if((known?0:!strncmp(d.name,"ZYD_",4)?1:2)==priority)order[n++]=i;
        }
        char info[64];
        snprintf(info,sizeof(info),"%s   %u / %u",tr("Page","Seite","Strona"),unsigned(pageIndex)+1,unsigned((n+per-1)/per));
        label(net,14,62,282,F12,MUTED,tr("Tap a row to connect","Zum Verbinden antippen","Dotknij wiersza, aby połączyć"));
        label(net,305,62,160,F12,cyan,info,LV_TEXT_ALIGN_RIGHT);
        for(int row=0;row<per&&pageIndex*per+row<n;row++){
            int index=order[pageIndex*per+row];const auto& d=b.devices[index];
            bool known=b.saved&&d.address_type==b.saved_type&&!strcmp(b.saved_addr,d.address);
            auto* item=action(net,8,81+row*58,464,55,"",ble_pick,(void*)intptr_t(index));
            const bool zyd=!strncmp(d.name,"ZYD_",4);
            sym(item,7,17,27,LV_SYMBOL_BLUETOOTH,known?lime:zyd?cyan:MUTED,F18);
            scrollName(item,42,6,280,d.name[0]&&strcmp(d.name,"(unnamed)")?d.name:tr("Unnamed","Ohne Namen","Bez nazwy"),&dash_v16,known?lime:zyd?cyan:TEXT);
            snprintf(info,sizeof(info),"%s    %d dBm",d.address,d.rssi);
            label(item,42,29,270,F12,MUTED,info);
            label(item,316,18,114,F12,known?lime:orange,known?tr("Saved","Gespeichert","Zapisane"):tr("Connect","Verbinden","Połącz"),LV_TEXT_ALIGN_RIGHT);
            sym(item,431,18,26,LV_SYMBOL_RIGHT,TEXT,F18);
        }
        radio(8,261,175,50,tr("Rescan","Neu suchen","Skanuj BLE"),UiNetKind::BleScan);
        if(b.saved)nav(190,261,158,50,tr("Saved","Gespeichert","Zapisane"),NetPage::Peer);
        pager(n,per,369,264);
        return;
    }else{
        pageIndex=0;
        card_bg(8,65,464,132,true);
        emblem(net,26,104,0);
        const char* status=b.lost&&!busy?tr("Link lost","Verbindung verloren","Utracono łącze"):b.phase==UiRadioPhase::Ready?tr("No results","Keine Geräte","Brak urządzeń"):phase_text(b.phase,false);
        label(net,82,91,370,&dash_v16,orange,status);
        label(net,82,137,360,F16,MUTED,b.saved?b.saved_addr:tr("Choose your scooter after scanning","Nach der Suche Roller wählen","Po skanowaniu wybierz hulajnogę"));
        radio(8,262,464,50,tr("Scan BLE","BLE suchen","Skanuj BLE"),UiNetKind::BleScan,true,!busy);
    }
    if(b.saved){
      radio(8,208,280,45,b.reconnect?tr("Auto reconnect · ON","Automatik · AN","Łącz ponownie · WŁ"):tr("Auto reconnect · OFF","Automatik · AUS","Łącz ponownie · WYŁ"),UiNetKind::BleAuto,b.reconnect,!busy);
      radio(297,208,175,45,tr("Forget","Vergessen","Zapomnij"),UiNetKind::BleForget,false,!busy);
    }
}
void wireless(){
    auto& w=wifiState;auto s=OtaState(w.ota_state);
    bool busy=s==OtaState::Downloading||s==OtaState::Checking;
    if(bleState.connected||demo_enabled||bleState.phase==UiRadioPhase::Connecting||bleState.phase==UiRadioPhase::Scanning){
      label(net,16,98,448,F16,MUTED,demo_enabled?tr("Exit demo via USB: demo off","Demo per USB beenden: demo off","Wyłącz demo przez USB: demo off"):tr("BLE busy · wait or disconnect","BLE aktiv · warten oder trennen","BLE zajęte · poczekaj lub rozłącz"));
      if(!demo_enabled)nav(10,200,460,55,"BLE",NetPage::Ble);return;
    }
    if(netPage==NetPage::Networks){
      if(pageIndex*3>=w.count)pageIndex=0;
      bool scanning=w.phase==UiRadioPhase::Scanning||w.phase==UiRadioPhase::Connecting;
      label(net,14,65,451,F16,cyan,(!scanning&&!w.count)?tr("No networks","Keine Netze","Brak sieci"):phase_text(w.phase,false));
      if(!scanning)for(int j=0;j<3;j++){
        int i=pageIndex*3+j;if(i>=w.count)break;
        auto& n=w.networks[i];auto* b=action(net,8,90+j*55,464,51,"",wifi_pick,(void*)intptr_t(i),F16,true);
        scrollName(b,20,14,294,n.ssid,&dash_v16);char v[36];snprintf(v,sizeof(v),"%s  %d dBm",n.secured?"WPA":"OPEN",n.rssi);label(b,318,16,125,F12,MUTED,v,LV_TEXT_ALIGN_RIGHT);
      }
      radio(8,265,154,46,tr("Scan","Suchen","Skanuj"),UiNetKind::WifiScan,true,!scanning);
      enabled(action(net,170,265,190,46,tr("Manual SSID","Manuell","Ręcznie"),wifi_manual),!scanning);
      if(!scanning)pager(w.count,3,370,265);return;
    }
    if(netPage==NetPage::Ota){
      const char* states[]={tr("OTA disabled","OTA inaktiv","OTA wyłączone"),tr("OTA ready","OTA bereit","OTA gotowe"),tr("Checking","Prüfen","Sprawdzanie"),tr("Up to date","Aktuell","Aktualna wersja"),tr("Available","Verfügbar","Dostępna wersja"),tr("Installing","Installation","Instalacja"),tr("Restart required","Neustart nötig","Wymagany restart"),tr("Error","Fehler","Błąd")};
      card_bg(8,68,464,153,true);
      label(net,25,84,430,&dash_v22,cyan,states[w.ota_state]);
      char info[96];
      snprintf(info,sizeof(info),"Velocity %s   %s%s",w.running_version,
               w.ota_version[0]?"  >  ":"",w.ota_version);
      label(net,25,116,424,F16,TEXT,info);
      const char* text=w.ota_message;
      if(s==OtaState::Idle)text=tr("Signed updates from GitHub Releases","Signierte Updates von GitHub Releases","Podpisane aktualizacje z GitHub Releases");
      if(s==OtaState::UpToDate)text=tr("No newer signed update.","Keine neuere signierte Version.","Brak nowszej podpisanej wersji.");
      if(s==OtaState::Available)text=tr("Signature checked. Review before installing.","Signatur geprüft. Vor Installation prüfen.","Podpis sprawdzony. Sprawdź przed instalacją.");
      if(s==OtaState::ReadyToReboot)text=tr("Image verified. Restart while parked.","Geprüft. Neustart im Stand.","Obraz sprawdzony. Uruchom ponownie na postoju.");
      if(s==OtaState::Downloading)text=tr("Keep power connected.","Strom nicht trennen.","Nie odłączaj zasilania.");
      if(s==OtaState::Checking)text=strstr(w.ota_message,"network time")?
          tr("Waiting for network time","Zeitsynchronisation","Synchronizacja czasu z siecią"):
          tr("Checking GitHub Releases","GitHub Releases prüfen","Sprawdzanie GitHub Releases");
      if(s==OtaState::Error&&strstr(w.ota_message,"No ota.json"))text=tr("No ota.json in the latest public release.","In der letzten Version fehlt ota.json.","Brak ota.json w ostatnim publicznym wydaniu.");
      if(s==OtaState::Error&&strstr(w.ota_message,"Clock not synced"))text=tr("Clock not synced. Check NTP and retry.","Keine Uhrzeit. NTP prüfen.","Brak czasu z sieci. Sprawdź NTP i ponów próbę.");
      auto* msg=label(net,25,146,418,F12,MUTED,text);lv_label_set_long_mode(msg,LV_LABEL_LONG_WRAP);
      if(s==OtaState::Downloading){
          auto* bar=lv_bar_create(net);lv_obj_set_pos(bar,25,184);lv_obj_set_size(bar,352,12);
          lv_obj_set_style_bg_color(bar,lv_color_hex(cyan),LV_PART_INDICATOR);
          lv_bar_set_value(bar,w.ota_progress,LV_ANIM_OFF);
          char percent[12];snprintf(percent,sizeof(percent),"%u%%",unsigned(w.ota_progress));
          label(net,384,178,64,F16,TEXT,percent,LV_TEXT_ALIGN_RIGHT);
      }
      if(s==OtaState::ReadyToReboot)radio(8,253,464,58,tr("Restart","Neustart","Restart"),UiNetKind::OtaReboot,true);
      else if(!w.connected)label(net,15,255,445,F16,MUTED,tr("Connect Wi-Fi","WLAN verbinden","Połącz Wi-Fi"));
      else if(s==OtaState::Available)nav(8,253,464,58,tr("Review installation","Installation prüfen","Sprawdź instalację"),NetPage::OtaConfirm,true);
      else if(!busy&&s!=OtaState::Disabled)radio(8,253,464,58,tr("Check update","Update suchen","Sprawdź aktualizację"),UiNetKind::OtaCheck,true);
      return;
    }
    card_bg(8,65,464,51);emblem(net,22,76,1);label(net,80,76,211,&dash_v22,TEXT,"WI-FI");
    radioSwitch(356,68,w.radio_on,w.radio_on?UiNetKind::WifiDisconnect:UiNetKind::WifiScan,!busy);
    card_bg(8,124,464,110,true);sym(net,19,154,66,LV_SYMBOL_WIFI,cyan,&lv_font_montserrat_40);divider(net,97,142,72);
    scrollName(net,112,139,337,w.connected?w.ssid:phase_text(w.phase,false),&dash_v22);
    if(w.connected){char v[68];snprintf(v,sizeof(v),"%.18s   %d dBm   %.15s",phase_text(w.phase,true),w.rssi,w.ip);scrollName(net,112,178,337,v,F16,lime);}
    else label(net,112,181,345,F12,MUTED,w.phase==UiRadioPhase::Error?tr("Check SSID, password and signal","Netz, Passwort und Signal prüfen","Sprawdź SSID, hasło i zasięg"):tr("Wi-Fi for OTA only","WLAN nur für OTA","Wi-Fi tylko do OTA"));
    if(w.connected)radio(8,243,226,52,tr("Disconnect","Trennen","Rozłącz"),UiNetKind::WifiDisconnect,false,!busy);
    else nav(8,243,226,52,tr("Networks","Netze","Sieci"),NetPage::Networks,true);
    nav(242,243,230,52,"OTA",NetPage::Ota);
    scrollName(net,13,299,452,s==OtaState::Disabled?tr("OTA disabled","OTA inaktiv","OTA wyłączone"):w.ota_message,F12,MUTED);
}
uint8_t removeIndex=0,removeVersion=0;
void removeAsk(lv_event_t* e){removeIndex=intptr_t(lv_event_get_user_data(e));removeVersion=nfcState.version;open_net(NetPage::DeleteCard);}
void removeCard(lv_event_t*){
    UiNetAction a{};a.kind=UiNetKind::NfcDelete;a.setting_field=removeIndex;a.setting_value=removeVersion;
    if(queue_net(a))open_net(NetPage::Nfc);
}
void cards(){
    auto n=nfcState;
    if(netPage==NetPage::DeleteCard){
        char txt[86];snprintf(txt,sizeof(txt),tr("Delete local card %u?","Lokale Karte %u löschen?","Usunąć lokalną kartę %u?"),removeIndex+1);
        label(net,15,130,450,&dash_v22,TEXT,txt,LV_TEXT_ALIGN_CENTER);
        action(net,12,245,210,56,tr("Cancel","Abbrechen","Anuluj"),net_back);
        primary(action(net,229,245,239,56,tr("Delete","Löschen","Usuń"),removeCard));return;
    }
    const char* status=n.state==2?tr("Reader ready","Leser bereit","Czytnik gotowy"):n.state==1?tr("Initializing","Initialisierung","Inicjalizacja"):n.state==3?tr("Check PN532 · I2C","PN532 · I2C prüfen","Sprawdź PN532 · I2C"):tr("Reader off","Leser aus","Czytnik wyłączony");
    card_bg(8,64,464,48);emblem(net,17,71,2);
    label(net,63,78,228,&dash_v16,n.state==2?lime:orange,status);
    char v[32];snprintf(v,sizeof(v),"%u / 4",n.count);label(net,288,78,65,F16,MUTED,n.state==2?v:"");
    bool active=n.state==2||n.state==1;
    radioSwitch(363,65,active,active?UiNetKind::NfcOff:UiNetKind::NfcOn);
    const char* result[]={tr("Local tags only · no scooter lock","Nur lokal · keine Rollersperre","Karty lokalne · bez blokady pojazdu"),tr("Card added","Gespeichert","Dodano kartę"),tr("Already registered","Bereits registriert","Karta już zapisana"),tr("List full","Liste voll","Lista pełna"),tr("Storage error","Speicherfehler","Błąd zapisu"),tr("Timed out","Zeit abgelaufen","Upłynął czas"),tr("Remove card first","Karte entfernen","Odsuń kartę"),tr("Deleted","Gelöscht","Usunięto"),tr("Recognized locally","Lokal erkannt","Rozpoznano lokalnie"),tr("Unknown card","Unbekannte Karte","Nieznana karta")};
    label(net,14,116,450,F12,n.armed?orange:cyan,n.armed?tr("Present a card · 30 s","Karte auflegen · 30 s","Przyłóż kartę · 30 s"):result[n.result]);
    if(pageIndex*2>=n.count)pageIndex=0;
    if(n.state!=2||n.armed||!n.count){
        card_bg(8,145,464,96,true);emblem(net,32,175,2);divider(net,84,161,63);
        label(net,105,165,348,&dash_v16,TEXT,n.armed?tr("Waiting for card","Warte auf Karte","Czekam na kartę"):"PN532 · I2C");
        label(net,105,195,345,F12,MUTED,n.armed?tr("Hold one card near the reader","Eine Karte auflegen","Zbliż jedną kartę"):n.state==2?tr("No cards","Keine Karten","Brak kart"):tr("Local identification only","Nur lokale Erkennung","Tylko rozpoznawanie lokalne"));
    }
    if(n.state==2&&!n.armed)for(int j=0;j<2;j++){
        int i=pageIndex*2+j;if(i>=n.count)break;
        auto* b=action(net,8,137+j*57,464,54,"",removeAsk,(void*)intptr_t(i),F16,true);
        emblem(b,20,11,2);divider(b,67,10,34);
        snprintf(v,sizeof(v),"%s %u",tr("Card","Karte","Karta"),i+1);label(b,88,11,185,&dash_v22,TEXT,v);
        label(b,272,17,155,F12,MUTED,tr("Remove...","Entfernen...","Usuń..."),LV_TEXT_ALIGN_RIGHT);
        sym(b,425,16,24,LV_SYMBOL_RIGHT,TEXT,F18);
    }
    if(n.state==2){
      radio(8,260,n.count>2&&!n.armed?350:464,51,n.armed?tr("Cancel","Abbrechen","Anuluj"):n.count==4?tr("List full","Liste voll","Lista pełna"):tr("+ Add card","+ Karte hinzufügen","+ Dodaj kartę"),n.armed?UiNetKind::NfcCancel:UiNetKind::NfcEnroll,true,n.armed||n.count<4);
      if(!n.armed)pager(n.count,2,370,263);
    }
}
void displayPage(){
    label(net,15,65,451,F12,MUTED,tr("Cockpit theme","Cockpit-Design","Motyw kokpitu"));
    const char* names[]={"PRO","SPORT","APEX","VELOCITY"};
    for(int i=0;i<4;i++)choices[i]=action(net,8+i*117,85,112,65,names[i],choose,(void*)intptr_t(i));
    label(net,15,162,450,F12,MUTED,tr("Language","Sprache","Język"));
    const char* langs[]={"English","Deutsch","Polski"};
    for(int i=0;i<3;i++)choices[i+4]=action(net,8+i*156,184,151,53,langs[i],choose,(void*)intptr_t(i+4));
    action(net,8,260,192,51,tr("Cancel","Abbrechen","Anuluj"),net_back);
    primary(action(net,208,260,264,51,tr("Apply","Übernehmen","Zastosuj"),settings_apply));
    refresh_choice_styles();
}
void details(){
    const char* titles[]={tr("Battery","Akku","Bateria"),tr("Voltage","Spannung","Napięcie"),tr("Current","Strom","Prąd"),tr("Power VxA","Watt VxA","Moc VxA"),tr("Controller","Regler","Sterownik"),tr("Motor","Motor","Silnik"),tr("Trip","Strecke","Dystans"),tr("Odometer","Gesamt","Przebieg")};
    for(int i=0;i<8;i++){
        int x=8+i%2*236,y=65+i/2*54;
        auto* c=card_bg(x,y,228,50,true);
        auto* icon=panel(c,10,11,28,28);if(i==0)batteryTile=icon;lv_obj_add_event_cb(icon,meter_icon,LV_EVENT_DRAW_MAIN,(void*)intptr_t(i));divider(c,41,11,28);
        label(c,47,16,73,F12,TEXT,titles[i]);
        detail_values[i]=label(c,113,10,103,&dash_v22,TEXT,"--",LV_TEXT_ALIGN_RIGHT);
    }
    detail_values[8]=label(net,10,285,95,F16,TEXT,"--");
    label(net,107,286,24,F12,MUTED,"CC");detail_values[9]=label(net,134,286,51,F12,TEXT,"--");
    detail_status=label(net,180,285,286,F12,cyan,monitor_text(),LV_TEXT_ALIGN_RIGHT);
    label(net,11,303,457,F12,MUTED,tr("* provisional   -- unavailable","* vorläufig   -- nicht verfügbar","* wstępne   -- brak danych"));
    ui_update(last_telemetry);
}
