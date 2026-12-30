#pragma once
#include <stdint.h>
enum class KineticTheme : uint8_t { Pro=0, Sport=1, Apex=2, Velocity=3 };
enum class UiLanguage : uint8_t { English=0, German=1, Polish=2 };
struct UiPreferences { KineticTheme theme; UiLanguage language; };
constexpr UiPreferences ui_preferences_decode(uint8_t theme, uint8_t lang) {
    return {theme<=3?static_cast<KineticTheme>(theme):KineticTheme::Pro,
            lang<=2?static_cast<UiLanguage>(lang):UiLanguage::English};
}
constexpr bool ui_preferences_equal(UiPreferences a,UiPreferences b) {
    return a.theme==b.theme && a.language==b.language;
}
constexpr bool ui_settings_allowed(bool demo,bool connected,bool speedValid,float speed) {
    return demo || !connected || (speedValid && speed>=0 && speed<0.5f);
}
