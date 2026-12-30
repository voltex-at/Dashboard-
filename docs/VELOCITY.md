# Dashboardy 0.4.0 DEV · Velocity

Audyt 0.3.3 z dev/0.3.3 (2be34c8). Lokalna gałąź master miała podstawę 0.3.2 i zmiany 0.3.3. Przed edycją utrwalono lokalną kopię. PlatformIO espressif32 6.10.0, Arduino, LVGL 9.2.2, Arduino_GFX 1.5.5, ST7796, 480×320 RGB565. Bez zmian pinów, rotacji, mapowania FT, partycji i profilu zaufania OTA.

|Przed|Parametr / akcja|Stan w 0.3.3|Po|Weryfikacja|
|---|---|---|---|---|
|Kokpit|prędkość, tryb, lampka, CC, BLE, strzałki|FFF2 / F1F2, prędkość wstępna|Velocity, poprzednie motywy|LVGL, model BLE|
|Kokpit|bateria, V, A, moc V × A, temperatura sterownika|ważność pól osobno|boki i dolny pasek|LVGL, testy dekodera|
|Kokpit|dystans, przebieg, średnia, zasięg|średnia i zasięg bez źródła LIVE|dół i środek, brak = --|LVGL|
|Pojazd|światła, tempomat, tryb, km/h lub mph|potwierdzany zapis przy postoju|Pojazd|symulacja dotyku, test kodera|
|Zaawansowane|kickstart 0/1 i limity 1–3|eksperymentalne, wpis 1–255|Pojazd / Zaawansowane|symulacja, bez sterownika|
|Parametry surowe|limit CC, 3 limity, flagi startu, blokady, oświetlenia|odczyt|Zaawansowane / Surowe parametry|LVGL|
|LIVE|9 wartości, tempomat, jednostki, źródło|FFF2 / F1F2|Telemetria|LVGL, testy ramek|
|Ekran|Pro / Sport / Apex, EN / DE / PL, zastosuj / anuluj|NVS ui_config|Ekran, dodany Velocity|host, restart sprzętowy niebadany|
|BLE|skan, wybór MAC i typu, rozłącz, ponów LIVE|worker, do 20 urządzeń, brak zapamiętania|Bluetooth|host, radio niebadane|
|OTA|skan, SSID z listy lub ręczny, hasło, rozłącz|RAM, tylko aktualizacje, wygaszanie 180 s|Wi-Fi / Sieci|host, radio niebadane|
|OTA|sprawdź, wersja, pobierz, instaluj, restart, błędy|wymaga zaufania, niedostępne w DEV bez kluczy|Wi-Fi / OTA|symulacja, bez instalacji|
|NFC|PN532 włącz / wyłącz, stan, rejestracja 30 s, 4 skróty w NVS|lokalne, bez sterowania blokadą|NFC|host, test ramki, sprzęt niebadany|
|USB|help, heap, demo, theme, lang, touch status / map / trace / reinit|diagnostyka, touch_map w NVS|konsola + theme velocity|przegląd kodu, kompilacja|
|USB|ble scan, target, connect, gatt, read, readall, subscribe, decode, clear, disconnect, status|worker i logi|konsola|przegląd kodu|
|USB|wifi set / forget / status, ota check / install / reboot / status, nfc on / off / enroll / status / clear|jak wcześniej|konsola|przegląd kodu|
|Web, AP, dźwięk, regulacja jasności|brak w kompilacji bazowej|gateway.cpp wyłączony, BL cyfrowy|bez atrap|platformio.ini i kod|
