/**
 * @file    test_app.c
 * @brief   Pruebas de la capa APP (y del antirrebote) en el PC, con drivers simulados.
 * @ingroup PRUEBAS
 *
 * Cada prueba arranca el sistema como main(), con el mismo orden de Update,
 * y lo hace correr milisegundo a milisegundo.
 */
#include "fakes.h"
#include "app_config.h"
#include "app_cli.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "app_schedule.h"
#include "app_settings.h"
#include "app_status.h"
#include "app_ui.h"
#include "drv_buttons.h"
#include "drv_stepper.h"
#include <stdio.h>
#include <string.h>

static int s_fail_total, s_pass_total, s_fail_here;

#define CHECK(cond) do { if (!(cond)) { printf("      fallo: %s (linea %d)\n", #cond, __LINE__); s_fail_here++; } } while (0)

/* ---------------- Arranque y bucle como en main() ---------------- */

static void boot(uint32_t start_tick, bool wipe_store)
{
    fake_reset(start_tick, wipe_store);
    DRV_Buttons_Init();
    APP_Settings_Init();
    APP_Clock_Init();
    APP_Level_Init();
    APP_Feeder_Init();
    APP_Schedule_Init();
    APP_Status_Init();
    APP_UI_Init();
}

static void run_ms(uint32_t ms)
{
    while (ms-- > 0u)
    {
        uint32_t now;

        fake_tick_1ms();
        now = g_tick;
        DRV_Buttons_Update(now);
        APP_Clock_Update(now);
        APP_Level_Update(now);
        APP_Schedule_Update(now);
        APP_Feeder_Update(now);
        APP_UI_Update(now);
        APP_Status_Update(now);
        APP_Settings_Update(now);
    }
}

/* Pulsacion corta (100 ms) o larga (1 s) */
static void tap(BSP_Button_t b)   { g_btn[b] = true; run_ms(100); g_btn[b] = false; run_ms(60); }
static void hold(BSP_Button_t b)  { g_btn[b] = true; run_ms(1000); g_btn[b] = false; run_ms(60); }
static void taps(BSP_Button_t b, int n) { while (n-- > 0) { tap(b); } }

#define OK    CFG_KEY_OK_BUTTON
#define UP    CFG_KEY_UP_BUTTON
#define DOWN  CFG_KEY_DOWN_BUTTON

/* ---------------- Pruebas puras ---------------- */

static void t01_pocket_steps(void)
{
    uint32_t sum = 0;
    uint8_t p;

    for (p = 0; p < CFG_ROTOR_POCKETS; p++)
    {
        uint32_t s = APP_Feeder_StepsForPocket(p);
        CHECK((s == 533u) || (s == 534u));
        sum += s;
    }
    CHECK(sum == CFG_STEPS_PER_REV);                       /* 6 bolsillos = una vuelta exacta */
    CHECK(APP_Feeder_StepsForPocket(6) == APP_Feeder_StepsForPocket(0));
}

static void t02_ramp(void)
{
    const uint32_t N = 533;
    uint32_t i, prev = 0;

    CHECK(DRV_Stepper_RateFor(0, N, 400, 1600, 8) == 400);          /* arranca despacio */
    CHECK(DRV_Stepper_RateFor(N / 2, N, 400, 1600, 8) == 1600);     /* crucero */
    CHECK(DRV_Stepper_RateFor(N - 1, N, 400, 1600, 8) == 408);      /* frena al final */
    for (i = 0; i <= N / 2; i++)
    {
        uint32_t r = DRV_Stepper_RateFor(i, N, 400, 1600, 8);
        CHECK(r >= prev);
        CHECK(r == DRV_Stepper_RateFor(N - i, N, 400, 1600, 8));    /* simetrica */
        prev = r;
    }
    CHECK(DRV_Stepper_RateFor(5, 10, 400, 1600, 8) == 440);         /* movimiento corto: no llega a crucero */
}

static void t03_schedule_once_per_day(void)
{
    APP_ScheduleMem_t mem = {{0}};
    APP_Meal_t meals[CFG_MEAL_COUNT] = {{0}};
    uint8_t portions = 0;

    meals[0] = (APP_Meal_t){ 1, 7, 0, 4 };
    CHECK(APP_Schedule_Due(&mem, meals, 10, 7 * 60, &portions) == 0x01);
    CHECK(portions == 4);
    CHECK(APP_Schedule_Due(&mem, meals, 10, 7 * 60, &portions) == 0x00);  /* mismo minuto: nada */
    CHECK(APP_Schedule_Due(&mem, meals, 10, 7 * 60 + 1, &portions) == 0x00);
    CHECK(APP_Schedule_Due(&mem, meals, 11, 7 * 60, &portions) == 0x01);  /* dia siguiente */
}

static void t04_schedule_disabled_and_sum(void)
{
    APP_ScheduleMem_t mem = {{0}};
    APP_Meal_t meals[CFG_MEAL_COUNT] = {{0}};
    uint8_t portions = 0;

    meals[0] = (APP_Meal_t){ 0, 8, 0, 3 };
    meals[1] = (APP_Meal_t){ 1, 9, 30, 2 };
    meals[2] = (APP_Meal_t){ 1, 9, 30, 5 };
    CHECK(APP_Schedule_Due(&mem, meals, 1, 8 * 60, &portions) == 0x00);    /* apagada */
    CHECK(APP_Schedule_Due(&mem, meals, 1, 9 * 60 + 30, &portions) == 0x06);
    CHECK(portions == 7);                                                  /* 2 + 5 */
}

static void t05_schedule_next(void)
{
    APP_Meal_t meals[CFG_MEAL_COUNT] = {{0}};
    uint8_t idx = 99;

    CHECK(!APP_Schedule_Next(meals, 0, &idx));                             /* ninguna activa */
    meals[1] = (APP_Meal_t){ 1, 7, 0, 4 };
    meals[3] = (APP_Meal_t){ 1, 19, 0, 4 };
    CHECK(APP_Schedule_Next(meals, 6 * 60, &idx) && (idx == 1));
    CHECK(APP_Schedule_Next(meals, 7 * 60, &idx) && (idx == 3));           /* la de este minuto ya paso */
    CHECK(APP_Schedule_Next(meals, 20 * 60, &idx) && (idx == 1));          /* da la vuelta */
}

static void t06_level_median(void)
{
    uint16_t v[5] = { 50, 52, 300, 49, 51 };
    CHECK(APP_Level_Median(v, 5) == 51);
    CHECK(APP_Level_Median(v, 1) == 50);
    CHECK(APP_Level_Median(v, 0) == 0);
}

static void t07_level_percent(void)
{
    CHECK(APP_Level_ToPercent(20, 20, 90) == 100);
    CHECK(APP_Level_ToPercent(90, 20, 90) == 0);
    CHECK(APP_Level_ToPercent(55, 20, 90) == 50);
    CHECK(APP_Level_ToPercent(10, 20, 90) == 100);
    CHECK(APP_Level_ToPercent(120, 20, 90) == 0);
    CHECK(APP_Level_ToPercent(50, 90, 20) == 0);                           /* calibracion al reves */
}

static void t08_level_low_hysteresis(void)
{
    boot(0, true);
    /* Calibracion de fabrica 20..90 mm: 75 mm = 21 %, 76 = 20 %, 70 = 29 %, 69 = 30 % */
    g_ultra_mm = 75; run_ms(400);
    CHECK(APP_Level_IsValid() && !APP_Level_IsLow() && (APP_Level_Percent() == 21));
    g_ultra_mm = 76; run_ms(400);
    CHECK(APP_Level_IsLow());                                              /* 20 %: entra */
    g_ultra_mm = 70; run_ms(400);
    CHECK(APP_Level_IsLow());                                              /* 29 %: sigue baja */
    g_ultra_mm = 69; run_ms(400);
    CHECK(!APP_Level_IsLow());                                             /* 30 %: sale */
}

static void t09_level_stale_and_no_echo(void)
{
    boot(0, true);
    g_ultra_mm = 50; run_ms(500);
    CHECK(APP_Level_IsValid() && (APP_Level_Mm() == 50));
    g_ultra_mm = 0; run_ms(1000);                                          /* sin eco */
    CHECK(APP_Level_IsValid() && (APP_Level_Mm() == 50));                  /* aun dentro de 1,5 s */
    run_ms(600);
    CHECK(!APP_Level_IsValid());
    g_ultra_mm = 5; run_ms(500);                                           /* fuera de rango */
    CHECK(!APP_Level_IsValid());
}

/* ---------------- Dosificador ---------------- */

static void t10_feeder_three_portions(void)
{
    boot(0, true);
    CHECK(APP_Feeder_Request(3));
    run_ms(5000);
    CHECK(g_step_move_count == 3);
    CHECK((g_step_moves[0] == CFG_ROTOR_FORWARD_SIGN * 533) &&             /* el signo sigue a app_config.h */
          (g_step_moves[1] == CFG_ROTOR_FORWARD_SIGN * 533) &&
          (g_step_moves[2] == CFG_ROTOR_FORWARD_SIGN * 534));
    CHECK(APP_Feeder_Served() == 3);
    CHECK(!APP_Feeder_IsBusy());
    CHECK(!g_step_enabled && (g_step_enable_events == 2));                 /* se encendio y se apago */
    CHECK(APP_Feeder_Request(3));
    run_ms(5000);
    CHECK(g_step_total == CFG_ROTOR_FORWARD_SIGN * 3200);                  /* 6 bolsillos = 1 vuelta */
}

static void t11_feeder_queue(void)
{
    boot(0, true);
    CHECK(APP_Feeder_Request(2));
    run_ms(900);                                                           /* ya moviendo */
    CHECK(APP_Feeder_Request(2));                                          /* se suma */
    CHECK(!APP_Feeder_Request(CFG_PENDING_MAX));                           /* desbordaria */
    CHECK(!APP_Feeder_Request(0));
    run_ms(8000);
    CHECK(APP_Feeder_Served() == 4);
}

static void t12_feeder_stuck_motor(void)
{
    boot(0, true);
    g_step_stuck = true;
    CHECK(APP_Feeder_Request(3));
    run_ms(CFG_FEED_CALL_MS + CFG_MOVE_TIMEOUT_MS + 200);
    CHECK(APP_Feeder_Faults() == 1);
    CHECK(!APP_Feeder_IsBusy());
    CHECK(!g_step_enabled);                                                /* no se queda con corriente */
}

static void t13_tick_overflow(void)
{
    boot(0xFFFFF000u, true);                                               /* 4 s antes del desborde */
    CHECK(APP_Feeder_Request(6));
    run_ms(10000);
    CHECK(APP_Feeder_Served() == 6);
    CHECK(g_step_total == CFG_ROTOR_FORWARD_SIGN * 3200);
}

/* ---------------- Horarios con el sistema completo ---------------- */

static void t14_scheduled_meal(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 6, 59, 58);                                   /* comida 1: 07:00 x4 */
    run_ms(3000);
    run_ms(6000);
    CHECK(APP_Feeder_Served() == 4);
    run_ms(50000);                                                         /* resto del minuto 07:00 */
    CHECK(APP_Feeder_Served() == 4);                                       /* no repite */
}

static void t15_no_schedule_without_clock(void)
{
    boot(0, true);
    fake_rtc_set(true, false, 6, 59, 58);                                  /* RTC cuenta, hora sin ajustar */
    run_ms(10000);
    CHECK(APP_Feeder_Served() == 0);
}

static void t16_warm_reset_no_double_meal(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 7, 0, 10);                                    /* reset en caliente a las 07:00:10 */
    run_ms(8000);
    CHECK(APP_Feeder_Served() == 0);
}

static void t17_user_sets_clock_at_meal_time(void)
{
    boot(0, true);
    fake_rtc_set(true, false, 0, 0, 0);
    run_ms(500);
    tap(OK);                                                               /* sin hora: va directo a ajustarla */
    CHECK(APP_UI_Screen() == UI_CLOCK_EDIT);
    taps(DOWN, 5);                                                         /* 12 -> 07 */
    tap(OK);
    tap(OK);                                                               /* minuto 00, guarda */
    CHECK(g_rtc_set_calls == 1);
    run_ms(300);
    CHECK(APP_Clock_Now()->valid && (APP_Clock_Now()->hour == 7));
    run_ms(8000);
    CHECK(APP_Feeder_Served() == 4);                                       /* la de las 07:00 si se sirve */
}

/* ---------------- Interfaz ---------------- */

static void t18_ui_edit_meal(void)
{
    const APP_Meal_t *m;

    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);
    run_ms(300);
    tap(OK);                    CHECK(APP_UI_Screen() == UI_MENU);
    tap(OK);                    CHECK(APP_UI_Screen() == UI_MEALS);
    tap(OK);                    CHECK(APP_UI_Screen() == UI_MEAL_EDIT);
    CHECK(strstr(g_screen, "COMIDA 1") != NULL);
    tap(UP);                                                               /* 07 -> 08 */
    tap(OK);
    g_btn[UP] = true; run_ms(2140); g_btn[UP] = false; run_ms(60);       /* mantener: PRESS + 14 REPEAT = 15 */
    tap(OK);
    tap(DOWN);                                                             /* 4 -> 3 porciones */
    tap(OK);
    CHECK(strstr(g_screen, "OK guarda") != NULL);
    tap(OK);
    CHECK(APP_UI_Screen() == UI_MESSAGE);
    m = &APP_Settings_Get()->meals[0];
    CHECK((m->hour == 8) && (m->minute == 15) && (m->portions == 3) && (m->enabled == 1));
    CHECK(g_store_saves == 0);                                             /* aun dentro de la espera */
    run_ms(CFG_SETTINGS_SAVE_DELAY_MS + 50);
    CHECK(g_store_saves == 1);
    CHECK(APP_UI_Screen() == UI_MEALS);                                    /* el aviso ya caduco */
}

static void t19_ui_idle_timeout_discards(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);
    run_ms(300);
    tap(OK); tap(OK); tap(OK);                                             /* editar comida 1 */
    taps(UP, 3);
    run_ms(CFG_UI_IDLE_TIMEOUT_MS + 100);
    CHECK(APP_UI_Screen() == UI_HOME);
    CHECK(APP_Settings_Get()->meals[0].hour == 7);                         /* sin cambios */
    CHECK(g_store_saves == 0);
}

static void t20_ui_back_discards(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);
    run_ms(300);
    tap(OK); tap(OK); tap(OK);
    taps(UP, 2);
    hold(OK);                                                              /* atras */
    CHECK(APP_UI_Screen() == UI_MEALS);
    CHECK(APP_Settings_Get()->meals[0].hour == 7);
}

static void t21_ui_feed_now_and_cancel(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);
    run_ms(300);
    tap(OK);                                                               /* menu */
    tap(DOWN);                                                             /* Dar comida ahora */
    tap(OK);                    CHECK(APP_UI_Screen() == UI_FEED_NOW);
    taps(UP, 6);                                                           /* 2 -> 8 */
    tap(OK);
    CHECK(APP_Feeder_Pending() == 8);
    run_ms(2000);                                                          /* aviso y primer bolsillo */
    hold(OK);                                                              /* en HOME: cancelar */
    run_ms(3000);
    CHECK(!APP_Feeder_IsBusy());
    CHECK((APP_Feeder_Served() >= 1) && (APP_Feeder_Served() < 8));
    CHECK((g_step_total % 533) <= 2);                                      /* termino bolsillos enteros */
}

static void t22_ui_calibration(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);
    g_ultra_mm = 95;
    run_ms(500);
    tap(OK); taps(DOWN, 3); tap(OK);                                       /* Calibrar tolva */
    CHECK(APP_UI_Screen() == UI_CAL_EMPTY);
    CHECK(strstr(g_screen, "95 mm") != NULL);
    tap(OK);                    CHECK(APP_UI_Screen() == UI_CAL_FULL);
    g_ultra_mm = 25; run_ms(500);
    tap(OK);
    CHECK((APP_Settings_Get()->level_full_mm == 25) && (APP_Settings_Get()->level_empty_mm == 95));

    run_ms(CFG_UI_MESSAGE_MS + 100);                                       /* calibracion imposible */
    CHECK(APP_UI_Screen() == UI_MENU);
    g_ultra_mm = 90; run_ms(500);
    tap(OK);                                                               /* el cursor sigue en "Calibrar" */
    tap(OK);
    g_ultra_mm = 80; run_ms(500);
    tap(OK);
    CHECK(strstr(g_screen, "Calibracion no valida") != NULL);
    CHECK(APP_Settings_Get()->level_full_mm == 25);
}

static void t23_settings_validation(void)
{
    APP_Settings_t s;

    APP_Settings_Defaults(&s);
    CHECK(APP_Settings_IsValid(&s));
    s.meals[2].hour = 25;
    CHECK(!APP_Settings_IsValid(&s));
    APP_Settings_Defaults(&s);
    s.version = 99;
    CHECK(!APP_Settings_IsValid(&s));
    APP_Settings_Defaults(&s);
    s.meals[0].portions = 0;
    CHECK(!APP_Settings_IsValid(&s));
}

static void t24_settings_persist_across_reset(void)
{
    APP_Meal_t m = { 1, 6, 45, 5 };

    boot(0, true);
    CHECK(!APP_Settings_LoadedFromFlash());
    CHECK(APP_Settings_SetMeal(2, &m, g_tick));
    run_ms(CFG_SETTINGS_SAVE_DELAY_MS + 50);
    boot(0, false);                                                        /* reset sin borrar la flash */
    CHECK(APP_Settings_LoadedFromFlash());
    CHECK((APP_Settings_Get()->meals[2].hour == 6) && (APP_Settings_Get()->meals[2].minute == 45));
}

static void t25_buttons(void)
{
    DRV_BtnEvent_t e;
    int i, presses = 0, repeats = 0, longs = 0;

    boot(0, true);
    DRV_Buttons_SetMode(BSP_BTN_S1, DRV_BTN_MODE_TAP_LONG);
    DRV_Buttons_SetMode(BSP_BTN_S3, DRV_BTN_MODE_REPEAT);

    for (i = 0; i < 10; i++)                                               /* rebote: 10 ms si, 10 ms no */
    {
        g_btn[BSP_BTN_S1] = true;  for (int k = 0; k < 10; k++) { fake_tick_1ms(); DRV_Buttons_Update(g_tick); }
        g_btn[BSP_BTN_S1] = false; for (int k = 0; k < 10; k++) { fake_tick_1ms(); DRV_Buttons_Update(g_tick); }
    }
    CHECK(!DRV_Buttons_GetEvent(&e));

    g_btn[BSP_BTN_S1] = true;                                              /* largo: solo LONG */
    for (i = 0; i < 1200; i++) { fake_tick_1ms(); DRV_Buttons_Update(g_tick); }
    g_btn[BSP_BTN_S1] = false;
    for (i = 0; i < 100; i++) { fake_tick_1ms(); DRV_Buttons_Update(g_tick); }
    while (DRV_Buttons_GetEvent(&e))
    {
        if (e.type == DRV_BTN_EVT_LONG) { longs++; }
        if (e.type == DRV_BTN_EVT_PRESS) { presses++; }
    }
    CHECK((longs == 1) && (presses == 0));

    g_btn[BSP_BTN_S3] = true;                                              /* repeticion: 1 + 4 */
    for (i = 0; i < 1000; i++) { fake_tick_1ms(); DRV_Buttons_Update(g_tick); }
    g_btn[BSP_BTN_S3] = false;
    for (i = 0; i < 100; i++) { fake_tick_1ms(); DRV_Buttons_Update(g_tick); }
    presses = 0;
    while (DRV_Buttons_GetEvent(&e))
    {
        if (e.type == DRV_BTN_EVT_PRESS) { presses++; }
        if (e.type == DRV_BTN_EVT_REPEAT) { repeats++; }
    }
    CHECK((presses == 1) && (repeats >= 3) && (repeats <= 5));
}

static void t26_sound_toggle(void)
{
    uint32_t before;

    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);
    run_ms(300);
    tap(OK); taps(DOWN, 4); tap(OK);                                       /* Sonido: si -> no */
    CHECK(APP_Settings_Get()->sound_on == 0);
    before = g_buzzer_plays;
    taps(UP, 3);
    CHECK(g_buzzer_plays == before);                                       /* teclas mudas */
}

static void t27_every_screen_fits(void)
{
    /* La OLED simulada aborta si un texto se sale de 128 x 64: se recorren todas
       las pantallas con los valores mas anchos. */
    APP_Meal_t wide = { 1, 23, 59, CFG_PORTIONS_MAX };
    uint8_t i;

    boot(0, true);
    for (i = 0; i < CFG_MEAL_COUNT; i++) { (void)APP_Settings_SetMeal(i, &wide, g_tick); }
    fake_rtc_set(true, true, 23, 50, 0);
    g_ultra_mm = 20;
    run_ms(500);
    CHECK(strstr(g_screen, "Prox 23:59 x20 (100g)") != NULL);
    CHECK(strstr(g_screen, "100%") != NULL);
    tap(OK);                     CHECK(APP_UI_Screen() == UI_MENU);
    tap(OK);                     CHECK(APP_UI_Screen() == UI_MEALS);
    taps(DOWN, 6);               CHECK(strstr(g_screen, "Volver") != NULL);   /* la lista se desplaza */
    tap(UP); tap(OK);            CHECK(strstr(g_screen, "COMIDA 6") != NULL);
    taps(OK, 3);                 CHECK(strstr(g_screen, "Porciones: 20 (100g)") != NULL);
    tap(OK);                     CHECK(APP_UI_Screen() == UI_MESSAGE);
    run_ms(CFG_UI_MESSAGE_MS + 100);
    CHECK(APP_UI_Screen() == UI_MEALS);
    hold(OK);                    CHECK(APP_UI_Screen() == UI_MENU);
    tap(DOWN); tap(OK);          CHECK(APP_UI_Screen() == UI_FEED_NOW);
    taps(UP, 30);                CHECK(strstr(g_screen, "x20") != NULL);
    tap(OK);
    run_ms(CFG_UI_MESSAGE_MS + 100);
    CHECK(APP_UI_Screen() == UI_HOME);
    CHECK(strstr(g_screen, "Sirviendo, faltan") != NULL);
    hold(OK);                                                              /* cancelar */
    run_ms(CFG_UI_MESSAGE_MS + 2000);
    CHECK(!APP_Feeder_IsBusy());
    tap(OK); taps(DOWN, 2); tap(OK);
    CHECK(APP_UI_Screen() == UI_CLOCK_EDIT);
    tap(OK); tap(OK);            CHECK(APP_UI_Screen() == UI_MESSAGE);
    run_ms(CFG_UI_MESSAGE_MS + 100);
    tap(OK); taps(DOWN, 3); tap(OK);
    CHECK(APP_UI_Screen() == UI_CAL_EMPTY);
    tap(OK);                     CHECK(APP_UI_Screen() == UI_CAL_FULL);
    hold(OK);                    CHECK(APP_UI_Screen() == UI_MENU);
    hold(OK);                    CHECK(APP_UI_Screen() == UI_HOME);
    g_ultra_mm = 0; run_ms(2000);
    CHECK(strstr(g_screen, "sin lectura") != NULL);
}

static void t28_meals_overflow_queue(void)
{
    /* Seis comidas de 20 porciones en el mismo minuto no caben (maximo 40):
       se sirve lo que cabe en lugar de perderlas todas. */
    APP_Meal_t big = { 1, 8, 0, CFG_PORTIONS_MAX };
    uint8_t i;

    boot(0, true);
    for (i = 0; i < CFG_MEAL_COUNT; i++) { (void)APP_Settings_SetMeal(i, &big, g_tick); }
    fake_rtc_set(true, true, 7, 59, 59);
    run_ms(1500);
    CHECK(APP_Feeder_Pending() + APP_Feeder_Served() == CFG_PENDING_MAX);
}

/* ---------------- Consola ---------------- */

static void t29_cli_serve_and_move(void)
{
    boot(0, true);
    APP_Cli_Execute("servir 2");
    run_ms(3000);
    CHECK(APP_Feeder_Served() == 2);
    CHECK(strstr(g_log, "servir: 2 porciones pedidas") != NULL);

    APP_Cli_Execute("mover 1600");                                         /* media vuelta adelante */
    run_ms(2000);
    CHECK(g_step_move_count == 3);
    CHECK(g_step_moves[2] == CFG_ROTOR_FORWARD_SIGN * 1600);                /* adelante = sentido de servir */
    CHECK(!g_step_enabled);

    APP_Cli_Execute("  mover   -533  ");                                   /* un bolsillo atras, con espacios */
    run_ms(1500);
    CHECK(g_step_moves[3] == -CFG_ROTOR_FORWARD_SIGN * 533);
    CHECK(APP_Feeder_Served() == 2);                                       /* mover no cuenta porciones */
    CHECK(!APP_Feeder_IsBusy() && !g_step_enabled);
    CHECK(strstr(g_log, "mover: listo") != NULL);
}

static void t30_cli_rejects_bad_orders(void)
{
    static const char *const bad[] =
    {
        "mover", "mover 0", "mover 32001", "mover -32001", "mover 12abc", "mover abc",
        "servir", "servir 0", "servir 41", "servir -3", "bailar", "moverr 10", "estadisticasssss"
    };
    size_t i;

    boot(0, true);
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++)
    {
        APP_Cli_Execute(bad[i]);
        run_ms(50);
    }
    run_ms(2000);
    CHECK(g_step_move_count == 0);                                         /* nada mal escrito mueve el motor */
    CHECK(!APP_Feeder_IsBusy() && !g_step_enabled);
    CHECK(strstr(g_log, "uso: mover") != NULL);
    CHECK(strstr(g_log, "uso: servir") != NULL);
    CHECK(strstr(g_log, "no conozco 'bailar'") != NULL);
    CHECK(strstr(g_log, "demasiado larga") != NULL);

    fake_log_clear();
    APP_Cli_Execute("");
    APP_Cli_Execute("   ");
    CHECK(g_log[0] == '\0');                                               /* lineas vacias: ni respuesta */
    APP_Cli_Execute("ayuda");
    CHECK(strstr(g_log, "mover <pasos>") != NULL);
    APP_Cli_Execute("estado");
    CHECK(strstr(g_log, "dosificador: quieto") != NULL);
}

static void t31_cli_move_vs_feeding_and_stop(void)
{
    boot(0, true);
    CHECK(APP_Feeder_Request(3));
    run_ms(900);                                                           /* sirviendo */
    APP_Cli_Execute("mover 100");
    CHECK(strstr(g_log, "ocupado") != NULL);                               /* no se mete en la tanda */
    run_ms(3000);
    CHECK(APP_Feeder_Served() == 3);
    CHECK(g_step_move_count == 3);

    APP_Cli_Execute("mover 32000");                                        /* 10 vueltas */
    run_ms(500);
    CHECK(APP_Feeder_IsJogging() && g_step_enabled);
    APP_Cli_Execute("parar");
    run_ms(20);
    CHECK(!APP_Feeder_IsBusy() && !g_step_enabled && !DRV_Stepper_IsBusy());   /* parado en seco y sin corriente */
    CHECK(strstr(g_log, "mover: parado") != NULL);

    g_step_stuck = true;                                                   /* el motor no termina nunca */
    APP_Cli_Execute("mover 400");
    run_ms(400u * 1000u / CFG_STEP_START_SPS + CFG_MOVE_TIMEOUT_MS + 100u);
    CHECK(APP_Feeder_Faults() == 1);
    CHECK(!APP_Feeder_IsBusy() && !g_step_enabled);
}

static void t32_cli_screen_and_serve_after_move(void)
{
    boot(0, true);
    fake_rtc_set(true, true, 10, 0, 0);                                    /* sin comidas activas a esta hora */
    run_ms(500);
    APP_Cli_Execute("mover 3200");
    run_ms(300);
    CHECK(strstr(g_screen, "Motor por consola") != NULL);                  /* y cabe en la pantalla */
    APP_Cli_Execute("servir 1");                                           /* espera a que acabe de mover */
    run_ms(5000);
    CHECK(g_step_move_count == 2);
    CHECK(g_step_moves[1] == CFG_ROTOR_FORWARD_SIGN * 533);
    CHECK(APP_Feeder_Served() == 1);
    CHECK(!APP_Feeder_IsBusy() && !g_step_enabled);
}

/* ---------------- Runner ---------------- */

typedef struct { const char *id; const char *name; void (*fn)(void); } Test_t;

static const Test_t tests[] =
{
    { "T01", "bolsillos: 533/534 y una vuelta exacta",          t01_pocket_steps },
    { "T02", "rampa del motor simetrica y acotada",             t02_ramp },
    { "T03", "una comida se sirve una vez por dia",             t03_schedule_once_per_day },
    { "T04", "comida apagada no sale; coincidentes se suman",   t04_schedule_disabled_and_sum },
    { "T05", "proxima comida y vuelta de medianoche",           t05_schedule_next },
    { "T06", "mediana descarta un eco suelto",                  t06_level_median },
    { "T07", "distancia a porcentaje con recorte",              t07_level_percent },
    { "T08", "tolva baja con histeresis",                       t08_level_low_hysteresis },
    { "T09", "sin eco o fuera de rango: lectura caducada",      t09_level_stale_and_no_echo },
    { "T10", "3 porciones = 3 bolsillos, driver apagado",       t10_feeder_three_portions },
    { "T11", "cola de porciones y limite",                      t11_feeder_queue },
    { "T12", "motor trabado: fallo y driver apagado",           t12_feeder_stuck_motor },
    { "T13", "desborde del tick a mitad de servicio",           t13_tick_overflow },
    { "T14", "comida programada con el sistema completo",       t14_scheduled_meal },
    { "T15", "sin hora ajustada no se sirve",                   t15_no_schedule_without_clock },
    { "T16", "reset en caliente no repite la comida",           t16_warm_reset_no_double_meal },
    { "T17", "ajustar la hora justo a la de una comida",        t17_user_sets_clock_at_meal_time },
    { "T18", "editar una comida desde los botones",             t18_ui_edit_meal },
    { "T19", "inactividad vuelve al inicio sin guardar",        t19_ui_idle_timeout_discards },
    { "T20", "atras descarta la edicion",                       t20_ui_back_discards },
    { "T21", "dar comida ahora y cancelar",                     t21_ui_feed_now_and_cancel },
    { "T22", "calibrar la tolva y rechazar una imposible",      t22_ui_calibration },
    { "T23", "ajustes corruptos se rechazan",                   t23_settings_validation },
    { "T24", "los ajustes sobreviven al reset",                 t24_settings_persist_across_reset },
    { "T25", "antirrebote, pulsacion larga y repeticion",       t25_buttons },
    { "T26", "sonido apagado desde el menu",                    t26_sound_toggle },
    { "T27", "ningun texto se sale de la pantalla",             t27_every_screen_fits },
    { "T28", "comidas que no caben en la cola: se recortan",    t28_meals_overflow_queue },
    { "T29", "consola: servir y mover adelante y atras",        t29_cli_serve_and_move },
    { "T30", "consola: ordenes mal escritas no mueven nada",    t30_cli_rejects_bad_orders },
    { "T31", "consola: mover vs tanda, parar y tiempo limite",  t31_cli_move_vs_feeding_and_stop },
    { "T32", "consola: pantalla y servir tras mover",           t32_cli_screen_and_serve_after_move },
};

int main(void)
{
    size_t i;

    for (i = 0; i < sizeof tests / sizeof tests[0]; i++)
    {
        s_fail_here = 0;
        tests[i].fn();
        printf("%s  %-48s %s\n", tests[i].id, tests[i].name, (s_fail_here == 0) ? "PASA" : "FALLA");
        if (s_fail_here == 0) { s_pass_total++; } else { s_fail_total++; }
    }
    printf("\n%d de %d pruebas pasan\n", s_pass_total, s_pass_total + s_fail_total);
    return (s_fail_total == 0) ? 0 : 1;
}
