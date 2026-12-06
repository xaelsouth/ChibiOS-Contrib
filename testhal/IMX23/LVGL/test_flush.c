#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define MXS_LCDIF_H
#define MXS_PXP_H
#define IMX23_LRADC_H
#define IMX23_LVGL_H
#define CLI_SYSLOG_H
#define IMX23_DMA_BUF
#define MSG_OK 0
#define MSG_TIMEOUT (-1)
#define TIME_MS2I(ms) (ms)
#define CH_CFG_ST_FREQUENCY 1000U
#define IMX23_LVGL_THREAD_PRIO 0
#define IMX23_LRADC_TOUCH_RELEASED 1
#define IMX23_LRADC_TOUCH_UNSTABLE 2
#define LV_COLOR_FORMAT_RGB565 1
#define LV_DISPLAY_RENDER_MODE_PARTIAL 1
#define LV_INDEV_STATE_RELEASED 0
#define LV_INDEV_STATE_PRESSED 1
#define LV_INDEV_TYPE_POINTER 0
#define MXS_PXP_S0_FMT_RGB565 4
#define MXS_PXP_OUT_FMT_RGB888 1
#define THD_FUNCTION(name, arg) void name(void *arg)

#include "imx23_touch.h"

typedef int msg_t;
typedef uint32_t systime_t;
typedef uint32_t sysinterval_t;
typedef int32_t lv_coord_t;
typedef struct { int32_t x1, y1, x2, y2; } lv_area_t;
typedef struct { void *user_data; } lv_display_t;
typedef struct { void *user_data; } lv_indev_t;
typedef struct {
  int state;
  struct { int32_t x, y; } point;
} lv_indev_data_t;
typedef struct { uint8_t x_sense, y_sense; } imx23_lradc_ts_t;
typedef struct { int dummy; } mutex_t;
typedef struct { int dummy; } binary_semaphore_t;
typedef struct { uint32_t width, height; } mxs_lcdif_timing_t;
#define IMX23_LVGL_TOUCH_LOG 16U
typedef struct { uint32_t start_ms, duration_ms; uint16_t samples; } imx23_lvgl_press_t;
typedef struct {
  const void *src;
  void *dst;
  uint32_t src_w, src_h, dst_w, dst_h;
  uint8_t src_fmt, dst_fmt;
} mxs_pxp_job_t;
typedef struct {
  lv_display_t *disp;
  void *lcd_fb;
  uint32_t hor_res, ver_res;
  bool use_pxp;
  uint32_t flushes, rendered_frames, pxp_jobs, pxp_errors;
  uint32_t touch_errors, touch_pressed, touch_released, touch_unstable;
  uint32_t touch_transitions;
  uint32_t touch_ticks, flush_ticks, handler_ticks, handler_max_ticks;
  char thd_wa[1];
  lv_indev_t *indev;
  imx23_lradc_ts_t ts;
  imx23_touch_cal_t cal;
  imx23_touch_filter_t filter;
  bool touch_raw_mode;
  imx23_lvgl_press_t touch_log[16];
  uint32_t touch_log_count;
  bool started;
  mutex_t run_lock;
  binary_semaphore_t run_done;
  void (*run_fn)(void *arg);
  void *run_arg;
} imx23_lvgl_t;

static void *lv_display_get_user_data(lv_display_t *d) { return d->user_data; }
static uint32_t lv_draw_buf_width_to_stride(uint32_t w, int fmt) {
  (void)fmt;
  return (w * 2U + 3U) & ~3U;
}
static systime_t chVTGetSystemTimeX(void) { return 0; }
static systime_t chVTTimeElapsedSinceX(systime_t t) { return t; }
static bool lv_display_flush_is_last(lv_display_t *d) { (void)d; return true; }
static void lv_display_flush_ready(lv_display_t *d) { (void)d; }
static void *lv_indev_get_user_data(lv_indev_t *d) { return d->user_data; }
static int imx23_lradc_touch_read(const imx23_lradc_ts_t *t, uint16_t *x, uint16_t *y) {
  (void)t; (void)x; (void)y; return IMX23_LRADC_TOUCH_RELEASED;
}
static void chMtxObjectInit(mutex_t *m) { (void)m; }
static void chMtxLock(mutex_t *m) { (void)m; }
static void chMtxUnlock(mutex_t *m) { (void)m; }
static void chBSemObjectInit(binary_semaphore_t *b, bool t) { (void)b; (void)t; }
static msg_t chBSemWait(binary_semaphore_t *b) { (void)b; return MSG_OK; }
static void chBSemSignalI(binary_semaphore_t *b) { (void)b; }
static void chSysLock(void) {}
static void chSysUnlock(void) {}
static void chSchRescheduleS(void) {}
static void chRegSetThreadName(const char *n) { (void)n; }
static void lv_timer_handler(void) {}
static void chThdSleepMilliseconds(unsigned ms) { (void)ms; }
static void lv_init(void) {}
static lv_display_t *lv_display_create(int32_t w, int32_t h) { (void)w; (void)h; return NULL; }
static void lv_display_set_color_format(lv_display_t *d, int f) { (void)d; (void)f; }
static void lv_display_set_buffers(lv_display_t *d, void *b, void *b2, uint32_t n, int m) {
  (void)d; (void)b; (void)b2; (void)n; (void)m;
}
static void lv_display_set_flush_cb(lv_display_t *d, void (*f)(lv_display_t *, const lv_area_t *, uint8_t *)) { (void)d; (void)f; }
static void lv_display_set_user_data(lv_display_t *d, void *p) { (void)d; (void)p; }
static void mxs_pxp_init(void) {}
static void mxs_lcdif_init(const mxs_lcdif_timing_t *t, void *fb) { (void)t; (void)fb; }
static void lv_tick_set_cb(uint32_t (*cb)(void)) { (void)cb; }
static void chThdCreateStatic(void *wa, unsigned n, int p, void (*f)(void *), void *a) { (void)wa; (void)n; (void)p; (void)f; (void)a; }
static void imx23_lradc_init(void) {}
static lv_indev_t *lv_indev_create(void) { return NULL; }
static void lv_indev_set_type(lv_indev_t *d, int t) { (void)d; (void)t; }
static void lv_indev_set_read_cb(lv_indev_t *d, void (*f)(lv_indev_t *, lv_indev_data_t *)) { (void)d; (void)f; }
static void lv_indev_set_user_data(lv_indev_t *d, void *p) { (void)d; (void)p; }
static void lv_indev_set_display(lv_indev_t *d, lv_display_t *p) { (void)d; (void)p; }
static void *lv_indev_get_read_timer(lv_indev_t *d) { (void)d; return NULL; }
static void lv_timer_set_period(void *t, unsigned p) { (void)t; (void)p; }

static int fail_job;
static unsigned log_count;
static void cli_syslog_printf(unsigned severity, const char *fmt, ...) {
  (void)severity; (void)fmt; log_count++;
}
static msg_t mxs_pxp_run(const mxs_pxp_job_t *j, sysinterval_t timeout) {
  const uint16_t *src = j->src;
  uint32_t *dst = j->dst;
  uint32_t i;
  (void)timeout;
  assert(j->src_w == j->dst_w && j->src_h == j->dst_h);
  assert(j->src_w <= 128U && j->src_h <= 16U);
  assert((j->src_w % 8U) == 0U && (j->src_h % 8U) == 0U);
  if (fail_job) return MSG_TIMEOUT;
  for (i = 0; i < j->src_w * j->src_h; i++) dst[i] = src[i];
  return MSG_OK;
}

#include "../../../demos/IMX23/RT-IMX23-HELLO/lvgl/imx23_lvgl.c"

static void check_area(unsigned width, unsigned height) {
  enum { FB_WIDTH = 300, FB_HEIGHT = 50, X = 7, Y = 4 };
  uint32_t fb[FB_WIDTH * FB_HEIGHT];
  uint16_t src[FB_WIDTH * FB_HEIGHT];
  uint32_t stride = ((width * 2U + 3U) & ~3U) / 2U;
  imx23_lvgl_t port = { .lcd_fb = fb, .hor_res = FB_WIDTH, .use_pxp = true };
  lv_display_t display = { .user_data = &port };
  lv_area_t area = { X, Y, X + (int32_t)width - 1, Y + (int32_t)height - 1 };
  unsigned x, y;

  for (y = 0; y < FB_HEIGHT; y++)
    for (x = 0; x < FB_WIDTH; x++) fb[y * FB_WIDTH + x] = 0xDEADBEEFU;
  for (y = 0; y < height; y++)
    for (x = 0; x < width; x++) src[y * stride + x] = (uint16_t)(1U + x + y * width);

  lvgl_flush_cb(&display, &area, (uint8_t *)src);
  assert(port.pxp_jobs > 0 && port.pxp_errors == 0);
  for (y = 0; y < FB_HEIGHT; y++) {
    for (x = 0; x < FB_WIDTH; x++) {
      uint32_t expected = 0xDEADBEEFU;
      if (x >= X && x < X + width && y >= Y && y < Y + height)
        expected = src[(y - Y) * stride + x - X];
      assert(fb[y * FB_WIDTH + x] == expected);
    }
  }
}

int main(void) {
  uint16_t src[64] = {0};
  uint32_t dst[64] = {0};
  imx23_lvgl_t port = { .lcd_fb = dst, .hor_res = 8, .use_pxp = true };
  lv_display_t display = { .user_data = &port };
  lv_area_t area = { 0, 0, 7, 7 };

  check_area(1, 1);
  check_area(17, 9);
  check_area(260, 35);
  fail_job = 1;
  lvgl_flush_cb(&display, &area, (uint8_t *)src);
  assert(port.pxp_errors == 1 && port.pxp_jobs == 0 && log_count == 1);
  lvgl_flush_cb(&display, &area, (uint8_t *)src);
  assert(port.pxp_errors == 1 && log_count == 1);
  puts("LVGL PXP flush tests passed");
  return 0;
}
