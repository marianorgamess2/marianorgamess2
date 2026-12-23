#include <SDL2/SDL.h>
#ifndef HORIZON_UI_ONLY
#include "jvm_runner.h"
#endif
#include <orbis/Sysmodule.h>
#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <dirent.h>
#include <sys/stat.h>
#include <cerrno>
#include <cmath>
#include <string>

namespace {
constexpr int W = 1280;
constexpr int H = 720;
#ifdef HORIZON_UI_ONLY
constexpr bool UI_ONLY_BUILD = true;
#else
constexpr bool UI_ONLY_BUILD = false;
#endif
constexpr const char* JAVA_HOME = "/data/horizon/runtime25";
constexpr const char* JAVA_BUNDLE = "/app0/assets/runtime25";
enum class Screen { Home, Worlds, Multiplayer, Packs, Import, Settings };
int selected = 0;
Screen screen = Screen::Home;
bool running = true;
bool introActive = true;
Uint32 introStarted = 0;
float cursorX = W * 0.5f, cursorY = H * 0.5f;
float cursorTargetX = W * 0.5f, cursorTargetY = H * 0.5f;
float selectionY = 420.0f;
Uint32 screenChangedAt = 0;
bool cursorVisible = true;
int nativePadHandle = -1;
bool nativeUserServiceReady = false;
bool nativeTouching = false;
bool nativeTouchClickDown = false;
bool nativeL1Down = false, nativeR1Down = false;
bool renameProfileMode = false;
char profileNameBuffer[32] = {};
int targetFps = 60;
Uint32 lastFrameAt = 0;
int nativeTouchWidth = 1920, nativeTouchHeight = 943;
float selectionPulse = 0.0f;
bool importScanned = false;
bool importFound = false;
char importStatus[256] = "PRESS IMPORT TO SEARCH";
char importPath[1024] = {};
constexpr int MAX_LOCAL_PROFILES = 4;
char localProfiles[MAX_LOCAL_PROFILES][32] = {"Player"};
int localProfileCount = 1;
int activeLocalProfile = 0;
char contentItems[8][80] = {};
int contentItemCount = 0;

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

void saveLocalProfiles() {
    if (!ensureDirectory("/data/horizon")) return;
    FILE* file = std::fopen("/data/horizon/profiles.txt", "w");
    if (!file) return;
    for (int i = 0; i < localProfileCount; ++i)
        std::fprintf(file, "%s\n", localProfiles[i]);
    std::fclose(file);
}

void loadLocalProfiles() {
    FILE* file = std::fopen("/data/horizon/profiles.txt", "r");
    if (!file) return;
    localProfileCount = 0;
    char line[64];
    while (localProfileCount < MAX_LOCAL_PROFILES && std::fgets(line, sizeof(line), file)) {
        size_t n = std::strlen(line);
        while (n && (line[n-1] == '\n' || line[n-1] == '\r')) line[--n] = 0;
        if (!n) continue;
        bool valid = true;
        for (size_t i = 0; i < n; ++i)
            if (!((line[i] >= 'a' && line[i] <= 'z') || (line[i] >= 'A' && line[i] <= 'Z') ||
                  (line[i] >= '0' && line[i] <= '9') || line[i] == ' ' || line[i] == '_' || line[i] == '-'))
                valid = false;
        if (!valid || n >= sizeof(localProfiles[0])) continue;
        std::snprintf(localProfiles[localProfileCount++], sizeof(localProfiles[0]), "%s", line);
    }
    std::fclose(file);
    if (localProfileCount == 0) {
        localProfileCount = 1;
        std::snprintf(localProfiles[0], sizeof(localProfiles[0]), "Player");
    }
    activeLocalProfile = 0;
}

void cycleProfile(int delta) {
    activeLocalProfile = (activeLocalProfile + delta + localProfileCount) % localProfileCount;
    std::snprintf(importStatus,sizeof(importStatus),"ACTIVE PROFILE: %s",localProfiles[activeLocalProfile]);
}

void addLocalProfile() {
    if (localProfileCount >= MAX_LOCAL_PROFILES) {
        std::snprintf(importStatus, sizeof(importStatus), "PROFILE LIMIT REACHED - MAX 4 LOCAL PROFILES");
        return;
    }
    const int number = localProfileCount + 1;
    std::snprintf(localProfiles[localProfileCount], sizeof(localProfiles[0]), "Player %d", number);
    activeLocalProfile = localProfileCount++;
    saveLocalProfiles();
    std::snprintf(importStatus, sizeof(importStatus), "LOCAL PROFILE ADDED - EDITABLE NAME COMING LATER");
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

void appendContentDirectory(const char* path, const char* prefix, bool directoriesOnly) {
    if (contentItemCount >= 8) return;
    DIR* dir = opendir(path);
    if (!dir) return;
    struct dirent* entry = nullptr;
    while ((entry = readdir(dir)) != nullptr && contentItemCount < 8) {
        if (!std::strcmp(entry->d_name, ".") || !std::strcmp(entry->d_name, "..")) continue;
        std::string full = std::string(path) + "/" + entry->d_name;
        struct stat st{};
        if (lstat(full.c_str(), &st) != 0) continue;
        if (!S_ISDIR(st.st_mode) && !S_ISREG(st.st_mode)) continue;
        if (directoriesOnly && !S_ISDIR(st.st_mode)) continue;
        std::snprintf(contentItems[contentItemCount], sizeof(contentItems[0]),
                      "%s %s", prefix, entry->d_name);
        ++contentItemCount;
    }
    closedir(dir);
}

void scanContentForScreen(Screen target) {
    contentItemCount = 0;
    if (target == Screen::Worlds) {
        appendContentDirectory("/data/horizon/.minecraft/saves", "WORLD", true);
    } else if (target == Screen::Packs) {
        appendContentDirectory("/data/horizon/.minecraft/mods", "MOD", false);
        appendContentDirectory("/data/horizon/.minecraft/resourcepacks", "PACK", false);
    }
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
void roundedFill(SDL_Renderer* r, int x, int y, int w, int h, int radius, SDL_Color c) {
    radius = std::max(0, std::min(radius, std::min(w, h) / 2));
    SDL_SetRenderDrawColor(r, c.r, c.g, c.b, c.a);
    for (int row=0; row<h; ++row) {
        int inset=0;
        if(row<radius || row>=h-radius) {
            const float dy=row<radius?float(radius-row)-0.5f:float(row-(h-radius))+0.5f;
            inset=radius-static_cast<int>(std::sqrt(std::max(0.0f,float(radius*radius)-dy*dy)));
        }
        SDL_Rect line{x+inset,y+row,std::max(0,w-inset*2),1}; SDL_RenderFillRect(r,&line);
    }
}

void gradientRect(SDL_Renderer* r, int x, int y, int w, int h, SDL_Color top, SDL_Color bottom) {
    if (h <= 0) return;
    for (int row = 0; row < h; ++row) {
        const float t = h <= 1 ? 0.0f : float(row) / float(h - 1);
        SDL_SetRenderDrawColor(r,
            static_cast<Uint8>(top.r + (bottom.r - top.r) * t),
            static_cast<Uint8>(top.g + (bottom.g - top.g) * t),
            static_cast<Uint8>(top.b + (bottom.b - top.b) * t),
            static_cast<Uint8>(top.a + (bottom.a - top.a) * t));
        SDL_RenderDrawLine(r, x, y + row, x + w - 1, y + row);
    }
}

void fillPolygon(SDL_Renderer* r, const SDL_Point* points, int count, SDL_Color color) {
    if (!points || count < 3) return;
    int minY = points[0].y, maxY = points[0].y;
    for (int i = 1; i < count; ++i) {
        minY = std::min(minY, points[i].y);
        maxY = std::max(maxY, points[i].y);
    }
    SDL_SetRenderDrawColor(r, color.r, color.g, color.b, color.a);
    for (int y = minY; y <= maxY; ++y) {
        int intersections[32], n = 0;
        for (int i = 0; i < count && n < 32; ++i) {
            const SDL_Point a = points[i], b = points[(i + 1) % count];
            if ((a.y <= y && b.y > y) || (b.y <= y && a.y > y)) {
                const float t = float(y - a.y) / float(b.y - a.y);
                intersections[n++] = static_cast<int>(a.x + t * (b.x - a.x));
            }
        }
        std::sort(intersections, intersections + n);
        for (int i = 0; i + 1 < n; i += 2)
            SDL_RenderDrawLine(r, intersections[i], y, intersections[i + 1], y);
    }
}

void renderReferenceBackground(SDL_Renderer* r, Uint32 now) {
    // Native SDL2 recreation of the supplied launcher's sunset lake illustration.
    gradientRect(r, 0, 0, W, H, {112, 82, 190, 255}, {255, 174, 151, 255});
    gradientRect(r, 0, 0, W, 390, {126, 94, 207, 255}, {255, 177, 159, 90});

    // Soft sun halo and sunset disc.
    for (int radius = 230; radius >= 158; radius -= 8) {
        const Uint8 alpha = static_cast<Uint8>(std::max(0, 8 + (230 - radius) / 2));
        SDL_SetRenderDrawColor(r, 255, 211, 164, alpha);
        for (int deg = 0; deg < 360; deg += 3) {
            const float a = deg * 0.0174532925f;
            const int x = 640 + static_cast<int>(std::cos(a) * radius);
            const int y = 410 + static_cast<int>(std::sin(a) * radius);
            SDL_RenderDrawPoint(r, x, y);
        }
    }
    for (int radius = 158; radius > 0; --radius) {
        const float t = 1.0f - float(radius) / 158.0f;
        SDL_SetRenderDrawColor(r, 255, static_cast<Uint8>(239 - 35 * t),
                               static_cast<Uint8>(194 - 42 * t), 255);
        for (int y = 410 - radius; y <= 410 + radius; ++y) {
            const int dx = static_cast<int>(std::sqrt(std::max(0.0f, float(radius * radius - (y - 410) * (y - 410)))));
            SDL_RenderDrawLine(r, 640 - dx, y, 640 + dx, y);
        }
    }
    SDL_SetRenderDrawColor(r, 255, 153, 157, 120);
    for (int i = 0; i < 3; ++i) SDL_RenderDrawLine(r, 490, 405 + i * 14, 790, 405 + i * 14);

    const SDL_Point farMountains[] = {
        {-20,470},{42,400},{126,432},{233,330},{345,420},{460,372},
        {575,445},{690,402},{810,340},{930,423},{1030,345},{1145,420},
        {1225,380},{1300,430},{1300,520},{-20,520}
    };
    fillPolygon(r, farMountains, sizeof(farMountains)/sizeof(farMountains[0]), {198,151,214,255});
    const SDL_Point nearMountains[] = {
        {-20,500},{80,445},{180,490},{310,430},{430,500},{555,455},
        {700,510},{835,455},{980,505},{1110,445},{1220,490},{1300,460},
        {1300,555},{-20,555}
    };
    fillPolygon(r, nearMountains, sizeof(nearMountains)/sizeof(nearMountains[0]), {145,103,198,255});

    gradientRect(r, 0, 500, W, H - 500, {255,174,153,255}, {76,49,146,255});
    // Reflection ribbons in the lake.
    for (int i = 0; i < 11; ++i) {
        const int half = 75 + i * 22;
        const int y = 510 + i * 18;
        const int drift = static_cast<int>(std::sin((now * 0.00035f) + i * 0.7f) * 12.0f);
        SDL_SetRenderDrawColor(r, 255, 220, 187, static_cast<Uint8>(120 - i * 7));
        SDL_RenderDrawLine(r, 640 - half + drift, y, 640 + half + drift, y);
        SDL_RenderDrawLine(r, 640 - half / 2 - drift, y + 4, 640 + half / 2 - drift, y + 4);
    }

    // Dark foreground hills frame the glass panels.
    const SDL_Point leftHill[] = {{0,590},{0,535},{75,505},{160,530},{235,610},{300,720},{0,720}};
    const SDL_Point rightHill[] = {{1280,720},{980,720},{1040,615},{1110,550},{1190,520},{1280,555}};
    fillPolygon(r, leftHill, sizeof(leftHill)/sizeof(leftHill[0]), {48,25,104,245});
    fillPolygon(r, rightHill, sizeof(rightHill)/sizeof(rightHill[0]), {48,25,104,245});

    // Sparse stars and warm fireflies; deterministic positions avoid per-frame allocations.
    for (int i = 0; i < 34; ++i) {
        const int x = (i * 197 + 53) % W;
        const int y = (i * 71 + 19) % 260;
        const Uint8 a = static_cast<Uint8>(105 + ((i * 31 + (now / 90)) % 140));
        SDL_SetRenderDrawColor(r, 255, 247, 255, a);
        SDL_RenderDrawPoint(r, x, y);
    }
}

void back();

void change(int delta) {
    const int count = screen == Screen::Home ? 3 : (screen == Screen::Settings ? 4 : 1);
    const int next = std::max(0, std::min(count - 1, selected + delta));
    if (next != selected) selectionPulse = 1.0f;
    selected = next;
}
void setScreen(Screen next) { if(screen!=next){screen=next;selected=0;selectionPulse=1.0f;screenChangedAt=SDL_GetTicks();scanContentForScreen(next);} }
void cycleSection(int delta) {
    const Screen sections[]={Screen::Home,Screen::Worlds,Screen::Multiplayer,Screen::Packs,Screen::Settings};
    int current=0; for(int i=0;i<5;++i) if(sections[i]==screen) current=i;
    setScreen(sections[(current+delta+5)%5]);
}
void beginRenameProfile() {
    std::snprintf(profileNameBuffer,sizeof(profileNameBuffer),"%s",localProfiles[activeLocalProfile]);
    renameProfileMode=true; SDL_StartTextInput();
    std::snprintf(importStatus,sizeof(importStatus),"TYPE PROFILE NAME - ENTER TO SAVE");
}
void finishRenameProfile(bool save) {
    if(save && profileNameBuffer[0]) {
        bool valid=true;
        for(size_t i=0;profileNameBuffer[i];++i) {
            const char c=profileNameBuffer[i];
            if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c==' '||c=='_'||c=='-')) valid=false;
        }
        if(valid) { std::snprintf(localProfiles[activeLocalProfile],sizeof(localProfiles[0]),"%s",profileNameBuffer); saveLocalProfiles(); std::snprintf(importStatus,sizeof(importStatus),"PROFILE NAME SAVED"); }
        else std::snprintf(importStatus,sizeof(importStatus),"USE LETTERS NUMBERS SPACE _ OR -");
    }
    renameProfileMode=false; SDL_StopTextInput();
}
void confirm() {
    if(renameProfileMode){finishRenameProfile(true);return;}
#ifdef HORIZON_UI_ONLY
    if (screen == Screen::Home && selected == 2) addLocalProfile();
    else std::snprintf(importStatus, sizeof(importStatus), "UI TEST BUILD - MINECRAFT START DISABLED");
#else
    if(screen==Screen::Home) {
        if(selected==0) {
            if(!minecraft263FilesPresent()) std::snprintf(importStatus,sizeof(importStatus),"MINECRAFT 26.3 FILES MISSING - IMPORT .MINECRAFT");
            else if(installBundledJava25() && ensureDirectory("/data/horizon/tmp"))
                runJava25JniSmokeTest(importStatus,sizeof(importStatus));
        } else if(selected==1) { setScreen(Screen::Import); scanForMinecraft(); }
        else addLocalProfile();
    } else if(screen==Screen::Import) importDetectedFolder();
    else if(screen==Screen::Settings) {
        if(selected==0){setScreen(Screen::Import);scanForMinecraft();}
        else if(selected==1){targetFps=targetFps==60?30:60;std::snprintf(importStatus,sizeof(importStatus),"FRAME LIMIT SET TO %d FPS",targetFps);}
        else if(selected==2)beginRenameProfile();
        else back();
    } else std::snprintf(importStatus,sizeof(importStatus),"CONTENT BACKEND NOT CONNECTED YET");
#endif
}
void back(){setScreen(Screen::Home);}

void activateAt(int x,int y) {
    if(y>=22&&y<100&&x>=288&&x<1050){
        const int tab=(x-288)/150;
        const Screen sections[]={Screen::Home,Screen::Worlds,Screen::Multiplayer,Screen::Packs,Screen::Settings};
        if(tab>=0&&tab<5)setScreen(sections[tab]);
        return;
    }
    if(screen==Screen::Home&&y>=120&&y<155&&x>=292&&x<1050){
        const int tab=(x-292)/150;
        const Screen sections[]={Screen::Home,Screen::Packs,Screen::Worlds,Screen::Multiplayer,Screen::Packs};
        if(tab>=0&&tab<5)setScreen(sections[tab]);
        return;
    }
    if(x<270&&y>=185&&y<185+localProfileCount*55){
        const int index=(y-185)/55;
        if(index>=0&&index<localProfileCount){activeLocalProfile=index;std::snprintf(importStatus,sizeof(importStatus),"ACTIVE LOCAL PROFILE CHANGED");}
        return;
    }
    if(x<270&&y>=405&&y<430){addLocalProfile();return;}
    if(x<270&&y>=435&&y<460){
        std::snprintf(importStatus,sizeof(importStatus),"MICROSOFT SIGN-IN NOT IMPLEMENTED");
        return;
    }
    if(x<270&&y>=465&&y<495){beginRenameProfile();return;}
    if(screen==Screen::Home&&x>=290&&x<890&&y>=420&&y<558){selected=std::max(0,std::min(2,(y-420)/46));confirm();}
    else if(screen==Screen::Import&&x>=290&&y>=235&&y<565)confirm();
    else if(screen==Screen::Settings&&x>=290&&y>=280&&y<470){selected=std::max(0,std::min(1,(y-300)/90));confirm();}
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
    const Uint32 now=SDL_GetTicks(); const float dt=1.0f/60.0f;
    selectionPulse=std::max(0.0f,selectionPulse-dt*2.8f);
    const float selectionTarget = screen==Screen::Home ? 420.0f+selected*46.0f :
                                  (screen==Screen::Settings ? 300.0f+selected*90.0f : 300.0f);
    selectionY+=(selectionTarget-selectionY)*0.22f;
    cursorX+=(cursorTargetX-cursorX)*0.34f; cursorY+=(cursorTargetY-cursorY)*0.34f;
    SDL_SetRenderDrawBlendMode(r,SDL_BLENDMODE_BLEND);
    fill(r,0,0,W,H,{10,9,24,255});
    if(introActive){
        const Uint32 elapsed=now-introStarted; if(elapsed>=2500)introActive=false;
        const float in=std::min(1.0f,elapsed/650.0f);
        const float out=elapsed>1850?std::max(0.0f,1.0f-(elapsed-1850)/650.0f):1.0f;
        const Uint8 alpha=static_cast<Uint8>(255.0f*in*out);
        text(r,W/2-150,H/2-35,"HORIZON",8,{245,240,255,alpha});
        text(r,W/2-110,H/2+48,"MINECRAFT FOR PS4",2,{174,145,255,alpha});
        SDL_RenderPresent(r);SDL_UpdateWindowSurface(window);return;
    }
    renderReferenceBackground(r, now);
    fill(r,0,0,W,5,{145,91,255,210});
    text(r,38,30,"HORIZON",4,{245,240,255,255});
    text(r,40,67,UI_ONLY_BUILD?"UI PREVIEW BUILD":"JAVA EDITION",1,{160,139,205,255});
    const char* tabs[]={"HOME","WORLDS","MULTI","PACKS","SETTINGS"};
    const Screen sections[]={Screen::Home,Screen::Worlds,Screen::Multiplayer,Screen::Packs,Screen::Settings};
    for(int i=0;i<5;++i){
        const bool active=screen==sections[i];const int x=300+i*150;
        if(active)fill(r,x-12,22,132,62,{47,31,76,255});
        text(r,x,42,tabs[i],2,active?SDL_Color{239,220,255,255}:SDL_Color{137,128,163,255});
        if(active)fill(r,x-12,82,132,3,{174,116,255,255});
    }
    fill(r,28,112,1224,2,{56,42,82,255});
    // Persistent profile and instance sidebar.
    roundedFill(r,28,132,235,550,22,{42,22,82,205});
    text(r,48,155,"PROFILES",2,{183,155,226,255});
    for(int i=0;i<localProfileCount;++i){
        const int py=185+i*55;const bool active=i==activeLocalProfile;
        roundedFill(r,46,py,198,45,12,active?SDL_Color{111,76,164,225}:SDL_Color{52,34,88,190});
        if(active)fill(r,46,py,4,45,{173,113,255,255});
        text(r,60,py+17,localProfiles[i],1,{246,240,255,255});
    }
    text(r,48,405,"+ ADD PROFILE",1,{175,144,229,255});
    text(r,48,435,"MICROSOFT LOGIN",1,{117,108,139,255});
    text(r,48,475,"EDIT PROFILE NAME",1,{175,144,229,255});
    text(r,48,505,"INSTANCE",2,{183,155,226,255});
    roundedFill(r,46,535,198,62,12,{29,26,49,255});text(r,60,552,"MINECRAFT",2,{236,230,248,255});
    text(r,60,577,"JAVA 26.3",1,{164,145,195,255});
    text(r,48,590,"STORAGE",1,{183,155,226,255});text(r,48,615,"/DATA/HORIZON",1,{135,126,157,255});
    text(r,48,620,UI_ONLY_BUILD?"LAUNCHER UI TEST":"HORIZON 1.16",1,{161,130,218,255});
    const int X=292;
    if(screen==Screen::Home){
        const char* subTabs[]={"OVERVIEW","MODS","WORLDS","MULTI","PACKS"};
        for(int i=0;i<5;++i){
            const int sx=X+i*150;
            fill(r,sx,124,132,25,i==0?SDL_Color{48,32,76,255}:SDL_Color{22,19,38,255});
            text(r,sx+10,133,subTabs[i],1,i==0?SDL_Color{237,220,255,255}:SDL_Color{139,128,163,255});
        }
        text(r,X,170,"WELCOME BACK",2,{185,161,221,255});text(r,X,204,"YOUR MINECRAFT",4,{246,241,255,255});
        text(r,X,240,"ADVENTURE STARTS HERE",2,{169,145,207,255});
        roundedFill(r,X,265,590,300,24,{57,35,91,205});roundedFill(r,X,265,590,4,2,{213,170,255,245});
        text(r,X+28,292,"JAVA EDITION",2,{181,153,229,255});text(r,X+28,335,"MINECRAFT 26.3",3,{246,241,255,255});
        text(r,X+28,382,UI_ONLY_BUILD?"VISUAL PREVIEW - NO GAME BACKEND":"LOCAL INSTANCE / JAVA 25",1,{162,146,189,255});
        const char* actions[]={"PLAY","IMPORT GAME FILES","PROFILE OPTIONS"};
        for(int i=0;i<3;++i){int y=420+i*46;bool active=i==selected;
            roundedFill(r,X+24,y,535,42,14,active?SDL_Color{184,139,238,235}:SDL_Color{79,54,119,190});
            text(r,X+44,y+12,actions[i],1,{246,240,255,255});}
        fill(r,X+24,static_cast<int>(selectionY),4,36,{205,151,255,255});
        roundedFill(r,900,265,290,142,20,{48,29,79,195});text(r,922,289,"INSTANCE STATUS",1,{181,153,229,255});
        text(r,922,324,minecraft263FilesPresent()?"GAME FILES FOUND":"GAME FILES MISSING",1,minecraft263FilesPresent()?SDL_Color{116,218,166,255}:SDL_Color{255,190,112,255});
        text(r,922,359,UI_ONLY_BUILD?"GAME BACKEND DISABLED":(java25RuntimePresent()?"JAVA 25 READY":"JAVA 25 NOT INSTALLED"),1,UI_ONLY_BUILD?SDL_Color{255,190,112,255}:(java25RuntimePresent()?SDL_Color{116,218,166,255}:SDL_Color{255,190,112,255}));
        roundedFill(r,900,423,290,142,20,{48,29,79,195});text(r,922,448,"CAPTURES / CHANGELOG",1,{181,153,229,255});
        text(r,922,481,"NO CAPTURES AVAILABLE",1,{233,226,247,255});text(r,922,510,"1.16 REDESIGN IN PROGRESS",1,{162,146,189,255});
        text(r,X,600,importStatus,1,{255,197,120,255});text(r,X,645,"UP DOWN SELECT  L R CHANGE SECTION",1,{139,128,163,255});
    }else if(screen==Screen::Worlds||screen==Screen::Multiplayer||screen==Screen::Packs){
        const char* heading=screen==Screen::Worlds?"WORLDS":(screen==Screen::Multiplayer?"MULTIPLAYER":"MODS AND PACKS");
        const char* sub=screen==Screen::Worlds?"YOUR SINGLE-PLAYER SAVES":(screen==Screen::Multiplayer?"SERVER SHORTCUTS":"CUSTOMIZE YOUR INSTANCE");
        const char* card=screen==Screen::Worlds?"WORLD LIBRARY":(screen==Screen::Multiplayer?"SERVER LIST":"CONTENT LIBRARY");
        const char* empty=screen==Screen::Worlds?"NO WORLDS INDEXED YET":(screen==Screen::Multiplayer?"NO SERVERS SAVED":"NO PACKS INDEXED");
        const char* detail=screen==Screen::Worlds?"WORLD DISCOVERY AND LAUNCH ARE NOT CONNECTED":(screen==Screen::Multiplayer?"SERVER AUTHENTICATION AND CONNECTION NOT WIRED":"MOD LOADING AND PACK INSTALLATION NOT CONNECTED");
        text(r,X,151,heading,3,{246,241,255,255});text(r,X,194,sub,1,{169,145,207,255});
        roundedFill(r,X,235,895,330,22,{48,29,79,195});text(r,X+28,270,card,2,{185,157,229,255});
        if(contentItemCount==0) text(r,X+28,325,empty,2,{242,235,252,255});
        else for(int i=0;i<contentItemCount&&i<6;++i)
            text(r,X+28,320+i*34,contentItems[i],1,{242,235,252,255});
        text(r,X+28,535,detail,1,{163,147,190,255});
        text(r,X,610,"SECTION STATUS: DEVELOPMENT",1,{255,197,120,255});
    }else if(screen==Screen::Import){
        text(r,X,151,"IMPORT GAME FILES",3,{246,241,255,255});text(r,X,194,"SCAN USB AND DATA STORAGE",1,{169,145,207,255});
        fill(r,X,235,895,330,{25,21,44,255});text(r,X+28,270,"MINECRAFT FOLDER",2,{185,157,229,255});
        text(r,X+28,325,importStatus,1,importFound?SDL_Color{116,218,166,255}:SDL_Color{255,190,112,255});
        text(r,X+28,370,"REQUIRED: ASSETS LIBRARIES VERSIONS",1,{163,147,190,255});
        text(r,X+28,415,"PRESS CROSS TO COPY THE DETECTED FOLDER",1,{242,235,252,255});
        text(r,X,610,"CROSS IMPORT CIRCLE BACK",1,{139,128,163,255});
    }else{
        text(r,X,151,"SETTINGS",3,{246,241,255,255});text(r,X,194,"LAUNCHER CONFIGURATION",1,{169,145,207,255});
        fill(r,X,235,895,330,{25,21,44,255});
        const char* opts[]={"SCAN FOR MINECRAFT DATA",targetFps==60?"FRAME LIMIT: 60 FPS":"FRAME LIMIT: 30 FPS","RENAME ACTIVE PROFILE","BACK TO HOME"};
        for(int i=0;i<4;++i){int y=270+i*66;bool active=i==selected;
            roundedFill(r,X+24,y,840,50,16,active?SDL_Color{184,139,238,235}:SDL_Color{79,54,119,190});
            text(r,X+46,y+20,opts[i],1,{242,235,252,255});}
        text(r,X+28,545,"FPS IS A FRAME CAP, NOT A PERFORMANCE GUARANTEE",1,{163,147,190,255});
        text(r,X,610,"SETTINGS",1,{255,197,120,255});
    }
    if(screenChangedAt && now-screenChangedAt<220){
        const Uint8 fade=static_cast<Uint8>(150.0f*(1.0f-float(now-screenChangedAt)/220.0f));
        fill(r,28,112,1224,570,{8,6,18,fade});
    }
    if(renameProfileMode){
        roundedFill(r,330,270,620,150,14,{39,30,61,245});
        text(r,365,300,"RENAME PROFILE - TYPE WITH KEYBOARD",1,{242,235,252,255});
        roundedFill(r,365,335,550,42,8,{20,17,34,255});
        text(r,382,350,profileNameBuffer,2,{255,255,255,255});
    }
    drawCursor(r);SDL_RenderPresent(r);SDL_UpdateWindowSurface(window);
}
}

int main(int, char**) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK | SDL_INIT_GAMECONTROLLER) != 0) {
        std::printf("Horizon SDL init failed: %s\n", SDL_GetError());
        return 1;
    }

    // Match the official OpenOrbis SDL2 sample: load the PS4 FreeType
    // system module before creating the SDL window. This avoids a known
    // Orbis SDL startup failure caused by unresolved FreeType NIDs.
    const int freetypeResult = sceSysmoduleLoadModule(ORBIS_SYSMODULE_FREETYPE_OL);
    if (freetypeResult < 0) {
        std::printf("Horizon FreeType module load failed: 0x%x\n",
                    static_cast<unsigned int>(freetypeResult));
        SDL_Quit();
        return 4;
    }

    SDL_Window* window = SDL_CreateWindow("Launcher UI TEST", SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED, W, H, SDL_WINDOW_FULLSCREEN_DESKTOP);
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
    SDL_RenderSetLogicalSize(renderer,W,H);
    // Use the native Orbis pad API for DS4 touch data: this SDL2 port does not
    // define SDL_CONTROLLERTOUCHPAD events.
    int userId = -1;
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_USER_SERVICE);
    sceSysmoduleLoadModuleInternal(ORBIS_SYSMODULE_INTERNAL_PAD);
    if ((nativeUserServiceReady = (sceUserServiceInitialize(nullptr) >= 0)) &&
        sceUserServiceGetInitialUser(&userId) >= 0 &&
        scePadInit() >= 0 && userId >= 0) {
        nativePadHandle = scePadOpen(userId, ORBIS_PAD_PORT_TYPE_STANDARD, 0, nullptr);
        if (nativePadHandle >= 0) {
            OrbisPadInformation info{};
            if (scePadGetControllerInformation(nativePadHandle, &info) == 0 &&
                info.touchResolutionX > 0 && info.touchResolutionY > 0) {
                nativeTouchWidth = info.touchResolutionX;
                nativeTouchHeight = info.touchResolutionY;
            }
        }
    }
    SDL_GameController* controller = SDL_NumJoysticks() > 0 && SDL_IsGameController(0) ? SDL_GameControllerOpen(0) : nullptr;
    SDL_Joystick* stick = (!controller && SDL_NumJoysticks() > 0) ? SDL_JoystickOpen(0) : nullptr;
    loadLocalProfiles();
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
            if(renameProfileMode && e.type==SDL_TEXTINPUT) {
                size_t used=std::strlen(profileNameBuffer);
                if(used+std::strlen(e.text.text)<sizeof(profileNameBuffer))
                    std::strncat(profileNameBuffer,e.text.text,sizeof(profileNameBuffer)-used-1);
                continue;
            }
            if (e.type == SDL_KEYDOWN) {
                if(renameProfileMode) {
                    if(e.key.keysym.sym==SDLK_BACKSPACE){size_t n=std::strlen(profileNameBuffer);if(n)profileNameBuffer[n-1]=0;}
                    else if(e.key.keysym.sym==SDLK_RETURN)finishRenameProfile(true);
                    else if(e.key.keysym.sym==SDLK_ESCAPE)finishRenameProfile(false);
                    continue;
                }
                switch (e.key.keysym.sym) {
                    case SDLK_UP: change(-1); break;
                    case SDLK_DOWN: change(1); break;
                    case SDLK_LEFT: cycleSection(-1); break;
                    case SDLK_RIGHT: cycleSection(1); break;
                    case SDLK_RETURN: case SDLK_SPACE: confirm(); break;
                    case SDLK_ESCAPE: back(); break;
                    default: break;
                }
            }
            if (e.type == SDL_JOYHATMOTION) {
                if (e.jhat.value & SDL_HAT_UP) change(-1);
                else if (e.jhat.value & SDL_HAT_DOWN) change(1);
                else if (e.jhat.value & SDL_HAT_LEFT) cycleSection(-1);
                else if (e.jhat.value & SDL_HAT_RIGHT) cycleSection(1);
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
            }
            if (e.type == SDL_MOUSEBUTTONDOWN) {
                cursorTargetX = static_cast<float>(e.button.x);
                cursorTargetY = static_cast<float>(e.button.y);
                cursorVisible = true;
                if (e.button.button == SDL_BUTTON_LEFT)
                    activateAt(e.button.x, e.button.y);
            }
        }
        if (nativePadHandle >= 0) {
            OrbisPadData padData{};
            if (scePadReadState(nativePadHandle, &padData) == 0 && padData.connected) {
                const bool touching=padData.touch.fingers>0;
                if(touching) {
                    cursorTargetX=std::max(0.0f,std::min(float(W-1),float(padData.touch.touch[0].x)*W/float(nativeTouchWidth)));
                    cursorTargetY=std::max(0.0f,std::min(float(H-1),float(padData.touch.touch[0].y)*H/float(nativeTouchHeight)));
                    cursorVisible=true;
                }
                const bool touchClick=(padData.buttons & ORBIS_PAD_BUTTON_TOUCH_PAD)!=0;
                if(touchClick&&!nativeTouchClickDown)activateAt(static_cast<int>(cursorX),static_cast<int>(cursorY));
                nativeTouchClickDown=touchClick;
                const bool l1=(padData.buttons & ORBIS_PAD_BUTTON_L1)!=0;
                const bool r1=(padData.buttons & ORBIS_PAD_BUTTON_R1)!=0;
                if(l1&&!nativeL1Down)cycleProfile(-1);
                if(r1&&!nativeR1Down)cycleProfile(1);
                nativeL1Down=l1; nativeR1Down=r1;
                nativeTouching=touching;
            }
        }
        render(renderer, window);
        const Uint32 frameMs=targetFps==60?16u:33u;
        const Uint32 elapsed=SDL_GetTicks()-lastFrameAt;
        if(elapsed<frameMs)SDL_Delay(frameMs-elapsed);
        lastFrameAt=SDL_GetTicks();
    }
    if (nativePadHandle >= 0) scePadClose(nativePadHandle);
    if (nativeUserServiceReady) sceUserServiceTerminate();
    if (controller) SDL_GameControllerClose(controller);
    if (stick) SDL_JoystickClose(stick);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
