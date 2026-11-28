# Changelog
All notable changes to this project will be documented in this file. Entries before Vortex64 describe the Project64 releases the core comes from.

Minor note: Before version 4.0, the changelog didn't exist, and the changelog that did exist that was implemented after version 2.3.2 was very basic and version history before that was 99% guessed. So after 4.0 we hope for that to change!

This project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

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