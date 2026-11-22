// devkitA64 newlib gaps the DKR-R runtime needs on Horizon.
//
// Horizon commits memory eagerly and its newlib has no <sys/mman.h>, no
// getpagesize and no quick_exit. flock(), geteuid() and the reentrant
// getentropy backend are declared but not implemented by the Horizon
// libraries.
#include <errno.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <sys/reent.h>
#include <sys/types.h>
#include <unistd.h>

#include <switch/kernel/random.h>

#include "sys/mman.h"

#define DKR_SWITCH_PAGE_SIZE 4096U

static size_t page_rounded(size_t length) {
    return (length + DKR_SWITCH_PAGE_SIZE - 1U) & ~(size_t)(DKR_SWITCH_PAGE_SIZE - 1U);
}

void* mmap(void* address, size_t length, int protection, int flags, int fd, off_t offset) {
    // The runtime's only patterns are anonymous private mappings, optionally
    // followed by mprotect. There is no demand paging here: hand back a fully
    // writable, zero-filled block of the requested size.
    (void)address;
    (void)protection;
    (void)flags;
    (void)fd;
    (void)offset;
    if (length == 0) {
        errno = EINVAL;
        return MAP_FAILED;
    }
    void* memory = aligned_alloc(DKR_SWITCH_PAGE_SIZE, page_rounded(length));
    if (memory == NULL) {
        errno = ENOMEM;
        return MAP_FAILED;
    }
    memset(memory, 0, page_rounded(length));
    return memory;
}

int munmap(void* address, size_t length) {
    (void)length;
    free(address);
    return 0;
}

int mprotect(void* address, size_t length, int protection) {
    (void)address;
    (void)length;
    (void)protection;
    return 0;
}

int getpagesize(void) {
    return (int)DKR_SWITCH_PAGE_SIZE;
}

// newlib declares flock() but the Horizon backend does not implement it.
// A homebrew .nro is the only process touching its own files, so the lock is
// advisory bookkeeping; the atomic-replace paths still validate every write.
int flock(int fd, int operation) {
    (void)fd;
    (void)operation;
    return 0;
}

// The installer lock treats a non-root process differently. Horizon homebrew
// runs as the application process without a POSIX uid; report root so the
// lock file keeps its created mode instead of trying chmod paths the SD card
// rejects anyway.
uid_t geteuid(void) {
    return 0;
}

// libc's getentropy() wrapper calls the reentrant backend, which newlib ships
// without a Horizon implementation. Back it with the CSRNG service.
int _getentropy_r(struct _reent* reent, void* buffer, size_t length) {
    (void)reent;
    if (buffer == NULL && length != 0) {
        errno = EFAULT;
        return -1;
    }
    randomGet(buffer, length);
    return 0;
}

void quick_exit(int status) {
    _Exit(status);
}
