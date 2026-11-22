// The online directory is a libdatachannel (WebRTC) client. A build with
// DKR_NETPLAY_WEBRTC=0 links no transport, so the directory reports itself
// unavailable and every request is a no-op. Kept separate from
// online_directory.cpp so the transport-free build links no socket code.
#include "online_directory.hpp"

#include <mutex>
#include <unordered_map>

namespace dkr::online {
namespace {
std::shared_ptr<Bridge> bridge_for(const void* owner) {
    static std::mutex mutex;
    static std::unordered_map<const void*, std::shared_ptr<Bridge>> bridges;
    std::scoped_lock lock(mutex);
    auto& entry = bridges[owner];
    if (!entry)
        entry = std::make_shared<Bridge>();
    return entry;
}
std::shared_ptr<const View> unavailable_view() {
    static const auto view = [] {
        auto value = std::make_shared<View>();
        value->feature_enabled = false;
        value->status = "The online directory is not available in this build.";
        value->error = value->status;
        return std::shared_ptr<const View>(value);
    }();
    return view;
}
std::string g_compatibility;
} // namespace

void bind_account(AccountView, AccountRequest) {
}
void shutdown_account() {
}
void configure(const std::filesystem::path&) {
}
std::shared_ptr<const View> view() {
    return unavailable_view();
}
void connect(bool) {
}
void refresh_profile() {
}
void visibility(bool) {
}
void hidden(bool) {
}
void request_join(std::string, std::string, bool, std::string) {
}
void cancel_join() {
}
bool take_bootstrap(const void*, Bootstrap&) {
    return false;
}
std::shared_ptr<Bridge> bridge(const void* owner) {
    return bridge_for(owner);
}
void forget(const void* owner) {
    static std::mutex mutex;
    static std::unordered_map<const void*, std::shared_ptr<Bridge>> bridges;
    std::scoped_lock lock(mutex);
    bridges.erase(owner);
}
void publish(const void*, Json) {
}
std::vector<Json> commands(const void* owner) {
    std::scoped_lock lock(bridge_for(owner)->mutex);
    return {};
}
int hosting_mode(const void*) {
    return 0;
}
void respond(const void*, Json) {
}
secure::KeyPair client_key(const void*) {
    return {};
}
bool bypass_code_resolution(const void*, const secure::Key&) {
    return false;
}
bool begin_code_join(const void*, std::string, std::string, const secure::Key&, bool) {
    return false;
}
std::string compatibility() {
    return g_compatibility;
}
void compatibility(std::string value) {
    g_compatibility = std::move(value);
}
} // namespace dkr::online
