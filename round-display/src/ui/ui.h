#pragma once
#include "idle.h"
#include "machine_state.h"
#ifdef __cplusplus
extern "C" {
#endif

#define READY_BAND_C 1.5f
#define LOW_WATER_PERCENT 10
#define WARMUP_S (15 * 60)
#define HOME_ON_FINISH_MS 10000
#define MENU_IDLE_MS 30000 /* menus close when nobody touches them */
#define MANUAL_MAX_FLOW 80 /* tenths of ml/s */

/* What the machine should do when the brew switch is flipped. */
typedef enum { MODE_BREW, MODE_MANUAL, MODE_FLUSH, MODE_DESCALE } ui_mode_t;

typedef struct {
  void (*tare)(void);
  void (*long_press)(void); /* on an empty part of the main screen; may be NULL */
  void (*start_demo)(void);
} ui_host_t;

void ui_create(const ui_host_t *host);
void ui_update(uint32_t now_ms, const machine_state_t *s);
ui_mode_t ui_mode(void);
int ui_manual_flow(void);  /* tenths of ml/s */
bool ui_menu_open(void);
int ui_brightness(void);        /* percent; follows the dial while it is being turned */
void ui_set_idle(screen_t screen);
void ui_go_home(void);          /* close everything, back to normal brewing */
void ui_message(const char *text); /* short notice over everything, e.g. firmware warnings */
#ifdef __cplusplus
}
#endif
