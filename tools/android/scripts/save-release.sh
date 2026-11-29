#!/usr/bin/env bash
# Guarda una copia de un APK firmado en la carpeta de versiones, para no perderla con la
# siguiente compilación, y la anota en su índice.
#
#   save-release.sh "qué cambió"                guarda el último APK firmado
#   save-release.sh "qué cambió" otro.apk       guarda ese APK
#
# El nombre lleva la fecha del APK y el commit actual; si hay cambios sin commit se
# marca con "-mod", porque entonces el commit no basta para saber de qué código salió.
# Si el APK se compiló antes de ese commit, pasa el commit correcto en COMMIT=...
#
#   RELEASES_DIR   carpeta de versiones (por defecto, "releases" junto al repositorio)
#   ANDROID_BUILD  carpeta de compilación (por defecto, ~/android-build)
set -euo pipefail

repo="$(cd "$(dirname "$0")/../../.." && pwd)"
releases="${RELEASES_DIR:-$(dirname "$repo")/releases}"
build="${ANDROID_BUILD:-$HOME/android-build}"

note="${1:?uso: save-release.sh \"qué cambió\" [apk]}"
apk="${2:-$build/out/Mixxx-debug-signed.apk}"
[ -f "$apk" ] || { echo "No existe el APK: $apk" >&2; exit 1; }

if [ -n "${COMMIT:-}" ]; then
    commit="$COMMIT"
else
    commit="$(git -C "$repo" rev-parse --short=10 HEAD)"
    [ -z "$(git -C "$repo" status --porcelain)" ] || commit="$commit-mod"
fi

mkdir -p "$releases"
index="$releases/VERSIONES.md"
if [ ! -f "$index" ]; then
    {
        echo "# Versiones del APK"
        echo
        echo "Firmadas con la llave de depuración. Solo arm64 (ARMv8.2 con dotprod)."
        echo
        echo "| Archivo | Compilado | Código | SHA-256 (inicio) | Qué cambió |"
        echo "|---|---|---|---|---|"
    } > "$index"
fi

sum="$(sha256sum "$apk" | cut -d' ' -f1)"
short="${sum:0:16}"
if grep -qF "| $short |" "$index"; then
    echo "Ese APK ya estaba guardado:"
    grep -F "| $short |" "$index"
    exit 0
fi

name="NahualDeck-$(date -r "$apk" +%Y%m%d-%H%M)-$commit.apk"
[ ! -e "$releases/$name" ] || name="${name%.apk}-$short.apk"
cp "$apk" "$releases/$name"
(cd "$releases" && echo "$sum  $name" >> SHA256SUMS)
echo "| $name | $(date -r "$apk" '+%Y-%m-%d %H:%M') | $commit | $short | $note |" >> "$index"
echo "$releases/$name"
