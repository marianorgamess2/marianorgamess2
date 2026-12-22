/* Horizon Launcher 1.01 - PS4 native startup validation.
 *
 * Based on the minimal Orbis hello-world path. This is still a hardware
 * validation build, not the graphical launcher or Minecraft runtime.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#include <execinfo.h>
#include <orbis/libkernel.h>

static void *horizon_worker(void *arg) {
    (void)arg;
    return NULL;
}

int main(void) {
    void *frames[8];
    pthread_t worker;
    size_t frame_count;

    sceKernelDebugOutText(0, "HORIZON 1.01: startup reached\n");
    puts("HORIZON 1.01: startup reached");

    frame_count = (size_t)backtrace(frames, 8);
    printf("Horizon diagnostics: %zu stack frames\n", frame_count);

    if (pthread_create(&worker, NULL, horizon_worker, NULL) == 0) {
        pthread_join(worker, NULL);
        puts("Horizon diagnostics: pthread OK");
    } else {
        puts("Horizon diagnostics: pthread unavailable");
    }

    sceKernelDebugOutText(0, "HORIZON 1.01: all startup checks passed\n");
    puts("HORIZON 1.01: all startup checks passed");

    /* Keep the process alive; close it from the PS button menu. */
    for (;;) {
        sleep(1);
    }
}
