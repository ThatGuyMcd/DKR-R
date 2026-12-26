#include <dkr/magic_codes.h>
#include <dkr/visual_assets.h>

// The host consumes the declarative profiles and the frozen options before
// the session. Do not issue per-frame VM commands or intercept guest rendering.
DKR_EXPORT unsigned billboard_profile_version(void) {
    return DKR_VISUAL_ASSETS_VERSION;
}
