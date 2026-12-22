#include <SDL2/SDL.h>
#include "jvm_runner.h"
#include <orbis/Sysmodule.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <cerrno>
#include <string>

namespace {
constexpr int W = 1280;
constexpr int H = 720;
constexpr const char* JAVA_HOME = "/data/horizon/runtime25";
constexpr const char* JAVA_BUNDLE = "/app0/assets/runtime25";
enum class Screen { Home, Import, Settings };
int selected = 0;
Screen screen = Screen::Home;
bool running = true;
bool introActive = true;
Uint32 introStarted = 0;
float cursorX = W * 0.5f, cursorY = H * 0.5f;
float cursorTargetX = W * 0.5f, cursorTargetY = H * 0.5f;
float selectionY = 270.0f;
bool cursorVisible = true;
float selectionPulse = 0.0f;
bool importScanned = false;
bool importFound = false;
char importStatus[256] = "PRESS IMPORT TO SEARCH";
char importPath[1024] = {};

bool isDirectory(const std::string& path) {
    struct stat st {};
    return lstat(path.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
}

bool isRegularFile(const std::string& path) {
    struct stat st {};
    return stat(path.c_str(), &st) == 0 && S_ISREG(st.st_mode);
}

// Java 25 runtime presence check; PLAY performs a real JNI VM smoke test below.
bool java25RuntimePresent() {
    const std::string home = JAVA_HOME;
    return isDirectory(home) &&
        isRegularFile(home + "/lib/server/libjvm.prx") &&
        isRegularFile(home + "/lib/modules") &&
        isRegularFile(home + "/lib/orbis-modules.list");
}

bool hasMinecraftLayout(const std::string& path) {
    const char* required[] = {"assets", "libraries", "versions"};
    for (const char* name : required) {
        std::string child = path + "/" + name;
        if (!isDirectory(child)) return false;
    }
    return true;
}

bool checkCandidate(const std::string& path, const char* name) {
    if ((std::strcmp(name, ".minecraft") == 0 ||
         std::strcmp(name, "minecraftps4") == 0) && hasMinecraftLayout(path)) {
        std::snprintf(importPath, sizeof(importPath), "%s", path.c_str());
        return true;
    }
    return false;
}

bool searchDirectory(const std::string& path, int depth, int& visited) {
    if (depth < 0 || visited >= 30000) return false;
    DIR* dir = opendir(path.c_str());
    if (!dir) return false;
    struct dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr && visited < 30000) {
        if (std::strcmp(entry->d_name, ".") == 0 ||
            std::strcmp(entry->d_name, "..") == 0) continue;
        ++visited;
        std::string child = path + "/" + entry->d_name;
        struct stat st {};
        if (lstat(child.c_str(), &st) != 0 || !S_ISDIR(st.st_mode)) continue;
        if (checkCandidate(child, entry->d_name)) {
            closedir(dir);
            return true;
        }
        if (depth > 0 && searchDirectory(child, depth - 1, visited)) {
            closedir(dir);
            return true;
        }
    }
    closedir(dir);
    return false;
}


constexpr const char* INSTALL_PATH = "/data/horizon/.minecraft";

bool minecraft263FilesPresent() {
    const std::string root = INSTALL_PATH;
    return hasMinecraftLayout(root) &&
        isDirectory(root + "/versions/26.3") &&
        isRegularFile(root + "/versions/26.3/26.3.json") &&
        isRegularFile(root + "/versions/26.3/26.3.jar");
}


bool ensureDirectory(const std::string& path) {
    if (path.empty()) return false;
    if (isDirectory(path)) return true;
    const size_t slash = path.find_last_of('/');
    if (slash != std::string::npos && slash > 0) {
        const std::string parent = path.substr(0, slash);
        if (!isDirectory(parent) && !ensureDirectory(parent)) return false;
    }
    if (mkdir(path.c_str(), 0777) == 0) return true;
    return errno == EEXIST && isDirectory(path);
}

bool copyFileSafe(const std::string& source, const std::string& destination) {
    FILE* in = std::fopen(source.c_str(), "rb");
    if (!in) return false;
    FILE* out = std::fopen(destination.c_str(), "wb");
    if (!out) { std::fclose(in); return false; }
    char buffer[64 * 1024];
    bool ok = true;
    for (;;) {
        size_t n = std::fread(buffer, 1, sizeof(buffer), in);
        if (n && std::fwrite(buffer, 1, n, out) != n) { ok = false; break; }
        if (n < sizeof(buffer)) {
            if (std::ferror(in)) ok = false;
            break;
        }
    }
    if (std::fclose(in) != 0) ok = false;
    if (std::fclose(out) != 0) ok = false;
    return ok;
}

bool copyTreeSafe(const std::string& source, const std::string& destination,
                  int depth, int& visited) {
    if (depth < 0 || visited >= 100000) return false;
    struct stat stRoot {};
    if (lstat(source.c_str(), &stRoot) != 0 || !S_ISDIR(stRoot.st_mode)) return false;
    if (!ensureDirectory(destination)) return false;
    DIR* dir = opendir(source.c_str());
    if (!dir) return false;
    bool ok = true;
    struct dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr) {
        if (!std::strcmp(entry->d_name, ".") || !std::strcmp(entry->d_name, "..")) continue;
        if (++visited > 100000) { ok = false; break; }
        std::string from = source + "/" + entry->d_name;
        std::string to = destination + "/" + entry->d_name;
        struct stat st {};
        if (lstat(from.c_str(), &st) != 0) { ok = false; break; }
        if (S_ISDIR(st.st_mode)) {
            if (!copyTreeSafe(from, to, depth - 1, visited)) { ok = false; break; }
        } else if (S_ISREG(st.st_mode)) {
            if (!copyFileSafe(from, to) || chmod(to.c_str(), st.st_mode & 0777) != 0) {
                ok = false;
                break;
            }
        } else { ok = false; break; }
    }
    closedir(dir);
    return ok;
}

bool installBundledJava25() {
    if (java25RuntimePresent()) return true;
    if (!isDirectory(JAVA_BUNDLE)) {
        std::snprintf(importStatus, sizeof(importStatus), "JAVA 25 BUNDLE MISSING FROM PKG");
        return false;
    }
    std::snprintf(importStatus, sizeof(importStatus), "INSTALLING JAVA 25 - PLEASE WAIT");
    if (!ensureDirectory("/data/horizon")) {
        std::snprintf(importStatus, sizeof(importStatus), "JAVA INSTALL FAILED - CANNOT CREATE DATA FOLDER");
        return false;
    }
    int visited = 0;
    if (!copyTreeSafe(JAVA_BUNDLE, JAVA_HOME, 16, visited) || !java25RuntimePresent()) {
        std::snprintf(importStatus, sizeof(importStatus), "JAVA INSTALL FAILED - CHECK FREE STORAGE");
        return false;
    }
    std::snprintf(importStatus, sizeof(importStatus), "JAVA 25 INSTALLED - RUNTIME CHECK PASSED");
    return true;
}

bool importDetectedFolder() {
    if (!importFound || importPath[0] == '\0') {
        std::snprintf(importStatus, sizeof(importStatus), "SCAN FOR A MINECRAFT FOLDER FIRST");
        return false;
    }
    if (std::strcmp(importPath, INSTALL_PATH) == 0) {
        std::snprintf(importStatus, sizeof(importStatus), "MINECRAFT DATA ALREADY INSTALLED");
        return true;
    }
    std::snprintf(importStatus, sizeof(importStatus), "COPYING MINECRAFT DATA...");
    int visited = 0;
    if (!ensureDirectory("/data/horizon")) {
        std::snprintf(importStatus, sizeof(importStatus), "CANNOT CREATE /DATA/HORIZON");
        return false;
    }
    if (!copyTreeSafe(importPath, INSTALL_PATH, 16, visited)) {
        std::snprintf(importStatus, sizeof(importStatus), "COPY FAILED - CHECK SPACE AND PERMISSIONS");
        return false;
    }
    if (!hasMinecraftLayout(INSTALL_PATH)) {
        std::snprintf(importStatus, sizeof(importStatus), "COPY INVALID - REQUIRED FOLDERS MISSING");
        return false;
    }
    std::snprintf(importStatus, sizeof(importStatus), "IMPORT OK - GAME RUNTIME NOT READY");
    return true;
}

void scanForMinecraft() {
    importScanned = true;
    importFound = false;
    importPath[0] = '\0';
    std::snprintf(importStatus, sizeof(importStatus), "SEARCHING DATA AND USB");
    const char* roots[] = {
        "/data/pkg", "/data", "/mnt/usb0", "/mnt/usb1",
        "/mnt/usb2", "/mnt/usb3", "/mnt/usb4"
    };
    for (const char* root : roots) {
        if (!isDirectory(root)) continue;
        int visited = 0;
        if (searchDirectory(root, 5, visited)) {
            importFound = true;
            std::snprintf(importStatus, sizeof(importStatus), "MINECRAFT FOLDER FOUND");
            return;
        }
    }
    std::snprintf(importStatus, sizeof(importStatus), "NOT FOUND - CHECK FOLDER CONTENTS");
}

const uint8_t* glyph(char c) {
    static const uint8_t blank[7] = {};
    static const uint8_t font[36][7] = {
        {14,17,17,31,17,17,17},{30,17,17,30,17,17,30},
        {14,17,16,16,16,17,14},{30,17,17,17,17,17,30},
        {31,16,16,30,16,16,31},{31,16,16,30,16,16,16},
        {14,17,16,23,17,17,15},{17,17,17,31,17,17,17},
        {14,4,4,4,4,4,14},{7,2,2,2,18,18,12},
        {17,18,20,24,20,18,17},{16,16,16,16,16,16,31},
        {17,27,21,21,17,17,17},{17,25,21,19,17,17,17},
        {14,17,17,17,17,17,14},{30,17,17,30,16,16,16},
        {14,17,17,17,21,18,13},{30,17,17,30,20,18,17},
        {15,16,16,14,1,1,30},{31,4,4,4,4,4,4},
        {17,17,17,17,17,17,14},{17,17,17,17,17,10,4},
        {17,17,17,21,21,21,10},{17,17,10,4,10,17,17},
        {17,17,10,4,4,4,4},{31,1,2,4,8,16,31},
        {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31},{30,1,1,14,1,1,30},
        {2,6,10,18,31,2,2},{31,16,16,30,1,1,30},
        {14,16,16,30,17,17,14},{31,1,2,4,8,8,8},
        {14,17,17,14,17,17,14},{14,17,17,15,1,1,14}
    };
    if (c >= 'a' && c <= 'z') c = char(c - 'a' + 'A');
    if (c >= 'A' && c <= 'Z') return font[c - 'A'];
    if (c >= '0' && c <= '9') return font[26 + c - '0'];
    return blank;
}

void text(SDL_Renderer* r, int x, int y, const char* s, int scale, SDL_Color color) {
    SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);
    for (; *s; ++s, x += 6 * scale) {
        const uint8_t* rows = glyph(*s);
        for (int yy = 0; yy < 7; ++yy)
            for (int xx = 0; xx < 5; ++xx)
                if (rows[yy] & (1u << (4 - xx))) {
                    SDL_Rect p{x + xx * scale, y + yy * scale, scale, scale};
                    SDL_RenderFillRect(r, &p);
                }
    }
}

void fill(SDL_Renderer* r, int x, int y, int w, int h, SDL_Color c) {
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    SDL_Rect rect{x,y,w,h};
    SDL_RenderFillRect(r, &rect);
}

void back();

void change(int delta) {
    const int count = screen == Screen::Home ? 3 : (screen == Screen::Settings ? 2 : 1);
    const int next = std::max(0, std::min(count - 1, selected + delta));
    if (next != selected) selectionPulse = 1.0f;
    selected = next;
}
void confirm() {
    if (screen == Screen::Home) {
        if (selected == 0) {
            if (!minecraft263FilesPresent()) {
                std::snprintf(importStatus, sizeof(importStatus), "MINECRAFT 26.3 FILES MISSING - IMPORT .MINECRAFT");
            } else if (!installBundledJava25()) {
                // installBundledJava25() reports the exact installation failure.
            } else if (!ensureDirectory("/data/horizon/tmp")) {
                std::snprintf(importStatus, sizeof(importStatus), "JNI TEST FAILED - CANNOT CREATE TEMP FOLDER");
            } else {
                runJava25JniSmokeTest(importStatus, sizeof(importStatus));
            }
        } else if (selected == 1) {
            screen = Screen::Import;
            scanForMinecraft();
        } else if (selected == 2) {
            screen = Screen::Settings;
            selected = 0;
        }
    } else if (screen == Screen::Import) {
        importDetectedFolder();
    } else if (screen == Screen::Settings) {
        if (selected == 0) {
            scanForMinecraft();
            screen = Screen::Import;
        } else {
            back();
        }
    }
}
void back() { screen = Screen::Home; selected = 0; selectionPulse = 1.0f; }

void activateAt(int x, int y) {
    if (screen == Screen::Home && x >= 80 && x < 840 && y >= 270 && y < 578) {
        selected = std::max(0, std::min(2, (y - 270) / 112)); confirm();
    } else if (screen == Screen::Settings && x >= 110 && x < 960 && y >= 323 && y < 487) {
        selected = std::max(0, std::min(1, (y - 323) / 82)); confirm();
    } else if (screen == Screen::Import && x >= 80 && x < 1200 && y >= 380 && y < 560) {
        confirm();
    }
}

void drawCursor(SDL_Renderer* r) {
    if (!cursorVisible) return;
    const int x = static_cast<int>(cursorX), y = static_cast<int>(cursorY);
    SDL_SetRenderDrawColor(r, 245, 248, 255, 235);
    SDL_Rect outer{x - 2, y - 13, 4, 26}; SDL_RenderFillRect(r, &outer);
    SDL_Rect horizontal{x - 13, y - 2, 26, 4}; SDL_RenderFillRect(r, &horizontal);
    SDL_SetRenderDrawColor(r, 160, 105, 255, 255);
    SDL_Rect dot{x - 3, y - 3, 6, 6}; SDL_RenderFillRect(r, &dot);
}

void render(SDL_Renderer* r, SDL_Window* window) {
    const Uint32 now = SDL_GetTicks();
    const float dt = 1.0f / 60.0f;
    selectionPulse = std::max(0.0f, selectionPulse - dt * 2.8f);
    const float targetSelectionY = screen == Screen::Home ? 270.0f + selected * 112.0f :
                                   (screen == Screen::Settings ? 323.0f + selected * 82.0f : 390.0f);
    selectionY += (targetSelectionY - selectionY) * 0.22f;
    cursorX += (cursorTargetX - cursorX) * 0.34f;
    cursorY += (cursorTargetY - cursorY) * 0.34f;
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    fill(r,0,0,W,H,{10,9,24,255});
    // Lightweight ambient accent: static panels and thin lines only, no blur/shaders.
    fill(r,0,0,W,5,{137,86,255,255});
    if (introActive) {
        const Uint32 elapsed = now - introStarted;
        if (elapsed >= 2500) introActive = false;
        const float in = std::min(1.0f, elapsed / 650.0f);
        const float out = elapsed > 1850 ? std::max(0.0f, 1.0f - (elapsed - 1850) / 650.0f) : 1.0f;
        const Uint8 alpha = static_cast<Uint8>(255.0f * in * out);
        fill(r,0,0,W,H,{9,8,22,255});
        text(r, W/2 - 150, H/2 - 35, "HORIZON", 8, {245,240,255,alpha});
        text(r, W/2 - 110, H/2 + 48, "MINECRAFT FOR PS4", 2, {174,145,255,alpha});
        SDL_RenderPresent(r);
        SDL_UpdateWindowSurface(window);
        return;
    }
    fill(r,0,0,W,5,{137,86,255,255});
    text(r,64,48,"HORIZON",5,{245,240,255,255});
    text(r,68,96,"MINECRAFT LAUNCHER FOR PS4",2,{174,145,255,255});
    fill(r,64,150,1152,2,{55,43,82,255});

    if (screen == Screen::Home) {
        text(r,84,195,"WELCOME",3,{235,242,255,255});
        const char* labels[] = {"PLAY","IMPORT DATA","SETTINGS"};
        const char* hints[] = {"CHECK MC 26.3 AND JAVA 25","FIND OR COPY A MINECRAFT FOLDER","SCAN DATA AND USB DEVICES"};
        for (int i=0;i<3;++i) {
            int y=270+i*112;
            bool active=i==selected;
            fill(r,80 - (active ? static_cast<int>(selectionPulse * 5.0f) : 0),y,760,84,active?SDL_Color{55,37,91,255}:SDL_Color{22,20,39,255});
            fill(r,80,y,3,84,SDL_Color{65,54,91,255});
            text(r,112,y+17,labels[i],3,{245,248,255,255});
            text(r,420,y+28,hints[i],1,{150,174,198,255});
        }
        fill(r,80,static_cast<int>(selectionY),7,84,{164,112,255,255});
        fill(r,900,270,300,308,{20,28,42,255});
        text(r,930,300,"PROJECT STATUS",2,{74,190,255,255});
        text(r,930,365,"RUST CORE",2,{235,242,255,255});
        text(r,930,395,"TESTED",2,{100,220,160,255});
        text(r,930,455,"PS4 UI",2,{235,242,255,255});
        text(r,930,485,"1.16 DEV",2,{190,151,255,255});
        text(r,84,620,importStatus,1,{255,197,95,255});
        text(r,84,650,"UP DOWN  SELECT  BACK",2,{130,154,180,255});
    } else if (screen == Screen::Import) {
        text(r,84,205,"IMPORT MINECRAFT DATA",3,{235,242,255,255});
        fill(r,80,280,1120,250,{20,28,42,255});
        text(r,120,325,"FOLDER IMPORT",3,{74,190,255,255});
        text(r,120,390,"PRESS CROSS TO COPY THE DETECTED FOLDER",2,{235,242,255,255});
        text(r,120,445,"REQUIRED: ASSETS  LIBRARIES  VERSIONS",2,{150,174,198,255});
        text(r,120,485,importStatus,2,importFound?SDL_Color{100,220,160,255}:SDL_Color{255,197,95,255});
        if (importFound) text(r,120,525,"SOURCE FOUND - /DATA/HORIZON/.MINECRAFT",1,{150,174,198,255});
        text(r,84,650,"CROSS COPY FOLDER  CIRCLE BACK",2,{130,154,180,255});
    } else {
        text(r,84,205,"SETTINGS",3,{235,242,255,255});
        fill(r,80,280,1120,250,{20,28,42,255});
        const char* options[] = {"SEARCH DATA AND USB", "BACK TO HOME"};
        for (int i=0;i<2;++i) {
            int y=335+i*82;
            bool active=i==selected;
            fill(r,110,y-12,850,62,active?SDL_Color{30,83,119,255}:SDL_Color{24,31,46,255});
            text(r,140,y,options[i],2,{235,242,255,255});
        }
        text(r,120,520,"INSTALL TARGET: /DATA/HORIZON/.MINECRAFT",1,{150,174,198,255});
        text(r,84,650,"UP DOWN SELECT  CIRCLE BACK",2,{130,154,180,255});
    }
    drawCursor(r);
    SDL_RenderPresent(r);
    SDL_UpdateWindowSurface(window);
}
}

int main(int, char**) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0) {
        std::printf("Horizon SDL init failed: %s\\n", SDL_GetError());
        return 1;
    }

    // Match the official OpenOrbis SDL2 sample: load the PS4 FreeType
    // system module before creating the SDL window. This avoids a known
    // Orbis SDL startup failure caused by unresolved FreeType NIDs.
    const int freetypeResult = sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL);
    if (freetypeResult < 0) {
        std::printf("Horizon FreeType module load failed: 0x%x\\n",
                    static_cast<unsigned int>(freetypeResult));
        SDL_Quit();
        return 4;
    }

    SDL_Window* window = SDL_CreateWindow("Horizon Launcher", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, W, H, 0);
    if (!window) {
        std::printf("Horizon window failed: %s\n", SDL_GetError());
        SDL_Quit();
        return 2;
    }
    SDL_Surface* windowSurface = SDL_GetWindowSurface(window);
    SDL_Renderer* renderer = windowSurface ? SDL_CreateSoftwareRenderer(windowSurface) : nullptr;
    if (!renderer) {
        std::printf("Horizon renderer failed: %s\n", SDL_GetError());
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 3;
    }
    SDL_GameController* controller = SDL_NumJoysticks() > 0 && SDL_IsGameController(0) ? SDL_GameControllerOpen(0) : nullptr;
    SDL_Joystick* stick = (!controller && SDL_NumJoysticks() > 0) ? SDL_JoystickOpen(0) : nullptr;
    introStarted = SDL_GetTicks();
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (introActive && (e.type == SDL_KEYDOWN || e.type == SDL_MOUSEBUTTONDOWN ||
                                e.type == SDL_JOYBUTTONDOWN || e.type == SDL_CONTROLLERBUTTONDOWN)) {
                introActive = false;
                continue;
            }
            if (e.type == SDL_KEYDOWN) {
                switch (e.key.keysym.sym) {
                    case SDLK_UP: change(-1); break;
                    case SDLK_DOWN: change(1); break;
                    case SDLK_RETURN: case SDLK_SPACE: confirm(); break;
                    case SDLK_ESCAPE: back(); break;
                    default: break;
                }
            }
            if (e.type == SDL_CONTROLLERTOUCHPADMOTION) {
                cursorTargetX = std::max(0.0f, std::min(float(W - 1), e.ctouchpad.x * W));
                cursorTargetY = std::max(0.0f, std::min(float(H - 1), e.ctouchpad.y * H));
                cursorVisible = true;
            }
            if (e.type == SDL_CONTROLLERTOUCHPADDOWN) {
                cursorTargetX = e.ctouchpad.x * W;
                cursorTargetY = e.ctouchpad.y * H;
                cursorVisible = true;
                activateAt(static_cast<int>(cursorTargetX), static_cast<int>(cursorTargetY));
            }
            if (e.type == SDL_JOYHATMOTION) {
                if (e.jhat.value & SDL_HAT_UP) change(-1);
                else if (e.jhat.value & SDL_HAT_DOWN) change(1);
            }
            if (e.type == SDL_JOYBUTTONDOWN) {
                switch (e.jbutton.button) {
                    case 0: confirm(); break;
                    case 1: back(); break;
                    case 13: change(-1); break;
                    case 14: change(1); break;
                    case 9: back(); break;
                    default: break;
                }
            }
            if (e.type == SDL_MOUSEMOTION) {
                cursorTargetX = static_cast<float>(e.motion.x);
                cursorTargetY = static_cast<float>(e.motion.y);
                cursorVisible = true;
                int y=e.motion.y;
                if (screen == Screen::Home && y>=270 && y<578)
                    selected=std::max(0,std::min(2,(y-270)/112));
                else if (screen == Screen::Settings && y>=323 && y<487)
                    selected=std::max(0,std::min(1,(y-323)/82));
            }
            if (e.type == SDL_MOUSEBUTTONDOWN) {
                cursorTargetX = static_cast<float>(e.button.x);
                cursorTargetY = static_cast<float>(e.button.y);
                cursorVisible = true;
                int y=e.button.y;
                if (screen == Screen::Home && y>=270 && y<578) {
                    selected=std::max(0,std::min(2,(y-270)/112)); confirm();
                } else if (screen == Screen::Settings && y>=323 && y<487) {
                    selected=std::max(0,std::min(1,(y-323)/82)); confirm();
                } else if (screen == Screen::Import && y>=380 && y<540) {
                    confirm();
                } else if (screen != Screen::Home && y>620) back();
            }
        }
        render(renderer, window);
        SDL_Delay(16);
    }
    if (controller) SDL_GameControllerClose(controller);
    if (stick) SDL_JoystickClose(stick);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
