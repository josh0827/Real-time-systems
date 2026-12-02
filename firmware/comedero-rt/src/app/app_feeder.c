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
    FEED_DONE
} FeedState_t;

static FeedState_t s_state;
static uint32_t    s_t0;
static uint8_t     s_pending;     /* porciones por servir */
static uint8_t     s_phase;       /* bolsillo del rotor frente a la salida, 0..5 */
static uint8_t     s_batch;       /* porciones servidas en esta tanda */
static uint32_t    s_served;
static uint32_t    s_faults;

static void APP_Feeder_Goto(FeedState_t next, uint32_t now);

void APP_Feeder_Init(void)
{
    DRV_Stepper_SetProfile(CFG_STEP_START_SPS, CFG_STEP_MAX_SPS, CFG_STEP_ACCEL);
    DRV_Stepper_Enable(false);
    s_state   = FEED_IDLE;
    s_pending = 0u;
    s_phase   = 0u;
    s_served  = 0u;
    s_faults  = 0u;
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

/* El bolsillo en curso se termina para no desalinear el rotor. */
void APP_Feeder_Cancel(void)
{
    if ((s_state == FEED_WAIT_MOVE) && (s_pending > 0u))
    {
        s_pending = 1u;                                      /* la que se esta moviendo */
    }
    else
    {
        s_pending = 0u;                                      /* MOVE vera la cola vacia y cerrara */
    }
}

bool     APP_Feeder_IsBusy(void)  { return (s_state != FEED_IDLE) || (s_pending > 0u); }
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
