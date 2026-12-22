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
#include <dirent.h>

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
bool collectJars(const std::string& root, int depth, std::vector<std::string>& jars) {
    if (depth < 0) return true;
    DIR* dir = opendir(root.c_str());
    if (!dir) return false;
    struct dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (!std::strcmp(entry->d_name, ".") || !std::strcmp(entry->d_name, "..")) continue;
        const std::string path = root + "/" + entry->d_name;
        struct stat st {};
        if (lstat(path.c_str(), &st) != 0) continue;
        if (S_ISDIR(st.st_mode)) {
            if (depth > 0) collectJars(path, depth - 1, jars);
        } else if (S_ISREG(st.st_mode)) {
            const std::size_t n = path.size();
            if (n >= 4 && path.compare(n - 4, 4, ".jar") == 0) jars.push_back(path);
        }
    }
    closedir(dir);
    return true;
}

bool buildMinecraftClassPath(std::string& classPath, char* message, std::size_t size) {
    const std::string adapter =
        "/app0/assets/graphics/lwjgl-orbis/lwjgl-3.4.3/orbis-lwjgl-3.4.3-adapter.jar";
    if (!fileExists(BOOTSTRAP_JAR) || !fileExists(adapter.c_str())) {
        report(message, size, "JNI: bootstrap or LWJGL 3.4.3 Orbis adapter JAR missing");
        return false;
    }
    std::vector<std::string> jars;
    const std::string libraries = std::string(GAME_HOME) + "/libraries";
    const std::string versionJar = std::string(GAME_HOME) + "/versions/26.3/26.3.jar";
    if (!directoryExists(libraries.c_str()) || !fileExists(versionJar.c_str())) {
        report(message, size, "JNI: Minecraft 26.3 libraries or client JAR missing");
        return false;
    }
    collectJars(libraries, 12, jars);
    std::sort(jars.begin(), jars.end());
    classPath = std::string(BOOTSTRAP_JAR) + ":" + adapter;
    for (const auto& jar : jars) classPath += ":" + jar;
    classPath += ":" + versionJar;
    return true;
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

bool loadJdkVm(char* message, std::size_t size, int32_t& jvmHandle) {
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
    // The JDK's wrapped dlopen loads libjava/libnet/etc. on demand and runs
    // each PRX's runtime configuration and initializers itself.
    return configureAndInitialize(jvmHandle, "libjvm", message, size);
}
}

bool runJava25JniSmokeTest(char* message, std::size_t messageSize) {
    if (!directoryExists(JAVA_HOME) || !fileExists(BOOTSTRAP_JAR) ||
        !fileExists((std::string(JAVA_HOME) + "/lib/modules").c_str()) ||
        !fileExists((std::string(JAVA_HOME) + "/lib/orbis-modules.list").c_str())) {
        report(message, messageSize, "JNI: Java 25 runtime or bootstrap JAR is missing");
        return false;
    }
    if (!directoryExists(GAME_HOME) || !directoryExists(TEMP_HOME)) {
        report(message, messageSize, "JNI: game or temporary directory is missing");
        return false;
    }

    int32_t jvmHandle = -1;
    if (!loadJdkVm(message, messageSize, jvmHandle)) return false;


    using CreateVm = jint (JNICALL *)(JavaVM**, void**, void*);
    const auto createVm = resolve<CreateVm>(jvmHandle, "JNI_CreateJavaVM");
    if (!createVm) {
        report(message, messageSize, "JNI: JNI_CreateJavaVM export not found");
        return false;
    }

    std::string minecraftClassPath;
    if (!buildMinecraftClassPath(minecraftClassPath, message, messageSize)) {
        vm->DestroyJavaVM();
        return false;
    }
    std::string classPath = std::string("-Djava.class.path=") + minecraftClassPath;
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
    report(message, messageSize, "JAVA 25 + JNI OK - LWJGL 3.4.3 ADAPTER AND GAME CLASSPATH READY; CLIENT BOOTSTRAP PENDING");
    return true;
}
