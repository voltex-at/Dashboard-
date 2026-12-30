#include "ui_preferences.h"
#include <cassert>
int main(){
    for(uint8_t i=0;i<4;i++)for(uint8_t j=0;j<3;j++){
       auto p=ui_preferences_decode(i,j);assert(static_cast<uint8_t>(p.theme)==i);assert(static_cast<uint8_t>(p.language)==j);
       assert(ui_preferences_equal(p,p));
    }
    auto invalid=ui_preferences_decode(255,42);
    assert(invalid.theme==KineticTheme::Pro && invalid.language==UiLanguage::English);
    assert(ui_settings_allowed(false,false,false,0));
    assert(!ui_settings_allowed(false,true,false,0));
    assert(!ui_settings_allowed(false,true,true,25));
    assert(ui_settings_allowed(false,true,true,0));
    assert(ui_settings_allowed(true,true,true,25));
}
