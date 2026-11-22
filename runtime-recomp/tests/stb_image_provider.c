// stb_image and stb_image_write for builds without RT64 (host tests and the
// RT64-off runtime). A build that links RT64 gets both implementations from
// its texture cache and rice importer, so this file is only compiled when the
// renderer is absent.
#define STB_IMAGE_IMPLEMENTATION
#include "stb/stb_image.h"
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb/stb_image_write.h"
