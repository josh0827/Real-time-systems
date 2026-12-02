/**
 * @file    app_version.h
 * @brief   Version del firmware (versionado semantico MAJOR.MINOR.PATCH).
 *
 * @details
 * - MAJOR: cambio incompatible (ajustes guardados que dejan de valer o
 *   cableado distinto).
 * - MINOR: funciones nuevas compatibles con lo anterior.
 * - PATCH: correcciones y ajustes de parametros.
 *
 * Cada cambio de version se anota en CHANGELOG.md. El arranque imprime la
 * version y la fecha de compilacion por el registro.
 *
 * @ingroup APP_CONFIG
 */
#ifndef APP_VERSION_H
#define APP_VERSION_H

#define FW_VERSION_MAJOR    1u          /**< cambios incompatibles */
#define FW_VERSION_MINOR    1u          /**< funciones nuevas compatibles */
#define FW_VERSION_PATCH    0u          /**< correcciones */
#define FW_VERSION_STRING   "1.1.0"     /**< la misma version como texto */

#endif /* APP_VERSION_H */
