// Pass the stock SDK starting-bananas demo.nrm. The fixture changes only
// in-memory test metadata. The SDK payload is inspected, never run. Library writes use disposable storage.
#include "track_lab/included_session.hpp"
#include "track_lab/included_export.hpp"
#include "track_lab/export.hpp"
#include "track_lab/workshop.hpp"
#include <algorithm>
#include <iostream>

namespace {
using namespace dkr::track_lab::included;
using dkr::mods::Bytes;
using dkr::mods::Error;
namespace code = dkr::mods::code;

unsigned checks = 0;
void expect(bool ok, const char* message) {
    if (!ok)
        throw std::runtime_error(message);
    ++checks;
}

struct Fixture {
    Bytes bytes;
    std::string path;
    Json row;

    explicit Fixture(Bytes data) : bytes(std::move(data)) {
        const auto pkg = code::inspect(bytes, "1.0.30");
        path = "codes/" + pkg->digest + ".nrm";
        row = {{"id", pkg->id},
               {"version", pkg->version},
               {"api", pkg->api},
               {"path", path},
               {"sha256", pkg->digest},
               {"bytes", bytes.size()},
               {"settings", code::configuration(*pkg, Json::object())}};
    }
    Member member() const {
        return {path, bytes, true};
    }
};

struct Archive {
    mz_zip_archive zip{};
    bool writing = false;
    ~Archive() {
        if (writing)
            mz_zip_writer_end(&zip);
        else
            mz_zip_reader_end(&zip);
    }
};

Fixture variant(const Fixture& source, const char* id, const Json& metadata, const Json& manifest) {
    Archive input, output;
    output.writing = true;
    expect(mz_zip_reader_init_mem(&input.zip, source.bytes.data(), source.bytes.size(), 0) != 0, "read demo");
    expect(mz_zip_writer_init_heap(&output.zip, 0, 0) != 0, "start fixture");
    for (const std::string name : {"mod.json", "dkr.json", "mod_binary.bin", "mod_syms.bin"}) {
        std::size_t size = 0;
        std::unique_ptr<void, decltype(&mz_free)> data(
            mz_zip_reader_extract_file_to_heap(&input.zip, name.c_str(), &size, 0), mz_free);
        expect(data != nullptr, "missing demo entry");
        const auto* ptr = static_cast<const std::uint8_t*>(data.get());
        std::string text;
        if (name == "mod.json" || name == "dkr.json") {
            auto doc = code::parse_document({ptr, size});
            if (name == "mod.json") {
                doc["id"] = id;
                doc.update(manifest);
            } else {
                doc["systems"] = Json::array();
                doc.update(metadata);
            }
            text = doc.dump();
            ptr = reinterpret_cast<const std::uint8_t*>(text.data());
            size = text.size();
        }
        expect(mz_zip_writer_add_mem(&output.zip, name.c_str(), ptr, size, 0) != 0, "store fixture member");
    }
    void* raw = nullptr;
    std::size_t size = 0;
    expect(mz_zip_writer_finalize_heap_archive(&output.zip, &raw, &size) != 0, "finish fixture");
    std::unique_ptr<void, decltype(&mz_free)> owner(raw, mz_free);
    const auto* first = static_cast<const std::uint8_t*>(raw);
    return Fixture(Bytes(first, first + size));
}
} // namespace

int main(int argc, char** argv) try {
    if (argc != 2)
        throw std::runtime_error("Pass the stock SDK starting-bananas demo.nrm");
    const Fixture demo(dkr::mods::read_file(argv[1], code::MaxPackage));
    const auto modules = code::inspect(demo.bytes, "1.0.30")->modules;
    const auto member = demo.member();
    const Json track = {{"schemaVersion", 3}, {"id", "banana-grid"}, {"includedMagicCodes", Json::array({demo.row})}};
    const auto run = [&](const Json& doc, std::vector<Member> entries) {
        return validate(doc, entries, "1.0.30", "us.v80", modules);
    };
    const auto reject = [&](const Json& doc, std::vector<Member> entries) {
        try {
            run(doc, entries);
        } catch (const Error&) {
            ++checks;
            return;
        }
        throw std::runtime_error("Accepted an invalid fixture at check " + std::to_string(checks + 1));
    };
    for (int schema : {1, 2}) {
        const Json legacy = {{"schemaVersion", schema}};
        expect(run(legacy, {}).ordered.empty(), "legacy");
        reject(legacy, {member});
        auto downgrade = track;
        downgrade["schemaVersion"] = schema;
        reject(downgrade, {});
    }
    const auto reviewed = run(track, {member});
    Bytes course;
    const auto inspect = [&](const std::string& extra, bool omit, bool badSize) {
        Archive archive;
        archive.writing = true;
        expect(mz_zip_writer_init_heap(&archive.zip, 0, 0) != 0, "start course");
        auto doc = track;
        doc["adds"] = Json::array({Json{{"file", "header.bin"}}, Json{{"file", "model.bin"}}});
        if (badSize)
            doc["includedMagicCodes"][0]["bytes"] = 1;
        const auto text = doc.dump();
        const auto add = [&](const std::string& name, const void* data, std::size_t size) {
            expect(mz_zip_writer_add_mem(&archive.zip, name.c_str(), data, size, 0) != 0, "add course member");
        };
        const std::string root = "banana-grid.dkrmap/";
        add(root + "manifest.json", text.data(), text.size());
        add(root + "header.bin", "h", 1);
        if (!omit)
            add(root + "model.bin", "m", 1);
        add(root + demo.path, demo.bytes.data(), demo.bytes.size());
        if (!extra.empty())
            add(extra, "e", 1);
        void* data = nullptr;
        std::size_t length = 0;
        expect(mz_zip_writer_finalize_heap_archive(&archive.zip, &data, &length) != 0, "finish course");
        std::unique_ptr<void, decltype(&mz_free)> owner(data, mz_free);
        const auto* first = static_cast<const std::uint8_t*>(data);
        course.assign(first, first + length);
        return dkr::runtime::custom_tracks::inspect_included_archive({static_cast<const std::uint8_t*>(data), length},
                                                                     "1.0.30", "us.v80", modules);
    };
    const auto preview = inspect("", false, false);
    namespace ct = dkr::runtime::custom_tracks;
    {
        using namespace dkr::track_lab;
        ct::included_detail::Scratch scratch(std::filesystem::temp_directory_path());
        const auto& root = scratch.path();
        ExportContext ctx{root / "library", "1.0.30", modules};
        code::Library library(ctx.library, ctx.version);
        const auto digest = library.import(demo.bytes);
        auto courseDraft = starter(0, "banana-grid");
        courseDraft.includedCodes.push_back({digest, library.scan().at(0).settings.dump()});
        std::string message;
        const auto draft = root / "project.tracklab";
        expect(save_project(courseDraft, draft, message), "save code reference");
        Project reopened;
        expect(open_project(draft, reopened, message) && reopened.includedCodes.at(0).digest == digest,
               "reopen code reference");
        expect(!export_track(reopened, root / "legacy", message), "no silent downgrade");
        expect(!export_track(reopened, root / "unapproved", message, &ctx), "unapproved code");
        library.approve(digest, true);
        if (!export_track(reopened, root / "combined", message, &ctx))
            throw std::runtime_error(message);
        auto archive = dkr::mods::read_file(root / "combined" / "banana-grid.zip", dkr::mods::MaxArchive);
        const auto summary = ct::inspect_included_archive(archive, ctx.version, "us.v80", modules);
        expect(summary.codes.size() == 1 && summary.codes[0].digest == digest, "exported package digest");
        expect(!std::filesystem::exists(root / "combined" / "banana-grid.dkrmap"), "no unreviewed standalone map");
        expect(!library.scan().at(0).enabled, "no activation");
        library.approve(digest, false);
        expect(!export_track(reopened, root / "revoked", message, &ctx), "revoked approval");
    }
    const auto original = std::make_shared<const code::FrozenSet>();
    auto slot = original;
    unsigned started = 0, stopped = 0;
    ct::CourseConsent consent{preview, "us.v80", {}};
    const auto launch = [&](ct::CourseUse use, bool fail) {
        ct::with_included_course(
            std::filesystem::temp_directory_path(), course, "banana-grid", use, consent, "1.0.30", "us.v80", modules,
            slot,
            [&] {
                ++started;
                expect(slot != original && slot->identity == preview.code_identity && slot->ordered.size() == 1,
                       "approved temporary loadout");
                const auto combined = ct::included_detail::combine(*slot, *slot, "us.v80", modules);
                expect(combined.ordered.size() == 1 && combined.identity == slot->identity, "exact deduplication");
                if (fail)
                    throw Error("synthetic launch failure");
            },
            [&]() noexcept { ++stopped; });
    };
    const auto denied = [&](ct::CourseUse use) {
        try {
            launch(use, false);
            throw std::runtime_error("admitted denied course");
        } catch (const Error&) {
            expect(!started && !stopped && slot == original, "rejection preserves original selection");
        }
    };
    denied(ct::CourseUse::OfflineSingleCourse);
    consent.accepted_digests.insert(preview.codes.front().digest);
    denied(ct::CourseUse::Linked);
    denied(ct::CourseUse::Ranked);
    denied(ct::CourseUse::Replay);
    consent.shown.archive_digest.clear();
    denied(ct::CourseUse::OfflineSingleCourse);
    consent.shown = preview;
    launch(ct::CourseUse::OfflineSingleCourse, false);
    expect(slot == original && started == 1 && stopped == 1, "stock selection restored");
    try {
        launch(ct::CourseUse::OfflineSingleCourse, true);
        throw std::runtime_error("launch failure was swallowed");
    } catch (const Error&) {
        expect(slot == original && started == 2 && stopped == 2, "restore on exception");
    }
    expect(preview.requires_review() && preview.codes.size() == 1 && preview.code_identity == reviewed.identity &&
               preview.archive_digest.size() == 64 &&
               preview.codes.front().digest == demo.row.at("sha256").get<std::string>() &&
               preview.codes.front().settings == demo.row.at("settings"),
           "review only");
    for (const std::string name : {"extra", "banana-grid.dkrmap/header.bin", "../x", "missing", "size"}) {
        try {
            inspect(name == "missing" || name == "size" ? "" : name, name == "missing", name == "size");
            throw std::runtime_error("Unexpectedly accepted " + name);
        } catch (const Error&) {
            ++checks;
        }
    }
    expect(reviewed.ordered.size() == 1 && reviewed.identity.size() == 64, "valid package");
    auto tweaked = track;
    tweaked["includedMagicCodes"][0]["settings"]["bananas"] = 4.0;
    expect(run(tweaked, {member}).identity != reviewed.identity, "settings binding");
    reject(track, {});
    reject(track, {member, member});
    reject(track, {{demo.path, demo.bytes, false}});
    for (const auto* path : {"../code.nrm", "codes/x/y.nrm", "C:/other.nrm", "codes\\bad.nrm"})
        reject(track, {{path, demo.bytes, true}});
    for (const auto* key : {"api", "version", "id", "sha256", "bytes", "settings", "path", "unexpected"}) {
        auto changed = track;
        changed["includedMagicCodes"][0][key] = nullptr;
        reject(changed, {member});
    }
    auto empty = track;
    empty["includedMagicCodes"] = Json::array();
    reject(empty, {});
    auto many = track;
    many["includedMagicCodes"] = std::vector<Json>(MaxCodes + 1, demo.row);
    reject(many, std::vector<Member>(MaxCodes + 1, member));
    const auto base = variant(demo, "base", Json::object(), Json::object());
    const auto child = variant(demo, "child", Json::object(), {{"dependencies", {"base"}}});
    const auto conflict = variant(demo, "conflict", {{"conflicts", {"base"}}}, Json::object());
    const auto dev = variant(demo, "dev", {{"development", true}}, Json::object());
    const auto edition = variant(demo, "base", Json::object(), {{"version", "2.0.0"}});
    const auto doc = [&](const Fixture& f) {
        auto value = track;
        value["includedMagicCodes"] = Json::array({base.row, f.row});
        return value;
    };
    const auto good = doc(child);
    const auto pair = run(good, {child.member(), base.member()});
    expect(pair.ordered.size() == 2 && pair.ordered.front()->id == "base", "dependency order");
    expect(pair.identity == run(good, {base.member(), child.member()}).identity, "stable order");
    auto missing = good;
    missing["includedMagicCodes"] = Json::array({child.row});
    reject(missing, {child.member()});
    reject(good, {base.member(), base.member()});
    reject(doc(edition), {base.member(), edition.member()});
    reject(doc(conflict), {base.member(), conflict.member()});
    reject(doc(dev), {base.member(), dev.member()});
    try {
        validate(track, std::span(&member, 1), "1.0.30", "us.v80", {});
        throw std::runtime_error("Accepted missing SDK modules");
    } catch (const Error&) {
        ++checks;
    }
    std::cout << "Included Magic Codes: " << checks << " fixture checks passed\n";
    return 0;
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
