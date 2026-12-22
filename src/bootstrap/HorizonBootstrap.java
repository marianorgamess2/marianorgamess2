package org.horizon.bootstrap;

/** Minimal Java 17-compatible entry point used to prove the Orbis Java 25 JNI path. */
public final class HorizonBootstrap {
    private HorizonBootstrap() {}

    public static void main(String[] args) {
        System.out.println("HORIZON_JNI_SMOKE_OK");
        System.out.println("java.version=" + System.getProperty("java.version"));
        System.out.println("java.home=" + System.getProperty("java.home"));
        System.out.println("user.dir=" + System.getProperty("user.dir"));
    }
}
