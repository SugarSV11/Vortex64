# Changelog
All notable changes to this project will be documented in this file. Entries before Vortex64 describe the Project64 releases the core comes from.

Minor note: Before version 4.0, the changelog didn't exist, and the changelog that did exist that was implemented after version 2.3.2 was very basic and version history before that was 99% guessed. So after 4.0 we hope for that to change!

This project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [1.1.4] - Vortex64
### Added
- `--help` y `--version` en `vortex64` y `vortex64-cli`. No necesitan pantalla ni tocan los ajustes o registros del usuario.

### Changed
- Los plugins incluidos se presentan como "Vortex64" (audio, entrada y vídeo), también en sus mensajes de registro. Los créditos a Project64 no cambian.
- El script del AppImage se detiene si un binario pide una glibc posterior a la 2.35 (`MAX_GLIBC` lo cambia).
- `appimagetool` (1.9.1) y su runtime (20251108) se descargan en versiones fijas y se comprueba su SHA256.
- La compilación continua incluye GLideN64.

### Fixes
- El AppImage llevaba una segunda copia de los plugins de vídeo, audio y entrada en `usr/lib`.
- AppImage en español: los botones estándar ("Cancelar", "Cerrar"...) salían en inglés.
- La interfaz y GLideN64 no arrancaban en sistemas sin `libOpenGL.so.0`; ahora enlazan `libGL.so.1`.
- Las pruebas usan la SDL2 que indica pkg-config, no siempre la del sistema.
- GLideN64 se cerraba (SIGSEGV) con programas que usan 4 MB de memoria: daba por hecho 8 MB.
- GLideN64 se cerraba con fondos de sprite más grandes que la memoria que queda.
- `vortex64-cli --help` intentaba abrir `--help` como si fuera una ROM.
- README: versión, requisitos del AppImage y estado de las pruebas de compatibilidad.

## [1.1.3] - Vortex64
### Changed
- Animaciones del lanzador más fluidas:
  - Cambio de página con deslizamiento: la página nueva entra desde abajo o desde arriba según su lugar en la barra lateral, y la anterior se desvanece (también entre las páginas de Ajustes).
  - El indicador de la barra lateral se estira como una gota al moverse y se asienta con un pequeño rebote.
  - Las portadas entran una tras otra (fundido y subida) al abrir una página, cambiar de vista o buscar.
  - Botones de la barra lateral e Iniciar: onda de luz desde el punto pulsado y efecto de muelle al soltar.
  - Las ventanas (Ajustes, Acerca de, información...) aparecen con un fundido.

### Performance
- Recompilador x64: las operaciones de la FPU (aritmética, conversiones y comparaciones S/D/W/L) llaman directamente a su función y ya no vacían la caché de registros enteros; las cargas, guardados y movimientos de la FPU (LWC1, LDC1, SWC1, SDC1, MFC1, DMFC1, CFC1, MTC1, DMTC1) solo devuelven a memoria los registros que usan. Mismo resultado que antes (comprobado con jit-fuzz-test en todos los modos): Super Mario 64 usa un ~15 % menos de CPU en el hilo de emulación.
- Leer un ajuste de un archivo .ini ya no fuerza una escritura física al disco (fsync en cada búsqueda dentro del archivo): de ~1.800 a ~10 en los primeros 20 s de un juego; se nota al cargar juegos, sobre todo en discos duros.
- Lanzador: el fondo de la ventana y el banner del juego se dibujan una vez y se reutilizan en cada repintado; la portada de cada ROM se busca en el disco una sola vez.
- `VORTEX_BENCH=1`: herramienta de medida (sin limitador de velocidad; cada segundo escribe en stderr los fotogramas y la CPU del hilo de emulación).

### Fixes
- Ajustes → Audio / RSP / Plugins: el botón "Acerca de…" de los plugins incluidos con Vortex64 no hacía nada; ahora muestra su información.
- Tras pulsar un botón de la barra lateral (Ajustes, Debugger, Acerca de) o Iniciar con el ratón quedaba dibujado el marco de foco; ahora solo aparece al navegar con el teclado.

## [1.1.2] - Vortex64
### Added
- Mandos sin configurar: cualquier mando conectado (Xbox, PlayStation, Switch, genéricos USB…) controla al Jugador 1 al instante, con la disposición habitual de un mando de N64 (A abajo, B izquierda/derecha, Z gatillo izquierdo, L/R hombros, stick izquierdo = stick, stick derecho = botones C, cruceta = cruceta). Con varios mandos, cada uno va al siguiente jugador que esté activo y no tenga mando asignado. Un mando asignado a mano en el diálogo sigue mandando, y el teclado funciona a la vez. Mandos que SDL no conoce: disposición genérica, o un `~/.config/vortex64/gamecontrollerdb.txt` propio.

### Fixes
- Los mandos no respondían dentro del juego: SDL descartaba sus pulsaciones porque la ventana de vídeo de SDL nunca tiene el foco (lo tiene la ventana principal).
- GLideN64 cerraba Vortex64 con "free(): invalid pointer" al salir, al cerrar el juego o al cambiar de plugin: el búfer de texturas (TxMemBuf) se destruía antes que el filtro de texturas, y este lo liberaba otra vez.
- En PCs con NVIDIA o Intel (y en general cuando el visual X11 de la ventana no coincidía con el que elige SDL para OpenGL), GLideN64 cerraba el emulador al iniciar el juego y Project64-Video abría el juego en una segunda ventana; un clic en esa ventana quitaba el foco a Vortex64 y el juego se pausaba. Ahora el plugin de vídeo crea su propia ventana OpenGL dentro de la ventana de Vortex64 (con el visual correcto en cualquier driver), sin tomar el ratón ni el teclado. Si aun así no puede, GLideN64 usa la ventana de Vortex64 y, como último recurso, una ventana propia en vez de cerrarse.
- `SDL_VIDEODRIVER=wayland` o `QT_QPA_PLATFORM=wayland` puestos en el sistema impedían incrustar el juego (segunda ventana). Vortex64 usa X11/Xwayland siempre; `VORTEX_KEEP_VIDEO_ENV=1` conserva los valores del sistema para pruebas.

## [1.1.1] - Vortex64
### Added
- Ajustes → Gráficos → Resolución en pantalla completa: el juego se dibuja a la resolución elegida (480p a 4320p/8K) y se escala a toda la pantalla, sin cambiar el modo del monitor (GLideN64).
- Supermuestreo en GLideN64: un fotograma dibujado por encima del tamaño de la pantalla se reduce promediando todos sus píxeles (bordes suaves y más detalle).

### Fixes
- Majora's Mask (y otros juegos que reescriben su código) se detenía con "Break point found at Recompiler.cpp 383": la tabla de saltos del recompilador se limpiaba en la zona equivocada con punteros de 64 bits.

## [1.1.0] - Vortex64
### Added
- Biblioteca rediseñada como lanzador: barra lateral de iconos con indicador deslizante, destacado del juego seleccionado y botón Iniciar con resplandor.
- Animaciones: portadas que se elevan con brillo, anillo de selección, fundidos entre páginas, vistas y ajustes, buscador que se expande y menús con aparición suave.
- Portadas desde imágenes locales (`.png`, `.jpg`, `.webp`) junto a la ROM o en `~/.config/vortex64/covers/`.

### Changed
- Recompilador x64: las operaciones enteras, las comparaciones y las cargas/guardados se compilan también en los juegos de 64 bits (Ocarina of Time usa un 25 % menos de CPU).

### Fixes
- Sin dispositivo de audio el juego corría sin límite de velocidad.
- El botón "Configurar…" de Ajustes → Gráficos quedaba desactivado con GLideN64.
- Biblioteca: copia de seguridad del archivo de favoritos e historial si está dañado, y caché de portadas limitada.

## [1.0.0] - Vortex64
### Added
- Vortex64: emulador de Nintendo 64 nativo para Linux (sin Wine ni Proton), con interfaz Qt6 y video/audio/entrada SDL2.
- AppImage portable; los ejecutables son `vortex64` (interfaz) y `vortex64-cli`.
- Suite de tests sin pantalla integrada en CTest (`ctest --test-dir build`).
- Migración automática desde las carpetas de configuración de Project64.

### Changed
- Código renombrado a `Vortex64-*`; eliminados el código y los archivos exclusivos de Windows y Android.
- Los tests que inyectan teclado/ratón/mando se niegan a correr fuera de un Xvfb aislado.

### Fixes
- Compila con GCC 16 (`std::isnan`, `std::fpclassify`).
- AppImage sin librerías corruptas (el `patchelf` de linuxdeploy dejaba inservibles las librerías con RELR).

## [Unreleased]
- ROM info now always shows even if "hide advanced options" is checked
- If emulator runs into permanent loop, it will no longer end emulation

## [3.0.1] - June 17, 2021

## [3.0.0] - May 26, 2021
### Added
- GLideN64 has been added and you can select it as the default plugin in the welcome screen
- New audio plugin
- New input plugin
- Added enhancements functionality
- Added Shygoo's debugger code
- Added the ability to change defaults

### Changed
- Saves now have their own unique directory
- Cheat system has been completely rebuilt
- Project64 is now large address aware
- Default compiler is now Visual Studio 2015

### Fixes
- Fixed FPU issue
- Fix issues in key assignment

### Removed
- N/A

## [2.3.2] - January 23, 2017

## [2.3.1] - October 2, 2016

## [2.3] - August 12, 2016

## [2.2] - March 30, 2015

## [2.1] - March 29, 2015

## [2.0] - Unknown date

## [1.7] - Unknown date
- Changes unknown, but first major open-source release
- Major updates to the core

## [1.6.1] - Unknown date
- Last update of the Jabo plugins
- Minor update

## [1.6] - Unknown date
- Last major release before major changes and open-source release in 1.7

## [1.1 - 1.5] - Unknown date
- Changes unknown currently

## [1.0] - May 26, 2001
- First release!