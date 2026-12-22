#include <SDL2/SDL.h>
#include <orbis/Sysmodule.h>
#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>

namespace {
constexpr int W = 1280;
constexpr int H = 720;
enum class Screen { Home, Import, Settings };
int selected = 0;
Screen screen = Screen::Home;
bool running = true;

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

void change(int delta) {
    const int count = screen == Screen::Home ? 3 : 1;
    selected = std::max(0, std::min(count - 1, selected + delta));
}
void confirm() {
    if (screen == Screen::Home) {
        if (selected == 1) screen = Screen::Import;
        else if (selected == 2) screen = Screen::Settings;
    }
}
void back() { screen = Screen::Home; selected = 0; }

void render(SDL_Renderer* r, SDL_Window* window) {
    fill(r,0,0,W,H,{12,16,27,255});
    fill(r,0,0,W,8,{74,190,255,255});
    text(r,64,48,"HORIZON",5,{240,246,255,255});
    text(r,68,96,"MINECRAFT LAUNCHER FOR PS4",2,{110,178,220,255});
    fill(r,64,150,1152,2,{43,58,79,255});

    if (screen == Screen::Home) {
        text(r,84,195,"WELCOME",3,{235,242,255,255});
        const char* labels[] = {"PLAY","IMPORT ZIP","SETTINGS"};
        const char* hints[] = {"MINECRAFT RUNTIME NOT CONNECTED","ADD YOUR .MINECRAFT ZIP","CONFIGURE YOUR DATA FOLDER"};
        for (int i=0;i<3;++i) {
            int y=270+i*112;
            bool active=i==selected;
            fill(r,80,y,760,84,active?SDL_Color{30,83,119,255}:SDL_Color{24,31,46,255});
            fill(r,80,y,active?8:3,84,active?SDL_Color{74,190,255,255}:SDL_Color{53,70,92,255});
            text(r,112,y+17,labels[i],3,{245,248,255,255});
            text(r,420,y+28,hints[i],1,{150,174,198,255});
        }
        fill(r,900,270,300,308,{20,28,42,255});
        text(r,930,300,"PROJECT STATUS",2,{74,190,255,255});
        text(r,930,365,"RUST CORE",2,{235,242,255,255});
        text(r,930,395,"TESTED",2,{100,220,160,255});
        text(r,930,455,"PS4 UI",2,{235,242,255,255});
        text(r,930,485,"EARLY BUILD",2,{255,197,95,255});
        text(r,84,650,"UP DOWN  SELECT  BACK",2,{130,154,180,255});
    } else if (screen == Screen::Import) {
        text(r,84,205,"IMPORT MINECRAFT DATA",3,{235,242,255,255});
        fill(r,80,280,1120,250,{20,28,42,255});
        text(r,120,325,"USB ZIP IMPORT",3,{74,190,255,255});
        text(r,120,390,"NEXT: CONNECT THE ZIP IMPORTER TO THIS SCREEN",2,{235,242,255,255});
        text(r,120,445,"REQUIRED: ASSETS  LIBRARIES  VERSIONS",2,{150,174,198,255});
        text(r,84,650,"CIRCLE OR ESC  BACK",2,{130,154,180,255});
    } else {
        text(r,84,205,"SETTINGS",3,{235,242,255,255});
        fill(r,80,280,1120,250,{20,28,42,255});
        text(r,120,335,"MINECRAFT FOLDER",2,{74,190,255,255});
        text(r,120,385,"SAVED PATH SUPPORT IS IN THE RUST CORE",2,{235,242,255,255});
        text(r,120,445,"PS4 FILE PICKER INTEGRATION IS NEXT",2,{150,174,198,255});
        text(r,84,650,"CIRCLE OR ESC  BACK",2,{130,154,180,255});
    }
    SDL_RenderPresent(r);
    SDL_UpdateWindowSurface(window);
}
}

int main(int, char**) {
    setvbuf(stdout, nullptr, _IONBF, 0);
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) {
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
    SDL_Joystick* stick = SDL_NumJoysticks() > 0 ? SDL_JoystickOpen(0) : nullptr;
    while (running) {
        SDL_Event e;
        while (SDL_PollEvent(&e)) {
            if (e.type == SDL_QUIT) running = false;
            if (e.type == SDL_KEYDOWN) {
                switch (e.key.keysym.sym) {
                    case SDLK_UP: change(-1); break;
                    case SDLK_DOWN: change(1); break;
                    case SDLK_RETURN: case SDLK_SPACE: confirm(); break;
                    case SDLK_ESCAPE: back(); break;
                    default: break;
                }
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
            if (e.type == SDL_MOUSEMOTION && screen == Screen::Home) {
                int y=e.motion.y;
                if (y>=270 && y<578) selected=std::max(0,std::min(2,(y-270)/112));
            }
            if (e.type == SDL_MOUSEBUTTONDOWN && screen == Screen::Home) {
                int y=e.button.y;
                if (y>=270 && y<578) { selected=std::max(0,std::min(2,(y-270)/112)); confirm(); }
            }
        }
        render(renderer, window);
        SDL_Delay(16);
    }
    if (stick) SDL_JoystickClose(stick);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 0;
}
