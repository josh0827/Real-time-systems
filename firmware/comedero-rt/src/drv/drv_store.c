/**
 * @file    drv_store.c
 * @brief   Bloque de configuracion en la ultima pagina de la flash, sobre la API
 *          de flash de Zephyr.
 *
 * Mismo formato y misma direccion que el original (0x080FF800, ultima pagina
 * del banco 2, cabecera con firma, tamano y CRC-32): los horarios guardados
 * con el firmware de Estructuras se leen aqui y al reves.
 *
 * Cambia como se escribe. El original encadenaba borrado y programacion por
 * interrupcion desde el superloop. Aqui DRV_Store_Save() solo copia el bloque
 * y DRV_Store_Update() borra y programa de una vez desde el hilo de ajustes,
 * el de menor prioridad con trabajo periodico. El driver de Zephyr espera al
 * fin del borrado (~22 ms) consultando la bandera BSY sin bloquear
 * interrupciones, asi que cualquier hilo mas importante lo expropia. El
 * programa corre desde el banco 1, que se puede leer mientras se borra el 2.
 */
#include "drv_store.h"

#include <string.h>
#include <zephyr/kernel.h>
#include <zephyr/drivers/flash.h>
#include <soc.h>

#define STORE_ADDR          0x080FF800u                 /* ultima pagina del banco 2 */
#define STORE_OFFSET        0x000FF800u                 /* lo mismo, desde el inicio de la flash */
#define STORE_PAGE_SIZE     2048u
#define STORE_FLASH_KB      1024u
#define STORE_MAGIC         0x434F4D31u                 /* "COM1" */
#define STORE_HEADER_SIZE   16u
#define STORE_BYTES         ((STORE_HEADER_SIZE + DRV_STORE_MAX_SIZE + 7u) & ~7u)

typedef struct
{
	uint32_t magic;
	uint32_t size;
	uint32_t crc;
	uint32_t reserved;
} StoreHeader_t;

BUILD_ASSERT(sizeof(StoreHeader_t) == STORE_HEADER_SIZE, "cabecera de 16 bytes");

static const struct device *const s_flash = DEVICE_DT_GET(DT_CHOSEN(zephyr_flash_controller));

static uint8_t s_buf[STORE_BYTES] __aligned(8);
static uint32_t s_len;
static volatile bool s_pending;
static DRV_Store_Result_t s_result;
static bool s_available;

void DRV_Store_Init(void)
{
	s_available = device_is_ready(s_flash) &&
		      (*(const uint16_t *)FLASHSIZE_BASE == STORE_FLASH_KB);
	s_result = DRV_STORE_IDLE;
}

bool DRV_Store_Load(void *dst, uint32_t size)
{
	const StoreHeader_t *hdr = (const StoreHeader_t *)STORE_ADDR;
	const uint8_t *payload   = (const uint8_t *)(STORE_ADDR + STORE_HEADER_SIZE);

	if (!s_available || (dst == NULL) || (size > DRV_STORE_MAX_SIZE)) {
		return false;
	}
	if ((hdr->magic != STORE_MAGIC) || (hdr->size != size) ||
	    (hdr->crc != DRV_Store_Crc32(payload, size))) {
		return false;
	}
	memcpy(dst, payload, size);
	return true;
}

bool DRV_Store_Save(const void *src, uint32_t size)
{
	StoreHeader_t hdr;

	if (!s_available || s_pending || (src == NULL) || (size > DRV_STORE_MAX_SIZE)) {
		return false;
	}
	hdr.magic    = STORE_MAGIC;
	hdr.size     = size;
	hdr.crc      = DRV_Store_Crc32(src, size);
	hdr.reserved = 0u;

	memset(s_buf, 0xFF, sizeof s_buf);
	memcpy(s_buf, &hdr, sizeof hdr);
	memcpy(&s_buf[STORE_HEADER_SIZE], src, size);
	s_len     = (STORE_HEADER_SIZE + size + 7u) & ~7u;        /* la L4 programa de 8 en 8 bytes */
	s_result  = DRV_STORE_BUSY;
	s_pending = true;
	return true;
}

/* Lo llama el hilo de ajustes, sin el cerrojo de la APP. */
void DRV_Store_Update(uint32_t now)
{
	int err;

	ARG_UNUSED(now);
	if (!s_pending) {
		return;
	}
	err = flash_erase(s_flash, STORE_OFFSET, STORE_PAGE_SIZE);
	if (err == 0) {
		err = flash_write(s_flash, STORE_OFFSET, s_buf, s_len);
	}
	if ((err == 0) && (memcmp((const void *)STORE_ADDR, s_buf, s_len) != 0)) {
		err = -EIO;
	}
	s_result  = (err == 0) ? DRV_STORE_OK : DRV_STORE_FAILED;
	s_pending = false;
}

DRV_Store_Result_t DRV_Store_Result(void)
{
	return s_result;
}

uint32_t DRV_Store_Crc32(const void *data, uint32_t size)
{
	const uint8_t *p = (const uint8_t *)data;
	uint32_t crc = 0xFFFFFFFFu;

	for (uint32_t i = 0; i < size; i++) {
		crc ^= p[i];
		for (uint8_t bit = 0; bit < 8u; bit++) {
			crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
		}
	}
	return ~crc;
}
