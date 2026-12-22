package org.horizon.bootstrap;

import java.lang.reflect.Method;

/**
 * First-stage game backend test: starts the Java 25 VM, resolves the LWJGL 3.4.3
 * Orbis facade and creates a real OpenGL context through its SDL3 API.
 */
public final class HorizonBootstrap {
    private HorizonBootstrap() {}

    public static void main(String[] args) throws Exception {
        System.out.println("HORIZON_JNI_SMOKE_OK");
        System.out.println("java.version=" + System.getProperty("java.version"));
        System.out.println("java.home=" + System.getProperty("java.home"));
        System.out.println("user.dir=" + System.getProperty("user.dir"));

        Class<?> init = Class.forName("org.lwjgl.sdl.SDLInit");
        Class<?> video = Class.forName("org.lwjgl.sdl.SDLVideo");
        Class<?> error = Class.forName("org.lwjgl.sdl.SDLError");
        Method sdlInit = init.getMethod("SDL_Init", int.class);
        Method sdlQuit = init.getMethod("SDL_Quit");
        Method createWindow = video.getMethod("SDL_CreateWindow",
                CharSequence.class, int.class, int.class, long.class);
        Method createContext = video.getMethod("SDL_GL_CreateContext", long.class);
        Method swapWindow = video.getMethod("SDL_GL_SwapWindow", long.class);
        Method destroyContext = video.getMethod("SDL_GL_DestroyContext", long.class);
        Method destroyWindow = video.getMethod("SDL_DestroyWindow", long.class);
        Method getError = error.getMethod("SDL_GetError");

        if (!((Boolean) sdlInit.invoke(null, 0x20))) {
            throw new IllegalStateException("SDL3 facade init failed: " + getError.invoke(null));
        }

        long window = 0;
        long context = 0;
        try {
            window = (Long) createWindow.invoke(null, "Horizon 26.3 backend probe", 1280, 720, 0x2L);
            if (window == 0) {
                throw new IllegalStateException("SDL3 window creation failed: " + getError.invoke(null));
            }
            context = (Long) createContext.invoke(null, window);
            if (context == 0) {
                throw new IllegalStateException("SDL3 OpenGL context failed: " + getError.invoke(null));
            }
            if (!((Boolean) swapWindow.invoke(null, window))) {
                throw new IllegalStateException("SDL3 OpenGL swap failed: " + getError.invoke(null));
            }
            System.out.println("HORIZON_SDL3_EGL_BACKEND_OK");
        } finally {
            if (context != 0) destroyContext.invoke(null, context);
            if (window != 0) destroyWindow.invoke(null, window);
            sdlQuit.invoke(null);
        }
    }
}
