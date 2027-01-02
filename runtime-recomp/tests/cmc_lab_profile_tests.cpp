#include "../src/game/cmc_lab/test_profile.hpp"
#include "magic_code_library.hpp"
#include <iostream>
#include <random>

namespace fs = std::filesystem;
using namespace dkr::cmc_lab;
using namespace dkr::mods;

namespace {
void check(bool condition) {
    if (!condition)
        throw std::runtime_error("CMC Lab isolation check failed");
}

template <typename F> void rejects(F action) {
    try {
        action();
    } catch (const Error&) {
        return;
    }
    throw std::runtime_error("CMC Lab accepted an invalid test request");
}
} // namespace

int main(int argc, char** argv) {
    const auto home = fs::canonical(fs::temp_directory_path()) / ("cmc-lab-" + std::to_string(std::random_device{}()));
    check(fs::create_directory(home));
    const auto jobs = home / "cmc-lab" / "jobs";
    const auto file = jobs / "job-10" / "demo.nrm";
    fs::create_directories(file.parent_path());
    const Bytes original{1, 2, 3};
    const auto sentinel = home / "mods" / "custom-magic-codes" / "library.json";
    fs::create_directories(sentinel.parent_path());
    write_new_file(sentinel, original);
    write_new_file(file, original);
    const auto hash = sha256(original);
    TestRequest untrusted{file, hash};
    check(!untrusted.confirmed());
    untrusted.confirmed_sha256 = std::string(64, '0');
    check(!untrusted.confirmed());
    untrusted.confirmed_sha256 = hash;
    check(untrusted.confirmed());
    untrusted.sha256.clear();
    check(!untrusted.confirmed());
    const auto attempt = [&](const fs::path& p, const std::string& digest) {
        TestProfile job(home);
        rejects([&] { job.stage({p, digest}, DKR_CODE_HOST_VERSION); });
        check(fs::is_empty(job.directory()));
        check(job.cleanup() && job.cleanup());
    };
    check(!test_available());
    rejects([&] { TestProfile::verify_launch(home, hash, DKR_CODE_HOST_VERSION); });
    rejects([] { TestProfile relative("relative"); });
    attempt("demo.nrm", hash);
    attempt(sentinel, hash);
    attempt(jobs / "job-10" / ".." / "job-10" / file.filename(), hash);
    attempt(jobs / "job-10" / "nested" / file.filename(), hash);
    attempt(file, std::string(64, '0'));
    attempt(file, hash); // Same digest, invalid package. Never import by hash alone.
    std::error_code ec;
    const auto alias = jobs / "job-10" / "alias.nrm";
    fs::create_hard_link(sentinel, alias, ec);
    if (!ec) {
        attempt(alias, hash);
        fs::remove(alias);
    }
    fs::create_directory_symlink(file.parent_path(), jobs / "redirect", ec);
    if (!ec) {
        attempt(jobs / "redirect" / file.filename(), hash);
        fs::remove(jobs / "redirect");
    }
    fs::path first;
    {
        TestProfile job(home);
        first = job.directory();
        TestProfile other(home);
        check(first != other.directory());
        rejects([&] { job.enable_after_confirmation(hash); });
        write_new_file(first / "runtime.log", original);
        check(other.cleanup() && fs::exists(first));
    }
    check(!fs::exists(first));
    std::cout << "Rejected invalid requests and preserved concurrent profiles\n";
    // Optional local proof with a shipped package. No approval, enable or execution.
    if (argc == 2) {
        const auto bytes = read_file(utf8_path(argv[1]), code::MaxPackage);
        const auto closed = jobs / "job-10" / "shipped.nrm";
        write_new_file(closed, bytes);
        TestProfile job(home);
        const auto review = job.stage({closed, sha256(bytes)}, DKR_CODE_HOST_VERSION);
        check(review.digest == sha256(bytes));
        rejects([&] { TestProfile::verify_launch(job.directory(), review.digest, DKR_CODE_HOST_VERSION); });
        rejects([&] { job.enable_after_confirmation(hash); });
        rejects([&] { job.stage({closed, review.digest}, DKR_CODE_HOST_VERSION); });
        const auto items = code::Library(job.directory() / "mods" / "custom-magic-codes", DKR_CODE_HOST_VERSION).scan();
        check(items.size() == 1 && !items.front().enabled && !items.front().approved);
        check(job.cleanup());
        check(read_file(closed, code::MaxPackage) == bytes);
        std::cout << "Verified shipped package import, disabled and unapproved, then removed test profile\n";
    }
    check(read_file(sentinel, 3) == original && read_file(file, 3) == original);
    fs::remove_all(home);
    std::cout << "Primary library and project remain byte-identical\n";
}
