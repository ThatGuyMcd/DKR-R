// RT64-off builds link no texture-pack library: the pack index, importer and
// renderer binding live in runtime_texture_packs.cpp, which ships with the
// renderer. The Mod Store's install manager is compiled either way, so keep it
// linkable and report texture packs as a gated feature instead of pretending a
// pack was installed.
#include "mod_store_install.hpp"
#include "runtime_texture_packs.hpp"

#include <stdexcept>

namespace dkr::runtime::texture_packs {
void configure(const std::filesystem::path&) {
}
std::vector<PackInfo> snapshot(bool) {
    return {};
}
} // namespace dkr::runtime::texture_packs

namespace dkr::store {
StorePrepared prepare_store_texture(const std::filesystem::path&, const std::filesystem::path&, const std::string&,
                                    std::stop_token, const std::function<void(float, std::string)>&) {
    throw std::runtime_error("Texture packs require the RT64 renderer.");
}
void publish_store_texture(const Json&, const Json&) {
    throw std::runtime_error("Texture packs require the RT64 renderer.");
}
} // namespace dkr::store
