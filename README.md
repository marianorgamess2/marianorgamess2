# Horizon Launcher — PS4

Proyecto de desarrollo para PS4 14.02 + GoldHEN. El repositorio usa GitHub Actions para compilar desde la nube; no hace falta una PC local.

## Estado real

- [x] Repositorio preparado.
- [x] Compilación en GitHub Actions configurada.
- [ ] Primer PKG de prueba de arranque.
- [ ] Interfaz propia Horizon.
- [ ] Importador ZIP seguro para .minecraft.
- [ ] Guardado de la ruta y detección de USB.
- [ ] Entrada teclado, mouse y DualShock 4.
- [ ] Cliente Minecraft compatible con Orbis.

## Primer objetivo

El primer workflow compila el ejemplo mínimo `hello` del bundle Orbis SDK y genera un PKG de prueba. Es una prueba de toolchain/instalación, **no es todavía el launcher Horizon ni ejecuta Minecraft**.

## Cómo generar el PKG

1. Abrí la pestaña **Actions** de este repositorio.
2. Elegí **Build PS4 test PKG**.
3. Tocá **Run workflow**.
4. Esperá a que termine en verde.
5. Abrí la ejecución y descargá el artefacto `horizon-ps4-test-pkg`.
6. Copiá el archivo `.pkg` a un USB FAT32 o exFAT y probá instalarlo en la PS4 mediante el método homebrew que ya utilizás.

Si falla, compartí una captura de la sección roja del log de Actions.

## Toolchain

El workflow fija el bundle `orbis-sdk-v1` y verifica su SHA-256 antes de usarlo. El bundle trae OpenOrbis, overlay, scripts de empaquetado y ejemplos. El workflow usa el ejemplo de arranque para validar primero el entorno antes de sumar código propio.

## Rust

La meta del proyecto sigue siendo un launcher con lógica en Rust. El primer PKG es deliberadamente una prueba nativa mínima en C/C++ porque todavía no hay un target Rust/Orbis establecido en este repositorio. No se afirma que Rust ya compile para PS4 ni que el cliente Minecraft esté resuelto.
