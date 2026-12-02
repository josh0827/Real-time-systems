/**
 * @file    drv_buttons.c
 * @brief   FSM de antirrebote por boton y cola de eventos.
 *
 *   RELEASED --pin bajo--> PRESS_DEBOUNCE --20 ms estable--> PRESSED
 *      ^                        | rebote                       | (REPEAT: PRESS ya)
 *      |                        v                              | mantener: LONG o REPEAT
 *      +--20 ms estable-- RELEASE_DEBOUNCE <--pin alto---------+
 *                           (TAP_LONG: PRESS si fue corto)
 *
 * comedero-rt: es el driver original con dos cambios.
 *  1. La cola tiene un productor (hilo de botones, 5 ms) y un consumidor
 *     (hilo de la interfaz, 20 ms) que ya no corren en el mismo bucle: meter
 *     y sacar eventos va con un spinlock. En el PC (pruebas) no hace falta.
 *  2. DRV_Buttons_Suppress(): si S1 sirvio de paro, esa pulsacion no llega a
 *     la interfaz como OK al soltarla (si no, podria volver a pedir comida).
 */
#include "drv_buttons.h"

#ifdef __ZEPHYR__
#include <zephyr/kernel.h>
static struct k_spinlock s_qlock;
#define QUEUE_LOCK()    k_spinlock_key_t qkey = k_spin_lock(&s_qlock)
#define QUEUE_UNLOCK()  k_spin_unlock(&s_qlock, qkey)
#else
#define QUEUE_LOCK()    do { } while (0)
#define QUEUE_UNLOCK()  do { } while (0)
#endif

#define BTN_QUEUE_SIZE   8u
#define BTN_SUPPRESS_IDLE_MS 1000u   /* una supresion sin pulsacion real caduca */

typedef enum
{
    BTN_RELEASED = 0,
    BTN_PRESS_DEBOUNCE,
    BTN_PRESSED,
    BTN_RELEASE_DEBOUNCE
} BtnState_t;

typedef struct
{
    BtnState_t    state;
    DRV_BtnMode_t mode;
    uint32_t      t_change;    /* cuando empezo el rebote actual */
    uint32_t      t_pressed;   /* cuando se acepto la pulsacion */
    uint32_t      t_repeat;    /* ultimo REPEAT emitido */
    bool          long_sent;   /* ya se emitio LONG en esta pulsacion */
    volatile bool suppress;    /* esta pulsacion no genera eventos */
    uint32_t      t_suppress;  /* cuando se pidio la supresion */
} Btn_t;

static Btn_t s_btn[BSP_BTN_COUNT];
static DRV_BtnEvent_t s_queue[BTN_QUEUE_SIZE];
static uint8_t  s_head, s_tail;
static uint32_t s_last_sample;

static void DRV_Buttons_Push(BSP_Button_t b, DRV_BtnEvtType_t type);
static void DRV_Buttons_Step(BSP_Button_t b, bool pressed, uint32_t now);

/* Todos los botones sueltos y en modo TAP_LONG. */
void DRV_Buttons_Init(void)
{
    uint8_t i;

    for (i = 0; i < BSP_BTN_COUNT; i++)
    {
        s_btn[i].state = BTN_RELEASED;
        s_btn[i].mode  = DRV_BTN_MODE_TAP_LONG;
    }
    s_head = s_tail = 0u;
}

void DRV_Buttons_SetMode(BSP_Button_t btn, DRV_BtnMode_t mode)
{
    if (btn < BSP_BTN_COUNT)
    {
        s_btn[btn].mode = mode;
    }
}

/* Muestrea los botones cada DRV_BTN_SAMPLE_MS. */
void DRV_Buttons_Update(uint32_t now)
{
    uint8_t i;

    if ((uint32_t)(now - s_last_sample) < DRV_BTN_SAMPLE_MS)
    {
        return;
    }
    s_last_sample = now;
    for (i = 0; i < BSP_BTN_COUNT; i++)
    {
        DRV_Buttons_Step((BSP_Button_t)i, BSP_Button_IsPressed((BSP_Button_t)i), now);
    }
}

/* Saca el evento mas antiguo de la cola. */
bool DRV_Buttons_GetEvent(DRV_BtnEvent_t *evt)
{
    bool got = false;
    QUEUE_LOCK();

    if (s_head != s_tail)
    {
        *evt   = s_queue[s_tail];
        s_tail = (uint8_t)((s_tail + 1u) % BTN_QUEUE_SIZE);
        got    = true;
    }
    QUEUE_UNLOCK();
    return got;
}

void DRV_Buttons_Flush(void)
{
    QUEUE_LOCK();
    s_tail = s_head;
    QUEUE_UNLOCK();
}

/* La pulsacion en curso de 'btn' no genera PRESS ni LONG. */
void DRV_Buttons_Suppress(BSP_Button_t btn)
{
    if (btn < BSP_BTN_COUNT)
    {
        s_btn[btn].t_suppress = s_last_sample;
        s_btn[btn].suppress   = true;
    }
}

/* ---------------- Internas ---------------- */

/* Mete un evento; si la cola esta llena se pierde el nuevo. */
static void DRV_Buttons_Push(BSP_Button_t b, DRV_BtnEvtType_t type)
{
    uint8_t next;

    if (s_btn[b].suppress)
    {
        return;                                                /* fue un paro */
    }
    QUEUE_LOCK();
    next = (uint8_t)((s_head + 1u) % BTN_QUEUE_SIZE);
    if (next != s_tail)
    {
        s_queue[s_head].button = b;
        s_queue[s_head].type   = type;
        s_head = next;
    }
    QUEUE_UNLOCK();
}

/* Una iteracion de la FSM de un boton. */
static void DRV_Buttons_Step(BSP_Button_t b, bool pressed, uint32_t now)
{
    Btn_t *k = &s_btn[b];

    switch (k->state)
    {
        case BTN_RELEASED:
            if (pressed)
            {
                k->t_change = now;
                k->state    = BTN_PRESS_DEBOUNCE;
            }
            else if (k->suppress && ((uint32_t)(now - k->t_suppress) >= BTN_SUPPRESS_IDLE_MS))
            {
                k->suppress = false;                           /* el paro fue un pulso suelto */
            }
            break;

        case BTN_PRESS_DEBOUNCE:
            if (!pressed)
            {
                k->state = BTN_RELEASED;                       /* fue un rebote */
            }
            else if ((uint32_t)(now - k->t_change) >= DRV_BTN_DEBOUNCE_MS)
            {
                k->t_pressed = now;
                k->t_repeat  = now;
                k->long_sent = false;
                k->state     = BTN_PRESSED;
                if (k->mode == DRV_BTN_MODE_REPEAT)
                {
                    DRV_Buttons_Push(b, DRV_BTN_EVT_PRESS);    /* +/- responden al pulsar */
                }
            }
            break;

        case BTN_PRESSED:
            if (!pressed)
            {
                k->t_change = now;
                k->state    = BTN_RELEASE_DEBOUNCE;
            }
            else if (k->mode == DRV_BTN_MODE_TAP_LONG)
            {
                if (!k->long_sent && ((uint32_t)(now - k->t_pressed) >= DRV_BTN_LONG_MS))
                {
                    k->long_sent = true;
                    DRV_Buttons_Push(b, DRV_BTN_EVT_LONG);
                }
            }
            else if (((uint32_t)(now - k->t_pressed) >= DRV_BTN_REPEAT_DELAY_MS) &&
                     ((uint32_t)(now - k->t_repeat) >= DRV_BTN_REPEAT_MS))
            {
                k->t_repeat = now;
                DRV_Buttons_Push(b, DRV_BTN_EVT_REPEAT);
            }
            break;

        case BTN_RELEASE_DEBOUNCE:
        default:
            if (pressed)
            {
                k->state = BTN_PRESSED;                        /* rebote al soltar */
            }
            else if ((uint32_t)(now - k->t_change) >= DRV_BTN_DEBOUNCE_MS)
            {
                if ((k->mode == DRV_BTN_MODE_TAP_LONG) && !k->long_sent)
                {
                    DRV_Buttons_Push(b, DRV_BTN_EVT_PRESS);    /* corto: OK al soltar */
                }
                k->state    = BTN_RELEASED;
                k->suppress = false;                           /* la siguiente ya cuenta */
            }
            break;
    }
}
