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
- [x] Comprobar la copia al terminar.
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
- [ ] Identificar un runtime/cliente que pueda ejecutarse legal y técnicamente en Orbis.
- [ ] Resolver renderizado, audio, entrada, memoria, archivos y red.
- [ ] Implementar el lanzamiento real.
- [ ] No habilitar PLAY hasta superar pruebas de arranque reales.

## Nota de arquitectura

La lógica compartida del launcher/importador está en Rust. El frontend PS4 actual es C++/SDL2 y todavía no enlaza el crate Rust. Minecraft Java Edition requiere su propio runtime compatible; escribir el launcher en Rust no convierte Java en Rust ni resuelve por sí solo la ejecución en Orbis.


## Fase 5 — runtime Java para Orbis
- [ ] R0: ejecutar HelloWorld con OpenJDK Orbis mediante JNI runner.
- [ ] R1: validar gráficos, entrada y perfil LWJGL 3.2.2.
- [ ] R2: ejecutar Minecraft 1.18.2 como primera versión candidata.
- [ ] R3: integrar runner en Horizon y habilitar PLAY solo tras pruebas reales.

Detalle técnico y criterios de salida: [docs/RUNTIME.md](RUNTIME.md).
