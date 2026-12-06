#include <dkr/development.h>

DKR_CALLBACK(on_boot) void custom_soundtracks(void) {
    if (dkr2_capability("soundtrack") == 1 && dkr2_capability("soundtrack-adventure") == 1 &&
        dkr2_capability("soundtrack-hubs") == 1 && dkr2_capability("soundtrack-bosses") == 1)
        dkr_log("Custom Soundtracks is ready for Track Select, offline Adventure courses, hubs and boss races.");
}
