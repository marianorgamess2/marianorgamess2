#include "jvm_runner.h"

#include <jni.h>
#include <orbis/libkernel.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>

namespace {
constexpr const char* JAVA_HOME = "/data/horizon/runtime25";
constexpr const char* GAME_HOME = "/data/horizon/.minecraft";
constexpr const char* TEMP_HOME = "/data/horizon/tmp";
constexpr const char* BOOTSTRAP_JAR = "/app0/assets/bootstrap.jar";

struct LoadedModule {
    std::string path;
    int32_t handle;
};
static std::vector<LoadedModule> loadedModules;

void report(char* out, std::size_t size, const char* message) {
    if (out && size) std::snprintf(out, size, "%s", message ? message : "UNKNOWN JNI ERROR");
}

bool directoryExists(const char* path) {
    struct stat st {};
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}
bool fileExists(const char* path) {
    struct stat st {};
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

int32_t loadModule(const std::string& path) {
    for (const auto& module : loadedModules)
        if (module.path == path) return module.handle;
    const int32_t handle = static_cast<int32_t>(
        sceKernelLoadStartModule(path.c_str(), 0, nullptr, 0, nullptr, nullptr));
    if (handle < 0) return handle;
    loadedModules.push_back({path, handle});
    return handle;
}

template <typename Function>
Function resolve(int32_t module, const char* name) {
    void* address = nullptr;
    if (sceKernelDlsym(module, name, &address) < 0 || !address) return nullptr;
    return reinterpret_cast<Function>(address);
}

bool configureAndInitialize(int32_t module, const char* label, char* message, std::size_t size) {
    using Configure = int (*)(const char*, const char*, const char*);
    using Initialize = int (*)();
    const auto configure = resolve<Configure>(module, "orbis_configure_runtime_v2");
    const auto initialize = resolve<Initialize>(module, "orbis_run_initializers");
    if (!configure || !initialize) {
        std::snprintf(message, size, "JNI: missing Orbis runtime exports in %s", label);
        return false;
    }
    if (configure(JAVA_HOME, GAME_HOME, TEMP_HOME) != 0) {
        std::snprintf(message, size, "JNI: runtime configuration failed in %s", label);
        return false;
    }
    if (initialize() < 0) {
        std::snprintf(message, size, "JNI: native initializers failed in %s", label);
        return false;
    }
    return true;
}

bool validModuleName(const char* name) {
    if (!name || !*name || std::strlen(name) > 80) return false;
    for (const unsigned char* p = reinterpret_cast<const unsigned char*>(name); *p; ++p)
        if (!(std::isalnum(*p) || *p == '_' || *p == '-')) return false;
    return true;
}

bool loadJdkModules(char* message, std::size_t size, int32_t& jvmHandle) {
    const std::string jvmPath = std::string(JAVA_HOME) + "/lib/server/libjvm.prx";
    if (!fileExists(jvmPath.c_str())) {
        report(message, size, "JNI: libjvm.prx is missing");
        return false;
    }
    jvmHandle = loadModule(jvmPath);
    if (jvmHandle < 0) {
        std::snprintf(message, size, "JNI: cannot load libjvm.prx (0x%x)", unsigned(jvmHandle));
        return false;
    }
    if (!configureAndInitialize(jvmHandle, "libjvm", message, size)) return false;

    const std::string listPath = std::string(JAVA_HOME) + "/lib/orbis-native-modules.list";
    FILE* list = std::fopen(listPath.c_str(), "rb");
    if (!list) {
        report(message, size, "JNI: cannot open lib/orbis-native-modules.list");
        return false;
    }
    char name[128];
    while (std::fgets(name, sizeof(name), list)) {
        name[std::strcspn(name, "\r\n")] = '\0';
        if (!name[0]) continue;
        if (!validModuleName(name)) {
            std::fclose(list);
            report(message, size, "JNI: invalid module name in runtime list");
            return false;
        }
        const std::string path = std::string(JAVA_HOME) + "/lib/lib" + name + ".so";
        if (!fileExists(path.c_str())) {
            std::fclose(list);
            std::snprintf(message, size, "JNI: missing runtime module lib%s.so", name);
            return false;
        }
        const int32_t handle = loadModule(path);
        if (handle < 0) {
            std::fclose(list);
            std::snprintf(message, size, "JNI: cannot load lib%s.so (0x%x)", name, unsigned(handle));
            return false;
        }
        if (!configureAndInitialize(handle, name, message, size)) {
            std::fclose(list);
            return false;
        }
    }
    const bool readOk = !std::ferror(list);
    std::fclose(list);
    if (!readOk) {
        report(message, size, "JNI: error reading runtime module list");
        return false;
    }
    return true;
}
}

bool runJava25JniSmokeTest(char* message, std::size_t messageSize) {
    if (!directoryExists(JAVA_HOME) || !fileExists(BOOTSTRAP_JAR) ||
        !fileExists((std::string(JAVA_HOME) + "/lib/modules").c_str()) ||
        !fileExists((std::string(JAVA_HOME) + "/lib/orbis-native-modules.list").c_str())) {
        report(message, messageSize, "JNI: Java 25 runtime or bootstrap JAR is missing");
        return false;
    }
    if (!directoryExists(GAME_HOME) || !directoryExists(TEMP_HOME)) {
        report(message, messageSize, "JNI: game or temporary directory is missing");
        return false;
    }

    // The two OpenOrbis compatibility modules are staged in the application package.
    for (const char* path : {"/app0/sce_module/libc.prx", "/app0/sce_module/libSceFios2.prx"}) {
        if (!fileExists(path)) {
            std::snprintf(message, messageSize, "JNI: package module missing: %s", path);
            return false;
        }
        const int32_t handle = loadModule(path);
        if (handle < 0) {
            std::snprintf(message, messageSize, "JNI: cannot load package module %s (0x%x)", path, unsigned(handle));
            return false;
        }
    }

    int32_t jvmHandle = -1;
    if (!loadJdkModules(message, messageSize, jvmHandle)) return false;

    using CreateVm = jint (JNICALL *)(JavaVM**, void**, void*);
    const auto createVm = resolve<CreateVm>(jvmHandle, "JNI_CreateJavaVM");
    if (!createVm) {
        report(message, messageSize, "JNI: JNI_CreateJavaVM export not found");
        return false;
    }

    std::string classPath = std::string("-Djava.class.path=") + BOOTSTRAP_JAR + ":/app0/assets/graphics/lwjgl-orbis/lwjgl-3.4.3/orbis-lwjgl-3.4.3-adapter.jar";
    std::string javaHome = std::string("-Djava.home=") + JAVA_HOME;
    std::string userDir = std::string("-Duser.dir=") + GAME_HOME;
    std::string tempDir = std::string("-Djava.io.tmpdir=") + TEMP_HOME;
    const std::string nativePaths =
        "/app0/assets/graphics/lwjgl-orbis/lwjgl-3.4.3:"
        "/app0/assets/graphics/lwjgl-orbis/freetype-3.4.3:"
        "/app0/assets/graphics/lwjgl-orbis/spirv-3.4.3:"
        "/app0/assets/graphics/lwjgl-orbis/vma-3.4.3:"
        "/app0/assets/graphics/lwjgl-orbis/platform-native:"
        "/app0/assets/graphics/sdl-orbis/sdl3:"
        "/app0/assets/graphics/openal-soft-orbis/openal:";
    std::string libraryPath = std::string("-Djava.library.path=") + nativePaths + JAVA_HOME + "/lib";
    std::string lwjglPath = "-Dorg.lwjgl.librarypath=/app0/assets/graphics/lwjgl-orbis/lwjgl-3.4.3";
    JavaVMOption options[7] {};
    const char* values[] = {classPath.c_str(), javaHome.c_str(), userDir.c_str(),
                            tempDir.c_str(), libraryPath.c_str(), lwjglPath.c_str(), "-Xmx512m"};
    for (int i = 0; i < 7; ++i) options[i].optionString = const_cast<char*>(values[i]);
    JavaVMInitArgs args {};
    args.version = JNI_VERSION_1_8;
    args.nOptions = 7;
    args.options = options;
    args.ignoreUnrecognized = JNI_FALSE;

    JavaVM* vm = nullptr;
    JNIEnv* env = nullptr;
    const jint createResult = createVm(&vm, reinterpret_cast<void**>(&env), &args);
    if (createResult != JNI_OK || !vm || !env) {
        std::snprintf(message, messageSize, "JNI: JNI_CreateJavaVM failed (%d)", int(createResult));
        return false;
    }

    jclass bootstrap = env->FindClass("org/horizon/bootstrap/HorizonBootstrap");
    if (!bootstrap || env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        vm->DestroyJavaVM();
        report(message, messageSize, "JNI: bootstrap class not found");
        return false;
    }
    jmethodID mainMethod = env->GetStaticMethodID(bootstrap, "main", "([Ljava/lang/String;)V");
    if (!mainMethod || env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        vm->DestroyJavaVM();
        report(message, messageSize, "JNI: bootstrap main method not found");
        return false;
    }
    jclass stringClass = env->FindClass("java/lang/String");
    jobjectArray javaArgs = stringClass ? env->NewObjectArray(0, stringClass, nullptr) : nullptr;
    if (!javaArgs || env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        vm->DestroyJavaVM();
        report(message, messageSize, "JNI: cannot allocate bootstrap arguments");
        return false;
    }

    env->CallStaticVoidMethod(bootstrap, mainMethod, javaArgs);
    if (env->ExceptionCheck()) {
        env->ExceptionDescribe();
        env->ExceptionClear();
        vm->DestroyJavaVM();
        report(message, messageSize, "JNI: Java bootstrap threw an exception");
        return false;
    }
    const jint destroyResult = vm->DestroyJavaVM();
    if (destroyResult != JNI_OK) {
        std::snprintf(message, messageSize, "JNI: DestroyJavaVM returned %d", int(destroyResult));
        return false;
    }
    report(message, messageSize, "JAVA 25 + JNI OK - SDL3/MESA/LWJGL GAME BACKEND STILL REQUIRED");
    return true;
}
