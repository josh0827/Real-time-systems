/**
 * @file    rt_lock.c
 * @brief   Cerrojo de la capa APP, con dos implementaciones intercambiables en vivo.
 *
 * En el superloop la APP era secuencial; con hilos, la interfaz pide comida
 * (APP_Feeder_Request) mientras el dosificador la sirve (APP_Feeder_Update):
 * el estado compartido necesita un cerrojo. Hay dos, para el experimento de
 * la semana 6:
 *   mutex  k_mutex: el que tiene el cerrojo hereda la prioridad del que espera
 *          (inversion acotada por la seccion critica mas larga).
 *   sem    k_sem binario: sin herencia; una tarea de prioridad media puede
 *          retrasar al dosificador sin cota (inversion de prioridad).
 *
 * Cambiar de modo con hilos esperando: quien consigue el cerrojo comprueba que
 * el modo no cambio mientras esperaba; si cambio, lo suelta y vuelve a pedir
 * el del modo nuevo. La consola cambia el modo teniendo el cerrojo, asi nunca
 * hay dos duenos a la vez.
 *
 * instr_cerrojo sube mientras alguien lo tiene: el ancho del pulso es la
 * seccion critica, el termino B del analisis.
 */
#include "rt.h"

K_MUTEX_DEFINE(s_mutex);
K_SEM_DEFINE(s_sem, 1, 1);

static volatile enum rt_lock_mode s_mode = RT_LOCK_MUTEX;
static uint64_t s_t_acquired;

static void take(enum rt_lock_mode m)
{
	if (m == RT_LOCK_MUTEX) {
		(void)k_mutex_lock(&s_mutex, K_FOREVER);
	} else {
		(void)k_sem_take(&s_sem, K_FOREVER);
	}
}

static void give(enum rt_lock_mode m)
{
	if (m == RT_LOCK_MUTEX) {
		(void)k_mutex_unlock(&s_mutex);
	} else {
		k_sem_give(&s_sem);
	}
}

static enum rt_lock_mode s_held_mode;

void app_lock(enum rt_task_id who)
{
	uint64_t t_req = k_cycle_get_64();
	enum rt_lock_mode m;

	for (;;) {
		m = s_mode;
		take(m);
		if (m == s_mode) {
			break;
		}
		give(m);                     /* el modo cambio mientras esperaba */
	}
	s_held_mode  = m;
	s_t_acquired = k_cycle_get_64();
	rt_instr_set(RT_INSTR_CERROJO, 1);

	if (who < T_COUNT) {
		uint32_t wait = (uint32_t)(s_t_acquired - t_req);

		if (wait > rt_tasks[who].wait_max_cyc) {
			rt_tasks[who].wait_max_cyc = wait;
		}
	}
}

void app_unlock(enum rt_task_id who)
{
	uint32_t hold = (uint32_t)(k_cycle_get_64() - s_t_acquired);

	if ((who < T_COUNT) && (hold > rt_tasks[who].hold_max_cyc)) {
		rt_tasks[who].hold_max_cyc = hold;
	}
	rt_instr_set(RT_INSTR_CERROJO, 0);
	give(s_held_mode);
}

void rt_lock_set_mode(enum rt_lock_mode mode)
{
	app_lock(T_CONSOLA);
	s_mode = mode;
	app_unlock(T_CONSOLA);       /* suelta el del modo viejo (s_held_mode) */
}

enum rt_lock_mode rt_lock_get_mode(void)
{
	return s_mode;
}

const char *rt_lock_mode_name(enum rt_lock_mode mode)
{
	return (mode == RT_LOCK_MUTEX) ? "mutex (con herencia)" : "sem (sin herencia)";
}
