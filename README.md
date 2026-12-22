# Horizon Launcher — PS4

Launcher homebrew para PS4 con GoldHEN. El desarrollo y las compilaciones se realizan en GitHub Actions para poder trabajar desde un celular.

## Estado de la versión 1.10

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
- [ ] Runtime Java 25 compatible con Orbis.
- [ ] Backend SDL3/gráficos/audio compatible con Minecraft 26.3.
- [ ] Lanzamiento real de Minecraft 26.3 y prueba en PS4 real.

## Qué hace actualmente

El menú **Import Data** busca carpetas llamadas `.minecraft` o `minecraftps4` que contengan `assets`, `libraries` y `versions`. Si encuentra una, copia su contenido a:

```
/data/horizon/.minecraft
```

La copia comprueba errores de lectura/escritura y vuelve a validar las carpetas obligatorias. La copia no es todavía transaccional: ante un corte de energía o falta de espacio puede quedar una carpeta parcial, por lo que conviene conservar el original.

El core Rust tiene un importador ZIP seguro para el host, con límites de entradas/tamaño y protección contra rutas peligrosas. **Ese módulo todavía no está enlazado al binario Orbis**, por lo que el menú PS4 actual no extrae ZIP directamente.

## Lo que todavía no funciona

**PLAY todavía no inicia Minecraft.** En 1.10, PLAY comprueba los archivos `lib/server/libjvm.prx`, `lib/modules` y `lib/orbis-modules.list` en `/data/horizon/runtime25` y muestra un diagnóstico. El cargador JNI todavía no está integrado. El objetivo de desarrollo es Minecraft Java Edition **26.3**, que requiere Java 25 y cambió su backend de ventana/entrada de GLFW a SDL3. Por eso no alcanza con reutilizar el perfil GLFW/LWJGL preparado para versiones antiguas.

El candidato de JVM es OpenJDK 25 para Orbis de CyreneLauncher; falta auditarlo, integrarlo y probarlo en consola. También falta validar SDL3, gráficos, audio, entrada, memoria y red. Consulta [docs/RUNTIME.md](docs/RUNTIME.md) para las etapas y el hash fijado.

## Compilar

En GitHub: **Actions → Build Horizon Launcher 1.10 PS4 → Run workflow**. Descarga el artefacto `horizon-launcher-1.10-ps4` cuando termine correctamente.

El workflow verifica el formato SELF y el empaquetado del PKG. Un build verde confirma que pasó la compilación y las comprobaciones automáticas; no demuestra por sí solo que el PKG arranque en una PS4 real. La prueba de hardware sigue siendo necesaria.
