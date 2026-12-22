# Horizon Runtime — implementación por etapas

## Objetivo

Ejecutar Minecraft: Java Edition de forma nativa en Orbis/PS4. El frontend de Horizon seguirá siendo C++/SDL2 y el core de gestión seguirá siendo Rust. La JVM es un componente separado: no se reemplaza Java por Rust.

## Base técnica elegida

La primera base a evaluar es el port OpenJDK para Orbis mantenido por CyreneLauncher, junto con su runner JNI y sus adaptaciones gráficas. No se copiarán binarios ni código de terceros sin conservar sus licencias, avisos y revisiones exactas. Antes de integrar componentes se fijará un commit/release y se verificará su procedencia.

Referencias:
- https://github.com/CyreneLauncher/orbis-openjdk
- https://github.com/CyreneLauncher/CyreneLauncher/tree/main/orbis-java-app
- https://github.com/CyreneLauncher/CyreneLauncher/blob/main/orbis-java-app/README.md

## Alcance y límites conocidos

- OpenJDK 17/21/25 tiene ports publicados para Orbis; cada versión de Minecraft requiere una versión mínima de Java distinta.
- El runner de referencia usa la JNI Invocation API, carga una aplicación Java y proporciona servicios de pantalla/entrada.
- Minecraft no funciona con la JVM sola: necesita bibliotecas nativas compatibles, especialmente LWJGL, además de gráficos, audio, entrada y red.
- La documentación del runner de referencia enumera un perfil LWJGL exacto para Minecraft 1.18.2 (LWJGL 3.2.2). Eso lo convierte en el primer candidato de prueba, no en una promesa de compatibilidad completa.
- El runtime y el frontend Horizon todavía no están integrados. No habilitar PLAY hasta que el arranque real de la JVM y una prueba gráfica se completen en una PS4.

## Hitos

### R0 — JVM independiente
1. Fijar las revisiones del OpenJDK Orbis y runner JNI.
2. Compilar/obtener JDK 17 con sus módulos nativos compatibles.
3. Crear un runner mínimo que ejecute HelloWorld y guarde log.
4. Validar el PKG y probarlo en la PS4 real.

Criterio de salida: la consola ejecuta una clase Java y el log confirma versión de Java, arquitectura y salida correcta.

### R1 — gráficos y LWJGL
1. Integrar el bundle de gráficos Orbis compatible con la revisión de OpenJDK.
2. Ejecutar una prueba de ventana/contexto y entrada.
3. Validar el perfil LWJGL 3.2.2 de Minecraft 1.18.2.
4. Medir memoria y estabilidad en PS4 Slim.

Criterio de salida: una aplicación Java crea el contexto gráfico y renderiza en la consola sin bloquear ni cerrar el proceso.

### R2 — Minecraft mínimo
1. Resolver el manifiesto de una versión concreta y su classpath.
2. Comprobar la versión mínima de Java y las bibliotecas nativas requeridas.
3. Lanzar el cliente con argumentos reproducibles y registrar stdout/stderr.
4. Probar menú, mundo local, guardado y cierre.

### R3 — integración Horizon
1. Convertir el runner en un componente invocable desde Horizon.
2. Pasar la ruta de instancia, versión, classpath y opciones JVM mediante una interfaz validada.
3. Mostrar errores/logs en la UI y recuperar el launcher al cerrar Minecraft.
4. Habilitar PLAY solo para perfiles que hayan superado pruebas en hardware.

## Seguridad y distribución

- No descargar ni ejecutar JARs arbitrarios desde rutas no verificadas.
- Verificar hashes de runtimes, bibliotecas y archivos descargados.
- Respetar licencias de OpenJDK, Mesa, LWJGL, SDL, OpenAL y demás dependencias.
- No incluir cuentas, tokens ni credenciales en el PKG o en CI.
- Una compilación exitosa no sustituye una prueba en la consola.
