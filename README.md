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
- [ ] Runner JNI Orbis integrado y probado con Java 25.
- [ ] Backend SDL3/LWJGL/Mesa/OpenGL/audio compatible con Minecraft 26.3.
- [ ] Lanzamiento real de Minecraft 26.3 y prueba en PS4 real.

## Qué hace actualmente

El menú **Import Data** busca carpetas llamadas `.minecraft` o `minecraftps4` que contengan `assets`, `libraries` y `versions`. Si encuentra una, copia su contenido a:

```
/data/horizon/.minecraft
```

La copia comprueba errores de lectura/escritura y vuelve a validar las carpetas obligatorias. La copia no es todavía transaccional: ante un corte de energía o falta de espacio puede quedar una carpeta parcial, por lo que conviene conservar el original.

El core Rust tiene un importador ZIP seguro para el host, con límites de entradas/tamaño y protección contra rutas peligrosas. **Ese módulo todavía no está enlazado al binario Orbis**, por lo que el menú PS4 actual no extrae ZIP directamente.

## Lo que todavía no funciona

**PLAY todavía no inicia Minecraft.** En 1.10, PLAY comprueba la carpeta de versión `versions/26.3/26.3.json`, los recursos del juego y los archivos `lib/server/libjvm.prx`, `lib/modules` y `lib/orbis-modules.list` en `/data/horizon/runtime25`; muestra qué falta, pero todavía no crea la JVM. El cargador JNI todavía no está integrado. El objetivo de desarrollo es Minecraft Java Edition **26.3**, que requiere Java 25 y cambió su backend de ventana/entrada de GLFW a SDL3. Por eso no alcanza con reutilizar el perfil GLFW/LWJGL preparado para versiones antiguas.

El candidato de JVM es OpenJDK 25 para Orbis de CyreneLauncher; falta auditarlo, integrarlo y probarlo en consola. También falta validar SDL3, gráficos, audio, entrada, memoria y red. Consulta [docs/RUNTIME.md](docs/RUNTIME.md) y [docs/MC-26.3-PORTING.md](docs/MC-26.3-PORTING.md) para las etapas y los bloqueos técnicos.

## Compilar

En GitHub: **Actions → Build Horizon Launcher 1.10 PS4 → Run workflow**. Descarga el artefacto `horizon-launcher-1.10-ps4` cuando termine correctamente.

El workflow verifica el formato SELF y el empaquetado del PKG. Un build verde confirma que pasó la compilación y las comprobaciones automáticas; no demuestra por sí solo que el PKG arranque en una PS4 real. La prueba de hardware sigue siendo necesaria.


## Horizon 1.15 — Java 25 loader diagnostics

Version 1.15 adds a PS4-side trace at `/data/horizon/logs/jvm-loader.log` and enables the Orbis OpenJDK native-loader trace at `/data/horizon/logs/orbis-jvm-native.log` when the JVM PRX exports `orbis_set_debug_log`. The trace records the full `libjvm.prx` path, file size and ELF magic, the raw `sceKernelLoadStartModule` handle and start result, runtime configuration, and initializer results.

The build also checks the Java runtime's `build-provenance.json`: its `libc.a` SHA-256 must match the exact Orbis toolchain used for Horizon, and the runtime's packaged file inventory must match its provenance. A mismatch stops packaging rather than shipping a JVM with an unverified ABI.

**Important:** a successful CI build only validates compilation, package contents and provenance. It does not prove that the JVM loads on a physical PS4. The next hardware test must press PLAY once and inspect both logs if loading still fails. Minecraft client startup remains a separate milestone after the JVM smoke test succeeds.
