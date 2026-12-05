# Reino de Bolsillo — Constructor Medieval 3D (Target PS Vita 960×544)

Prototipo jugable de construcción de ciudades medievales en 3D con **Three.js**, mundo natural de **384×384** con ríos, lagos, cordilleras nevadas, desierto y bosques silvestres, **modo Rey a caballo** con colisiones físicas, **Panel Táctil Trasero de PS Vita**, audio ambiental medieval + SFX y **salas privadas multijugador**.

## Cómo compilar y jugar en GitHub en 2 minutos

### Opción 1 — Automático con GitHub Actions (sin instalar nada en tu PC)
1. Crea un repositorio nuevo en GitHub y sube todos los archivos del proyecto (arrastrando la carpeta en la web de GitHub o haciendo `git push` a `main` o `master`).
2. Ve a **Settings → Pages → Build and deployment → Source** y selecciona **GitHub Actions**.
3. En la pestaña **Actions**, GitHub ejecutará `.github/workflows/deploy.yml` automáticamente:
   - Compilará el juego con `npm run build` (funciona aunque no exista `package-lock.json`).
   - Publicará la web lista para jugar en tu enlace de **GitHub Pages**.
   - Adjuntará el paquete compilado **`reino-de-bolsillo-dist`** para descargarlo en `.zip` si quieres alojarlo en otro servidor.

### Opción 2 — Sin compilación (1 solo archivo)
`index.html` es completamente autocontenido (usa Three.js vía CDN). Si activas **Settings → Pages → Deploy from a branch (`main` / `root`)**, o si subes únicamente `index.html`, funciona directamente sin ejecutar Node ni Vite.

### Opción 3 — Compilación local en 2 comandos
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
