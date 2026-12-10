/**
 * @file    app_ui.c
 * @brief   FSM de la interfaz y dibujo de cada pantalla.
 * @ingroup APP_UI
 *
 * Cada vuelta: (1) se vacian los eventos de botones y cada tecla la atiende
 * la funcion de la pantalla actual, (2) se comprueban los tiempos (aviso que
 * caduca, inactividad) y (3) cada CFG_UI_REFRESH_MS, o tras una tecla, se
 * redibuja el framebuffer y se pide a la OLED que lo envie. Dibujar no
 * espera a la pantalla: DRV_OLED manda despues solo lo que cambio.
 */
#include "app_ui.h"
#include "app_config.h"
#include "app_settings.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "app_schedule.h"
#include "app_status.h"
#include "drv_buttons.h"
#include "drv_oled.h"
#include <stdio.h>

/* ---------------- Geometria de la pantalla (128 x 64) ---------------- */
#define UI_W            128
#define UI_TITLE_H      9         /* barra de titulo invertida */
#define UI_ROW_Y0       10        /* primera fila de una lista */
#define UI_ROW_H        9
#define UI_LIST_ROWS    6         /* filas 10, 19, 28, 37, 46, 55 */
#define UI_FOOTER_Y     56
#define UI_CHAR_W       6         /* 5 px + 1 de separacion, a escala 1 */

typedef enum
{
    KEY_NONE = 0,
    KEY_OK,
    KEY_BACK,
    KEY_UP,
    KEY_DOWN
} UiKey_t;

typedef enum
{
    MENU_MEALS = 0,
    MENU_FEED,
    MENU_CLOCK,
    MENU_CAL,
    MENU_SOUND,
    MENU_BACK,
    MENU_COUNT
} UiMenuItem_t;

static APP_UiScreen_t s_screen;
static uint8_t  s_cursor;          /* opcion marcada en MENU / HORARIOS */
static uint8_t  s_scroll;          /* primera fila visible de la lista */
static uint8_t  s_field;           /* campo en edicion */
static uint8_t  s_meal_idx;        /* comida en edicion */
static APP_Meal_t s_meal;          /* copia en edicion: no toca los ajustes hasta confirmar */
static uint8_t  s_hour, s_minute;  /* hora en edicion */
static uint8_t  s_portions;        /* "Dar comida ahora" */
static uint16_t s_cal_empty_mm;
static const char *s_msg;
static APP_UiScreen_t s_msg_next;
static uint32_t s_msg_t0;
static uint32_t s_last_key;
static uint32_t s_last_draw;
static bool     s_redraw;

static UiKey_t UI_MapEvent(const DRV_BtnEvent_t *e);
static void UI_Goto(APP_UiScreen_t next);
static void UI_Message(const char *text, APP_UiScreen_t next, APP_Sound_t sound, uint32_t now);
static void UI_HandleKey(UiKey_t key, uint32_t now);
static void UI_Draw(void);
static uint8_t UI_Wrap(uint8_t v, int8_t delta, uint8_t max);
static uint8_t UI_Clamp(uint8_t v, int8_t delta, uint8_t lo, uint8_t hi);

/* ================================================================== */

void APP_UI_Init(void)
{
    DRV_Buttons_SetMode(CFG_KEY_OK_BUTTON,   DRV_BTN_MODE_TAP_LONG);
    DRV_Buttons_SetMode(CFG_KEY_UP_BUTTON,   DRV_BTN_MODE_REPEAT);
    DRV_Buttons_SetMode(CFG_KEY_DOWN_BUTTON, DRV_BTN_MODE_REPEAT);
    s_screen   = UI_HOME;
    s_portions = 2u;
    s_redraw   = true;
}

void APP_UI_Update(uint32_t now)
{
    DRV_BtnEvent_t evt;

    /* 1) Teclas */
    while (DRV_Buttons_GetEvent(&evt))
    {
        UiKey_t key = UI_MapEvent(&evt);

        if (key == KEY_NONE)
        {
            continue;
        }
        s_last_key = now;
        s_redraw   = true;
        APP_Status_Sound(APP_SOUND_KEY);
        UI_HandleKey(key, now);
    }

    /* 2) Tiempos */
    if ((s_screen == UI_MESSAGE) && ((uint32_t)(now - s_msg_t0) >= CFG_UI_MESSAGE_MS))
    {
        UI_Goto(s_msg_next);
    }
    else if ((s_screen != UI_HOME) && (s_screen != UI_MESSAGE) &&
             ((uint32_t)(now - s_last_key) >= CFG_UI_IDLE_TIMEOUT_MS))
    {
        UI_Goto(UI_HOME);                                        /* inactividad: descarta la edicion */
    }

    /* 3) Dibujo */
    if (s_redraw || ((uint32_t)(now - s_last_draw) >= CFG_UI_REFRESH_MS))
    {
        s_last_draw = now;
        s_redraw    = false;
        UI_Draw();
        DRV_OLED_Present();
    }
}

APP_UiScreen_t APP_UI_Screen(void)
{
    return s_screen;
}

/* ================================================================== */
/*  Teclas                                                             */
/* ================================================================== */

static UiKey_t UI_MapEvent(const DRV_BtnEvent_t *e)
{
    if (e->button == CFG_KEY_OK_BUTTON)
    {
        return (e->type == DRV_BTN_EVT_LONG) ? KEY_BACK : KEY_OK;
    }
    if (e->button == CFG_KEY_UP_BUTTON)
    {
        return KEY_UP;                                           /* PRESS y REPEAT */
    }
    if (e->button == CFG_KEY_DOWN_BUTTON)
    {
        return KEY_DOWN;
    }
    return KEY_NONE;
}

/** @brief Reparte la tecla segun la pantalla actual. */
static void UI_HandleKey(UiKey_t key, uint32_t now)
{
    const APP_Settings_t *cfg = APP_Settings_Get();
    const APP_Time_t     *t   = APP_Clock_Now();
    int8_t step = (key == KEY_UP) ? 1 : ((key == KEY_DOWN) ? -1 : 0);

    switch (s_screen)
    {
        case UI_HOME:
            if (key == KEY_OK)
            {
                if (t->ready && !t->valid)
                {
                    s_hour = 12u; s_minute = 0u; s_field = 0u;   /* sin hora: directo a ajustarla */
                    UI_Goto(UI_CLOCK_EDIT);
                }
                else
                {
                    s_cursor = 0u;
                    UI_Goto(UI_MENU);
                }
            }
            else if ((key == KEY_BACK) && APP_Feeder_IsBusy())
            {
                APP_Feeder_Cancel();
                UI_Message("Servicio cancelado", UI_HOME, APP_SOUND_OK, now);
            }
            break;

        case UI_MENU:
            if (step != 0)
            {
                s_cursor = UI_Wrap(s_cursor, (int8_t)-step, MENU_COUNT - 1u);   /* subir = opcion anterior */
            }
            else if (key == KEY_BACK)
            {
                UI_Goto(UI_HOME);
            }
            else if (key == KEY_OK)
            {
                switch ((UiMenuItem_t)s_cursor)
                {
                    case MENU_MEALS:
                        s_cursor = 0u; s_scroll = 0u;
                        UI_Goto(UI_MEALS);
                        break;
                    case MENU_FEED:
                        UI_Goto(UI_FEED_NOW);
                        break;
                    case MENU_CLOCK:
                        s_hour   = t->valid ? t->hour : 12u;
                        s_minute = t->valid ? t->minute : 0u;
                        s_field  = 0u;
                        UI_Goto(UI_CLOCK_EDIT);
                        break;
                    case MENU_CAL:
                        UI_Goto(UI_CAL_EMPTY);
                        break;
                    case MENU_SOUND:
                        APP_Settings_SetSound(cfg->sound_on == 0u, now);
                        APP_Status_Sound(APP_SOUND_OK);
                        break;
                    case MENU_BACK:
                    default:
                        UI_Goto(UI_HOME);
                        break;
                }
            }
            break;

        case UI_MEALS:
            if (step != 0)
            {
                s_cursor = UI_Wrap(s_cursor, (int8_t)-step, CFG_MEAL_COUNT);    /* CFG_MEAL_COUNT = "Volver" */
            }
            else if (key == KEY_BACK)
            {
                s_cursor = MENU_MEALS;
                UI_Goto(UI_MENU);
            }
            else if (key == KEY_OK)
            {
                if (s_cursor >= CFG_MEAL_COUNT)
                {
                    s_cursor = MENU_MEALS;
                    UI_Goto(UI_MENU);
                }
                else
                {
                    s_meal_idx = s_cursor;
                    s_meal     = cfg->meals[s_cursor];
                    s_field    = 0u;
                    UI_Goto(UI_MEAL_EDIT);
                }
            }
            break;

        case UI_MEAL_EDIT:
            if (step != 0)
            {
                switch (s_field)
                {
                    case 0:  s_meal.hour     = UI_Wrap(s_meal.hour, step, 23u); break;
                    case 1:  s_meal.minute   = UI_Wrap(s_meal.minute, step, 59u); break;
                    case 2:  s_meal.portions = UI_Clamp(s_meal.portions, step, CFG_PORTIONS_MIN, CFG_PORTIONS_MAX); break;
                    default: s_meal.enabled  = (uint8_t)(s_meal.enabled == 0u); break;
                }
            }
            else if (key == KEY_BACK)
            {
                UI_Goto(UI_MEALS);                                   /* descarta */
            }
            else if (key == KEY_OK)
            {
                if (s_field < 3u)
                {
                    s_field++;
                }
                else if (APP_Settings_SetMeal(s_meal_idx, &s_meal, now))
                {
                    UI_Message("Comida guardada", UI_MEALS, APP_SOUND_OK, now);
                }
                else
                {
                    UI_Message("Valor no valido", UI_MEALS, APP_SOUND_ERROR, now);
                }
            }
            break;

        case UI_CLOCK_EDIT:
            if (step != 0)
            {
                if (s_field == 0u) { s_hour   = UI_Wrap(s_hour, step, 23u); }
                else               { s_minute = UI_Wrap(s_minute, step, 59u); }
            }
            else if (key == KEY_BACK)
            {
                UI_Goto(t->valid ? UI_MENU : UI_HOME);
            }
            else if (key == KEY_OK)
            {
                if (s_field == 0u)
                {
                    s_field = 1u;
                }
                else if (APP_Clock_Set(s_hour, s_minute))
                {
                    UI_Message("Hora ajustada", UI_HOME, APP_SOUND_OK, now);
                }
                else
                {
                    UI_Message("Reloj no listo", UI_HOME, APP_SOUND_ERROR, now);
                }
            }
            break;

        case UI_FEED_NOW:
            if (step != 0)
            {
                s_portions = UI_Clamp(s_portions, step, CFG_PORTIONS_MIN, CFG_PORTIONS_MAX);
            }
            else if (key == KEY_BACK)
            {
                UI_Goto(UI_MENU);
            }
            else if (key == KEY_OK)
            {
                if (APP_Feeder_Request(s_portions))
                {
                    UI_Message("Sirviendo...", UI_HOME, APP_SOUND_OK, now);
                }
                else
                {
                    UI_Message("Cola llena", UI_MENU, APP_SOUND_ERROR, now);
                }
            }
            break;

        case UI_CAL_EMPTY:
            if (key == KEY_BACK)
            {
                UI_Goto(UI_MENU);
            }
            else if (key == KEY_OK)
            {
                if (APP_Level_IsValid())
                {
                    s_cal_empty_mm = APP_Level_Mm();
                    UI_Goto(UI_CAL_FULL);
                }
                else
                {
                    UI_Message("Sensor sin lectura", UI_MENU, APP_SOUND_ERROR, now);
                }
            }
            break;

        case UI_CAL_FULL:
            if (key == KEY_BACK)
            {
                UI_Goto(UI_MENU);
            }
            else if (key == KEY_OK)
            {
                if (APP_Level_IsValid() && APP_Settings_SetLevelCal(APP_Level_Mm(), s_cal_empty_mm, now))
                {
                    UI_Message("Tolva calibrada", UI_MENU, APP_SOUND_OK, now);
                }
                else
                {
                    UI_Message("Calibracion no valida", UI_MENU, APP_SOUND_ERROR, now);
                }
            }
            break;

        case UI_MESSAGE:
        default:
            UI_Goto(s_msg_next);                                     /* cualquier tecla lo salta */
            break;
    }
}

static void UI_Goto(APP_UiScreen_t next)
{
    s_screen = next;
    s_redraw = true;
}

static void UI_Message(const char *text, APP_UiScreen_t next, APP_Sound_t sound, uint32_t now)
{
    s_msg      = text;
    s_msg_next = next;
    s_msg_t0   = now;
    APP_Status_Sound(sound);
    UI_Goto(UI_MESSAGE);
}

/** @brief Suma con vuelta: 0..max. */
static uint8_t UI_Wrap(uint8_t v, int8_t delta, uint8_t max)
{
    int16_t r = (int16_t)v + delta;

    if (r < 0)            { r = max; }
    if (r > (int16_t)max) { r = 0; }
    return (uint8_t)r;
}

/** @brief Suma sin vuelta: lo..hi. */
static uint8_t UI_Clamp(uint8_t v, int8_t delta, uint8_t lo, uint8_t hi)
{
    int16_t r = (int16_t)v + delta;

    if (r < (int16_t)lo) { r = lo; }
    if (r > (int16_t)hi) { r = hi; }
    return (uint8_t)r;
}

/* ================================================================== */
/*  Dibujo                                                             */
/* ================================================================== */

/** @brief Barra de titulo: texto y luego se invierte la franja. */
static void UI_Title(const char *text)
{
    (void)DRV_OLED_Text(2, 1, text, 1u);
    DRV_OLED_InvertRect(0, 0, UI_W, UI_TITLE_H);
}

static void UI_Center(int16_t y, const char *text, uint8_t scale)
{
    (void)DRV_OLED_Text((int16_t)((UI_W - DRV_OLED_TextWidth(text, scale)) / 2), y, text, scale);
}

static void UI_Footer(const char *text)
{
    UI_Center(UI_FOOTER_Y, text, 1u);
}

/** @brief Fila de lista; la marcada va invertida. */
static void UI_Row(uint8_t row, const char *text, bool selected)
{
    int16_t y = (int16_t)(UI_ROW_Y0 + row * UI_ROW_H);

    (void)DRV_OLED_Text(3, y, text, 1u);
    if (selected)
    {
        DRV_OLED_InvertRect(0, (int16_t)(y - 1), UI_W, UI_ROW_H);
    }
}

/** @brief Ajusta el desplazamiento para que el cursor quede a la vista. */
static void UI_KeepVisible(uint8_t cursor)
{
    if (cursor < s_scroll)
    {
        s_scroll = cursor;
    }
    else if (cursor >= (uint8_t)(s_scroll + UI_LIST_ROWS))
    {
        s_scroll = (uint8_t)(cursor - UI_LIST_ROWS + 1u);
    }
}

static void UI_DrawHome(void)
{
    const APP_Time_t     *t   = APP_Clock_Now();
    const APP_Settings_t *cfg = APP_Settings_Get();
    char buf[32];
    const char *status;
    bool alert = false;
    uint8_t idx;

    /* Nivel de la tolva */
    if (APP_Level_IsValid())
    {
        uint8_t pct = APP_Level_Percent();

        (void)DRV_OLED_Text(0, 0, "Tolva", 1u);
        DRV_OLED_Rect(34, 0, 64, 7);
        DRV_OLED_FillRect(35, 1, (int16_t)((pct * 62u) / 100u), 5, true);
        (void)snprintf(buf, sizeof buf, "%3u%%", pct);
        (void)DRV_OLED_Text(103, 0, buf, 1u);
    }
    else
    {
        (void)DRV_OLED_Text(0, 0, "Tolva: sin lectura", 1u);
    }

    /* Reloj grande; los dos puntos laten con los segundos */
    if (t->valid)
    {
        (void)snprintf(buf, sizeof buf, "%02u%c%02u", t->hour, ((t->second & 1u) == 0u) ? ':' : ' ', t->minute);
    }
    else
    {
        (void)snprintf(buf, sizeof buf, "--:--");
    }
    UI_Center(12, buf, 3u);

    /* Proxima comida */
    if (APP_Schedule_Next(cfg->meals, APP_Clock_MinuteOfDay(), &idx))
    {
        const APP_Meal_t *m = &cfg->meals[idx];
        (void)snprintf(buf, sizeof buf, "Prox %02u:%02u x%u (%ug)", m->hour, m->minute, m->portions,
                       (unsigned)(m->portions * CFG_GRAMS_PER_PORTION));
    }
    else
    {
        (void)snprintf(buf, sizeof buf, "Sin comidas activas");
    }
    UI_Center(40, buf, 1u);

    /* Linea de estado, de lo mas a lo menos urgente */
    if (!t->ready)
    {
        status = "Arrancando reloj...";
    }
    else if (!t->valid)
    {
        status = "AJUSTA LA HORA: OK";
        alert  = true;
    }
    else if (APP_Feeder_IsJogging())
    {
        status = "Motor por consola";
    }
    else if (APP_Feeder_IsBusy())
    {
        (void)snprintf(buf, sizeof buf, "Sirviendo, faltan %u", APP_Feeder_Pending());
        status = buf;
    }
    else if (APP_Level_IsLow())
    {
        status = "TOLVA BAJA: rellenar";
        alert  = true;
    }
    else if (!APP_Clock_IsPrecise())
    {
        status = "Reloj sin cristal";
    }
    else
    {
        status = "OK = menu";
    }
    UI_Center(55, status, 1u);
    if (alert)
    {
        DRV_OLED_InvertRect(0, 53, UI_W, 11);
    }
}

static void UI_DrawMenu(void)
{
    static const char *const labels[MENU_COUNT] =
    {
        "Horarios", "Dar comida ahora", "Ajustar hora", "Calibrar tolva", 0, "Volver"
    };
    uint8_t i;

    UI_Title("MENU");
    for (i = 0; i < MENU_COUNT; i++)
    {
        const char *text = labels[i];

        if (i == MENU_SOUND)
        {
            text = (APP_Settings_Get()->sound_on != 0u) ? "Sonido: si" : "Sonido: no";
        }
        UI_Row(i, text, i == s_cursor);
    }
}

static void UI_DrawMeals(void)
{
    const APP_Settings_t *cfg = APP_Settings_Get();
    char buf[24];
    uint8_t row;

    UI_Title("HORARIOS");
    UI_KeepVisible(s_cursor);
    for (row = 0; row < UI_LIST_ROWS; row++)
    {
        uint8_t i = (uint8_t)(s_scroll + row);

        if (i < CFG_MEAL_COUNT)
        {
            const APP_Meal_t *m = &cfg->meals[i];
            (void)snprintf(buf, sizeof buf, "%u  %02u:%02u  x%-2u  %s", i + 1u, m->hour, m->minute,
                           m->portions, (m->enabled != 0u) ? "si" : "no");
            UI_Row(row, buf, i == s_cursor);
        }
        else if (i == CFG_MEAL_COUNT)
        {
            UI_Row(row, "Volver", i == s_cursor);
        }
    }
}

static void UI_DrawMealEdit(void)
{
    char buf[24];
    int16_t x0;

    (void)snprintf(buf, sizeof buf, "COMIDA %u", s_meal_idx + 1u);
    UI_Title(buf);

    (void)snprintf(buf, sizeof buf, "%02u:%02u", s_meal.hour, s_meal.minute);
    x0 = (int16_t)((UI_W - DRV_OLED_TextWidth(buf, 2u)) / 2);
    (void)DRV_OLED_Text(x0, 13, buf, 2u);
    if (s_field == 0u) { DRV_OLED_InvertRect((int16_t)(x0 - 2), 11, 26, 18); }
    if (s_field == 1u) { DRV_OLED_InvertRect((int16_t)(x0 + 34), 11, 26, 18); }

    (void)snprintf(buf, sizeof buf, "Porciones: %2u (%ug)", s_meal.portions,
                   (unsigned)(s_meal.portions * CFG_GRAMS_PER_PORTION));
    (void)DRV_OLED_Text(3, 33, buf, 1u);
    if (s_field == 2u) { DRV_OLED_InvertRect(0, 32, UI_W, UI_ROW_H); }

    (void)DRV_OLED_Text(3, 43, (s_meal.enabled != 0u) ? "Activa: si" : "Activa: no", 1u);
    if (s_field == 3u) { DRV_OLED_InvertRect(0, 42, UI_W, UI_ROW_H); }

    UI_Footer((s_field < 3u) ? "+/- cambia  OK sigue" : "+/- cambia  OK guarda");
}

static void UI_DrawClockEdit(void)
{
    char buf[8];
    int16_t x0;

    UI_Title("AJUSTAR HORA");
    (void)snprintf(buf, sizeof buf, "%02u:%02u", s_hour, s_minute);
    x0 = (int16_t)((UI_W - DRV_OLED_TextWidth(buf, 3u)) / 2);
    (void)DRV_OLED_Text(x0, 17, buf, 3u);
    if (s_field == 0u) { DRV_OLED_InvertRect((int16_t)(x0 - 2), 15, 37, 25); }
    else               { DRV_OLED_InvertRect((int16_t)(x0 + 52), 15, 37, 25); }
    UI_Footer((s_field == 0u) ? "+/- hora  OK sigue" : "+/- min  OK guarda");
}

static void UI_DrawFeedNow(void)
{
    char buf[16];

    UI_Title("DAR COMIDA AHORA");
    (void)snprintf(buf, sizeof buf, "x%u", s_portions);
    UI_Center(15, buf, 3u);
    (void)snprintf(buf, sizeof buf, "unos %u g", (unsigned)(s_portions * CFG_GRAMS_PER_PORTION));
    UI_Center(42, buf, 1u);
    UI_Footer("+/- cantidad OK sirve");
}

static void UI_DrawCalibration(bool empty_step)
{
    char buf[16];

    UI_Title(empty_step ? "CALIBRAR 1/2: VACIA" : "CALIBRAR 2/2: LLENA");
    (void)DRV_OLED_Text(3, 12, empty_step ? "Vacia la tolva," : "Llena la tolva,", 1u);
    (void)DRV_OLED_Text(3, 21, "pon la tapa y OK", 1u);
    if (APP_Level_IsValid())
    {
        (void)snprintf(buf, sizeof buf, "%u mm", APP_Level_Mm());
    }
    else
    {
        (void)snprintf(buf, sizeof buf, "-- mm");
    }
    UI_Center(33, buf, 2u);
    UI_Footer("OK guarda  largo sale");
}

static void UI_DrawMessage(void)
{
    DRV_OLED_Rect(0, 18, UI_W, 26);
    UI_Center(28, (s_msg != 0) ? s_msg : "", 1u);
}

static void UI_Draw(void)
{
    DRV_OLED_Clear();
    switch (s_screen)
    {
        case UI_HOME:       UI_DrawHome();             break;
        case UI_MENU:       UI_DrawMenu();             break;
        case UI_MEALS:      UI_DrawMeals();            break;
        case UI_MEAL_EDIT:  UI_DrawMealEdit();         break;
        case UI_CLOCK_EDIT: UI_DrawClockEdit();        break;
        case UI_FEED_NOW:   UI_DrawFeedNow();          break;
        case UI_CAL_EMPTY:  UI_DrawCalibration(true);  break;
        case UI_CAL_FULL:   UI_DrawCalibration(false); break;
        case UI_MESSAGE:
        default:            UI_DrawMessage();          break;
    }
}
