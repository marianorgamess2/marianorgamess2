package runner.gpu;

/** JNI bridge consumed by the pinned LWJGL 3.4.3 Orbis adapter. */
public final class NativeInput {
    private NativeInput() {}

    public static final int WIDTH = 1280, HEIGHT = 720;
    public static final int TYPE = 0, RAW_KEY = 1, UNICODE_SCALAR = 2, MODIFIERS = 3;
    public static final int X = 4, Y = 5, BUTTON = 6, PRESSED_KEYS = 7, FOCUS = 15, WHEEL_DELTA = 16;
    public static final int EVENT_WORDS = 17;
    public static final int EVENT_RESET = 1, EVENT_FOCUS = 2, EVENT_KEY_DOWN = 3, EVENT_KEY_UP = 4;
    public static final int EVENT_TEXT = 5, EVENT_MODIFIERS = 6, EVENT_MOTION = 7;
    public static final int EVENT_BUTTON_DOWN = 8, EVENT_BUTTON_UP = 9, EVENT_WHEEL = 10;

    public static native int start();
    public static native void stop();
    public static native void setPointer(int x, int y);
    /** Returns 0 for one event, 1 for timeout/no event, or a negative error. */
    public static native int readEvent(int[] packet, int timeoutMillis);
}
