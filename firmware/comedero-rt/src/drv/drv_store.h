/**
 * @file    drv_store.h
 * @brief   Guarda un bloque de configuracion en la ultima pagina de la flash.
 *
 * Usa la ultima pagina del banco 2 (0x080FF800, 2 KB). El programa corre
 * desde el banco 1, y la L476 puede leer un banco mientras borra el otro, asi
 * que el borrado (unos 22 ms) y la escritura van por interrupcion sin frenar
 * el superloop. El bloque lleva firma, tamano y CRC-32: si algo no cuadra al
 * leerlo, DRV_Store_Load() devuelve false y la aplicacion usa sus valores
 * por defecto.
 */
#ifndef DRV_STORE_H
#define DRV_STORE_H

#include <stdbool.h>
#include <stdint.h>

#define DRV_STORE_MAX_SIZE   240u     /* bytes de datos utiles por bloque */

typedef enum
{
    DRV_STORE_IDLE = 0,    /**< sin escritura pendiente desde el arranque */
    DRV_STORE_BUSY,        /**< borrando o programando */
    DRV_STORE_OK,          /**< la ultima escritura se verifico */
    DRV_STORE_FAILED       /**< la ultima escritura fallo; los datos siguen en RAM */
} DRV_Store_Result_t;

void               DRV_Store_Init(void);                              /* interrupcion de la flash */
bool               DRV_Store_Load(void *dst, uint32_t size);          /* copia el bloque si es valido */
bool               DRV_Store_Save(const void *src, uint32_t size);    /* arranca la escritura; false si ocupado */
void               DRV_Store_Update(uint32_t now);                    /* FSM de borrado y programacion */
DRV_Store_Result_t DRV_Store_Result(void);
uint32_t           DRV_Store_Crc32(const void *data, uint32_t size);  /* pura, para las pruebas */

#endif /* DRV_STORE_H */
