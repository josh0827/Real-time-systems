/**
 * @file    app_cli.c
 * @brief   Consola de ordenes: separa la orden de su numero y llama a la APP.
 * @ingroup APP_CLI
 *
 * Una linea es "orden [numero]". Los numeros se validan enteros y en rango
 * antes de tocar nada: una orden mal escrita responde con su uso y no mueve
 * el motor.
 */
#include "app_cli.h"
#include "app_config.h"
#include "app_version.h"
#include "app_clock.h"
#include "app_feeder.h"
#include "app_level.h"
#include "drv_log.h"
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define CLI_WORD_MAX  12u     /* la orden mas larga es "estado" */

static bool APP_Cli_ParseInt(const char *s, long lo, long hi, long *out);
static void APP_Cli_Help(void);
static void APP_Cli_Status(void);

void APP_Cli_Execute(const char *line)
{
    char        word[CLI_WORD_MAX];
    const char *p = line;
    size_t      n = 0u;
    long        value;

    /* Orden: primera palabra. Argumento: lo que sigue, sin espacios delante. */
    while (*p == ' ')
    {
        p++;
    }
    while ((*p != '\0') && (*p != ' ') && (n < (sizeof word - 1u)))
    {
        word[n++] = *p++;
    }
    word[n] = '\0';
    if (n == 0u)
    {
        return;                                              /* linea vacia */
    }
    if ((*p != '\0') && (*p != ' '))
    {
        DRV_Log_Printf("? orden demasiado larga (escribe ayuda)\r\n");
        return;
    }
    while (*p == ' ')
    {
        p++;
    }

    if ((strcmp(word, "ayuda") == 0) || (strcmp(word, "help") == 0) || (strcmp(word, "?") == 0))
    {
        APP_Cli_Help();
    }
    else if (strcmp(word, "estado") == 0)
    {
        APP_Cli_Status();
    }
    else if (strcmp(word, "servir") == 0)
    {
        if (!APP_Cli_ParseInt(p, 1L, (long)CFG_PENDING_MAX, &value))
        {
            DRV_Log_Printf("uso: servir <porciones>, de 1 a %u\r\n", CFG_PENDING_MAX);
        }
        else if (APP_Feeder_Request((uint8_t)value))
        {
            DRV_Log_Printf("servir: %ld porciones pedidas\r\n", value);
        }
        else
        {
            DRV_Log_Printf("servir: no caben, quedan %u libres en la cola\r\n", APP_Feeder_Capacity());
        }
    }
    else if (strcmp(word, "mover") == 0)
    {
        if (!APP_Cli_ParseInt(p, -(long)CFG_JOG_MAX_STEPS, (long)CFG_JOG_MAX_STEPS, &value) || (value == 0L))
        {
            DRV_Log_Printf("uso: mover <micropasos>, de -%u a %u y distinto de 0 (3200 = 1 vuelta)\r\n",
                           CFG_JOG_MAX_STEPS, CFG_JOG_MAX_STEPS);
        }
        else if (!APP_Feeder_Jog((int32_t)value))
        {
            DRV_Log_Printf("mover: el dosificador esta ocupado (escribe parar)\r\n");
        }
        /* si se acepta, el dosificador escribe "mover: N micropasos" al arrancar */
    }
    else if (strcmp(word, "parar") == 0)
    {
        bool busy = APP_Feeder_IsBusy();

        APP_Feeder_Cancel();
        DRV_Log_Printf(busy ? "parar: cancelado\r\n" : "parar: no habia nada en marcha\r\n");
    }
    else
    {
        DRV_Log_Printf("? no conozco '%s' (escribe ayuda)\r\n", word);
    }
}

/* Entero decimal con signo opcional, sin nada detras salvo espacios, dentro de [lo, hi]. */
static bool APP_Cli_ParseInt(const char *s, long lo, long hi, long *out)
{
    char *end;
    long  v;

    if (*s == '\0')
    {
        return false;
    }
    v = strtol(s, &end, 10);
    if (end == s)
    {
        return false;                                        /* no empieza por un numero */
    }
    while (*end == ' ')
    {
        end++;
    }
    if ((*end != '\0') || (v < lo) || (v > hi))
    {
        return false;                                        /* "12abc" o fuera de rango */
    }
    *out = v;
    return true;
}

static void APP_Cli_Help(void)
{
    DRV_Log_Printf("ordenes:\r\n");
    DRV_Log_Printf("  ayuda           esta lista\r\n");
    DRV_Log_Printf("  estado          version, hora, tolva y dosificador\r\n");
    DRV_Log_Printf("  servir <n>      sirve n porciones (1 a %u), como 'Dar comida ahora'\r\n", CFG_PENDING_MAX);
    DRV_Log_Printf("  mover <pasos>   gira el rotor: 3200 = 1 vuelta, 533 = 1 bolsillo, negativo = atras\r\n");
    DRV_Log_Printf("  parar           corta 'mover'; 'servir' termina el bolsillo en curso\r\n");
}

static void APP_Cli_Status(void)
{
    const APP_Time_t *t = APP_Clock_Now();

    DRV_Log_Printf("comedero v%s\r\n", FW_VERSION_STRING);
    if (!t->ready)
    {
        DRV_Log_Printf("hora: el reloj esta arrancando\r\n");
    }
    else if (!t->valid)
    {
        DRV_Log_Printf("hora: sin ajustar (menu > Ajustar hora)\r\n");
    }
    else
    {
        DRV_Log_Printf("hora: %02u:%02u:%02u\r\n", t->hour, t->minute, t->second);
    }

    if (APP_Level_IsValid())
    {
        DRV_Log_Printf("tolva: %u %% (%u mm)%s\r\n", APP_Level_Percent(), APP_Level_Mm(),
                       APP_Level_IsLow() ? ", BAJA" : "");
    }
    else
    {
        DRV_Log_Printf("tolva: sin lectura del sensor\r\n");
    }

    DRV_Log_Printf("dosificador: %s, %u pendientes, %lu servidas, %lu fallos\r\n",
                   APP_Feeder_IsJogging() ? "moviendo a mano" : (APP_Feeder_IsBusy() ? "sirviendo" : "quieto"),
                   APP_Feeder_Pending(), (unsigned long)APP_Feeder_Served(), (unsigned long)APP_Feeder_Faults());
}
