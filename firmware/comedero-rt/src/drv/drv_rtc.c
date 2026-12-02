/**
 * @file    drv_rtc.c
 * @brief   RTC interno con el LSE, sobre la API RTC de Zephyr.
 *
 * El original arrancaba el LSE sin bloquear y, si no arrancaba en 3 s, usaba
 * el LSI. Aqui el oscilador lo arranca Zephyr antes de main (clk_lse en el
 * devicetree de la placa) y el RTC queda en el LSE (overlay).
 *
 * "Hora valida" se conserva con el mismo sentido: el RTC sigue en hora tras
 * un reset (tambien tras una mordida del watchdog), pero no tras un corte de
 * alimentacion (en la Nucleo VBAT va unido a VDD). El driver de Zephyr lo
 * dice solo: rtc_get_time() devuelve -ENODATA mientras el calendario no se
 * haya puesto en hora desde el ultimo corte (bandera INITS).
 */
#include "drv_rtc.h"

#include <errno.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/rtc.h>

static const struct device *const s_rtc = DEVICE_DT_GET(DT_NODELABEL(rtc));
static bool s_time_valid;

/* 2026-01-01 fue jueves: fecha de partida si nunca se ajusto. */
#define RTC_DEFAULT_YEAR   126          /* anos desde 1900 */
#define RTC_DEFAULT_WDAY   4

void DRV_RTC_Init(void)
{
	struct rtc_time t;

	s_time_valid = device_is_ready(s_rtc) && (rtc_get_time(s_rtc, &t) == 0);
}

void DRV_RTC_Update(uint32_t now)
{
	ARG_UNUSED(now);
}

bool DRV_RTC_IsReady(void)
{
	return device_is_ready(s_rtc);
}

bool DRV_RTC_IsTimeValid(void)
{
	return s_time_valid;
}

bool DRV_RTC_IsPrecise(void)
{
	return true;                        /* LSE por devicetree */
}

/* Sin hora puesta devuelve 00:00:00 del dia 0, como el original tras arrancar. */
bool DRV_RTC_Get(DRV_RTC_Time_t *t)
{
	struct rtc_time rt;
	int err;

	if ((t == NULL) || !device_is_ready(s_rtc)) {
		return false;
	}
	err = rtc_get_time(s_rtc, &rt);
	if (err == -ENODATA) {
		s_time_valid = false;
		t->hour = t->minute = t->second = 0u;
		t->day_key = 0u;
		return true;
	}
	if (err != 0) {
		return false;
	}
	s_time_valid = true;
	t->hour    = (uint8_t)rt.tm_hour;
	t->minute  = (uint8_t)rt.tm_min;
	t->second  = (uint8_t)rt.tm_sec;
	/* Mismo sello de dia que el original: (ano % 100) * 372 + mes * 31 + dia. */
	t->day_key = (uint16_t)((uint16_t)(rt.tm_year % 100) * 372u +
				(uint16_t)rt.tm_mon * 31u + (uint16_t)(rt.tm_mday - 1));
	return true;
}

/* Pone la hora (segundos a 0) y conserva la fecha si ya la habia. */
bool DRV_RTC_SetTime(uint8_t hour, uint8_t minute)
{
	struct rtc_time rt = { 0 };

	if (!device_is_ready(s_rtc) || (hour > 23u) || (minute > 59u)) {
		return false;
	}
	if (rtc_get_time(s_rtc, &rt) != 0) {
		rt.tm_year = RTC_DEFAULT_YEAR;
		rt.tm_mon  = 0;
		rt.tm_mday = 1;
		rt.tm_wday = RTC_DEFAULT_WDAY;
	}
	rt.tm_hour  = hour;
	rt.tm_min   = minute;
	rt.tm_sec   = 0;
	rt.tm_nsec  = 0;
	rt.tm_yday  = -1;
	rt.tm_isdst = -1;
	if (rtc_set_time(s_rtc, &rt) != 0) {
		return false;
	}
	s_time_valid = true;
	return true;
}
