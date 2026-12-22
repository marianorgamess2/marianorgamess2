# Hoja de ruta técnica de Horizon

## Fase 0 — cadena de compilación
- [x] Compilar el ejemplo nativo de Orbis.
- [x] Generar PKG mediante GitHub Actions.
- [x] Verificar encabezado SELF y metadatos básicos del PKG.
- [ ] Validar cada build en una PS4 real.

## Fase 1 — launcher nativo SDL2
- [x] Pantallas Inicio, Importar y Ajustes.
- [x] Navegación por teclado.
- [x] Eventos de cruceta SDL mediante `SDL_JOYHATMOTION`.
- [x] Acciones de mando Cross/Circle.
- [x] Mouse en Inicio y Ajustes, con acción de importar desde la pantalla Importar.
- [ ] Prueba completa de todos los botones con DualShock 4 en hardware.
- [ ] Integrar el logo personalizado en icon0/PKG.

## Fase 2 — gestión de datos
- [x] Buscar `.minecraft` y `minecraftps4` en `/data/pkg`, `/data` y montajes USB.
- [x] Validar `assets`, `libraries` y `versions`.
- [x] Copiar carpetas y rechazar symlinks/archivos especiales.
- [ ] Hacer importación transaccional con staging, rollback y comprobación de espacio libre.
- [ ] Integrar el importador ZIP Rust en el ejecutable Orbis.
- [ ] Persistir y editar la ruta desde Ajustes en PS4.

## Fase 3 — core Rust
- [x] Importador ZIP independiente con validación de rutas y límites.
- [x] Pruebas unitarias de estructura válida, ZIP incompleto y path traversal.
- [ ] Definir ABI C estable para frontend PS4.
- [ ] Compilar Rust para un target compatible con Orbis y enlazarlo al PKG.
- [ ] Ejecutar pruebas del core integrado en hardware.

## Fase 4 — ejecución de Minecraft
- [ ] Resolver renderizado, audio, entrada, memoria, archivos y red para Minecraft Java 26.3.
- [ ] Implementar el lanzamiento real.
- [ ] No habilitar PLAY hasta superar pruebas reales de arranque en hardware.

## Fase 5 — runtime Java para Orbis: Minecraft 26.3
- [x] Confirmar Java 25 como requisito de 26.3.
- [x] Confirmar el cambio de GLFW a SDL3 en 26.3.
- [x] Fijar el artefacto candidato OpenJDK 25 Orbis y su SHA-256 en `runtime/runtime.lock.json`.
- [ ] R0: integrar runner JNI y ejecutar HelloWorld Java 25 en PS4 real.
- [ ] R1: validar SDL3, gráficos, entrada y audio en PS4.
- [ ] R2: resolver bibliotecas y ejecutar el cliente vanilla 26.3.
- [ ] R3: integrar el runner en Horizon y habilitar PLAY tras pruebas reales.

Detalle técnico y criterios de salida: [docs/RUNTIME.md](RUNTIME.md).

## Nota de arquitectura

Rust seguirá siendo el núcleo de gestión de Horizon. El frontend PS4 actual es C++/SDL2 y todavía no enlaza el crate Rust. Minecraft Java Edition requiere su propio runtime compatible; Rust no convierte el cliente Java en código Rust ni reemplaza la JVM.
