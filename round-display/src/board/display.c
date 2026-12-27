/* Panel bring-up adapted from Waveshare's 07_LVGL_Test (Apache-2.0). */
#include "display.h"
#include <assert.h>
#include <lvgl.h>
#include <string.h>
#include "FT3168.h"
#include "driver/spi_master.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_sh8601.h"
#include "lcd_config.h"
#include "read_lcd_id_bsp.h"

#define SH8601_ID 0x86
#define BUF_LINES 32 /* full-width rows drawn at once; must be even */

static esp_lcd_panel_io_handle_t io;
static int x_offset;
static uint8_t *capture;
static display_stats_t stats;
static uint32_t stats_start;
static bool fake_down, fake_used;
static lv_point_t fake_point;

void display_capture(uint8_t *panel_pixels) {
  volatile int *busy = &lv_disp_get_default()->driver->draw_buf->flushing;
  while (*busy) vTaskDelay(1); /* let the last block finish */
  capture = panel_pixels;
}
display_stats_t display_take_stats(void) {
  display_stats_t s = stats;
  s.period_ms = lv_tick_elaps(stats_start);
  memset(&stats, 0, sizeof stats);
  stats_start = lv_tick_get();
  return s;
}
void display_fake_touch(bool down, int x, int y) {
  fake_down = down;
  fake_used = true;
  if (down) fake_point = (lv_point_t){x, y};
}
static int64_t frame_start;
static void start_frame(lv_disp_drv_t *drv) { frame_start = esp_timer_get_time(); }
static void count_frame(lv_disp_drv_t *drv, uint32_t unused, uint32_t pixels) {
  unsigned ms = (esp_timer_get_time() - frame_start + 500) / 1000;
  stats.frames++;
  stats.busy_ms += ms;
  stats.pixels += pixels;
  if (ms > stats.worst_ms) stats.worst_ms = ms;
}

static const sh8601_lcd_init_cmd_t sh8601_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 120}, {0x44, (uint8_t[]){0x01, 0xD1}, 2, 0},
    {0x35, (uint8_t[]){0x00}, 1, 0},   {0x53, (uint8_t[]){0x20}, 1, 10},
    {0x51, (uint8_t[]){0x00}, 1, 10},  {0x29, (uint8_t[]){0x00}, 0, 10},
};
static const sh8601_lcd_init_cmd_t co5300_cmds[] = {
    {0x11, (uint8_t[]){0x00}, 0, 80}, {0xC4, (uint8_t[]){0x80}, 1, 0},
    {0x53, (uint8_t[]){0x20}, 1, 1},  {0x63, (uint8_t[]){0xFF}, 1, 1},
    {0x51, (uint8_t[]){0x00}, 1, 1},  {0x29, (uint8_t[]){0x00}, 0, 10},
};

/* The picture is a quarter turn from the panel: picture (x, y) is panel (465 - y, x).
 * We turn each block ourselves because LVGL's own rotation cuts blocks at odd pixels,
 * which this panel shows as slanted, garbled strips. */
static uint16_t *turned[2];

/* Swaps the two bytes of both pixels in a word: the panel wants the high byte first. */
static inline uint32_t swap_bytes(uint32_t v) { return (v & 0x00FF00FF) << 8 | (v >> 8 & 0x00FF00FF); }

/* Works on squares of 2 x 2 pixels, so w and h must be even; round_area() sees to that. */
static void IRAM_ATTR turn(uint16_t *dst, const uint16_t *src, int w, int h) {
  for (int y = 0; y < h; y += 2) {
    const uint32_t *upper = (const uint32_t *)(src + y * w), *lower = (const uint32_t *)(src + (y + 1) * w);
    uint32_t *d = (uint32_t *)(dst + h - 2 - y);
    for (int x = 0; x < w; x += 2) {
      uint32_t u = swap_bytes(*upper++), l = swap_bytes(*lower++);
      d[0] = u << 16 | (l & 0xFFFF);
      d[h / 2] = (u & 0xFFFF0000) | l >> 16;
      d += h;
    }
  }
}

/* One core draws, the other turns and sends the finished blocks. */
typedef struct {
  lv_disp_drv_t *drv;
  lv_area_t area;
  lv_color_t *px;
} block_t;
static QueueHandle_t blocks;
static SemaphoreHandle_t panel_lock; /* the brightness command comes from the drawing core */

static void send_block(const block_t *b) {
  static int next;
  const lv_area_t *a = &b->area;
  int w = lv_area_get_width(a), h = lv_area_get_height(a);
  lv_area_t p = {EXAMPLE_LCD_H_RES - 1 - a->y2, a->x1, EXAMPLE_LCD_H_RES - 1 - a->y1, a->x2};
  uint16_t *out = turned[next];
  next = !next;
  int64_t t0 = esp_timer_get_time();
  turn(out, (const uint16_t *)b->px, w, h);
  int64_t t1 = esp_timer_get_time();
  stats.turn_us += t1 - t0;
  stats.blocks++;
  if ((p.x1 | p.y1 | ~p.x2 | ~p.y2) & 1) stats.misaligned++;
  if (capture)
    for (int y = 0; y < w; y++) memcpy(capture + ((p.y1 + y) * EXAMPLE_LCD_H_RES + p.x1) * 2, out + y * h, h * 2);
  lv_disp_flush_ready(b->drv); /* LVGL may reuse its buffer */
  /* Waits until the previous block has been sent, so the other buffer is free again next time. */
  xSemaphoreTake(panel_lock, portMAX_DELAY);
  esp_lcd_panel_draw_bitmap((esp_lcd_panel_handle_t)b->drv->user_data, p.x1 + x_offset, p.y1,
                            p.x2 + x_offset + 1, p.y2 + 1, out);
  xSemaphoreGive(panel_lock);
  stats.send_us += esp_timer_get_time() - t1;
}

static void send_task(void *unused) {
  block_t b;
  for (;;)
    if (xQueueReceive(blocks, &b, portMAX_DELAY)) send_block(&b);
}

static int64_t held_since;
static void held(lv_disp_drv_t *drv) { /* called over and over while both buffers are full */
  int64_t now = esp_timer_get_time();
  if (now - held_since < 50) stats.wait_us += now - held_since;
  held_since = now;
}

static void flush(lv_disp_drv_t *drv, const lv_area_t *a, lv_color_t *px) {
  block_t b = {drv, *a, px};
  xQueueSend(blocks, &b, portMAX_DELAY);
}

/* The panel only accepts areas that start even and end odd. */
static void round_area(lv_disp_drv_t *drv, lv_area_t *a) {
  a->x1 &= ~1;
  a->y1 &= ~1;
  a->x2 |= 1;
  a->y2 |= 1;
}

/* Turned the same way as the picture, see turn(). */
static void read_touch(lv_indev_drv_t *drv, lv_indev_data_t *data) {
  uint16_t x, y;
  data->state = LV_INDEV_STATE_RELEASED;
  if (fake_used) {
    data->point = fake_point;
    if (fake_down) data->state = LV_INDEV_STATE_PRESSED;
    else fake_used = false;
    return;
  }
  if (!getTouch(&x, &y)) return;
  data->state = LV_INDEV_STATE_PRESSED;
  data->point.x = LV_MIN(y, EXAMPLE_LCD_V_RES - 1);
  data->point.y = EXAMPLE_LCD_H_RES - 1 - LV_MIN(x, EXAMPLE_LCD_H_RES - 1);
}

static uint8_t last_brightness;
unsigned display_last_brightness(void) { return last_brightness; }

void display_brightness(uint8_t v) {
  last_brightness = v;
  /* 0x02 is the panel's "write register" opcode in QSPI mode. */
  xSemaphoreTake(panel_lock, portMAX_DELAY);
  esp_lcd_panel_io_tx_param(io, (0x02 << 24) | (0x51 << 8), &v, 1);
  xSemaphoreGive(panel_lock);
}

void display_init(void) {
  static lv_disp_draw_buf_t draw_buf;
  static lv_disp_drv_t drv;
  const size_t pixels = EXAMPLE_LCD_H_RES * BUF_LINES;

  panel_lock = xSemaphoreCreateMutex();
  Touch_Init();
  bool sh8601 = read_lcd_id() == SH8601_ID; /* otherwise it is a CO5300 */
  x_offset = sh8601 ? 0 : 6;

  const spi_bus_config_t bus = SH8601_PANEL_BUS_QSPI_CONFIG(
      EXAMPLE_PIN_NUM_LCD_PCLK, EXAMPLE_PIN_NUM_LCD_DATA0, EXAMPLE_PIN_NUM_LCD_DATA1,
      EXAMPLE_PIN_NUM_LCD_DATA2, EXAMPLE_PIN_NUM_LCD_DATA3, pixels * sizeof(lv_color_t));
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &bus, SPI_DMA_CH_AUTO));
  const esp_lcd_panel_io_spi_config_t io_cfg =
      SH8601_PANEL_IO_QSPI_CONFIG(EXAMPLE_PIN_NUM_LCD_CS, NULL, NULL);
  ESP_ERROR_CHECK(esp_lcd_new_panel_io_spi((esp_lcd_spi_bus_handle_t)SPI2_HOST, &io_cfg, &io));

  sh8601_vendor_config_t vendor = {
      .init_cmds = sh8601 ? sh8601_cmds : co5300_cmds,
      .init_cmds_size = sh8601 ? sizeof sh8601_cmds / sizeof *sh8601_cmds
                               : sizeof co5300_cmds / sizeof *co5300_cmds,
      .flags = {.use_qspi_interface = 1},
  };
  const esp_lcd_panel_dev_config_t cfg = {
      .reset_gpio_num = EXAMPLE_PIN_NUM_LCD_RST,
      .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
      .bits_per_pixel = LCD_BIT_PER_PIXEL,
      .vendor_config = &vendor,
  };
  esp_lcd_panel_handle_t panel;
  ESP_ERROR_CHECK(esp_lcd_new_panel_sh8601(io, &cfg, &panel));

  lv_init();
  lv_color_t *a = heap_caps_malloc(pixels * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  lv_color_t *b = heap_caps_malloc(pixels * sizeof(lv_color_t), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  for (int i = 0; i < 2; i++) turned[i] = heap_caps_malloc(pixels * sizeof(lv_color_t), MALLOC_CAP_DMA);
  assert(a && b && turned[0] && turned[1]);
  lv_disp_draw_buf_init(&draw_buf, a, b, pixels);
  blocks = xQueueCreate(2, sizeof(block_t));
  xTaskCreatePinnedToCore(send_task, "panel", 4096, NULL, 5, NULL, 0); /* the Arduino loop is on core 1 */
  lv_disp_drv_init(&drv);
  drv.hor_res = EXAMPLE_LCD_H_RES;
  drv.ver_res = EXAMPLE_LCD_V_RES;
  drv.flush_cb = flush;
  drv.rounder_cb = round_area;
  drv.draw_buf = &draw_buf;
  drv.user_data = panel;
  drv.render_start_cb = start_frame;
  drv.wait_cb = held;
  drv.monitor_cb = count_frame;

  ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
  ESP_ERROR_CHECK(esp_lcd_panel_init(panel)); /* leaves brightness at 0 */
  lv_disp_drv_register(&drv);

  static lv_indev_drv_t touch;
  lv_indev_drv_init(&touch);
  touch.type = LV_INDEV_TYPE_POINTER;
  touch.read_cb = read_touch;
  lv_indev_drv_register(&touch);
}
