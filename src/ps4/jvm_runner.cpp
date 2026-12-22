#include "jvm_runner.h"

#include <jni.h>
#include <orbis/libkernel.h>
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdarg>
#include <cstring>
#include <string>
#include <vector>
#include <sys/stat.h>
#include <SDL2/SDL.h>
#include <array>
#include <deque>
#include <dirent.h>
#include <cerrno>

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

constexpr const char* JVM_LOG_PATH = "/data/horizon/logs/jvm-loader.log";
int lastModuleStartResult = 0;

void logLine(const char* format, ...) {
    struct stat logDir {};
    if (stat("/data/horizon/logs", &logDir) != 0 || !S_ISDIR(logDir.st_mode))
        mkdir("/data/horizon/logs", 0777);
    FILE* file = std::fopen(JVM_LOG_PATH, "ab");
    if (!file) return;
    va_list args;
    va_start(args, format);
    std::vfprintf(file, format, args);
    va_end(args);
    std::fputc('\n', file);
    std::fclose(file);
}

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
    const std::string lwjglCore =
        libraries + "/org/lwjgl/lwjgl/3.4.3/lwjgl-3.4.3.jar";
    if (!directoryExists(libraries.c_str()) || !fileExists(versionJar.c_str()) ||
        !fileExists(lwjglCore.c_str())) {
        report(message, size, "JNI: Minecraft 26.3 client JAR or LWJGL 3.4.3 core library missing");
        return false;
    }
    collectJars(libraries, 12, jars);
    std::sort(jars.begin(), jars.end());
    classPath = std::string(BOOTSTRAP_JAR) + ":" + adapter;
    for (const auto& jar : jars) classPath += ":" + jar;
    classPath += ":" + versionJar;
    return true;
}

bool makeRuntimePrxsExecutable(const std::string& root, int depth, int& changed) {
    if (depth < 0) return false;
    DIR* dir = opendir(root.c_str());
    if (!dir) {
        logLine("PRX_PERMISSION_SCAN_OPEN_FAILED path=%s errno=%d", root.c_str(), errno);
        return false;
    }
    bool ok = true;
    struct dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (!std::strcmp(entry->d_name, ".") || !std::strcmp(entry->d_name, "..")) continue;
        const std::string path = root + "/" + entry->d_name;
        struct stat st {};
        if (lstat(path.c_str(), &st) != 0) {
            logLine("PRX_PERMISSION_STAT_FAILED path=%s errno=%d", path.c_str(), errno);
            ok = false;
            continue;
        }
        if (S_ISDIR(st.st_mode)) {
            if (!makeRuntimePrxsExecutable(path, depth - 1, changed)) ok = false;
            continue;
        }
        const std::size_t n = path.size();
        if (!S_ISREG(st.st_mode) || n < 4 || path.compare(n - 4, 4, ".prx") != 0) continue;
        const mode_t wanted = static_cast<mode_t>((st.st_mode & 0777) | S_IXUSR | S_IXGRP | S_IXOTH);
        errno = 0;
        if (chmod(path.c_str(), wanted) != 0) {
            logLine("PRX_CHMOD_FAILED path=%s mode=%04o errno=%d", path.c_str(),
                    static_cast<unsigned int>(st.st_mode & 07777), errno);
            ok = false;
            continue;
        }
        struct stat after {};
        if (stat(path.c_str(), &after) != 0 || (after.st_mode & 0111) == 0) {
            logLine("PRX_EXEC_PERMISSION_MISSING path=%s errno=%d", path.c_str(), errno);
            ok = false;
            continue;
        }
        ++changed;
        logLine("PRX_PERMISSION_OK path=%s mode=%04o", path.c_str(),
                static_cast<unsigned int>(after.st_mode & 07777));
    }
    closedir(dir);
    return ok;
}

int32_t loadModule(const std::string& path) {
    for (const auto& module : loadedModules)
        if (module.path == path) return module.handle;
    struct stat st {};
    const bool exists = stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
    unsigned char magic[4] {};
    FILE* probe = std::fopen(path.c_str(), "rb");
    if (probe) std::fread(magic, 1, sizeof(magic), probe);
    if (probe) std::fclose(probe);
    logLine("LOAD_REQUEST path=%s exists=%d size=%lld magic=%02x%02x%02x%02x",
            path.c_str(), exists ? 1 : 0,
            exists ? static_cast<long long>(st.st_size) : -1LL,
            magic[0], magic[1], magic[2], magic[3]);
    int startResult = 0;
    const int32_t handle = static_cast<int32_t>(
        sceKernelLoadStartModule(path.c_str(), 0, nullptr, 0, nullptr, &startResult));
    lastModuleStartResult = startResult;
    logLine("LOAD_RESULT path=%s handle=0x%08x start_result=%d",
            path.c_str(), static_cast<unsigned int>(handle), startResult);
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
    logLine("RUNTIME_CONFIGURE_BEGIN module=%s", label);
    const int configureResult = configure(JAVA_HOME, GAME_HOME, TEMP_HOME);
    logLine("RUNTIME_CONFIGURE_RESULT module=%s result=%d", label, configureResult);
    if (configureResult != 0) {
        std::snprintf(message, size, "JNI: runtime configuration failed in %s (%d)", label, configureResult);
        return false;
    }
    logLine("RUNTIME_INITIALIZERS_BEGIN module=%s", label);
    const int initializeResult = initialize();
    logLine("RUNTIME_INITIALIZERS_RESULT module=%s result=%d", label, initializeResult);
    if (initializeResult < 0) {
        std::snprintf(message, size, "JNI: native initializers failed in %s (%d)", label, initializeResult);
        return false;
    }
    return true;
}

constexpr int INPUT_WORDS = 17;
constexpr int INPUT_TYPE = 0, INPUT_RAW_KEY = 1, INPUT_SCALAR = 2, INPUT_MODIFIERS = 3;
constexpr int INPUT_X = 4, INPUT_Y = 5, INPUT_BUTTON = 6, INPUT_FOCUS = 15, INPUT_WHEEL = 16;
constexpr int INPUT_KEY_DOWN = 3, INPUT_KEY_UP = 4, INPUT_TEXT = 5, INPUT_MOTION = 7;
constexpr int INPUT_BUTTON_DOWN = 8, INPUT_BUTTON_UP = 9, INPUT_WHEEL_EVENT = 10;
std::deque<std::array<jint, INPUT_WORDS>> inputQueue;
bool inputKeys[256] {};
bool joyKeys[256] {};

jint inputModifiers() {
    const SDL_Keymod mod = SDL_GetModState();
    jint result = 0;
    if (mod & KMOD_LCTRL) result |= 1;
    if (mod & KMOD_LSHIFT) result |= 2;
    if (mod & KMOD_LALT) result |= 4;
    if (mod & KMOD_LGUI) result |= 8;
    if (mod & KMOD_RCTRL) result |= 16;
    if (mod & KMOD_RSHIFT) result |= 32;
    if (mod & KMOD_RALT) result |= 64;
    if (mod & KMOD_RGUI) result |= 128;
    return result;
}

void queueInputEvent(int type, int raw = 0, int scalar = 0, int x = 0, int y = 0,
                     int button = 0, int wheel = 0) {
    std::array<jint, INPUT_WORDS> packet {};
    packet[INPUT_TYPE] = type;
    packet[INPUT_RAW_KEY] = raw;
    packet[INPUT_SCALAR] = scalar;
    packet[INPUT_MODIFIERS] = inputModifiers();
    packet[INPUT_X] = x;
    packet[INPUT_Y] = y;
    packet[INPUT_BUTTON] = button;
    packet[INPUT_WHEEL] = wheel;
    inputQueue.push_back(packet);
}

void setJoystickKey(int raw, bool down) {
    if (raw < 0 || raw >= 256 || joyKeys[raw] == down) return;
    joyKeys[raw] = down;
    queueInputEvent(down ? INPUT_KEY_DOWN : INPUT_KEY_UP, raw);
}

int firstUtf8Scalar(const char* text) {
    const auto* p = reinterpret_cast<const unsigned char*>(text);
    if (!p || !p[0]) return 0;
    if (p[0] < 0x80) return p[0];
    if ((p[0] & 0xe0) == 0xc0 && p[1]) return ((p[0] & 0x1f) << 6) | (p[1] & 0x3f);
    if ((p[0] & 0xf0) == 0xe0 && p[1] && p[2])
        return ((p[0] & 0x0f) << 12) | ((p[1] & 0x3f) << 6) | (p[2] & 0x3f);
    if ((p[0] & 0xf8) == 0xf0 && p[1] && p[2] && p[3])
        return ((p[0] & 7) << 18) | ((p[1] & 0x3f) << 12) | ((p[2] & 0x3f) << 6) | (p[3] & 0x3f);
    return 0;
}

void processInputEvent(const SDL_Event& event) {
    switch (event.type) {
        case SDL_KEYDOWN:
        case SDL_KEYUP: {
            const int raw = static_cast<int>(event.key.keysym.scancode);
            if (raw >= 0 && raw < 256) {
                inputKeys[raw] = event.type == SDL_KEYDOWN;
                queueInputEvent(event.type == SDL_KEYDOWN ? INPUT_KEY_DOWN : INPUT_KEY_UP, raw);
            }
            break;
        }
        case SDL_TEXTINPUT:
            queueInputEvent(INPUT_TEXT, 0, firstUtf8Scalar(event.text.text));
            break;
        case SDL_MOUSEMOTION:
            queueInputEvent(INPUT_MOTION, 0, 0, event.motion.x, event.motion.y);
            break;
        case SDL_MOUSEBUTTONDOWN:
        case SDL_MOUSEBUTTONUP: {
            int button = event.button.button == SDL_BUTTON_LEFT ? 0 :
                         event.button.button == SDL_BUTTON_RIGHT ? 1 :
                         event.button.button == SDL_BUTTON_MIDDLE ? 2 : 7;
            queueInputEvent(event.type == SDL_MOUSEBUTTONDOWN ? INPUT_BUTTON_DOWN : INPUT_BUTTON_UP,
                            0, 0, 0, 0, button);
            break;
        }
        case SDL_MOUSEWHEEL:
            queueInputEvent(INPUT_WHEEL_EVENT, 0, 0, 0, 0, 0, event.wheel.y);
            break;
        case SDL_JOYHATMOTION:
            setJoystickKey(SDL_SCANCODE_W, (event.jhat.value & SDL_HAT_UP) != 0);
            setJoystickKey(SDL_SCANCODE_S, (event.jhat.value & SDL_HAT_DOWN) != 0);
            setJoystickKey(SDL_SCANCODE_A, (event.jhat.value & SDL_HAT_LEFT) != 0);
            setJoystickKey(SDL_SCANCODE_D, (event.jhat.value & SDL_HAT_RIGHT) != 0);
            break;
        case SDL_JOYAXISMOTION:
            if (event.jaxis.axis == 0) {
                setJoystickKey(SDL_SCANCODE_A, event.jaxis.value < -16000);
                setJoystickKey(SDL_SCANCODE_D, event.jaxis.value > 16000);
            } else if (event.jaxis.axis == 1) {
                setJoystickKey(SDL_SCANCODE_W, event.jaxis.value < -16000);
                setJoystickKey(SDL_SCANCODE_S, event.jaxis.value > 16000);
            }
            break;
        case SDL_JOYBUTTONDOWN:
        case SDL_JOYBUTTONUP: {
            const bool down = event.type == SDL_JOYBUTTONDOWN;
            const int button = event.jbutton.button;
            const int keys[] = {SDL_SCANCODE_SPACE, SDL_SCANCODE_ESCAPE, SDL_SCANCODE_Q,
                                SDL_SCANCODE_E, SDL_SCANCODE_LSHIFT, SDL_SCANCODE_LCTRL,
                                SDL_SCANCODE_TAB, SDL_SCANCODE_RETURN, SDL_SCANCODE_F3,
                                SDL_SCANCODE_ESCAPE};
            if (button >= 0 && button < static_cast<int>(sizeof(keys) / sizeof(keys[0])))
                setJoystickKey(keys[button], down);
            break;
        }
        case SDL_WINDOWEVENT:
            if (event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ||
                event.window.event == SDL_WINDOWEVENT_FOCUS_LOST) {
                std::array<jint, INPUT_WORDS> packet {};
                packet[INPUT_TYPE] = 2;
                packet[INPUT_FOCUS] = event.window.event == SDL_WINDOWEVENT_FOCUS_GAINED ? 1 : 0;
                packet[INPUT_MODIFIERS] = inputModifiers();
                inputQueue.push_back(packet);
            }
            break;
        default:
            break;
    }
}

jint JNICALL nativeInputStart(JNIEnv*, jclass) {
    inputQueue.clear();
    std::fill(inputKeys, inputKeys + 256, false);
    std::fill(joyKeys, joyKeys + 256, false);
    SDL_JoystickEventState(SDL_ENABLE);
    SDL_EventState(SDL_TEXTINPUT, SDL_ENABLE);
    SDL_StartTextInput();
    return 0;
}
void JNICALL nativeInputStop(JNIEnv*, jclass) {
    SDL_StopTextInput();
    inputQueue.clear();
    std::fill(joyKeys, joyKeys + 256, false);
}
void JNICALL nativeInputSetPointer(JNIEnv*, jclass, jint x, jint y) {
    SDL_WarpMouseInWindow(nullptr, x, y);
}
jint JNICALL nativeInputReadEvent(JNIEnv* env, jclass, jintArray output, jint timeoutMillis) {
    if (!output || env->GetArrayLength(output) < INPUT_WORDS) return -2;
    if (inputQueue.empty()) {
        SDL_Event event {};
        bool received = false;
        if (timeoutMillis > 0) received = SDL_WaitEventTimeout(&event, timeoutMillis) == 1;
        else received = SDL_PollEvent(&event) == 1;
        if (received) processInputEvent(event);
        while (inputQueue.empty() && SDL_PollEvent(&event) == 1) processInputEvent(event);
    }
    if (inputQueue.empty()) return 1;
    const auto packet = inputQueue.front();
    inputQueue.pop_front();
    env->SetIntArrayRegion(output, 0, INPUT_WORDS, packet.data());
    return env->ExceptionCheck() ? -3 : 0;
}

bool registerNativeInput(JNIEnv* env, char* message, std::size_t size) {
    jclass inputClass = env->FindClass("runner/gpu/NativeInput");
    if (!inputClass || env->ExceptionCheck()) {
        env->ExceptionClear();
        report(message, size, "JNI: runner/gpu/NativeInput class missing from bootstrap JAR");
        return false;
    }
    JNINativeMethod methods[] = {
        {const_cast<char*>("start"), const_cast<char*>("()I"), reinterpret_cast<void*>(nativeInputStart)},
        {const_cast<char*>("stop"), const_cast<char*>("()V"), reinterpret_cast<void*>(nativeInputStop)},
        {const_cast<char*>("setPointer"), const_cast<char*>("(II)V"), reinterpret_cast<void*>(nativeInputSetPointer)},
        {const_cast<char*>("readEvent"), const_cast<char*>("([II)I"), reinterpret_cast<void*>(nativeInputReadEvent)}
    };
    if (env->RegisterNatives(inputClass, methods, 4) != JNI_OK) {
        env->ExceptionClear();
        report(message, size, "JNI: failed to register PS4 input bridge");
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
    logLine("JVM_START java_home=%s jvm_path=%s", JAVA_HOME, jvmPath.c_str());
    jvmHandle = loadModule(jvmPath);
    if (jvmHandle < 0) {
        std::snprintf(message, size,
                      "JNI: libjvm load failed handle=0x%x start=%d",
                      unsigned(jvmHandle), lastModuleStartResult);
        logLine("JVM_LOAD_FAILED handle=0x%08x start_result=%d",
                static_cast<unsigned int>(jvmHandle), lastModuleStartResult);
        return false;
    }
    using SetDebugLog = int (*)(const char*);
    const auto setDebugLog = resolve<SetDebugLog>(jvmHandle, "orbis_set_debug_log");
    if (setDebugLog) {
        const int debugResult = setDebugLog("/data/horizon/logs/orbis-jvm-native.log");
        logLine("JVM_NATIVE_TRACE_CONFIG result=%d", debugResult);
    } else {
        logLine("JVM_NATIVE_TRACE_CONFIG export_missing=1");
    }
    // The JDK's wrapped dlopen loads libjava/libnet/etc. on demand and runs
    // each PRX's runtime configuration and initializers itself.
    return configureAndInitialize(jvmHandle, "libjvm", message, size);
}
}

bool runJava25JniSmokeTest(char* message, std::size_t messageSize) {
    logLine("========== HORIZON 1.15 JVM TEST BEGIN ==========");
    logLine("PREFLIGHT java_home=%d bootstrap=%d", directoryExists(JAVA_HOME) ? 1 : 0,
            fileExists(BOOTSTRAP_JAR) ? 1 : 0);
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

    int executablePrxCount = 0;
    if (!makeRuntimePrxsExecutable(JAVA_HOME, 12, executablePrxCount)) {
        report(message, messageSize, "JNI: could not set executable permissions on Java runtime PRX files");
        logLine("PRX_PERMISSION_SCAN_FAILED changed=%d", executablePrxCount);
        return false;
    }
    logLine("PRX_PERMISSION_SCAN_OK executable_prx_count=%d", executablePrxCount);

    int32_t jvmHandle = -1;
    if (!loadJdkVm(message, messageSize, jvmHandle)) {
        logLine("JVM_TEST_ABORT message=%s", message ? message : "(null)");
        return false;
    }


    using CreateVm = jint (JNICALL *)(JavaVM**, void**, void*);
    const auto createVm = resolve<CreateVm>(jvmHandle, "JNI_CreateJavaVM");
    if (!createVm) {
        report(message, messageSize, "JNI: JNI_CreateJavaVM export not found");
        return false;
    }

    std::string minecraftClassPath;
    if (!buildMinecraftClassPath(minecraftClassPath, message, messageSize)) return false;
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

    if (!registerNativeInput(env, message, messageSize)) {
        vm->DestroyJavaVM();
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
    logLine("JVM_TEST_RESULT success=1");
    report(message, messageSize, "JAVA 25 + JNI OK - MINECRAFT CLIENT LAUNCH STILL PENDING");
    return true;
}
