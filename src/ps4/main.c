#include <stdio.h>
#include <unistd.h>
#include <orbis/libkernel.h>

/*
 * Horizon first hardware milestone.
 * This intentionally tests only process startup and the Orbis debug channel.
 * It is not the graphical launcher and does not run Minecraft.
 */
int main(void) {
    sceKernelDebugOutText(0, "HORIZON LAUNCHER - PS4 BOOT TEST\n");
    puts("HORIZON LAUNCHER - PS4 BOOT TEST");
    sceKernelDebugOutText(0, "Boot test reached main(). Close with the PS button.\n");

    for (;;) {
        sleep(1);
    }
}
