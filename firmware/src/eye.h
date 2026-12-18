// Ekran koruyucu: canavar gözü. Bir süre dokunulmazsa tüm ekranı kaplar.
// Dokununca kapanır (o dokunuş hiçbir şeye tıklamaz). Sallayınca sinirlenir.
#pragma once

namespace eye {

void begin();     // LVGL kurulduktan sonra çağır
bool active();
void show();
void hide();
void provoke();   // sallama -> öfke

}  // namespace eye
