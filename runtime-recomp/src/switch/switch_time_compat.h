#pragma once
// newlib on Horizon has no timegm(). The definition lives in switch_compat.c;
// RT64's bundled implot calls it without a declaration, so the rt64 target is
// compiled with -include pointing here instead of patching the implot
// submodule.
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

time_t timegm(struct tm* tm);

#ifdef __cplusplus
}
#endif
