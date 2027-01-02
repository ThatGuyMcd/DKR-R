#include "save_storage.hpp"
#include "dkr_save_codec.hpp"
#include <cassert>
#include <cstdio>
#include <future>
#include <stdexcept>
#if !defined(_WIN32)
#include <unistd.h>
#endif

namespace storage = dkr::runtime::saves::storage;
namespace codec = dkr::runtime::saves::codec;
bool valid(const std::filesystem::path& path, storage::Bytes& bytes) {
    return storage::read_exact(path, 512, bytes) && codec::validate(bytes);
}
namespace {
// Hold the actual durable writer after flush but before either file is replaced.
// The validator uses only the synthetic profile below. No production hooks.
struct SaveGate {
    std::filesystem::path folder;
    std::promise<void> entered, release;
};
thread_local SaveGate* current_gate = nullptr;

bool stall_then_reject(const std::filesystem::path& path, storage::Bytes& bytes) {
    if (!valid(path, bytes))
        return false;
    if (current_gate && path.parent_path() == current_gate->folder &&
        path.filename().string().starts_with("progress.bin.pending-")) {
        current_gate->entered.set_value();
        current_gate->release.get_future().wait();
        return false;
    }
    return true;
}

void check_failed_commit(const std::filesystem::path& root) {
    auto profile = root / "fault-profile" / "saves";
    auto file = profile / "progress.bin";
    auto backup = profile / "progress.bin.bak";
    auto image = codec::blank_image();
    image.slots[0].name = "AAA";
    const auto first = codec::encode(image);
    image.slots[0].name = "BBB";
    const auto second = codec::encode(image);
    image.slots[0].name = "CCC";
    const auto next = codec::encode(image);
    std::string error;
    if (!storage::write_progress(file, first, valid, error) || !storage::write_progress(file, second, valid, error))
        throw std::runtime_error("Could not seed the isolated save");
    SaveGate gate;
    gate.folder = profile;
    auto ready = gate.entered.get_future();
    auto writer = std::async(std::launch::async, [&] {
        current_gate = &gate;
        std::string reason;
        return storage::write_progress(file, next, stall_then_reject, reason) || reason.empty();
    });
    using namespace std::chrono_literals;
    if (ready.wait_for(5s) != std::future_status::ready) {
        gate.release.set_value();
        throw std::runtime_error("Writer never reached the synthetic fault");
    }
    // The pending file is complete but uncommitted. A direct read must see
    // the old image, and a second owner must not pass the transaction lock.
    storage::Bytes bytes;
    const bool live = valid(file, bytes) && bytes == second;
    auto lease = storage::acquire(file, error);
    bool blocked = false;
    if (lease) {
        blocked = !lease->transaction.try_lock();
        if (!blocked)
            lease->transaction.unlock();
    }
    gate.release.set_value();
    if (writer.get() || !live || !blocked)
        throw std::runtime_error("Concurrent read, write exclusion or failed validation was incorrect");
    if (!valid(file, bytes) || bytes != second || !valid(backup, bytes) || bytes != second)
        throw std::runtime_error("Last good progress or backup changed after failure");
    for (const auto& item : std::filesystem::directory_iterator(profile))
        if (item.path().filename().string().starts_with("progress.bin.pending-"))
            throw std::runtime_error("Abandoned pending image");
    lease.reset();
    if (!storage::write_progress(file, next, valid, error) || !valid(file, bytes) || bytes != next ||
        storage::write_atomic(file, first, valid, error, &second) || !valid(file, bytes) || bytes != next ||
        !valid(backup, bytes) || bytes != second)
        throw std::runtime_error("Retry or stale-write refusal lost valid progress");
    std::puts("Save contention, failed primary promotion, backup, retry and stale overwrite refusal passed.");
}
} // namespace

int main() {
    // Isolated deterministic fixture only. Never opens the user's profile.
    const auto root =
        std::filesystem::temp_directory_path() /
        ("dkr-save-policy-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
    std::filesystem::create_directories(root);
    const auto offline = root / "saves" / "dkr.us.v77.bin";
    const auto online = root / "saves" / "online" / "sessions" / "0000000000000001" / "dkr.us.v77.bin";
    const auto original = codec::blank_bytes();
    std::string error;
    assert(storage::write_atomic(offline, original, valid, error));
#if !defined(_WIN32)
    // The temp root may sit behind OS links (macOS /var -> /private/var),
    // which are allowed; a link the user could have planted is not. As root
    // the planted link would itself be root-owned, so only check unprivileged.
    if (geteuid() != 0) {
        std::filesystem::create_directory_symlink(root / "saves", root / "planted");
        assert(!storage::write_atomic(root / "planted" / "dkr.us.v77.bin", original, valid, error));
        assert(error == "Save storage cannot use symbolic links.");
        std::filesystem::remove(root / "planted");
    }
#endif
    storage::protect_offline(root, true);
    // Compare the canonical root even when protection was installed using an
    // alias. This deliberately tests identity independently of link ownership:
    // a root-owned OS alias is legal for writes but not for offline save access.
    const auto root_alias = root.parent_path() / (root.filename().string() + "-alias");
    std::error_code alias_error;
    std::filesystem::create_directory_symlink(root, root_alias, alias_error);
    if (!alias_error) {
        storage::protect_offline(root_alias, true);
        assert(!storage::writable_path(offline, error));
        assert(error == "Offline saves are protected while an online session is active.");
        storage::protect_offline(root, true);
        assert(!storage::writable_path(root_alias / "saves" / "dkr.us.v77.bin", error));
        assert(error == "Offline saves are protected while an online session is active.");
        std::filesystem::remove(root_alias);
    }
    assert(!storage::write_atomic(offline, original, valid, error));
    assert(storage::write_atomic(online, original, valid, error));
    storage::Bytes retained;
    assert(valid(offline, retained) && retained == original);
    storage::protect_offline(root, false);
    auto changed_image = codec::blank_image();
    changed_image.slots[0].name = "NET";
    const auto changed = codec::encode(changed_image);
    assert(storage::write_atomic(online, changed, valid, error));
    assert(valid(online.string() + ".bak", retained) && retained == original);
    auto incomplete = changed;
    incomplete[12] ^= 1;
    assert(!storage::write_atomic(online, incomplete, valid, error));
    assert(valid(online, retained) && retained == changed);
    std::error_code ec;
    const auto alias = root / "saves" / "online" / "alias.bin";
    std::filesystem::create_hard_link(offline, alias, ec);
    if (!ec)
        assert(!storage::write_atomic(alias, changed, valid, error));
    check_failed_commit(root);
    std::filesystem::remove_all(root);
}
