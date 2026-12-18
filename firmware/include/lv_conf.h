// LVGL 8.3 ayarları - burada olmayan her şey LVGL'in varsayılanını kullanır.
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 1          // SPI byte sırası; DMA ile doğrudan gönderilebilsin

#define LV_MEM_CUSTOM 0
#define LV_MEM_SIZE (96U * 1024U)   // Wi-Fi için iç RAM'e yer kalsın

#define LV_TICK_CUSTOM 1
#define LV_TICK_CUSTOM_INCLUDE "Arduino.h"
#define LV_TICK_CUSTOM_SYS_TIME_EXPR (millis())

#define LV_DISP_DEF_REFR_PERIOD 16  // ~60 FPS hedef
#define LV_INDEV_DEF_READ_PERIOD 16
#define LV_INDEV_DEF_SCROLL_LIMIT 6    // kaydırma daha kısa hareketle başlasın (varsayılan 10)
#define LV_INDEV_DEF_SCROLL_THROW 6    // bırakınca daha akıcı kaysın

#define LV_USE_LOG 0

// Yerleşik fontlar (ASCII + ikonlar). Türkçe harfler src/fonts/tr_*.c içinde;
// tr_* fontları eksik karakterleri otomatik olarak bunlardan alır (fallback).
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1
#define LV_FONT_MONTSERRAT_40 1

#define LV_FONT_CUSTOM_DECLARE LV_FONT_DECLARE(tr_14) LV_FONT_DECLARE(tr_16) LV_FONT_DECLARE(tr_20)
#define LV_FONT_DEFAULT &tr_14

#endif
