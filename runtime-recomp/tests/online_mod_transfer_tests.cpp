#include "../src/game/cache_repair.hpp"
#include "online_library_sync.hpp"
#include "online_mod_transfer.hpp"
#include "online_mod_cache.hpp"
#include "legacy_character_artifact.hpp"
#include "temporary_directory.hpp"
#include <iostream>
#include <algorithm>
#include <chrono>
#include <future>

using namespace dkr::mods;
using namespace dkr::mods::online;
namespace {
unsigned checks = 0;
void check(bool value) {
    if (!value)
        throw Error("Mod transfer assertion " + std::to_string(checks));
    ++checks;
}
template <class F> void rejects(F function) {
    bool rejected = false;
    try {
        function();
    } catch (const std::exception&) {
        rejected = true;
    }
    check(rejected);
}
Bytes bytes(std::string_view text) {
    return {text.begin(), text.end()};
}
Message response(const Message& request, const Bytes& source, unsigned chunk) {
    const auto size = std::min<std::size_t>(chunk, source.size() - request.offset);
    return {request.operation == Operation::ManifestRequest ? Operation::ManifestChunk : Operation::PayloadChunk,
            request.manifest,
            request.payload,
            request.offset,
            request.total,
            Bytes(source.begin() + request.offset, source.begin() + request.offset + size)};
}
} // namespace
int main() {
    try {
        Manifest manifest;
        manifest.revision = "us.v77";
        Bytes payload(600001);
        for (unsigned i = 0; i < payload.size(); ++i)
            payload[i] = i % 251;
        const auto hash = sha256(payload), id = sha256(bytes("character")), artifact = sha256(bytes("artifact"));
        manifest.payloads.push_back({PayloadKind::Xdelta, hash, "us.v77", payload.size(), "Example"});
        manifest.content.push_back({Kind::Character, id, "Example", hash, artifact, id, CharacterAdapterVersion});
        const auto metadata = encode(manifest);
        const auto digest = identity(manifest);
        {
            // Exercise large selections without a matching RAM allocation.
            Manifest large;
            large.revision = manifest.revision;
            for (unsigned i = 0; i < 17; ++i) {
                const auto key = sha256(bytes(std::to_string(i)));
                large.payloads.push_back({PayloadKind::TrackLab, key, {}, 20ULL * MiB, {}});
                large.content.push_back({Kind::TrackLab, key, "Course", key, artifact, key, 1});
            }
            check(transfer_size(decode(encode(large))) == 340ULL * MiB);
            Message progress{Operation::Progress, identity(large), {}, 129 * MiB, 340 * MiB, Bytes{2, 'O', 'K'}};
            check(decode_message(encode_message(progress)) == progress);
            large.payloads.front().size = MaxStaged + 1;
            rejects([&] { (void)encode(large); });
            for (auto& file : large.payloads)
                file.size = MaxStaged;
            rejects([&] { (void)encode(large); });
        }
        Message status{Operation::Progress, digest, {}, 42, 25001, Bytes{2, 'D', 'o', 'w', 'n', 'l', 'o', 'a', 'd'}};
        check(decode_message(encode_message(status)) == status);
        auto legacy_wire = encode_message(status);
        legacy_wire[3] = 1;
        rejects([&] { decode_message(legacy_wire); });
        auto invalid_progress = status;
        invalid_progress.offset = 25002;
        rejects([&] { encode_message(invalid_progress); });
        invalid_progress = status;
        invalid_progress.bytes[0] = 5;
        rejects([&] { encode_message(invalid_progress); });
        invalid_progress = status;
        invalid_progress.bytes.push_back('\n');
        rejects([&] { encode_message(invalid_progress); });
        invalid_progress = status;
        invalid_progress.payload = hash;
        rejects([&] { encode_message(invalid_progress); });
        Download receiver;
        rejects([&] { receiver.consent(); });
        rejects([&] { receiver.prepared(digest); });
        receiver.offer(digest, static_cast<std::uint32_t>(metadata.size()));
        receiver.offer(digest, static_cast<std::uint32_t>(metadata.size())); // idempotent retry
        rejects([&] { receiver.offer(hash, static_cast<std::uint32_t>(metadata.size())); });
        while (receiver.phase() == TransferPhase::Manifest) {
            auto request = receiver.request(768);
            check(decode_message(encode_message(request)) == request);
            auto chunk = response(request, metadata, 31);
            check(decode_message(encode_message(chunk)) == chunk);
            const auto old = chunk;
            check(receiver.manifest_chunk(chunk));
            check(!receiver.manifest_chunk(old));
        }
        check(receiver.manifest() == canonical(manifest));
        check(receiver.phase() == TransferPhase::Consent);
        rejects([&] { receiver.request(768); }); // no bytes before user consent
        receiver.consent();
        rejects([&] { receiver.prepared(digest); });
        Bytes persisted;
        while (receiver.phase() == TransferPhase::Payloads) {
            auto request = receiver.request(768), chunk = response(request, payload, 768);
            check(decode_message(encode_message(chunk)) == chunk);
            check(receiver.accept_payload_chunk(chunk));
            auto wrong = chunk;
            wrong.manifest = hash;
            check(!receiver.accept_payload_chunk(wrong));
            wrong = chunk;
            wrong.payload = id;
            check(!receiver.accept_payload_chunk(wrong));
            persisted.insert(persisted.end(), chunk.bytes.begin(), chunk.bytes.end());
            receiver.persisted(chunk.bytes.size());
            check(!receiver.accept_payload_chunk(chunk));
            if (receiver.offset() == payload.size())
                receiver.payload_verified();
            else
                rejects([&] { receiver.payload_verified(); });
        }
        check(persisted == payload);
        check(receiver.received_bytes() == payload.size());
        rejects([&] { receiver.prepared(hash); });
        receiver.prepared(digest);
        check(receiver.phase() == TransferPhase::Verified);
        rejects([&] { receiver.request(768); });
        receiver.cancel();
        check(receiver.phase() == TransferPhase::Cancelled);
        receiver.offer(digest, metadata.size());
        auto corrupt = response(receiver.request(768), metadata, MaxChunkBytes);
        corrupt.bytes[0] ^= 1;
        rejects([&] { receiver.manifest_chunk(corrupt); });
        check(receiver.phase() != TransferPhase::Consent);
        for (std::size_t size = 0; size < 78; ++size)
            rejects([&] { decode_message(Bytes(size, 0)); });
        auto packet = encode_message({Operation::Cancel, digest});
        packet.push_back(0);
        rejects([&] { decode_message(packet); });
        rejects([&] { encode_message({Operation::PayloadChunk, digest, hash, 25000, 25001, Bytes(2)}); });
        rejects([&] { encode_message({Operation::PayloadChunk, digest, hash, 0, 25001, Bytes(MaxChunkBytes + 1)}); });
        check(decode_message(encode_message({Operation::Verified, digest, hash})).payload == hash);
        rejects([&] { encode_message({Operation::Verified, digest}); });
        rejects([&] { encode_message({Operation::Verified, digest, hash, 1}); });
        // Three recipients share immutable source bytes but have independent
        // consent/progress. Cancelling one cannot advance or cancel another.
        std::array<Download, 3> peers;
        for (auto& peer : peers) {
            peer.offer(digest, metadata.size());
            check(peer.manifest_chunk(response(peer.request(768), metadata, MaxChunkBytes)));
            peer.consent();
        }
        peers[1].cancel();
        check(peers[0].phase() == TransferPhase::Payloads && peers[2].phase() == TransferPhase::Payloads);
        peers[0].cached(hash, payload.size());
        check(peers[0].phase() == TransferPhase::Preparing);
        check(peers[2].offset() == 0);
        rejects([&] { peers[2].cached(id, payload.size()); });
        auto bundle = std::make_shared<Bundle>();
        bundle->manifest = manifest;
        bundle->payloads.emplace(hash, std::make_shared<const Bytes>(payload));
        {
            auto pending = std::make_shared<Bundle>(*bundle);
            unsigned reads = 0;
            pending->spill_last([&](const Payload& item, const Bytes& b) { check(sha256(b) == item.digest); });
            check(!pending->payloads.at(hash));
            rejects([&] { Upload incomplete(pending); });
            pending->reload = [&](const Payload& item) {
                ++reads;
                return bundle->payloads.at(item.digest);
            };
            Upload hosted(pending);
            const Message request{Operation::PayloadRequest, digest, hash, 0,
                                  static_cast<std::uint32_t>(payload.size())};
            rejects([&] { hosted.request(request, 768); });
            check(reads == 0);
            hosted.request({Operation::Consent, digest}, 768);
            hosted.request(request, 768);
            hosted.request(request, 768);
            check(reads == 1 && hosted.next()->bytes == Bytes(payload.begin(), payload.begin() + 768));
        }
        Upload upload(bundle);
        Download windowed;
        windowed.offer(digest, metadata.size());
        rejects([&] {
            upload.request({Operation::PayloadRequest, digest, hash, 0, static_cast<std::uint32_t>(payload.size())},
                           768);
        });
        while (windowed.phase() == TransferPhase::Manifest) {
            upload.request(windowed.request(768), 768);
            while (auto chunk = upload.next()) {
                check(windowed.manifest_chunk(*chunk));
                upload.sent();
            }
        }
        windowed.consent();
        upload.request({Operation::Consent, digest}, 768);
        rejects([&] { upload.request({Operation::Verified, digest, hash}, 768); });
        Bytes result;
        bool dropped = false;
        while (windowed.phase() == TransferPhase::Payloads) {
            upload.request(windowed.request(768), 768);
            while (auto chunk = upload.next()) {
                upload.sent();
                if (!dropped && chunk->offset == 768) {
                    dropped = true;
                    continue;
                }
                if (!windowed.accept_payload_chunk(*chunk))
                    continue;
                result.insert(result.end(), chunk->bytes.begin(), chunk->bytes.end());
                windowed.persisted(chunk->bytes.size());
                if (windowed.offset() == payload.size())
                    windowed.payload_verified();
            }
        }
        check(result == payload && dropped);
        upload.request({Operation::Preparing, digest}, 768);
        upload.request({Operation::Verified, digest, hash}, 768);
        check(upload.preparing() && !upload.next());
        upload.request({Operation::Cancel, digest}, 768);
        check(upload.cancelled());
        rejects([&] {
            upload.request({Operation::ManifestRequest, digest, {}, 0, static_cast<std::uint32_t>(metadata.size())},
                           768);
        });
        // Reliable/unordered bulk packets, including a lost first-window chunk,
        // must not discard the rest of that window or exceed its memory budget.
        Download ordered;
        ordered.offer(digest, metadata.size());
        check(ordered.manifest_chunk(response(ordered.request(768), metadata, MaxChunkBytes)));
        ordered.consent();
        Upload batched(bundle);
        batched.request({Operation::Consent, digest}, 768);
        ChunkInbox inbox;
        Bytes ordered_bytes;
        bool delayed = false;
        unsigned windows = 0;
        while (ordered.phase() == TransferPhase::Payloads) {
            batched.request(ordered.request(768), 768);
            ++windows;
            std::vector<Message> chunks;
            while (auto chunk = batched.next()) {
                chunks.push_back(*chunk);
                batched.sent();
            }
            check(chunks.size() <= TransferWindowBytes / 768 + 1);
            std::reverse(chunks.begin(), chunks.end());
            for (const auto& chunk : chunks) {
                if (!delayed && chunk.offset == 768) {
                    delayed = true;
                    continue;
                }
                const auto request = ordered.request(768);
                inbox.push(chunk, request);
                check(inbox.bytes() <= TransferWindowBytes);
                while (auto ready = inbox.take(ordered.request(768))) {
                    check(ordered.accept_payload_chunk(*ready));
                    ordered_bytes.insert(ordered_bytes.end(), ready->bytes.begin(), ready->bytes.end());
                    ordered.persisted(ready->bytes.size());
                    if (ordered.offset() == payload.size()) {
                        ordered.payload_verified();
                        break;
                    }
                }
            }
        }
        check(ordered_bytes == payload && delayed && windows == 4 && inbox.bytes() == 0);
        // Rolling credits must never resend an already transmitted tail. Lost
        // gaps use explicit requests, so unordered/lost delivery stays safe.
        for (const auto budget : {768U, 8192U}) {
            Download rolling;
            rolling.offer(digest, metadata.size());
            check(rolling.manifest_chunk(response(rolling.request(budget), metadata, MaxChunkBytes)));
            rolling.consent();
            Upload sender(bundle);
            sender.request({Operation::Consent, digest}, budget);
            sender.request(rolling.request(budget), budget);
            ChunkInbox pending;
            Bytes rebuilt;
            std::uint32_t anchor = 0;
            bool lost = false;
            unsigned credit_count = 0, retry_count = 0;
            while (rolling.phase() == TransferPhase::Payloads) {
                const auto chunk = sender.next();
                if (!chunk) {
                    sender.request(rolling.request(budget), budget);
                    ++retry_count;
                    continue;
                }
                sender.sent();
                if (!lost && chunk->offset == budget) {
                    lost = true;
                    continue;
                }
                pending.push(*chunk, rolling.request(budget));
                while (auto ready = pending.take(rolling.request(budget))) {
                    check(rolling.accept_payload_chunk(*ready));
                    rebuilt.insert(rebuilt.end(), ready->bytes.begin(), ready->bytes.end());
                    rolling.persisted(ready->bytes.size());
                    if (rolling.offset() == payload.size()) {
                        rolling.payload_verified();
                        break;
                    }
                    if (rolling.offset() - anchor >= transfer_window_bytes(budget) / 2) {
                        auto credit = rolling.request(budget);
                        credit.operation = Operation::PayloadCredit;
                        check(decode_message(encode_message(credit)) == credit);
                        const auto before = sender.next();
                        sender.request(credit, budget);
                        if (before)
                            check(sender.next()->offset == (std::max)(before->offset, credit.offset));
                        anchor = rolling.offset();
                        ++credit_count;
                    }
                }
            }
            check(rebuilt == payload && credit_count > 0 && retry_count == 1 && pending.bytes() == 0);
            auto invalid = Message{Operation::PayloadCredit, digest, id, 0, static_cast<std::uint32_t>(payload.size())};
            rejects([&] { sender.request(invalid, budget); });
        }
        const Message request{Operation::PayloadRequest, digest, hash, 0, static_cast<std::uint32_t>(payload.size())};
        auto good = response(request, payload, 768);
        check(inbox.push(good, request));
        check(!inbox.push(good, request));
        auto bad = good;
        bad.bytes[0] ^= 1;
        rejects([&] { inbox.push(bad, request); });
        bad = good;
        bad.offset = 10;
        rejects([&] { inbox.push(bad, request); });
        bad = good;
        bad.offset = TransferWindowBytes;
        check(!inbox.push(bad, request));
        bad = good;
        bad.manifest = id;
        check(!inbox.push(bad, request));
        inbox.clear();
        check(!inbox.bytes());
        const TemporaryDirectory fixture("online-cache-check");
        // macOS can put TMPDIR under the /var symlink. Resolve only the test
        // root so the storage checks still see links created inside the cache.
        const auto cache = private_storage_path(std::filesystem::canonical(fixture.path()));
        std::filesystem::create_directory(cache / "partials");
        std::filesystem::create_directory(cache / "payloads");
        // Cross multiple durable batches, then verify the actual published bytes.
        const Bytes large_payload(2U * 1024U * 1024U + 73U, 0x6d);
        Payload large_descriptor{};
        large_descriptor.digest = sha256(large_payload);
        large_descriptor.size = large_payload.size();
        {
            PayloadFile large(cache / "partials" / large_descriptor.digest, large_descriptor);
            for (std::size_t at = 0; at < large_payload.size(); at += 8192)
                large.append(View(large_payload).subspan(at, std::min<std::size_t>(8192, large_payload.size() - at)));
            check(large.size() == large_payload.size());
            large.publish(cache / "payloads" / large_descriptor.digest);
        }
        check(cached_payload(cache / "payloads", large_descriptor));
        const auto descriptor = manifest.payloads.front();
        {
            // Exercise both readers. A same-length corrupt hit on the helper
            // must fail before publishing the missing file on the main lane.
            const auto host_cache = cache / "frozen-host";
            check(std::filesystem::create_directory(host_cache));
            Bundle offered;
            offered.manifest.payloads = {descriptor, large_descriptor};
            offered.payloads.emplace(hash, std::make_shared<const Bytes>(payload));
            offered.payloads.emplace(large_descriptor.digest, std::make_shared<const Bytes>(large_payload));
            auto damaged = large_payload;
            damaged.back() ^= 1;
            write_new_file(host_cache / large_descriptor.digest, damaged);
            rejects([&] { cache_bundle(offered, host_cache); });
            check(!std::filesystem::exists(host_cache / hash));
            check(read_file(host_cache / large_descriptor.digest, damaged.size()) == damaged);
            check(std::filesystem::remove(host_cache / large_descriptor.digest));
            std::stop_source stopped;
            stopped.request_stop();
            rejects([&] { cache_bundle(offered, host_cache, stopped.get_token()); });
            check(std::filesystem::is_empty(host_cache));
            cache_bundle(offered, host_cache);
            cache_bundle(offered, host_cache);
            check(cached_payload(host_cache, descriptor) && cached_payload(host_cache, large_descriptor));
        }
        check(!cached_payload(cache / "payloads", descriptor));
        {
            PayloadFile partial(cache / "partials" / hash, descriptor);
            partial.append(View(payload).first(768));
            check(partial.size() == 768);
            rejects([&] { partial.publish(cache / "payloads" / hash); });
        }
        {
            PayloadFile partial(cache / "partials" / hash, descriptor);
            check(partial.size() == 768);
            Download resumed;
            resumed.offer(digest, metadata.size());
            check(resumed.manifest_chunk(response(resumed.request(768), metadata, MaxChunkBytes)));
            rejects([&] { resumed.resume_prefix(hash, 768); });
            resumed.consent();
            resumed.resume_prefix(hash, partial.size());
            check(resumed.request(768).offset == 768);
            while (partial.size() < payload.size()) {
                const auto chunk = response(resumed.request(768), payload, 768);
                check(resumed.accept_payload_chunk(chunk));
                partial.append(chunk.bytes);
                resumed.persisted(chunk.bytes.size());
                if (partial.size() == payload.size()) {
                    partial.publish(cache / "payloads" / hash);
                    resumed.payload_verified();
                }
            }
            check(resumed.phase() == TransferPhase::Preparing && resumed.received_bytes() == payload.size());
        }
        check(cached_payload(cache / "payloads", descriptor));
        auto invalid = descriptor;
        invalid.size--;
        rejects([&] { cached_payload(cache / "payloads", invalid); });
        const auto corrupt_name = sha256(bytes("wrong expected bytes"));
        invalid = descriptor;
        invalid.digest = corrupt_name;
        {
            PayloadFile bad(cache / "partials" / corrupt_name, invalid);
            for (std::size_t at = 0; at < payload.size(); at += 768)
                bad.append(View(payload).subspan(at, std::min<std::size_t>(768, payload.size() - at)));
            rejects([&] { bad.publish(cache / "payloads" / corrupt_name); });
        }
        check(!std::filesystem::exists(cache / "payloads" / corrupt_name));
        using dkr::lobby_stability::verify_or_repair_download;
        check(verify_or_repair_download(cache, "payloads", descriptor, {}));
        {
            // A cold online cache can become a full hit after the installed-mod
            // scan. A partial hit must still find files after the first miss.
            std::set<std::string> verified;
            check(!library::needs_download(manifest, cache, verified, {}));
            check(verified == std::set<std::string>{hash});
            check(!library::needs_download(manifest, cache, verified, {}));
            auto selection = manifest;
            selection.payloads.insert(selection.payloads.begin(), invalid);
            selection.payloads.push_back(large_descriptor);
            verified.clear();
            check(library::needs_download(selection, cache, verified, {}));
            check(verified == std::set<std::string>{hash, large_descriptor.digest});
            std::stop_source stop;
            stop.request_stop();
            rejects([&] { library::needs_download(selection, cache, verified, stop.get_token()); });
        }
        check(!verify_or_repair_download(cache, "other-job", descriptor, {}));
        check(!verify_or_repair_download(cache, "partials", invalid, {}));
        check(!std::filesystem::exists(cache / "partials" / invalid.digest));
        check(cached_payload(cache / "payloads", descriptor));
        write_new_file(cache / "payloads" / invalid.digest, Bytes{1, 2, 3});
        check(!verify_or_repair_download(cache, "payloads", invalid, {}));
        check(!std::filesystem::exists(cache / "payloads" / invalid.digest));
        check(cached_payload(cache / "payloads", descriptor));
        const auto incomplete = cache / "partials" / invalid.digest;
        write_new_file(incomplete, Bytes{1, 2, 3});
        check(!verify_or_repair_download(cache, "partials", invalid, {}));
        check(read_file(incomplete, 16) == Bytes({1, 2, 3}));
        std::stop_source cancelled;
        cancelled.request_stop();
        {
            using Lease = library::DownloadBudget::Lease;
            using namespace std::chrono_literals;
            library::DownloadBudget budget;
            rejects([&] { Lease ignored(budget, MiB, cancelled.get_token()); });
            const auto check_blocked = [&](std::uint64_t size) {
                std::stop_source stop;
                std::promise<void> started;
                auto waiter = std::async(std::launch::async, [&] {
                    started.set_value();
                    Lease lease(budget, size, stop.get_token());
                });
                started.get_future().wait();
                const auto result = waiter.wait_for(25ms);
                stop.request_stop();
                check(result == std::future_status::timeout);
                rejects([&] { waiter.get(); });
            };
            {
                Lease first(budget, 8 * MiB, {});
                Lease second(budget, 8 * MiB, {});
                Lease third(budget, 8 * MiB, {});
                Lease fourth(budget, 8 * MiB, {});
                check_blocked(1);
            }
            {
                Lease large(budget, 64 * MiB, {});
                check_blocked(MiB);
            }
            Lease next(budget, MiB, {});
            check_blocked(32 * MiB);
        }
        {
            Manifest selection;
            selection.payloads = {descriptor, invalid, large_descriptor};
            selection.content = {{Kind::Track, {}, "First", invalid.digest},
                                 {Kind::TrackLab, {}, "Installed", large_descriptor.digest},
                                 {Kind::Character, {}, "Second", hash},
                                 {Kind::Character, {}, "Shared", hash}};
            selection.code = {{"icons", "Icons", "1.0", invalid.digest}};
            const std::vector<std::string> errors{"Mismatch", "Unavailable", ""};
            library::check_results(selection, {"", "", ""}, {});
            try {
                library::check_results(selection, {library::NoMatch, "", ""}, {});
                check(false);
            } catch (const library::Unlisted& e) {
                check(e.digests == std::set<std::string>{hash});
            }
            try {
                library::check_results(selection, {library::NoMatch, "Corrupt archive", ""}, {});
                check(false);
            } catch (const library::Unlisted&) {
                check(false);
            } catch (const Error&) {
                check(true);
            }
            try {
                library::check_results(selection, errors, {});
                check(false);
            } catch (const Error& e) {
                check(e.what() ==
                      std::string(library::FailureTitle) +
                          "\n- First - Unavailable\n- Second - Mismatch\n- Shared - Mismatch\n- Icons - Unavailable");
                check(library::departure_reason(e.what()) == "Mod Library sync failed.");
                check(library::departure_reason("Other failure") == "Other failure");
            }
            try {
                library::check_results(selection, errors, cancelled.get_token());
                check(false);
            } catch (const Error& e) {
                check(std::string_view(e.what()) == "Mod Library sync cancelled.");
            }
        }
        rejects([&] { verify_or_repair_download(cache, "partials", invalid, cancelled.get_token()); });
        check(read_file(incomplete, 16) == Bytes({1, 2, 3}));
        auto traversal = invalid;
        traversal.digest = "../outside";
        rejects([&] { verify_or_repair_download(cache, "partials", traversal, {}); });
#ifndef _WIN32
        const auto link_target = cache / "partials" / sha256(bytes("symlink-target"));
        std::filesystem::create_symlink(cache / "payloads" / hash, link_target);
        auto linked = descriptor;
        linked.digest = sha256(bytes("symlink-target"));
        rejects([&] { verify_or_repair_download(cache, "partials", linked, {}); });
        check(cached_payload(cache / "payloads", descriptor));
#endif
        std::cout << checks << " bounded consent/range/retry/cache/resume/independent-recipient checks passed.\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
