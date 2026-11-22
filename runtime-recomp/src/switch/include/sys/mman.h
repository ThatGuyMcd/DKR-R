// Minimal <sys/mman.h> for devkitA64 newlib, which ships none. The pinned
// N64ModernRuntime and sljit allocate anonymous mappings for RDRAM and the
// live recompiler; src/switch/switch_compat.c backs them with aligned_alloc,
// so pages are read/write from creation and the protection flags are advisory.
#pragma once

#include <stddef.h>
#include <sys/types.h>

#define PROT_NONE 0x0
#define PROT_READ 0x1
#define PROT_WRITE 0x2
#define PROT_EXEC 0x4

#define MAP_SHARED 0x1
#define MAP_PRIVATE 0x2
#define MAP_FIXED 0x10
#define MAP_ANON 0x20
#define MAP_ANONYMOUS MAP_ANON
#define MAP_FAILED ((void*)-1)

#ifdef __cplusplus
extern "C" {
#endif

void* mmap(void* address, size_t length, int protection, int flags, int fd, off_t offset);
int munmap(void* address, size_t length);
int mprotect(void* address, size_t length, int protection);
int getpagesize(void);

#ifdef __cplusplus
}
#endif
