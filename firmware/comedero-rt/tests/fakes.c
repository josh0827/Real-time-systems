/**
 * @file    fakes.c
 * @brief   Implementacion de los dobles de BSP y DRV para las pruebas en el PC.
 * @ingroup PRUEBAS
 */
#include "fakes.h"
#include "drv_buzzer.h"
#include "drv_display7.h"
#include "drv_log.h"
#include "drv_oled.h"
#include "drv_rtc.h"
#include "drv_stepper.h"
#include "drv_store.h"
#include "drv_ultrasonic.h"
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t g_tick;
bool     g_btn[BSP_BTN_COUNT];

int32_t  g_step_moves[64];
uint32_t g_step_move_count;
int64_t  g_step_total;
bool     g_step_enabled;
bool     g_step_stuck;
uint32_t g_step_enable_events;
static bool     s_step_busy;
static uint32_t s_step_end;

uint16_t g_ultra_mm;
static uint32_t s_ultra_last;

static bool     s_rtc_ready, s_rtc_valid;
static uint32_t s_rtc_base_s;     /* segundos del dia en s_rtc_t0 */
static uint32_t s_rtc_t0;
static uint16_t s_rtc_day;
uint32_t g_rtc_set_calls;

bool     g_store_has_data;
uint32_t g_store_saves;
static uint8_t  s_store_mem[DRV_STORE_MAX_SIZE];
static uint32_t s_store_size;
static DRV_Store_Result_t s_store_result;

uint32_t g_buzzer_plays;
char     g_screen[1024];
char     g_log[4096];

void fake_log_clear(void) { g_log[0] = '\0'; }

void fake_reset(uint32_t start_tick, bool wipe_store)
{
    g_tick = start_tick;
    memset(g_btn, 0, sizeof g_btn);
    g_step_move_count = 0; g_step_total = 0; g_step_enabled = false; g_step_stuck = false;
    g_step_enable_events = 0; s_step_busy = false;
    g_ultra_mm = 0; s_ultra_last = start_tick;
    s_rtc_ready = false; s_rtc_valid = false; g_rtc_set_calls = 0;
    g_store_saves = 0; s_store_result = DRV_STORE_IDLE;
    if (wipe_store) { fake_store_wipe(); }
    g_buzzer_plays = 0;
    g_screen[0] = '\0';
    fake_log_clear();
}

void fake_tick_1ms(void)
{
    g_tick++;
    if (s_step_busy && !g_step_stuck && ((int32_t)(g_tick - s_step_end) >= 0))
    {
        s_step_busy = false;
    }
}

/* ---------------- BSP ---------------- */
void     BSP_Init(void) {}
uint32_t BSP_GetTick(void) { return g_tick; }
void     BSP_Led_Set(BSP_Led_t led, bool on) { (void)led; (void)on; }
void     BSP_Buzzer_Set(bool on) { (void)on; }
bool     BSP_Button_IsPressed(BSP_Button_t b) { return g_btn[b]; }
void     BSP_Instr_High(void) {}
void     BSP_Instr_Low(void) {}

/* ---------------- Motor ---------------- */
void DRV_Stepper_Init(void) {}
void DRV_Stepper_SetProfile(uint32_t a, uint32_t b, uint32_t c) { (void)a; (void)b; (void)c; }
void DRV_Stepper_Enable(bool on)
{
    if (on != g_step_enabled) { g_step_enable_events++; }
    g_step_enabled = on;
}
bool DRV_Stepper_Move(int32_t steps)
{
    if (s_step_busy) { return false; }
    if (g_step_move_count < 64) { g_step_moves[g_step_move_count] = steps; }
    g_step_move_count++;
    g_step_total += steps;
    s_step_busy = true;
    s_step_end  = g_tick + (uint32_t)(labs(steps) * 1000L / 1600L) + 1u;   /* a velocidad de crucero */
    return true;
}
bool     DRV_Stepper_IsBusy(void) { return s_step_busy; }
void     DRV_Stepper_Stop(void) { s_step_busy = false; }
uint32_t DRV_Stepper_StepsDone(void) { return 0; }

/* ---------------- Ultrasonido ---------------- */
void DRV_Ultra_Init(void) {}
DRV_Ultra_Status_t DRV_Ultra_GetSample(uint16_t *mm)
{
    if ((uint32_t)(g_tick - s_ultra_last) < DRV_ULTRA_PERIOD_MS) { return DRV_ULTRA_NONE; }
    s_ultra_last = g_tick;
    if (g_ultra_mm == 0u) { return DRV_ULTRA_NO_ECHO; }
    *mm = g_ultra_mm;
    return DRV_ULTRA_OK;
}
uint16_t DRV_Ultra_UsToMm(uint32_t us) { return (uint16_t)(us * 343u / 2000u); }

/* ---------------- RTC ---------------- */
void fake_rtc_set(bool ready, bool valid, uint8_t h, uint8_t m, uint8_t s)
{
    s_rtc_ready  = ready;
    s_rtc_valid  = valid;
    s_rtc_base_s = (uint32_t)h * 3600u + (uint32_t)m * 60u + s;
    s_rtc_t0     = g_tick;
    s_rtc_day    = 100u;
}
void DRV_RTC_Init(void) {}
void DRV_RTC_Update(uint32_t now) { (void)now; }
bool DRV_RTC_IsReady(void) { return s_rtc_ready; }
bool DRV_RTC_IsTimeValid(void) { return s_rtc_valid; }
bool DRV_RTC_IsPrecise(void) { return true; }
bool DRV_RTC_Get(DRV_RTC_Time_t *t)
{
    uint32_t total;

    if (!s_rtc_ready) { return false; }
    total = s_rtc_base_s + (g_tick - s_rtc_t0) / 1000u;
    t->day_key = (uint16_t)(s_rtc_day + total / 86400u);
    total %= 86400u;
    t->hour   = (uint8_t)(total / 3600u);
    t->minute = (uint8_t)((total / 60u) % 60u);
    t->second = (uint8_t)(total % 60u);
    return true;
}
bool DRV_RTC_SetTime(uint8_t h, uint8_t m)
{
    DRV_RTC_Time_t now;

    if (!s_rtc_ready) { return false; }
    (void)DRV_RTC_Get(&now);
    g_rtc_set_calls++;
    s_rtc_day    = now.day_key;
    s_rtc_base_s = (uint32_t)h * 3600u + (uint32_t)m * 60u;
    s_rtc_t0     = g_tick;
    s_rtc_valid  = true;
    return true;
}

/* ---------------- Flash ---------------- */
void fake_store_wipe(void) { g_store_has_data = false; s_store_size = 0; }
void DRV_Store_Init(void) {}
bool DRV_Store_Load(void *dst, uint32_t size)
{
    if (!g_store_has_data || (size != s_store_size)) { return false; }
    memcpy(dst, s_store_mem, size);
    return true;
}
bool DRV_Store_Save(const void *src, uint32_t size)
{
    if (size > DRV_STORE_MAX_SIZE) { return false; }
    memcpy(s_store_mem, src, size);
    s_store_size     = size;
    g_store_has_data = true;
    g_store_saves++;
    s_store_result   = DRV_STORE_OK;      /* la flash real tarda ~25 ms; aqui es inmediata */
    return true;
}
void DRV_Store_Update(uint32_t now) { (void)now; }
DRV_Store_Result_t DRV_Store_Result(void) { return s_store_result; }
uint32_t DRV_Store_Crc32(const void *d, uint32_t n) { (void)d; (void)n; return 0; }

/* ---------------- Zumbador y 7 segmentos ---------------- */
void DRV_Buzzer_Init(void) {}
void DRV_Buzzer_Play(const uint16_t *p, uint32_t now) { (void)p; (void)now; g_buzzer_plays++; }
void DRV_Buzzer_Stop(void) {}
void DRV_Buzzer_Update(uint32_t now) { (void)now; }
bool DRV_Buzzer_IsPlaying(void) { return false; }
void    DRV_Disp7_Init(void) {}
void    DRV_Disp7_Set(const uint8_t seg[DRV_DISP7_DIGITS]) { (void)seg; }
uint8_t DRV_Disp7_Digit(uint8_t v) { return v; }
void    DRV_Disp7_Update(uint32_t now) { (void)now; }

/* ---------------- Registro ---------------- */
void DRV_Log_Init(uint32_t baud) { (void)baud; }
void DRV_Log_Printf(const char *fmt, ...)
{
    size_t  len = strlen(g_log);
    va_list a;

    va_start(a, fmt);
    (void)vsnprintf(g_log + len, sizeof g_log - len, fmt, a);   /* las pruebas buscan en g_log */
    va_end(a);
    if (getenv("VERBOSE") != NULL)
    {
        va_start(a, fmt);
        printf("      [log %u] ", g_tick);
        vprintf(fmt, a);
        va_end(a);
    }
}
void     DRV_Log_Update(void) {}
uint32_t DRV_Log_Dropped(void) { return 0; }
bool     DRV_Log_ReadLine(char *line, uint16_t size) { (void)line; (void)size; return false; }

/* ---------------- OLED: solo apunta el texto ---------------- */
void DRV_OLED_Init(void) {}
void DRV_OLED_Update(uint32_t now) { (void)now; }
bool DRV_OLED_IsOnline(void) { return true; }
void DRV_OLED_Clear(void) { g_screen[0] = '\0'; }
void DRV_OLED_Pixel(int16_t x, int16_t y, bool on) { (void)x; (void)y; (void)on; }
void DRV_OLED_FillRect(int16_t x, int16_t y, int16_t w, int16_t h, bool on) { (void)x; (void)y; (void)w; (void)h; (void)on; }
void DRV_OLED_Rect(int16_t x, int16_t y, int16_t w, int16_t h) { (void)x; (void)y; (void)w; (void)h; }
void DRV_OLED_InvertRect(int16_t x, int16_t y, int16_t w, int16_t h) { (void)x; (void)y; (void)w; (void)h; }
int16_t DRV_OLED_TextWidth(const char *s, uint8_t scale)
{
    int16_t n = (int16_t)strlen(s);
    return (n > 0) ? (int16_t)(n * 6 * scale - scale) : 0;
}
int16_t DRV_OLED_Text(int16_t x, int16_t y, const char *s, uint8_t scale)
{
    size_t len = strlen(g_screen);
    int16_t w = DRV_OLED_TextWidth(s, scale);

    /* Ningun texto puede salirse de los 128 x 64 */
    if ((x < 0) || (y < 0) || ((x + w) > 128) || ((y + 7 * scale) > 64))
    {
        printf("      TEXTO FUERA DE PANTALLA: \"%s\" x=%d y=%d ancho=%d\n", s, x, y, w);
        exit(2);
    }
    snprintf(g_screen + len, sizeof g_screen - len, "%s|", s);
    return w;
}
void DRV_OLED_Present(void) {}
