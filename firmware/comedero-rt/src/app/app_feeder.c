/**
 * @file    app_feeder.c
 * @brief   FSM del dosificador.
 * @ingroup APP_FEEDER
 *
 *   IDLE --pedido--> CALL (aviso sonoro) --> WAKE (EN bajo, 5 ms) --> MOVE
 *                                                                      |
 *        +---------------------------- PAUSE <--quedan porciones-------+-- WAIT_MOVE
 *        |                                                             |
 *        +--> MOVE                         DONE (EN alto) <--no quedan-+
 *                                            |
 *                                           IDLE
 * Si un bolsillo no termina en CFG_MOVE_TIMEOUT_MS se para el motor, se
 * cuenta el fallo y se vacia la cola.
 *
 * Movimiento manual de la consola ('mover'), solo desde IDLE y sin cola:
 *
 *   IDLE --jog--> JOG_WAKE (EN bajo, 5 ms) --> JOG_MOVE --termina, parar o
 *                                                          tiempo limite--> IDLE (EN alto)
 */
#include "app_feeder.h"
#include "app_config.h"
#include "app_settings.h"
#include "app_status.h"
#include "drv_stepper.h"
#include "drv_log.h"

typedef enum
{
    FEED_IDLE = 0,
    FEED_CALL,
    FEED_WAKE,
    FEED_MOVE,
    FEED_WAIT_MOVE,
    FEED_PAUSE,
    FEED_DONE,
    FEED_JOG_WAKE,
    FEED_JOG_MOVE
} FeedState_t;

static FeedState_t s_state;
static uint32_t    s_t0;
static uint8_t     s_pending;     /* porciones por servir */
static uint8_t     s_phase;       /* bolsillo del rotor frente a la salida, 0..5 */
static uint8_t     s_batch;       /* porciones servidas en esta tanda */
static uint32_t    s_served;
static uint32_t    s_faults;
static int32_t     s_jog;         /* micropasos del movimiento manual; 0 = ninguno */
static bool        s_jog_stop;    /* 'parar' durante el movimiento manual */

static void     APP_Feeder_Goto(FeedState_t next, uint32_t now);
static void     APP_Feeder_EndJog(uint32_t now, const char *why);
static uint32_t APP_Feeder_JogTimeoutMs(int32_t steps);

void APP_Feeder_Init(void)
{
    DRV_Stepper_SetProfile(CFG_STEP_START_SPS, CFG_STEP_MAX_SPS, CFG_STEP_ACCEL);
    DRV_Stepper_Enable(false);
    s_state    = FEED_IDLE;
    s_pending  = 0u;
    s_phase    = 0u;
    s_served   = 0u;
    s_faults   = 0u;
    s_jog      = 0;
    s_jog_stop = false;
}

void APP_Feeder_Update(uint32_t now)
{
    switch (s_state)
    {
        case FEED_IDLE:
            if (s_pending > 0u)
            {
                s_batch = 0u;
                APP_Status_Sound(APP_SOUND_CALL);            /* el gato aprende el aviso */
                DRV_Log_Printf("sirviendo %u porciones\r\n", s_pending);
                APP_Feeder_Goto(FEED_CALL, now);
            }
            else if (s_jog != 0)
            {
                DRV_Stepper_Enable(true);                    /* sin aviso sonoro: lo pidio una persona */
                DRV_Log_Printf("mover: %ld micropasos\r\n", (long)s_jog);
                APP_Feeder_Goto(FEED_JOG_WAKE, now);
            }
            break;

        case FEED_CALL:
            if ((uint32_t)(now - s_t0) >= CFG_FEED_CALL_MS)
            {
                DRV_Stepper_Enable(true);
                APP_Feeder_Goto(FEED_WAKE, now);
            }
            break;

        case FEED_WAKE:
            if ((uint32_t)(now - s_t0) >= CFG_DRIVER_WAKE_MS)
            {
                APP_Feeder_Goto(FEED_MOVE, now);
            }
            break;

        case FEED_MOVE:
            if (s_pending == 0u)
            {
                APP_Feeder_Goto(FEED_DONE, now);             /* se cancelo antes de mover */
            }
            else if (DRV_Stepper_Move(CFG_ROTOR_FORWARD_SIGN * (int32_t)APP_Feeder_StepsForPocket(s_phase)))
            {
                APP_Feeder_Goto(FEED_WAIT_MOVE, now);
            }
            break;

        case FEED_WAIT_MOVE:
            if (!DRV_Stepper_IsBusy())
            {
                s_phase = (uint8_t)((s_phase + 1u) % CFG_ROTOR_POCKETS);
                if (s_pending > 0u)
                {
                    s_pending--;
                }
                s_batch++;
                s_served++;
                APP_Feeder_Goto((s_pending > 0u) ? FEED_PAUSE : FEED_DONE, now);
            }
            else if ((uint32_t)(now - s_t0) >= CFG_MOVE_TIMEOUT_MS)
            {
                DRV_Stepper_Stop();
                s_faults++;
                s_pending = 0u;
                DRV_Log_Printf("el motor no termino el bolsillo: tanda cancelada\r\n");
                APP_Feeder_Goto(FEED_DONE, now);
            }
            break;

        case FEED_PAUSE:
            if ((uint32_t)(now - s_t0) >= CFG_POCKET_PAUSE_MS)
            {
                APP_Feeder_Goto(FEED_MOVE, now);
            }
            break;

        case FEED_JOG_WAKE:
            if (s_jog_stop)
            {
                APP_Feeder_EndJog(now, "parado antes de arrancar");
            }
            else if (((uint32_t)(now - s_t0) >= CFG_DRIVER_WAKE_MS) &&
                     DRV_Stepper_Move(CFG_ROTOR_FORWARD_SIGN * s_jog))
            {
                APP_Feeder_Goto(FEED_JOG_MOVE, now);
            }
            break;

        case FEED_JOG_MOVE:
            if (s_jog_stop)
            {
                DRV_Stepper_Stop();                          /* a mano se para en seco, sin acabar */
                APP_Feeder_EndJog(now, "parado");
            }
            else if (!DRV_Stepper_IsBusy())
            {
                APP_Feeder_EndJog(now, "listo");
            }
            else if ((uint32_t)(now - s_t0) >= APP_Feeder_JogTimeoutMs(s_jog))
            {
                DRV_Stepper_Stop();
                s_faults++;
                APP_Feeder_EndJog(now, "el motor no termino");
            }
            break;

        case FEED_DONE:
        default:
            DRV_Stepper_Enable(false);                       /* sin corriente: no se calienta ni zumba */
            DRV_Log_Printf("servidas %u porciones (~%u g)\r\n", s_batch, (unsigned)(s_batch * CFG_GRAMS_PER_PORTION));
            APP_Feeder_Goto(FEED_IDLE, now);
            break;
    }
}

/* Acumula porciones; si ya esta sirviendo, se suman a la tanda en curso. */
bool APP_Feeder_Request(uint8_t portions)
{
    if ((portions == 0u) || ((uint16_t)(s_pending + portions) > CFG_PENDING_MAX))
    {
        return false;
    }
    s_pending = (uint8_t)(s_pending + portions);
    return true;
}

/* El bolsillo en curso se termina para no desalinear el rotor; el movimiento
   manual se corta en seco. */
void APP_Feeder_Cancel(void)
{
    if ((s_state == FEED_JOG_WAKE) || (s_state == FEED_JOG_MOVE))
    {
        s_jog_stop = true;                                   /* la FSM para el motor y apaga el driver */
    }
    else
    {
        s_jog = 0;                                           /* pedido y aun sin arrancar */
    }

    if ((s_state == FEED_WAIT_MOVE) && (s_pending > 0u))
    {
        s_pending = 1u;                                      /* la que se esta moviendo */
    }
    else
    {
        s_pending = 0u;                                      /* MOVE vera la cola vacia y cerrara */
    }
}

/* Solo con el dosificador quieto: el motor tiene un unico dueno. */
bool APP_Feeder_Jog(int32_t steps)
{
    if ((steps == 0) || (steps > (int32_t)CFG_JOG_MAX_STEPS) || (steps < -(int32_t)CFG_JOG_MAX_STEPS) ||
        APP_Feeder_IsBusy())
    {
        return false;
    }
    s_jog      = steps;
    s_jog_stop = false;
    return true;
}

bool     APP_Feeder_IsJogging(void) { return s_jog != 0; }
bool     APP_Feeder_IsBusy(void)  { return (s_state != FEED_IDLE) || (s_pending > 0u) || (s_jog != 0); }
uint8_t  APP_Feeder_Pending(void) { return s_pending; }
uint8_t  APP_Feeder_Capacity(void) { return (uint8_t)(CFG_PENDING_MAX - s_pending); }
uint32_t APP_Feeder_Served(void)  { return s_served; }
uint32_t APP_Feeder_Faults(void)  { return s_faults; }

uint32_t APP_Feeder_StepsForPocket(uint8_t phase)
{
    uint32_t p = phase % CFG_ROTOR_POCKETS;

    return ((p + 1u) * CFG_STEPS_PER_REV) / CFG_ROTOR_POCKETS - (p * CFG_STEPS_PER_REV) / CFG_ROTOR_POCKETS;
}

static void APP_Feeder_Goto(FeedState_t next, uint32_t now)
{
    s_state = next;
    s_t0    = now;
}

/* Cierra el movimiento manual: driver sin corriente y vuelta a IDLE. */
static void APP_Feeder_EndJog(uint32_t now, const char *why)
{
    DRV_Stepper_Enable(false);
    DRV_Log_Printf("mover: %s\r\n", why);
    s_jog      = 0;
    s_jog_stop = false;
    APP_Feeder_Goto(FEED_IDLE, now);
}

/* Lo que tardaria todo el recorrido a la velocidad de arranque, mas el margen
   de un bolsillo: si se pasa, el timer o el driver fallaron. */
static uint32_t APP_Feeder_JogTimeoutMs(int32_t steps)
{
    uint32_t n = (steps < 0) ? (uint32_t)(-steps) : (uint32_t)steps;

    return (n * 1000u) / CFG_STEP_START_SPS + CFG_MOVE_TIMEOUT_MS;
}
