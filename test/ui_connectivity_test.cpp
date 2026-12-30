#include "ui_connectivity.h"
#include <cassert>
int main(){
 assert(ota_radio_allowed(false,false,false));
 assert(!ota_radio_allowed(false,true,false));
 assert(!ota_radio_allowed(false,false,true));
 assert(!ota_radio_allowed(true,false,false));
 assert(ui_wifi_credentials_valid("Test", ""));
 assert(ui_wifi_credentials_valid("Test", "12345678"));
 assert(!ui_wifi_credentials_valid("Test", "1234567"));
 assert(!ui_wifi_credentials_valid("", "12345678"));
 assert(!ui_wifi_credentials_valid("123456789012345678901234567890123", ""));
 assert(!ui_wifi_credentials_valid("Test", "1234567890123456789012345678901234567890123456789012345678901234"));
 assert(!ui_network_allowed(false,true,true,15));
 assert(ui_network_allowed(false,true,false,0));
 assert(ui_network_confirm_required(false,true,false));
 assert(!ui_network_confirm_required(false,true,true));
}
