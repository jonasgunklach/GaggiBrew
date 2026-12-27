/* Only what differs from LVGL 8.4 defaults. */
#ifndef LV_CONF_H
#define LV_CONF_H
#define LV_COLOR_DEPTH 16
#define LV_COLOR_16_SWAP 0 /* turn() in display.c swaps the bytes */
#define LV_MEM_SIZE (48U * 1024U)
#define LV_DISP_DEF_REFR_PERIOD 16
#define LV_INDEV_DEF_READ_PERIOD 16
#define LV_FONT_MONTSERRAT_14 1
#define LV_MEMCPY_MEMSET_STD 1
#define LV_BUILD_EXAMPLES 0
#ifdef ESP_PLATFORM
#include "esp_attr.h"
#define LV_ATTRIBUTE_FAST_MEM IRAM_ATTR
#endif
#endif
