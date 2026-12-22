# Horizon Launcher — PS4

Proyecto para PS4 14.02 + GoldHEN, desarrollado desde celular usando GitHub y GitHub Actions.

## Estado actual

- [x] Repositorio y compilación en la nube configurados.
- [x] Primer código nativo Orbis: prueba de arranque Horizon.
- [x] Workflow que intenta compilar y empaquetar un PKG de prueba.
- [ ] Compilación ejecutada y PKG descargable.
- [ ] Interfaz gráfica real.
- [ ] Importador ZIP seguro para .minecraft.
- [ ] Memoria de la ruta de instalación.
- [ ] Acceso USB y almacenamiento persistente.
- [ ] Teclado, mouse y DualShock 4.
- [ ] Cliente Minecraft compatible con Orbis.

## Generar el primer PKG

1. Abrí la pestaña **Actions**.
2. Elegí **Build Horizon PS4 boot test**.
3. Tocá **Run workflow** y confirmá.
4. Esperá que termine.
5. Si el trabajo queda verde, abrí la ejecución y descargá el artefacto `horizon-ps4-boot-test`.

También se ejecuta automáticamente cuando se modifican los archivos del proyecto.

## Qué hace el primer PKG

El primer hito es deliberadamente pequeño: un proceso nativo Orbis que escribe un mensaje de diagnóstico y permanece abierto. Sirve para probar la toolchain, el empaquetado y el arranque en hardware. **No es todavía el launcher gráfico, no extrae Minecraft y no ejecuta el juego.**

## Importante sobre Rust y Minecraft

La aplicación final apunta a tener la lógica del launcher en Rust, pero primero estamos validando la toolchain nativa de PS4. No damos por hecho que un binario Rust de PC pueda ejecutarse en Orbis. Minecraft Java tampoco se convierte automáticamente a Rust: hace falta un cliente/runtime que funcione en PS4, una tarea separada y todavía no resuelta.

## Equipo de trabajo

- Celular: editar y descargar archivos desde GitHub.
- GitHub Actions: compilar en la nube.
- USB: transferir el PKG.
- PS4: instalar y probar con el entorno homebrew disponible.
