# Hoja de ruta técnica

## Fase 0 — validar el entorno
- Compilar el ejemplo oficial mínimo de Orbis.
- Empaquetar un PKG.
- Instalarlo y comprobar que la PS4 lo inicia.

## Fase 1 — launcher nativo
- Crear la aplicación Horizon propia.
- Dibujar una pantalla inicial y menú.
- Integrar eventos de mando, teclado y mouse usando APIs soportadas por Orbis.
- Probar cada cambio con un PKG.

## Fase 2 — gestión de archivos
- Enumerar dispositivos USB con rutas reales de Orbis.
- Elegir ZIP desde la interfaz.
- Extraer a una carpeta temporal con protección contra Zip Slip.
- Validar .minecraft/assets, libraries y versions.
- Guardar la ruta de instalación de forma persistente.

## Fase 3 — cliente de juego
- Investigar un runtime/cliente Minecraft compatible con Orbis.
- Resolver renderizado, audio, entrada, red, memoria y compatibilidad de versión.
- No habilitar JUGAR hasta que el cliente arranque realmente.

## Lenguaje
El launcher apunta a Rust, pero primero se valida la cadena nativa de PS4. Rust necesita un target y runtime adecuados para Orbis; no se debe asumir que un binario Rust de PC funciona en PS4.
