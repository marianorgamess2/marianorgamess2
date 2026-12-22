# Horizon Launcher — PS4

Launcher homebrew para PS4 con GoldHEN. El desarrollo y las compilaciones se realizan en GitHub Actions para poder trabajar desde un celular.

## Estado de la versión 1.09

- [x] Interfaz nativa SDL2 para PS4.
- [x] Búsqueda recursiva de carpetas `.minecraft` y `minecraftps4` en `/data/pkg`, `/data` y unidades USB montadas.
- [x] Comprobación de las carpetas `assets`, `libraries` y `versions` antes de importar.
- [x] Copia de carpetas con límites de profundidad/entradas y rechazo de enlaces simbólicos y archivos especiales.
- [x] Mensajes de estado visibles en Inicio e Importar.
- [x] Navegación con teclado y eventos de cruceta SDL (`SDL_JOYHATMOTION`).
- [x] Mouse en Inicio y Ajustes, y acción de importar con click.
- [x] Ajustes con opción de volver a buscar en dispositivos.
- [x] Core Rust independiente con importador ZIP, validación y pruebas unitarias.
- [ ] Enlace del core Rust dentro del ejecutable Orbis.
- [ ] Importación ZIP funcional desde el menú PS4.
- [ ] Guardado de configuración de la ruta desde el frontend PS4.
- [ ] Runtime Minecraft compatible con Orbis y lanzamiento real del juego.
- [ ] Prueba de la versión 1.09 en PS4 real.

## Qué hace actualmente

El menú **Import Data** busca carpetas llamadas `.minecraft` o `minecraftps4` que contengan `assets`, `libraries` y `versions`. Si encuentra una, Cross copia su contenido a:

```
/data/horizon/.minecraft
```

La copia comprueba errores de lectura/escritura y vuelve a validar las carpetas obligatorias. Si falla, muestra un mensaje en pantalla. La copia no es todavía transaccional: ante un corte de energía o falta de espacio puede quedar una carpeta parcial, por lo que conviene conservar el original.

El core Rust tiene un importador ZIP seguro para el host, con límites de entradas/tamaño y protección contra rutas peligrosas. **Ese módulo todavía no está enlazado al binario Orbis**, por lo que el menú PS4 actual no extrae ZIP directamente.

## Lo que todavía no funciona

**PLAY no inicia Minecraft.** El launcher no tiene todavía un runtime/cliente Minecraft que pueda ejecutarse en Orbis. El core del launcher está escrito en Rust, pero Minecraft Java Edition no se convierte automáticamente a Rust. La compatibilidad del runtime, gráficos, audio, entrada, memoria y red sigue siendo trabajo pendiente.

## Compilar

En GitHub: **Actions → Build Horizon Launcher 1.09 PS4 → Run workflow**. Descarga el artefacto `horizon-launcher-1.09-ps4` cuando termine correctamente.

El workflow verifica el formato SELF y el empaquetado del PKG. Un build verde confirma que pasó la compilación y las comprobaciones automáticas; no demuestra por sí solo que el PKG arranque en una PS4 real. La prueba de hardware sigue siendo necesaria.
