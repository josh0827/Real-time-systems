cmake_minimum_required(VERSION 3.20.0)
find_package(Zephyr REQUIRED HINTS $ENV{ZEPHYR_BASE})
project(comedero_rt)

# La capa APP es la de comedero-firmware, copiada sin cambios
# (tools/verificar_app.sh lo comprueba con diff).
file(GLOB APP_SRC src/app/*.c)

target_sources(app PRIVATE
	src/main.c
	src/bsp/bsp.c
	src/drv/drv_buttons.c
	src/drv/drv_buzzer.c
	src/drv/drv_display7.c
	src/drv/drv_log.c
	src/drv/drv_oled.c
	src/drv/drv_rtc.c
	src/drv/drv_stepper.c
	src/drv/drv_stepper_ramp.c
	src/drv/drv_store.c
	src/drv/drv_ultrasonic.c
	src/drv/font5x7.c
	src/rt/rt_lock.c
	src/rt/rt_tasks.c
	src/rt/rt_console.c
	${APP_SRC}
)

target_include_directories(app PRIVATE src/bsp src/drv src/app src/rt)
