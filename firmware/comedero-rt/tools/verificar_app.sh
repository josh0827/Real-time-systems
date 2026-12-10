#!/bin/sh
# Comprueba que la capa APP de comedero-rt es la de comedero-firmware, byte a byte.
# Uso (desde Git Bash o WSL):  sh tools/verificar_app.sh [ruta a comedero-firmware]
ORIG="${1:-/mnt/c/Users/gatom/Documents/estructuras-4100901/comedero-firmware}"
[ -d "$ORIG/src/app" ] || ORIG="C:/Users/gatom/Documents/estructuras-4100901/comedero-firmware"
cd "$(dirname "$0")/.." || exit 1
if diff -r "$ORIG/src/app" src/app; then
    echo "APP identica a $ORIG/src/app ($(ls src/app | wc -l) archivos, 0 lineas cambiadas)"
else
    echo "LA CAPA APP CAMBIO: revisa las diferencias de arriba"
    exit 1
fi
