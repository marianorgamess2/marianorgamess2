# Horizon Runtime — Minecraft Java Edition 26.3

## Objetivo y requisitos confirmados

El objetivo de este runtime es **Minecraft: Java Edition 26.3** para PS4/Orbis x86-64.

- Minecraft 26.1 y posteriores requieren **Java 25**; 26.3 hereda ese requisito.
- Las notas oficiales de 26.3 indican que Minecraft cambió su backend de ventana/entrada de GLFW a **SDL3**.
- Por lo tanto, el perfil LWJGL 3.2.2/GLFW documentado para Minecraft 1.18.2 NO sirve como perfil de 26.3. No se reutilizará ni se habilitará por error.
- La JRE 25 de Orbis de CyreneLauncher es un candidato de JVM, no una prueba de que el cliente 26.3 funcione en PS4.

Fuentes:
- https://www.minecraft.net/en-us/article/minecraft-java-edition-26-3
- https://www.minecraft.net/en-us/article/minecraft-java-edition-26-1
- https://github.com/CyreneLauncher/orbis-openjdk
- https://github.com/CyreneLauncher/CyreneLauncher/tree/main/orbis-java-app

## Base de runtime fijada

Primera dependencia para evaluar: artefacto **jre25-orbis-x86_64.tar.xz** publicado por CyreneLauncher.

- Release: https://github.com/CyreneLauncher/orbis-openjdk/releases/tag/download
- Archivo: jre25-orbis-x86_64.tar.xz
- Tamaño comprimido publicado: 25,953,632 bytes
- SHA-256 del manifiesto `SHA256SUMS`: 9ef2775f2583f5fa4d3caca9ac9e6f092380c8c3c418a390db52cb8186694af2
- Commit fuente declarado por la release: 82edc43c2020f675d44d133d6f27f5d28e675be9
- Manifiesto local: runtime/runtime.lock.json

La descarga se valida contra el manifiesto `SHA256SUMS` de la release, cuyo propio SHA-256 está fijado en `runtime/runtime.lock.json`, antes de extraerla. El workflow prepara el JRE y lo incorpora al PKG bajo `assets/runtime25`, junto con la licencia y la referencia a la revisión fuente. En el primer PLAY con los archivos 26.3 presentes, Horizon copia el runtime a `/data/horizon/runtime25` y verifica los tres componentes requeridos. Esto instala los archivos; todavía no prueba que la JVM arranque en la consola.

## Arquitectura Horizon

- **Rust:** gestión de instancias, verificación de archivos, configuración, resolución de argumentos, límites de memoria y coordinación del proceso.
- **Runner Orbis nativo:** puente JNI Invocation API para iniciar la JVM Java 25.
- **Minecraft 26.3:** cliente Java original; no se reescribe ni se convierte a Rust.
- **Gráficos/entrada/audio:** port nativo compatible con el backend SDL3 de 26.3, además de la ruta gráfica Orbis. No asumir compatibilidad GLFW.
- **Frontend actual:** C++/SDL2; todavía no está enlazado con el crate Rust.

El runner de referencia Cyrene usa un eboot nativo, un JAR bootstrap y runtimes instalados por separado. Su documentación pública declara soporte de JVM por JNI y un modo GPU, pero su perfil LWJGL exacto registrado es para Minecraft 1.18.2. Eso no demuestra compatibilidad con 26.3.

## Etapas y criterios de aceptación

### R0 — JVM Java 25 aislada
1. Descargar el runtime fijado en runtime.lock.json en CI.
2. Verificar SHA-256, extraer en un directorio de staging y auditar estructura/licencias.
3. Preparar un runner Orbis mínimo que cargue la JVM por JNI.
4. Ejecutar una clase HelloWorld y escribir versión/arquitectura/resultado en un log.

Criterio de salida: HelloWorld se ejecuta en una PS4 real y el log confirma Java 25. Un build verde de CI no sustituye esta prueba.

### R1 — backend SDL3 y gráficos Orbis para 26.3
1. Auditar la revisión fijada de sdl-orbis y sus APIs SDL3 reales.
2. Identificar el binding nativo SDL3 que usa exactamente Minecraft 26.3 y sus bibliotecas.
3. Construir una prueba Java mínima de creación de ventana/contexto, entrada y cierre.
4. Verificar audio y salida gráfica en hardware.

Criterio de salida: la prueba gráfica/entrada/audio se mantiene estable en la consola. No usar el perfil GLFW de 1.18.2 como sustituto.

### R2 — cliente Minecraft 26.3
1. Resolver el manifiesto oficial de 26.3 y validar hashes/tamaños de bibliotecas.
2. Construir el classpath y los argumentos del cliente sin ejecutar shell ni aceptar rutas arbitrarias.
3. Portar/adaptar solo las bibliotecas nativas que falten y respetar sus licencias.
4. Probar menú, mundo local, guardado, cierre y recuperación de Horizon.

Criterio de salida: cliente vanilla 26.3 llega al menú y carga un mundo en PS4 real.

### R3 — integración Horizon
1. Integrar el runner y el control de instancias con el core Rust mediante una ABI C estable.
2. Mostrar errores y logs desde la interfaz.
3. Activar PLAY solo cuando R0, R1 y R2 hayan pasado en hardware.

## Estado real

- [x] Requisito Java 25 confirmado para 26.3.
- [x] Cambio GLFW → SDL3 confirmado en las notas oficiales 26.3.
- [x] Artefacto candidato OpenJDK 25 Orbis identificado y hash fijado.
- [x] Runtime Java 25 descargado y auditado en CI: SHA-256, rutas seguras, enlaces, procedencia y presencia de `lib/server/libjvm.prx`, `lib/modules` y `lib/orbis-modules.list`.
- [x] Runtime Java 25 fijado, hash corregido y flujo de empaquetado/instalación automática implementado; pendiente confirmar build y prueba física.
- [x] PLAY de Horizon 1.10 realiza preflight de `lib/server/libjvm.prx`, `lib/modules` y `lib/orbis-modules.list` bajo `/data/horizon/runtime25`.\n- [ ] Runner JNI Java 25 compilado dentro del proyecto Horizon.
- [ ] HelloWorld probado en PS4 real.
- [ ] Backend SDL3/graphics/audio validado para Minecraft 26.3.
- [ ] Minecraft 26.3 iniciado en PS4 real.

**Resultado de auditoría CI (22-12-2026):** el workflow `Audit Orbis Java 25 runtime` terminó correctamente en el commit `e9f007cbcaf621ccfa8c7d9a3c3742e1762ddfda`. Esto confirma que el archivo publicado coincide con el hash fijado y contiene los componentes mínimos esperados; no confirma que la JVM arranque en PS4.

**PLAY en 1.10 solo ejecuta preflight; no inicia Java ni Minecraft.** No anunciar ejecución funcional hasta integrar JNI, SDL3 y superar pruebas en hardware.

## Auditoría del runner JNI de referencia (22-12-2026)

Se inspeccionó el código público de `CyreneLauncher/CyreneLauncher/orbis-java-app`:

- El ejecutable nativo no llama a `execve(java)`: carga la JVM Orbis como PRX desde `<java_home>/lib/server/libjvm.prx`.
- Resuelve el símbolo `JNI_CreateJavaVM` mediante `sceKernelDlsym` y crea la VM usando la JNI Invocation API.
- El runner usa un bootstrap Java (`app.jar`) compilado con `--release 17`, separado del JRE seleccionado.
- El README documenta configuración de `java_home`, JAR, directorio de trabajo, logs, opciones JVM y modo GPU.
- La documentación del propio proyecto limita su perfil LWJGL/GPU probado a una configuración de Minecraft 1.18.2. No es válido asumir que sirve para 26.3.

### Decisión de integración para Horizon 1.10

No copiar el ejecutable ni incorporar el código del runner sin revisar primero su licencia, dependencias y revisiones exactas. La ruta técnica correcta para R0 es portar/adaptar el patrón JNI anterior a un módulo nativo pequeño de Horizon, manteniendo el bootstrap y el runtime como componentes separados. El cargador debe validar rutas y archivos antes de cargar la PRX, registrar el resultado de `sceKernelDlsym`, informar el código de retorno de `JNI_CreateJavaVM` y cerrar la VM de forma controlada.

### Bloqueos que siguen abiertos

1. Revisar licencia y procedencia de cada archivo que se pretenda reutilizar.
2. Determinar la estructura real del JRE 25 exportado y validar en CI la presencia de la PRX, módulos y bibliotecas requeridas.
3. Implementar el runner R0 en el árbol de Horizon y enlazarlo con el SDK Orbis.
4. Ejecutar HelloWorld en PS4 física antes de integrar el cliente de Minecraft.
5. SDL3/LWJGL/OpenGL/audio para 26.3 continúa siendo un trabajo independiente; JNI por sí solo no proporciona compatibilidad gráfica.
