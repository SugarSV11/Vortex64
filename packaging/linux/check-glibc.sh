#!/usr/bin/env bash
# Falla si algún ELF de un AppDir (o de un AppImage extraído) pide una glibc posterior a la indicada.
# Uso: check-glibc.sh <directorio> <máximo, p. ej. 2.35>
set -euo pipefail
DIR=${1:?directorio}; MAX=${2:?versión máxima de glibc}
command -v readelf >/dev/null || { echo "ERROR: falta readelf (binutils)"; exit 1; }
[ -d "$DIR" ] || { echo "ERROR: no existe $DIR"; exit 1; }
BAD=0; SEEN=0; HIGHEST=0
while IFS= read -r -d '' F; do
    [ "$(head -c4 "$F" | tr -d '\0')" = $'\x7fELF' ] || continue
    SEEN=$((SEEN + 1))
    # solo la sección de versiones requeridas: las que una librería define no son una exigencia
    NEED=$(LC_ALL=C readelf -V -W "$F" | awk '/Version needs section/{n=1;next} /Version (definition|symbols) section/{n=0} n' |
        grep -oE 'GLIBC_[0-9]+(\.[0-9]+)+' | sed 's/GLIBC_//' | sort -V | tail -1 || true)
    [ -n "$NEED" ] || continue
    HIGHEST=$(printf '%s\n%s\n' "$HIGHEST" "$NEED" | sort -V | tail -1)
    if [ "$(printf '%s\n%s\n' "$MAX" "$NEED" | sort -V | tail -1)" != "$MAX" ]; then
        echo "  ${F#"$DIR"/} pide glibc $NEED"; BAD=$((BAD + 1))
    fi
done < <(find "$DIR" -type f -print0)
[ "$SEEN" -gt 0 ] || { echo "ERROR: no hay ningún ELF en $DIR"; exit 1; }
if [ "$BAD" -gt 0 ]; then
    echo "ERROR: $BAD de $SEEN binarios piden más que glibc $MAX (máximo encontrado: $HIGHEST). Compila en un sistema más antiguo."
    exit 1
fi
echo "glibc: $SEEN binarios, máximo requerido $HIGHEST (límite $MAX)"
