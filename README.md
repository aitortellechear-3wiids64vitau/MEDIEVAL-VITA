# Reino de Bolsillo — Constructor Medieval 3D (PS Vita Nativo + Web 960×544)

Juego de construcción de ciudades medievales en 3D con mundo natural de **384×384** (ríos, lagos, cordilleras nevadas, desierto y bosques silvestres), **modo Rey a caballo** con colisiones físicas, **Panel Táctil Trasero de PS Vita** y música ambiental medieval D-Dorian + SFX.

Incluye **dos versiones completas**:
1. **Juego nativo PS Vita (`.vpk` en `/vita/`)**: C++17 puro con VitaSDK (`SceDisplay`, `SceCtrl`, `SceTouch` frontal/trasero, `SceAudioOut`, guardado en `ux0:data/ReinoDeBolsillo/reino.bin`). No requiere `libshacccg.suprx`.
2. **Prototipo Web 3D (`index.html`)**: Versión Three.js con salas privadas multijugador y compatibilidad navegador/móvil.

## Descargar o Compilar el `.vpk` de PS Vita en GitHub

### Opción Automática (GitHub Actions + Releases)
1. Sube este proyecto a tu repositorio en GitHub (`main` o `master`).
2. GitHub ejecutará automáticamente `.github/workflows/build-vita-vpk.yml` usando `vitasdk/vitasdk:latest`.
3. Descarga **`ReinoDeBolsillo.vpk`** directamente desde:
   - La sección **Releases → `vpk-latest`** de tu repositorio, o
   - La pestaña **Actions → Compilar PS Vita VPK → Artifacts → `ReinoDeBolsillo-PSVita-VPK`**.
4. Copia `ReinoDeBolsillo.vpk` a `ux0:` en tu PS Vita e instálalo con **VitaShell**.

### Compilación local del `.vpk` (con VitaSDK instalado)
```bash
cmake -S vita -B build-vita -DCMAKE_BUILD_TYPE=Release
cmake --build build-vita -j
```
El paquete instalable quedará generado en `build-vita/ReinoDeBolsillo.vpk`.

## Cómo compilar la versión Web en GitHub

### Opción 1 — Automático con GitHub Actions (sin instalar nada en tu PC)
1. En **Settings → Pages → Build and deployment → Source**, selecciona **GitHub Actions**.
2. El workflow `.github/workflows/deploy.yml` compila con `npm run build`, publica en **GitHub Pages** y guarda el `.zip` en **Artifacts → `reino-de-bolsillo-dist`**.

### Opción 2 — Compilación local Web
```bash
npm install
npm run build
```
La compilación lista para subir queda generada en la carpeta `dist/`.

## Controles (PS Vita / Teclado + Ratón / Táctil)
- **Stick Izq / `WASD` / Flechas / Panel Trasero (`T`):** Mover cámara o caminar/galopar con El Rey
- **Stick Der / `IJKL` / Clic derecho:** Orbitar cámara 360° e inclinar
- **Gatillos L/R / Rueda / `+` `-` / Barra zoom trasera:** Zoom
- **Botón ✕ / Clic Izquierdo / `Enter`:** Colocar edificio o pintar terreno
- **Botón △ / `R`:** Rotar pieza 90°
- **Botón ○ / `Esc` / `Retroceso`:** Modo demolición (edificios y flora silvestre)
- **Botón □ / `Tab`:** Modo Foto (ocultar/mostrar HUD)
- **`F`:** Alternar entre **Modo Arquitecto** y **Modo Rey**
- **`H`:** Montar / Desmontar del Caballo Real (`Shift` para galopar)
- **`M`:** Activar / Pausar música ambiental medieval
