# NahualDeck

> *Texto escrito por un agente de IA (inicio del texto generado).*

**NahualDeck es una app para mezclar música en Android, basada en [Mixxx](https://mixxx.org).**
Tiene pantallas pensadas para el teléfono, en inglés o en español, para mezclar tocando la
pantalla o con una controladora. Es compatible con la Pioneer DDJ-FLX4.

**No es una versión oficial de Mixxx** y no tiene relación con su equipo. Si algo falla,
repórtalo [aquí](https://github.com/arturor19/NahualDeck/issues), no al proyecto Mixxx.

*NahualDeck is an experimental Android DJ app based on Mixxx, with touch screens designed for
phones (English and Spanish). It is not an official Mixxx build.*

Los nombres Pioneer DJ, DDJ-FLX4, Traktor y Kontrol son marcas de sus dueños y se
mencionan solo para indicar compatibilidad. NahualDeck no está afiliado a esas empresas ni
cuenta con su respaldo.

## Estado: versión de prueba

Puede fallar o cerrarse: **no la uses en un evento**. La descarga está en
[Releases](https://github.com/arturor19/NahualDeck/releases), con sus instrucciones de
instalación.

Se ha probado en **un solo teléfono**, un POCO X5 Pro con Android 14.

## Qué agrega

| Función | Detalle |
|---|---|
| **Vistas de mezcla** | Táctil (con mezclador) y una compatible con la FLX4. Cargar canciones con buscador, filtro por BPM y sugerencias |
| **Mezclador táctil** | GAIN, ecualizador, perilla FX, faders, crossfader, medidores de nivel antes del fader y aviso de saturación |
| **PAD FX 1 y 2** | 16 pads por deck: rolls y efectos mientras se mantienen. Se puede elegir qué hace cada uno |
| **Sampler** | 8 samples compartidos por los dos decks, que se guardan en la app |
| **Editor de beats** | Pantalla completa: beats numerados 1–4, arrastrar la rejilla, ajustes finos, BPM, TAP, deshacer y metrónomo |
| **Rejillas verificadas** | Un botón anota las rejillas que revisaste, para estudiar cómo mejorar el análisis |
| **Ondas RGB** | Bajos en rojo, medios en verde y agudos en azul; la barra del compás en amarillo |
| **Memoria USB** | Las unidades conectadas aparecen al cargar canciones |

### Lo que falta por confirmar o conviene saber

- **Cierre conocido:** el 28 de noviembre de 2026, en el primer arranque después de una
  actualización, la app se cerró una vez (`SIGSEGV` en un hilo de limpieza de memoria de
  Android). Android la volvió a abrir y funcionó. La causa no se conoce todavía.
- **Metrónomo:** el clic sale por la salida principal **aunque el fader del deck esté abajo**.
- **Pioneer DDJ-FLX4:** las señales MIDI de los pads de PAD FX no se han confirmado con la
  controladora.
- **Traktor Kontrol S2 MK2:** el soporte **no está terminado** ni probado. No cuenta como
  compatible.
- PAD FX, samples, el filtro por BPM y las sugerencias tienen poco uso real todavía.
- La instalación en un teléfono sin una versión anterior no se ha probado.
- La app todavía aparece con el nombre **Mixxx** y usa el identificador `org.mixxx`: puede
  chocar con otra app de Mixxx instalada. Está firmada con una llave de prueba.

## Requisitos

- Android **11 o superior** (el paquete declara Android 9, pero el código necesita el permiso de
  acceso a todos los archivos).
- Procesador **de 64 bits** (arm64). La versión *genérica* sirve para cualquiera; la
  *optimizada* exige ARMv8.2 con `dotprod`.
- **USB OTG** para controladoras y memorias USB.

## Privacidad de las rejillas verificadas

Si usas el botón de rejilla verificada, o abres el editor de beats, la app guarda en el
teléfono `Mixxx/nahual_verified_grids.json`, con los **nombres y rutas de esas canciones**. La
app no lo envía a ningún sitio. Revísalo antes de compartirlo.

## Compilar

### En GitHub

*Actions → **NahualDeck Android** → Run workflow*. Solo se ejecuta cuando alguien lo lanza.
El resultado es un APK **sin firmar**: hay que firmarlo antes de instalarlo.

### En una computadora con Linux y Docker

Desde la raíz del repositorio:

```bash
docker build -t mixxx-android-build -f tools/android/docker/Dockerfile tools/android/docker
mkdir -p ~/android-build/build ~/android-build/buildenv ~/android-build/out

docker run --rm \
  -v "$PWD":/src:ro \
  -v ~/android-build/build:/work/build \
  -v ~/android-build/buildenv:/buildenv \
  -e OPT_FLAGS='-O3 -g1 -DNDEBUG -flto=thin' -e OPT_LINK='-flto=thin' \
  -v "$PWD/tools/android/docker/build-apk.sh":/build-apk.sh:ro \
  mixxx-android-build /build-apk.sh

# firma con una llave de depuración propia (la crea si no existe)
docker run --rm \
  -v ~/android-build/build:/work/build:ro -v ~/android-build/out:/out \
  -v "$PWD/tools/android/docker/sign-apk.sh":/sign-apk.sh:ro \
  --entrypoint bash mixxx-android-build /sign-apk.sh
```

Para la versión optimizada, agrega a `OPT_FLAGS`
`-march=armv8.2-a+fp16+dotprod -mtune=cortex-a78`.

`tools/android/scripts/save-release.sh` guarda una copia con fecha de cada APK firmado.
**No subas tu llave de firma** al repositorio: sin ella no se puede actualizar una app ya
instalada.

El trabajo se centra en Android. Las versiones de escritorio heredadas de Mixxx no se han
vuelto a comprobar.

## Basado en Mixxx

NahualDeck parte de la versión de desarrollo 2.7 de [Mixxx](https://github.com/mixxxdj/mixxx),
software libre para DJ creado por su comunidad. Para saber cómo funciona la base, consulta el
[manual de Mixxx](https://manual.mixxx.org/). Para la guía de estilo y de compilación del
proyecto original, [CONTRIBUTING.md](CONTRIBUTING.md). Si Mixxx te sirve, puedes
[apoyar al proyecto](https://mixxx.org/donate).

## Licencia

Igual que Mixxx, NahualDeck se distribuye bajo la **GPL versión 2 o posterior**, sin ninguna
garantía. El texto completo y las licencias de las bibliotecas incluidas están en
[LICENSE](LICENSE).

> *Fin del texto generado por un agente de IA.*
