// Native file dialogs do not exist on Horizon: the console has no window
// manager and the app is sandboxed to its own mount points. Nativefiledialog
// is a hard dependency of the pinned RT64 CMake project, so this translation
// unit satisfies its C API and reports the gated feature instead of building
// a desktop toolkit. ROM selection is the fixed sdmc:/switch/DKR-R path.
#include <nfd.h>

#include <cstdlib>
#include <mutex>
#include <string>

namespace {
std::mutex error_mutex;
std::string error_text;

void set_error(const char* message) {
    std::lock_guard lock(error_mutex);
    error_text = message;
}

nfdresult_t unavailable() {
    set_error("Native file dialogs are not available on Nintendo Switch.");
    return NFD_ERROR;
}
} // namespace

extern "C" {

nfdresult_t NFD_Init(void) {
    return NFD_OKAY;
}

void NFD_Quit(void) {}

void NFD_FreePathN(nfdnchar_t* filePath) {
    std::free(filePath);
}

nfdresult_t NFD_OpenDialogN(nfdnchar_t** outPath, const nfdnfilteritem_t*, nfdfiltersize_t, const nfdnchar_t*) {
    if (outPath != nullptr)
        *outPath = nullptr;
    return unavailable();
}

nfdresult_t NFD_SaveDialogN(nfdnchar_t** outPath, const nfdnfilteritem_t*, nfdfiltersize_t, const nfdnchar_t*,
                           const nfdnchar_t*) {
    if (outPath != nullptr)
        *outPath = nullptr;
    return unavailable();
}

nfdresult_t NFD_PickFolderN(nfdnchar_t** outPath, const nfdnchar_t*) {
    if (outPath != nullptr)
        *outPath = nullptr;
    return unavailable();
}

void NFD_FreePathU8(nfdu8char_t* filePath) {
    std::free(filePath);
}

nfdresult_t NFD_OpenDialogU8(nfdu8char_t** outPath, const nfdu8filteritem_t*, nfdfiltersize_t, const nfdu8char_t*) {
    if (outPath != nullptr)
        *outPath = nullptr;
    return unavailable();
}

nfdresult_t NFD_SaveDialogU8(nfdu8char_t** outPath, const nfdu8filteritem_t*, nfdfiltersize_t, const nfdu8char_t*,
                           const nfdu8char_t*) {
    if (outPath != nullptr)
        *outPath = nullptr;
    return unavailable();
}

nfdresult_t NFD_PickFolderU8(nfdu8char_t** outPath, const nfdu8char_t*) {
    if (outPath != nullptr)
        *outPath = nullptr;
    return unavailable();
}

const char* NFD_GetError(void) {
    std::lock_guard lock(error_mutex);
    return error_text.c_str();
}

void NFD_ClearError(void) {
    std::lock_guard lock(error_mutex);
    error_text.clear();
}

} // extern "C"
