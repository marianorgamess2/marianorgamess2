# Horizon Launcher — PS4

Proyecto homebrew para PS4 con GoldHEN. Objetivo de compatibilidad: firmware 14.04, 14.02 y anteriores; el soporte efectivo debe confirmarse en hardware. El desarrollo y las compilaciones se realizan en GitHub Actions para poder trabajar desde un celular.

## Versión 1.03 — primera interfaz gráfica

- [x] Repositorio y compilación en la nube.
- [x] Código de arranque Orbis con comprobaciones básicas.
- [x] Verificación del encabezado SELF y del artefacto PKG en CI.
- [ ] Instalación y ejecución confirmadas en PS4 14.02.
- [x] Primera interfaz gráfica SDL2 con Inicio, Importar y Ajustes.\n- [x] Modelo de navegación (Inicio/Importar/Ajustes) y guardado versionado de la ruta seleccionada.
- [ ] Importador ZIP de la carpeta .minecraft.
- [ ] Guardado de la ubicación elegida.
- [x] Navegación inicial con DualShock 4, teclado y mouse.
- [ ] Cliente/runtime Minecraft compatible con Orbis.

## Qué incluía 1.01

La 1.01 es una compilación de validación: arranca un proceso nativo Orbis, ejecuta comprobaciones sencillas y muestra mensajes de diagnóstico. **Todavía no es el launcher gráfico y no ejecuta Minecraft.** El PKG no incluye archivos propietarios del juego.

El workflow inspecciona que el ejecutable tenga el encabezado SELF esperado y que el empaquetador genere el PKG con el identificador de contenido previsto. Esas verificaciones de CI no sustituyen la prueba en una PS4 real.

## Estado y próximas etapas

1. Crear la interfaz gráfica del launcher y la navegación con mando.
2. Añadir soporte de teclado y mouse.
3. Implementar selección de USB, lectura del ZIP, extracción segura y validación de .minecraft.
4. Guardar la ruta elegida y permitir volver a detectarla.
5. Investigar e integrar un runtime/cliente que realmente pueda ejecutarse en Orbis. Minecraft Java no se convierte automáticamente a Rust: esta es la parte técnica más grande y todavía no está resuelta.

## Compilar

En GitHub: **Actions → Build Horizon Launcher 1.03 PS4 validation → Run workflow**. Cuando termine correctamente, descargar el artefacto `horizon-launcher-1.03-ps4`.

Un resultado verde significa que la compilación y las comprobaciones automáticas pasaron; la compatibilidad final solo queda confirmada cuando se instala y abre en la PS4.
\n\nLa compilación 1.03 carga FreeType antes de crear la ventana SDL2 y comprueba los módulos de sistema incluidos en el PKG. El empaquetador actual establece `SYSTEM_VER=0`, que evita declarar un requisito mínimo superior, pero no garantiza por sí solo compatibilidad con todos los firmwares. La compilación automática tampoco sustituye la prueba en una PS4 real.\n