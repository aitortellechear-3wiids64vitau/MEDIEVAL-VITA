# Reino de Bolsillo — Constructor Medieval 3D (PS Vita, Nintendo 3DS, Wii U y Web)

Juego de construcción de ciudades medievales en 3D con mundo natural de **384×384** (ríos, lagos, cordilleras nevadas, desierto y bosques silvestres), **27 herramientas de construcción**, **Modo Rey a caballo** con colisiones físicas, **audio D-Dorian acústico + SFX**, y **Multijugador Wi-Fi LAN**.

Incluye **cuatro versiones completas**:
1. **PS Vita (`.vpk` en `/vita/`)**: C++17 nativo con VitaSDK, Panel Táctil Frontal/Trasero, audio 48 kHz sin cortes, **Multijugador Wi-Fi LAN (Host / Unirse / Bot IA)** y guardado en `ux0:data/ReinoDeBolsillo/reino.bin`.
2. **Nintendo 3DS (`.3dsx` en `/3ds/`)**: Doble pantalla nativa (Superior 3D 400×240 + Táctil Inferior 320×240 con minimapa e iconos 26×26), audio DSP `ndsp`, soporte Circle Pad / C-Stick y guardado en `sdmc:/3ds/ReinoDeBolsillo/reino.bin`.
3. **Nintendo Wii U (`.wuhb` y `.rpx` en `/wiiu/`)**: Salida simultánea GamePad + TV (`OSScreen`), controles táctiles VPAD, audio `sndcore2` y guardado en SD (`wiiu/ReinoDeBolsillo/reino.bin`).
4. **Versión Web 3D (`index.html`)**: Three.js jugable en navegador.

## Descargas Automáticas (GitHub Actions + Releases)
Al subir cambios a `main` o `master`, GitHub compila automáticamente las 3 consolas:
- **PS Vita (`ReinoDeBolsillo.vpk`)**: en **Releases → `vpk-latest`** o **Actions → `ReinoDeBolsillo-PSVita-VPK`**. Copia el `.vpk` a `ux0:` e instálalo con **VitaShell**.
- **Nintendo 3DS (`ReinoDeBolsillo.3dsx`)**: en **Releases → `consoles-latest`** o **Actions → `ReinoDeBolsillo-3DS`**. Cópialo a `sdmc:/3ds/ReinoDeBolsillo.3dsx` y ábrelo con **Homebrew Launcher**.
- **Nintendo Wii U (`ReinoDeBolsillo.wuhb` / `.rpx`)**: en **Releases → `consoles-latest`** o **Actions → `ReinoDeBolsillo-WiiU`**. Copia `.wuhb` a `sdmc:/wiiu/apps/` (Aroma) o `.rpx` (Tiramisu/Cemu).

## Multijugador Wi-Fi LAN en PS Vita
- Pulsa el botón **`SALA`** en la barra superior (o desde el Menú de Pausa).
- **Anfitrión (Host):** pulsa **`CREAR SALA`** y comparte tu IP local o Código de Sala (`VITA-XXXX`).
- **Invitado (Join):** ajusta la IP del anfitrión con D-Pad o tocando las casillas y pulsa **`UNIRSE A IP`**.
- **Modo Solo / Bot Compañero IA:** activa el bot aliado dentro de `SALA` para probar la construcción cooperativa en solitario.

## Controles Principales
- **Stick Izquierdo / Circle Pad:** Mover cursor de construcción o cabalgar con El Rey
- **Stick Derecho / C-Stick / Gatillos L-R:** Orbitar e inclinar cámara 3D
- **✕ / Botón A:** Colocar edificio o pintar terreno continuo
- **△ / Botón X:** Rotar pieza 90°
- **○ / Botón B:** Alternar modo demolición (o galopar a caballo en Modo Rey)
- **START / Botón Y:** Alternar entre Modo Arquitecto y Modo Rey (SELECT / MINUS para montar a caballo)
