#include "library_access.inl"

void Service::pause_track_lab() {
    impl_->lab_paused = true;
}

void Service::track_lab_action(std::string action, Json input, std::filesystem::path zip) {
    auto& p = *impl_;
    unsigned generation;
    std::string id;
    Json selected;
    const bool submit = action == "submit";
    {
        std::lock_guard lock(p.mutex);
        if (!p.configured || p.gameplay || p.token.empty() || !track_lab_access(p.state) || p.state.lab.busy)
            return;
        auto& lab = p.state.lab;
        id = lab.account;
        if ((!submit && action != "list" && action != "withdraw" && !laboratory::reviewer(p.state.user, id)) ||
            (action == "publish" && !laboratory::administrator(p.state.user, id))) {
            lab.error = "You do not have permission for that review action.";
            p.publish();
            return;
        }
        generation = p.account;
        const auto request_id = text(input, "requestId", 160);
        if (submit && (!laboratory::valid_listing(input) || zip.empty())) {
            lab.error = "Check the name, description, version, credits, permission and ZIP file.";
            p.publish();
            return;
        }
        if (action != "list" && (!submit || !request_id.empty())) {
            if (lab.requests) {
                for (const auto& entry : *lab.requests)
                    if (laboratory::field(entry, "id", request_id) &&
                        laboratory::may_act(entry, id, submit ? "revise" : action)) {
                        selected = entry;
                        break;
                    }
            }
            if (!identifier(request_id) || !selected.is_object() ||
                !laboratory::field(selected, "sha256", text(input, "sha256")) || !selected.contains("revision") ||
                !input.contains("revision") || selected["revision"] != input["revision"]) {
                lab.error = "Refresh this request before continuing.";
                p.publish();
                return;
            }
        }
        lab.status = submit ? "Checking your private package..." : "Contacting the Mod Library...";
        lab.error.clear();
        if (submit)
            lab.receipt.clear();
        lab.total = lab.transferred = 0;
        lab.busy = true;
        p.lab_paused = false;
        p.publish();
    }
    const bool queued = p.queue([&p, generation, id, action = std::move(action), input = std::move(input),
                                 selected = std::move(selected), zip = std::move(zip)](std::stop_token stop) {
        const auto origin = std::string(Api) + "/v1/track-lab";
        std::string credential;
        {
            std::lock_guard lock(p.mutex);
            if (generation != p.account)
                return;
            credential = p.token;
        }
        auto current = [&] {
            if (stop.stop_requested() || p.lab_paused)
                throw Error("Transfer paused. Select the same build to resume.");
            std::lock_guard lock(p.mutex);
            if (p.gameplay || generation != p.account || p.token.empty() || p.token != credential ||
                !track_lab_access(p.state) || p.state.lab.account != id)
                throw Error("Your Library access changed. Refresh and try again.");
        };
        const auto progress = [&](std::uint64_t transferred, std::uint64_t total, const std::string& status) {
            p.update([&](Snapshot& s) {
                if (generation == p.account && track_lab_access(s)) {
                    s.lab.transferred = transferred;
                    s.lab.total = total;
                    s.lab.status = status;
                }
            });
        };
        auto call = [&](const std::string& path, const Json* value = nullptr) {
            current();
            Request request{origin + path, value ? "POST" : "GET", value ? value->dump() : "", credential};
            if (path == "/publish" || path.ends_with("/complete"))
                request.timeout = 120000;
            auto result = document(request, stop);
            current();
            return result;
        };
        const auto capabilities = [](const Json& response) {
            if (response.value("protocol", 0) != 1 || !response.value("private", false) ||
                !response.contains("requests") || !response["requests"].is_array())
                throw Error("Private submissions are unavailable. Your local ZIP is safe.");
        };
        const auto failed = [&](const std::string& message) {
            p.update([&](Snapshot& s) {
                if (generation != p.account)
                    return;
                s.lab.busy = false;
                s.lab.status.clear();
                s.lab.error = message;
            });
        };
        try {
            Json result;
            std::filesystem::path received;
            std::shared_ptr<laboratory::ReviewZip> review;
            std::shared_ptr<const std::vector<laboratory::Artwork>> artwork;
            auto status = std::string("Request updated.");
            if (action == "list") {
                result = call("");
                status = "Private requests refreshed.";
            } else if (action == "submit") {
                const auto settings = call("");
                capabilities(settings);
                const auto size = std::filesystem::file_size(zip);
                const auto chunk = settings.value("chunkBytes", 0ULL);
                if (!chunk || chunk > Chunk || !size || size > laboratory::upload_limit ||
                    size > settings.value("maxBytes", 0ULL))
                    throw Error("The ZIP exceeds the private upload limit. You can keep the full local export.");
                if (lower(zip.extension().string()) != ".zip" || !package_signature(zip))
                    throw Error("Export a Track Lab ZIP first.");
                // Read once before uploading. Subsequent local edits cannot replace these bytes.
                std::ifstream file(zip, std::ios::binary);
                std::vector<std::uint8_t> bytes(size);
                if (!file.read(reinterpret_cast<char*>(bytes.data()), std::streamsize(size)) || file.peek() != EOF)
                    throw Error("Could not freeze the exported ZIP. Export it again.");
                const auto checksum = dkr::updates::hash(bytes);
                const Json creation{{"listing", input}, {"size", size}, {"sha256", checksum}};
                auto upload = call("/uploads", &creation);
                const auto token = text(upload, "id");
                auto offset = upload.value("offset", size + 1);
                if (!identifier(token) || offset > size || (offset < size && offset % chunk) ||
                    !laboratory::field(upload, "sha256", checksum))
                    throw Error("The private upload could not be verified.");
                while (offset < size) {
                    current();
                    progress(offset, size, "Sending this ZIP privately for review...");
                    const auto count = std::min<std::uint64_t>(chunk, size - offset);
                    auto result_chunk =
                        document({origin + "/uploads/" + token + "/chunk?offset=" + std::to_string(offset),
                                  "POST",
                                  std::string(reinterpret_cast<const char*>(bytes.data() + offset), std::size_t(count)),
                                  credential,
                                  "application/octet-stream",
                                  {},
                                  0,
                                  MaxJson,
                                  60000},
                                 stop);
                    offset += count;
                    if (result_chunk.value("offset", 0ULL) != offset)
                        throw Error("Chunk unconfirmed. Select the same ZIP to retry.");
                }
                progress(size, size, "Verifying your package...");
                const Json confirm{{"sha256", checksum}};
                result = call("/uploads/" + token + "/complete", &confirm);
                const auto receipt = text(result, "receipt");
                if (!identifier(receipt) || !laboratory::field(result, "sha256", checksum))
                    throw Error("No confirmed receipt. Check My requests before retrying.");
                status = "Sent privately. Request " + receipt;
            } else if (action == "download") {
                const auto request_id = text(selected, "id"), checksum = text(selected, "sha256");
                const auto expected = selected.value("size", 0ULL);
                if (!hash_string(checksum) || !expected || expected > laboratory::upload_limit)
                    throw Error("The reviewed file details are incomplete.");
                current();
                Request req{origin + "/file/" + request_id + "?sha256=" + checksum +
                                "&revision=" + std::to_string(selected.at("revision").get<std::uint64_t>()),
                            "GET",
                            {},
                            credential};
                req.limit = expected;
                req.timeout = 120000;
                progress(0, expected, "Downloading the private revision...");
                const auto data = http(req, stop);
                current();
                if (data.status != 200 || data.body.size() != expected ||
                    dkr::updates::hash(std::span(reinterpret_cast<const std::uint8_t*>(data.body.data()),
                                                 data.body.size())) != checksum)
                    throw Error("The submitted file could not be verified.", data.status);
                if (const auto count = selected.value("hdCount", 0U)) {
                    progress(expected, expected, "Preparing HD artwork for review...");
                    artwork = laboratory::preview_artwork(data.body, text(selected, "trackId"), count);
                }
                current();
                review = std::make_shared<laboratory::ReviewZip>(p.root / "track-lab-reviews" / nonce());
                received = review->path;
                dkr::mods::write_new_file(received, dkr::mods::Bytes(data.body.begin(), data.body.end()));
                status = "Verified " + checksum.substr(0, 12) + ". Ready for a private test.";
            } else {
                result = call("/" + action, &input);
                if (action == "publish")
                    status = "Published the reviewed build.";
            }
            if (received.empty())
                capabilities(result);
            current();
            p.update([&](Snapshot& s) {
                if (generation != p.account || !s.lab.busy)
                    return;
                s.lab.busy = false;
                if (!track_lab_access(s) || p.gameplay)
                    return;
                s.lab.error.clear();
                s.lab.status = status;
                if (!received.empty()) {
                    p.lab_review = std::move(review);
                    s.lab.download_zip = received;
                    s.lab.download_request = text(selected, "id");
                    s.lab.download_digest = text(selected, "sha256");
                    s.lab.download_revision = selected.at("revision").get<std::uint64_t>();
                    s.lab.artwork = std::move(artwork);
                    s.lab.transferred = s.lab.total;
                    return;
                }
                if (action == "submit")
                    s.lab.receipt = text(result, "receipt");
                s.lab.requests = std::make_shared<const Json>(std::move(result["requests"]));
                if (!s.lab.download_request.empty() &&
                    std::none_of(s.lab.requests->begin(), s.lab.requests->end(), [&](const Json& item) {
                        return laboratory::field(item, "id", s.lab.download_request) &&
                               laboratory::field(item, "sha256", s.lab.download_digest) &&
                               item.value("revision", 0ULL) == s.lab.download_revision &&
                               laboratory::may_act(item, id, "download");
                    })) {
                    s.lab.download_request.clear();
                    s.lab.download_digest.clear();
                    s.lab.download_revision = 0;
                    s.lab.download_zip.clear();
                    s.lab.artwork.reset();
                }
            });
        } catch (const Error& e) {
            if (e.status == 401)
                p.expire(credential);
            if (e.status == 403)
                p.update([&](Snapshot& s) {
                    if (generation == p.account)
                        s.lab = {};
                });
            failed(e.status == 404 ? "Private submissions are unavailable on this service. Keep your local ZIP."
                                   : e.what());
        } catch (const std::exception&) {
            failed("Could not complete the private request. Check My requests before retrying.");
        }
    });
    if (!queued)
        p.update([&](Snapshot& s) {
            if (generation == p.account) {
                s.lab.busy = false;
                s.lab.error = "Wait for the library queue to finish, then try again.";
            }
        });
}
