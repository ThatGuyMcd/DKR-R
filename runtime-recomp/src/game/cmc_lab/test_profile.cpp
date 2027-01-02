#include "test_profile.hpp"
#include "../mods/magic_code_library.hpp"
#include "../mods/online_mod_bundle.hpp"
#include <algorithm>
#include <random>

namespace dkr::cmc_lab {
namespace {
namespace fs = std::filesystem;
using mods::Error;
using mods::online::check_storage;

bool simple_name(const fs::path& part) {
    const auto name = part.u8string();
    return !name.empty() && name.size() <= 128 && std::ranges::all_of(name, [](char8_t c) {
        return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_';
    });
}

mods::Bytes checked_build(const fs::path& home, const TestRequest& request) {
    const auto& file = request.package;
    const auto job = file.parent_path();
    if (!file.is_absolute() || job.parent_path() != home / "cmc-lab" / "jobs" || !simple_name(job.filename()) ||
        !simple_name(file.stem()) || file.extension() != ".nrm")
        throw Error("Choose a finished CMC Lab build from this project workspace.");
    check_storage(file, false);
    if (fs::hard_link_count(file) != 1)
        throw Error("Build a separate package for testing.");
    auto bytes = mods::read_file(file, mods::code::MaxPackage);
    if (bytes.empty() || mods::sha256(bytes) != request.sha256)
        throw Error("The package has changed. Rebuild it before testing.");
    return bytes;
}

fs::path library_root(const fs::path& profile) {
    return profile / "mods" / "custom-magic-codes";
}
} // namespace

TestProfile::TestProfile(const fs::path& home) : home_(home) {
    if (!home.is_absolute() || home.lexically_normal() != home || home == home.root_path())
        throw Error("CMC Lab needs a local launcher profile.");
    const auto lab = home / "cmc-lab";
    check_storage(lab / "jobs", true);
    std::random_device random;
    mods::Bytes nonce(16);
    for (auto& b : nonce)
        b = static_cast<std::uint8_t>(random());
    directory_ = lab / ("test-" + mods::sha256(nonce));
    if (!fs::create_directory(directory_))
        throw Error("Could not create a fresh test profile.");
}

TestProfile::~TestProfile() {
    cleanup();
}

TestProfile::Review TestProfile::stage(const TestRequest& request, std::string_view host_version) {
    if (directory_.empty() || !host_version_.empty() || host_version.empty())
        throw Error("Start a new test for this build.");
    check_storage(directory_, true);
    const auto bytes = checked_build(home_, request);
    host_version_ = host_version;
    mods::code::Library library(library_root(directory_), host_version_);
    const auto digest = library.import(bytes);
    const auto items = library.scan();
    if (digest != request.sha256 || items.size() != 1 || items.front().digest != digest || !items.front().selected ||
        items.front().approved || items.front().enabled)
        throw Error("The test profile did not start with one disabled code.");
    if (!items.front().compatibility.empty())
        throw Error(items.front().compatibility);
    staged_digest_ = digest;
    return {items.front().name, items.front().version, digest};
}

void TestProfile::enable_after_confirmation(std::string_view confirmed_digest) {
    if (directory_.empty() || staged_digest_.empty() || confirmed_digest != staged_digest_)
        throw Error("Review and approve this exact build for this test only.");
    check_storage(directory_, true);
    mods::code::Library library(library_root(directory_), host_version_);
    const auto items = library.scan();
    if (items.size() != 1 || items.front().digest != staged_digest_ || !items.front().selected ||
        items.front().approved || items.front().enabled ||
        mods::sha256(*library.payload(staged_digest_)) != staged_digest_)
        throw Error("The staged package has changed. Start a new test.");
    library.approve(staged_digest_, true);
    library.enable(staged_digest_, true);
    staged_digest_.clear();
}

void TestProfile::verify_launch(const fs::path& profile, std::string_view digest, std::string_view host_version,
                                bool course) {
    const auto name = profile.filename().u8string();
    if (!profile.is_absolute() || profile != profile.lexically_normal() ||
        profile.parent_path().filename() != "cmc-lab" || !name.starts_with(u8"test-") || name.size() != 69 ||
        name.find_first_not_of(u8"0123456789abcdef", 5) != std::u8string::npos || digest.empty() ||
        digest.size() % 64 != 0 || digest.size() > (course ? 512U : 64U))
        throw Error("Invalid CMC Lab test profile.");
    const auto root = library_root(profile);
    check_storage(root / "library.json", false);
    mods::code::Library library(root, std::string(host_version));
    const auto items = library.scan();
    if (items.size() != digest.size() / 64)
        throw Error("The reviewed package count changed.");
    for (std::size_t pos = 0; pos < digest.size(); pos += 64) {
        const auto expected = digest.substr(pos, 64);
        const auto item = std::ranges::find_if(items, [&](const auto& i) { return i.digest == expected; });
        if (item == items.end() || !item->approved || !item->selected || !item->enabled ||
            !item->compatibility.empty() || mods::sha256(*library.payload(item->digest)) != expected)
            throw Error("The test needs approved, unchanged builds.");
        for (std::size_t prev = 0; prev < pos; prev += 64)
            if (digest.substr(prev, 64) == expected)
                throw Error("Duplicate test package.");
    }
}

bool TestProfile::cleanup() noexcept {
    if (directory_.empty())
        return true;
    try {
        check_storage(directory_, true);
        for (const auto& entry : fs::recursive_directory_iterator(directory_))
            check_storage(entry.path(), entry.is_directory());
        fs::remove_all(directory_);
        directory_.clear();
        return true;
    } catch (...) {
        return false;
    }
}
} // namespace dkr::cmc_lab
