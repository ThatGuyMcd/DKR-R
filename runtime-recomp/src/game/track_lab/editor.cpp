#include "editor.hpp"
#include "camera_input.hpp"
#include "../library_ui/surface_policy.hpp"
#include <json/json.hpp>
#include "workshop.hpp"
#include "arena.hpp"
#include "auto_fix.hpp"
#include "project_io.hpp"
#include <functional>
#include "viewport.hpp"
#include "modelling.hpp"
#include "uv_editor.hpp"
#include "scenery.hpp"
#include "library_ui.hpp"
#include "export.hpp"
#include "import.hpp"
#include "imgui/imgui.h"
#include "stb/stb_image.h"
#include "imgui/imgui_internal.h"
#include "../tooltip.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <chrono>
#include <memory>
#include <map>
#include <cctype>
#include <utility>

namespace dkr::track_lab {
namespace {
namespace ui = ImGui;
namespace fs = std::filesystem;
const ImVec4 gold{1, .79f, .37f, 1}, mint{.42f, .94f, .8f, 1}, muted{.68f, .8f, .86f, 1}, red{1, .51f, .39f, 1};
constexpr const char* stages[] = {"Start", "Route", "Mesh", "Paint", "Objects", "AI", "Check", "Test", "Share"};
constexpr const char* tools[] = {"Banana",     "Balloon", "Zipper",        "Start",     "AI node",
                                 "Egg source", "Nest",    "Loop entrance", "Loop exit", "Treasure chest"};
constexpr const char* kinds[] = {"banana", "balloon", "zipper",  "start",    "node",
                                 "egg",    "nest",    "loop_in", "loop_out", "deposit"};
static_assert(std::size(kinds) == std::size(tools));
constexpr const char* templates[] = {"First lap",    "Glacier Run",  "Neon Switchback", "Fort Square",
                                     "Nest Gardens", "Blank canvas", "Orbit Pass *",    "Banana Bank"};
constexpr const char* descriptions[] = {"A gentle circuit with a complete racing line. Take the guided tour.",
                                        "A flowing banked road with a climb and a long descent.",
                                        "A series of quick direction changes for advanced drivers.",
                                        "Four starts, defended lanes and an arena AI network.",
                                        "Four nests, an egg source and a plane arena.",
                                        "Empty geometry with an editable route ready to rebuild.",
                                        "Experimental vertical loop. Test the approach, boost and exit.",
                                        "Collect bananas and bank them in your chest. Four chests share one arena."};
static_assert(std::size(templates) == std::size(descriptions));
constexpr const char* tips[] = {"Choose First lap for a ready-to-drive road. Pick a name and save a copy.",
                                "Pick a yellow point to shape the road. Press R3 for Mode & vehicles.",
                                "Pick a road face. Try Divide, then switch on Wire to see the new edges.",
                                "Choose a colour and brush the road. Increase the radius if no corners are in reach.",
                                "Choose a banana. Aim at the road and place it where drivers can reach it.",
                                "Pick a gate. Check the direction and move the racing line through the bend.",
                                "Run checks. Press R3 to review safe fixes. Use Undo if you change your mind.",
                                "Build the track. Test it in game and use Exit ROM to come back.",
                                "Check the files and credits. Submit privately only when you want a real review."};
constexpr const char* surfaceNames[] = {"Road",       "Grass",  "Sand",           "Boost",       "Stone",
                                        "Egg source", "Nest 1", "Nest 2",         "Nest 3",      "Nest 4",
                                        "Ice",        "Snow",   "Invisible wall", "No collision"};
constexpr int surfaces[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 13, 17, 255};
std::string str(const fs::path& p) {
    auto u = p.u8string();
    return {u.begin(), u.end()};
}
std::string stamp() {
    return std::to_string(
        std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::system_clock::now().time_since_epoch())
            .count());
}
bool key(ImGuiKey k) {
    return ui::IsKeyPressed(k, false);
}
ImFont* signFont{};
ImFont* logoFont{};
void heading(const char* text) {
    if (signFont)
        ui::PushFont(signFont);
    ui::TextColored(gold, "%s", text);
    if (signFont)
        ui::PopFont();
    ui::Separator();
    ui::Spacing();
}
void info(const std::string& s, ImVec4 col = muted) {
    ui::PushStyleColor(ImGuiCol_Text, col);
    ui::TextWrapped("%s", s.c_str());
    ui::PopStyleColor();
}
bool button(const char* text, bool selected = false, float width = -1, float height = 0) {
    if (selected) {
        ui::PushStyleColor(ImGuiCol_Button, ImVec4{.08f, .32f, .32f, 1});
        ui::PushStyleColor(ImGuiCol_Text, mint);
    }
    bool b = ui::Button(text, {width, height});
    if (selected)
        ui::PopStyleColor(2);
    return b;
}
bool action(const char* label) {
    ui::PushStyleColor(ImGuiCol_Button, gold);
    ui::PushStyleColor(ImGuiCol_Text, ImVec4{.04f, .13f, .17f, 1});
    ui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{1, .87f, .53f, 1});
    bool b = button(label);
    ui::PopStyleColor(3);
    return b;
}
void badge(const std::string& s) {
    ui::TextColored(mint, "%s", s.c_str());
}
template <typename T> int fit(int index, const std::vector<T>& v) {
    return v.empty() ? -1 : std::clamp(index, 0, int(v.size()) - 1);
}
struct Editor {
    Project p;
    ProjectIo tasks;
    std::uint64_t revision{1};
    bool driveOnReady{}, saveFailed{}, userSave{};
    std::uint64_t pendingWrite{};
    std::function<void()> afterSave;
    History undo;
    struct Rules {
        std::string mode;
        int allowed{}, primary{}, opponent{};
        std::string error;
    } rules;
    Viewport view, thumbnail;
    Project sample;
    int sampleId{-1}, style{};
    std::string typing;
    int target{};
    bool uppercase{true};
    bool tourTask{}, didDrive{};
    std::size_t tourBaseline{};
    int startGate{}, startItems{};
    // Imported arenas and hand-placed nodes use object positions. Other arenas
    // use the sampled curve, so editing those samples changes the exported path.
    std::vector<int> targets;
    int targetCount() const {
        return int(targets.empty() ? p.samples.size() : targets.size());
    }
    const char* stageTip() const {
        if (p.mode == "hub" && stage == 5)
            return "Use RB to continue to Check.";
        if (stage == 1 && !uses_gates(p))
            return "Press R3 to choose the mode and vehicles. Shape the floor in Mesh.";
        if (stage == 4) {
            if (p.mode == "bananas")
                return "Use one chest per player. Put each near a different AI node.";
            if (p.mode == "eggs")
                return "Place an egg source, four nests and a balloon. Match the floor surfaces in Mesh.";
            if (p.mode == "battle")
                return "Place weapons in reach of the arena routes.";
        }
        if (stage == 5 && !uses_gates(p))
            return p.mode == "eggs" ? "Check each nest and the approach to the egg source."
                                    : "Make sure the AI can travel between each pair of linked nodes.";
        if (stage == 7 && offline_only(p))
            return "Offline only. Start here with Build and drive. Exit ROM returns to Track Lab.";
        if (stage == 7)
            return "Build and drive uses the default vehicle. Choose other allowed vehicles in Tracks.";
        return tips[stage];
    }
    void objective() {
        tourTask = false;
        startGate = gate;
        startItems = int(p.objects.size());
        tourBaseline = undo.past.size();
    }
    void lesson() {
        const char* task[] = {"Save the project",           "Move or widen the bend",        "Try a mesh command",
                              "Paint a stroke on the road", "Place a banana on a road face", "Choose another gate",
                              "Run the course checks",      "Drive your test build",         "Read the review form"};
        if (stage == 1 || stage == 2 || stage == 3)
            tourTask = undo.past.size() > tourBaseline;
        else if (stage == 4)
            tourTask = int(p.objects.size()) > startItems;
        else if (stage == 5)
            tourTask = p.mode == "hub" || gate != startGate;
        else if (stage == 7)
            tourTask = didDrive;
        ui::TextColored(tourTask ? mint : gold, "%s  %d / 9", tourTask ? "DONE" : "GUIDE", stage + 1);
        ui::SameLine();
        if (button("Show me", false, 0)) {
            if (stage == 3 || stage == 4) {
                face = std::min(3, int(p.mesh.faces.size()) - 1);
                if (face >= 0) {
                    auto f = p.mesh.faces[face];
                    auto centre =
                        scale(add(add(p.mesh.vertices[f.a].pos, p.mesh.vertices[f.b].pos), p.mesh.vertices[f.c].pos),
                              1.f / 3);
                    view.frame(centre, 1100);
                }
                if (stage == 4) {
                    drawMode = true;
                    kind = 0;
                }
            } else if (stage == 5 && gate >= 0) {
                gate = (gate + 1) % targetCount();
                frame();
            } else
                frame();
            message = stageTip();
        }
        ui::SameLine();
        if (button(tourTask ? "Next" : "Skip", false, 0)) {
            p.lesson = std::min(9, stage + 1);
            dirty = true;
            lastChange = ui::GetTime();
            move(stage + 1);
            return;
        }
        info(stage == 5 && p.mode == "hub"  ? "Free drive has no AI. Continue to Check."
             : stage == 5 && !uses_gates(p) ? "Check another AI target"
                                            : task[stage],
             tourTask ? mint : gold);
    }
    std::map<fs::path, std::string> fileNames;
    bool advanced{}, draggingPoint{};
    float grabX{}, grabY{};
    Vec3 original{};
    int dragIndex{-1};
    std::uint32_t visited{};
    fs::path home, data, zip, opened, browser;
    std::string account, message, filter;
    std::uint64_t session{};
    bool active{}, dirty{}, guide{}, wide{}, wire{}, grid{true}, aim{}, mask{true}, modeTile{}, repeated{}, gesture{},
        changed{}, drawMode{}, preview{}, pendingClose{};
    int stage{}, point{}, face{}, vertex{}, object{}, gate{}, material{}, kind{}, tool{}, tileSize{1}, px{16}, py{16},
        dialog{}, fileKind{}, preset{}, selectedAxis{}, paintTool{};
    bool uvActive{}, uvPicking{};
    int lastStage{-1}, tileTool{}, anchorX{}, anchorY{}, focusPanel{};
    Tile tileStart;
    float radius{270}, opacity{.83f}, amount{100}, snap{10}, hue[4]{1, .44f, .16f, 1};
    double lastChange{}, lastSave{};
    bool savedOnce{};
    DriveRequest request;
    int testVehicle{-1};
    void requestDrive() {
        request = {zip, testVehicle};
        testVehicle = -1;
    }
    std::vector<Issue> issues;
    FixPreview fixes;
    std::vector<fs::path> files;
    std::vector<std::pair<fs::path, bool>> choices;
    std::uint32_t ink() const {
        return ui::ColorConvertFloat4ToU32({hue[0], hue[1], hue[2], hue[3]});
    }
    void touch() {
        ++revision;
        testVehicle = -1;
        driveOnReady = false;
        afterSave = {};
        saveFailed = false;
        didDrive = false;
        dirty = true;
        changed = true;
        lastChange = ui::GetTime();
        zip.clear();
    }
    void record(const char* name) {
        undo.record(p, name);
        touch();
    }
    void clamp() {
        point = fit(point, p.route);
        face = fit(face, p.mesh.faces);
        vertex = fit(vertex, p.mesh.vertices);
        targets.clear();
        if (stage == 5 && (arena_nodes(p) || p.mode == "eggs"))
            for (int i = 0; i < int(p.objects.size()); ++i) {
                const auto& type = p.objects[i].type;
                if (arena_nodes(p) ? type == "node" : type == "egg" || type == "nest")
                    targets.push_back(i);
            }
        gate = targets.empty() ? fit(gate, p.samples) : fit(gate, targets);
        object = fit(object, p.objects);
        material = fit(material, p.tiles);
    }
    void move(int i) {
        stage = std::clamp(i, 0, 8);
        if (stage != 7)
            driveOnReady = false;
        objective();
        gesture = false;
        aim = false;
        wide = false;
        drawMode = false;
        clamp();
        fixes = {};
        if (stage >= 6)
            inspectNow();
        dragIndex = -1;
        draggingPoint = false;
        if (stage == 2 || stage == 6)
            wire = true;
        else
            wire = false;
    }
    void history(bool redo) {
        if (undo.step(p, redo)) {
            clear_modelling();
            clear_uv();
            if (!canPlace(kinds[kind])) {
                kind = 0;
                drawMode = false;
            }
            touch();
            clamp();
            message = redo ? "Redid edit" : "Undid edit";
            gesture = false;
        }
        if (stage >= 6)
            inspectNow();
    }
    void pollJobs(bool playable) {
        for (auto& result : tasks.poll()) {
            if (!result.exporting && result.revision == pendingWrite)
                pendingWrite = 0;
            if (result.revision != revision)
                continue;
            if (result.exporting) {
                if (result.success) {
                    zip = result.path;
                    message = "Built " + str(zip);
                    if (driveOnReady && stage == 7 && playable && !saveFailed)
                        requestDrive();
                } else {
                    zip.clear();
                    message = result.message;
                }
                driveOnReady = false;
            } else if (result.success) {
                opened = result.path;
                fileNames[opened] = p.name;
                if (std::find(files.begin(), files.end(), opened) == files.end())
                    files.insert(files.begin(), opened);
                lastSave = ui::GetTime();
                savedOnce = true;
                saveFailed = false;
                if (stage == 0)
                    tourTask = true;
                if (userSave)
                    message = result.message;
                userSave = false;
            } else {
                dirty = true;
                saveFailed = true;
                afterSave = {};
                driveOnReady = false;
                userSave = false;
                message = result.message;
            }
        }
        if (afterSave && !pendingWrite && !dirty) {
            // Queue completions are drained at the next frame if the write
            // finished between poll and the status query.
            if (!savedOnce)
                return;
            auto next = std::exchange(afterSave, {});
            next();
        }
    }
    void save(bool automatic = false) {
        if (p.id.empty())
            return;
        userSave |= !automatic;
        saveFailed = false;
        savedOnce = false;
        tasks.save(p, home / (p.id + ".tracklab"), revision);
        pendingWrite = revision;
        dirty = false;
    }
    bool safeSwitch(std::function<void()> next = {}) {
        if (dirty)
            save();
        if (pendingWrite || tasks.saving()) {
            if (next)
                afterSave = std::move(next);
            message = afterSave ? "Finishing your save..." : "Saving the current project. Try again when it finishes.";
            return false;
        }
        driveOnReady = false;
        return true;
    }
    void list() {
        files.clear();
        std::error_code ec;
        for (fs::directory_iterator it(home, ec), end; !ec && it != end; it.increment(ec)) {
            if (it->path().extension() == ".tracklab" && it->is_regular_file(ec) && !it->is_symlink(ec))
                files.push_back(it->path());
        }
        std::sort(files.rbegin(), files.rend());
        for (const auto& path : files) {
            if (fileNames.contains(path))
                continue;
            std::ifstream in(path, std::ios::binary);
            char header[1100]{};
            if (in.getline(header, sizeof(header))) {
                std::string title = header;
                if (title.starts_with("{\"title\":") && title.ends_with(",")) {
                    title.back() = '}';
                    auto entry = nlohmann::json::parse(title, nullptr, false);
                    if (entry.is_object() && entry["title"].is_string())
                        fileNames[path] = entry["title"].get<std::string>();
                }
            }
        }
    }
    void load(Project in, std::string msg, bool fresh) {
        ++revision;
        testVehicle = -1;
        driveOnReady = false;
        afterSave = {};
        saveFailed = userSave = false;
        uvActive = uvPicking = modeTile = false;
        clear_modelling();
        clear_uv();
        p = std::move(in);
        undo = {};
        point = face = vertex = gate = object = material = kind = 0;
        dirty = fresh;
        changed = false;
        savedOnce = !fresh;
        zip.clear();
        message = std::move(msg);
        opened = home / (p.id + ".tracklab");
        lastChange = ui::GetTime();
        didDrive = false;
        move(1);
        view.frame(p, true);
    }
    void create(int n) {
        if (!safeSwitch([this, n] { create(n); }))
            return;
        load(starter(n, "lab-" + stamp()), "New local project. Your installed tracks stay unchanged.", true);
        guide = n == 0;
        save(true);
        if (n == 5)
            move(2);
        if (n == 6)
            view.frame(p.route[6].pos, 4500);
    }
    void open(fs::path path, bool backup = false) {
        if (!safeSwitch([this, path, backup] { open(path, backup); }))
            return;
        Project in;
        if (open_project(path, in, message)) {
            if (backup)
                in.id = "lab-" + stamp();
            else if (path.filename() != fs::u8path(in.id + ".tracklab")) {
                message = "The saved ID does not match this file.";
                return;
            }
            load(std::move(in), backup ? "Recovered as a new copy." : "Opened project.", backup);
            if (backup)
                save();
        }
    }
    void inspectNow() {
        issues = inspect(p);
        if (stage == 6)
            fixes = preview_fixes(p, revision);
        changed = false;
    }
    void applyFixes() {
        if (!fixes.candidate || fixes.revision != revision) {
            inspectNow();
            message = "The project changed. Review the new checks.";
            return;
        }
        record("Fix safe issues");
        p = std::move(*fixes.candidate);
        clear_modelling();
        clear_uv();
        clamp();
        if (face >= 0)
            vertex = p.mesh.faces[face].a;
        gesture = false;
        inspectNow();
        tourTask = true;
        message = issues.empty() ? "Fixed and checked. Undo restores the previous version."
                                 : "Safe fixes applied. Review the remaining issues or choose Undo.";
    }
    void fixPanel() {
        heading("Review fixes");
        if (button("Run checks again")) {
            inspectNow();
            tourTask = true;
        }
        if (fixes.candidate && fixes.revision == revision) {
            info("These changes can be undone together.", mint);
            for (const auto& line : fixes.changes)
                info(line, gold);
            if (!p.customMesh && fixes.candidate->customMesh)
                info("This locks the edited mesh. Rebuilding the route replaces these edits.");
            if (fixes.blockers || fixes.warnings) {
                info("After fixing", mint);
                ui::Text("%d blocking   %d warnings", fixes.blockers, fixes.warnings);
            } else {
                info("After fixing, this check will pass.", mint);
            }
            if (focusPanel == 2)
                ui::SetKeyboardFocusHere();
            if (action("Apply safe fixes"))
                applyFixes();
        } else if (!issues.empty()) {
            info("These need your judgement. Use the tools on the left to inspect them.", gold);
        } else {
            info("No repairs needed.", mint);
        }
        if (!undo.past.empty() && undo.past.back().name == "Fix safe issues" && button("Undo fix"))
            history(false);
        ui::Separator();
    }
    void build(bool drive = false) {
        if (tasks.building()) {
            if (drive) {
                driveOnReady = !driveOnReady;
                message = driveOnReady ? "Will start when ready." : "Auto-start cancelled. Keeping the ZIP.";
            }
            return;
        }
        inspectNow();
        if (std::any_of(issues.begin(), issues.end(), [](auto& i) { return i.blocking; })) {
            message = "Fix the blocking issues first.";
            move(6);
            return;
        }
        if (dirty)
            save(true);
        auto out = home / "Exports" / p.id / stamp();
        if (tasks.build(p, out, revision)) {
            zip.clear();
            driveOnReady = drive;
            message = "Building a private copy. You can keep editing.";
        }
    }
    void folder(fs::path path) {
        choices.clear();
        filter.clear();
        browser = path;
        std::error_code ec;
        for (fs::directory_iterator it(path, fs::directory_options::skip_permission_denied, ec), end; !ec && it != end;
             it.increment(ec)) {
            auto f = it->path();
            if (it->is_symlink(ec))
                continue;
            auto ext = str(f.extension());
            for (auto& ch : ext)
                ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
            bool dir = it->is_directory(ec);
            if (dir || (fileKind == 3 && ext == ".png") ||
                (fileKind == 1 && (ext == ".png" || ext == ".jpg" || ext == ".jpeg" || ext == ".bmp")) ||
                (fileKind == 2 && ext == ".wav"))
                choices.emplace_back(f, dir);
        }
        std::sort(choices.begin(), choices.end(),
                  [](auto& a, auto& b) { return a.second == b.second ? a.first < b.first : a.second > b.second; });
        if (ec)
            message = "This folder cannot be opened.";
    }
    void browse(int type) {
        fileKind = type;
        folder(type == 0 ? data / "custom-tracks" : home);
        dialog = 1;
    }
    void getAsset(const fs::path& path) {
        if (fileKind == 0) {
            if (!safeSwitch([this, path] {
                    fileKind = 0;
                    getAsset(path);
                }))
                return;
            Project in;
            std::string msg;
            if (!import_map(path, in, msg)) {
                message = msg;
                return;
            }
            in.id = "lab-" + stamp();
            in.customMesh = true;
            load(std::move(in), msg.empty() ? "Imported into a separate project." : msg, true);
            guide = false;
            save(true);
            move(2);
            return;
        }
        if (fileKind == 3) {
            record("Choose HD artwork");
            p.tiles[material].hdPath = str(path);
            message = "HD image selected. Build to check the scale and pair it.";
            return;
        }
        if (fileKind == 2) {
            record("Change music");
            p.music = str(path);
            message = "WAV selected. Build to check the file.";
            return;
        }
        std::error_code ec;
        auto count = fs::file_size(path, ec);
        if (ec || count > 16 * 1024 * 1024 || !count) {
            message = "Choose an image smaller than 16 MB.";
            return;
        }
        std::vector<unsigned char> bytes(count);
        if (!std::ifstream(path, std::ios::binary).read(reinterpret_cast<char*>(bytes.data()), count)) {
            message = "Could not read this image.";
            return;
        }
        int w = 0, h = 0, c = 0;
        if (!stbi_info_from_memory(bytes.data(), int(count), &w, &h, &c) || w <= 0 || h <= 0 || w > 8192 || h > 8192 ||
            std::int64_t(w) * h > 16777216) {
            message = "Choose an image up to 16 megapixels.";
            return;
        }
        auto* img = stbi_load_from_memory(bytes.data(), int(count), &w, &h, &c, 4);
        if (!img) {
            message = "This image could not be decoded.";
            return;
        }
        record("Import texture");
        p.tiles[material].edit_pixels();
        for (int y = 0; y < 32; y++)
            for (int x = 0; x < 32; x++) {
                auto* q = img + 4 * ((y * h / 32) * w + x * w / 32);
                p.tiles[material].pixels[y * 32 + x] = IM_COL32(q[0], q[1], q[2], q[3]);
            }
        stbi_image_free(img);
        modeTile = true;
        message = "Converted to a 32 x 32 tile. Undo restores the previous art.";
    }
    void rulesButton() {
        if (button("Mode & vehicles")) {
            rules = {p.mode, p.vehicles, p.defaultVehicle, p.boss, {}};
            dialog = 9;
        }
    }
    void showRules() const {
        info(std::string(mode_name(p.mode)) + "   /   " + vehicle_name(p.defaultVehicle), mint);
        if (offline_only(p)) {
            info(p.mode == "boss" ? std::string("Offline   /   ") + boss_name(p.boss) : "Offline   /   One player",
                 gold);
            return;
        }
        std::string choices;
        for (int i = 0; i < 3; ++i)
            if ((p.vehicles & (1 << i)) && i != p.defaultVehicle) {
                if (!choices.empty())
                    choices += ", ";
                choices += vehicle_name(i);
            }
        if (!choices.empty())
            info("Also allowed   " + choices);
    }
    bool editRules() {
        // Work on a draft. Back leaves the saved course and its last playable ZIP intact.
        heading("Game mode");
        constexpr const char* modes[] = {"race", "battle", "eggs", "bananas", "boss", "hub"};
        float width = (ui::GetContentRegionAvail().x - ui::GetStyle().ItemSpacing.x) / 2;
        for (int i = 0; i < int(std::size(modes)); ++i) {
            if (i % 2)
                ui::SameLine();
            if (button(mode_name(modes[i]), rules.mode == modes[i], width)) {
                rules.mode = modes[i];
                rules.error.clear();
            }
        }
        if (rules.mode == "boss") {
            info("Offline rematch. Each opponent uses a fixed vehicle.");
            heading("Opponent");
            ui::SetNextItemWidth(-1);
            if (ui::BeginCombo("##boss", boss_name(rules.opponent))) {
                for (int i = 0; i < 10; ++i) {
                    const std::string label = std::string(boss_name(i)) + "   /   " + vehicle_name(boss_vehicle(i));
                    if (ui::Selectable(label.c_str(), i == rules.opponent)) {
                        rules.opponent = i;
                        rules.error.clear();
                    }
                    if (i == rules.opponent)
                        ui::SetItemDefaultFocus();
                }
                ui::EndCombo();
            }
            info(std::string("Required vehicle   /   ") + vehicle_name(boss_vehicle(rules.opponent)), mint);
        } else if (rules.mode == "hub") {
            info("Explore alone offline. No objectives, exits or Adventure progress. Use Exit ROM to leave.");
            heading("Vehicle");
            for (int i = 0; i < 3; ++i)
                if (button(vehicle_name(i), i == rules.primary)) {
                    rules.primary = i;
                    rules.allowed |= 1 << i;
                    rules.error.clear();
                }
        } else {
            if (rules.mode == "race")
                info("Complete the laps in order. Use Test to set the lap count.");
            else if (rules.mode == "battle")
                info("Use weapon balloons to knock out the other three racers.");
            else if (rules.mode == "eggs")
                info("Bring eggs back to your nest. Planes work best for the AI.");
            else
                info("Carry up to two bananas home at once. Bank ten to win.");
            heading("Allowed vehicles");
            for (int i = 0; i < 3; ++i) {
                ui::PushID(i);
                const int bit = 1 << i;
                bool allowed = (rules.allowed & bit) != 0;
                ui::AlignTextToFramePadding();
                if (ui::Checkbox(vehicle_name(i), &allowed)) {
                    rules.error.clear();
                    if (!allowed && rules.allowed == bit)
                        rules.error = "Keep at least one vehicle. Add another first.";
                    else {
                        rules.allowed ^= bit;
                        if (!allowed && rules.primary == i)
                            rules.primary = (rules.allowed & 1) ? 0 : (rules.allowed & 2) ? 1 : 2;
                    }
                }
                ui::SameLine(ui::GetCursorStartPos().x + width + ui::GetStyle().ItemSpacing.x);
                if (button(rules.primary == i ? "Default###pick" : "Make default###pick", rules.primary == i, width)) {
                    rules.error.clear();
                    rules.allowed |= bit;
                    rules.primary = i;
                }
                ui::PopID();
            }
            info("Tick one or more vehicles. Build and drive uses the default.");
        }
        if (rules.mode != p.mode)
            info(
                "Keeps the mesh and paint. May replace starts, objectives, loop triggers and AI. Check surfaces and routes. Undo restores the previous setup.",
                gold);
        if (((rules.mode == "race" && rules.allowed != 1) ||
             (rules.mode == "boss" && boss_vehicle(rules.opponent) != 0)) &&
            std::any_of(p.objects.begin(), p.objects.end(), [](const auto& o) { return o.type == "loop_in"; }))
            info("Loops are designed for cars. The exit can switch a vehicle back to a car.", gold);
        if ((rules.allowed & 4) && (rules.mode == "battle" || rules.mode == "bananas"))
            info("Keep targets reachable in low flight.", gold);
        if (!rules.error.empty())
            info(rules.error, red);
        if (!action("Apply settings"))
            return false;
        int primary = rules.mode == "boss" ? boss_vehicle(rules.opponent) : rules.primary;
        int allowed = rules.mode == "boss" || rules.mode == "hub" ? 1 << primary : rules.allowed;
        const int opponent = rules.mode == "boss" ? rules.opponent : p.boss;
        if (rules.mode == p.mode && allowed == p.vehicles && primary == p.defaultVehicle && opponent == p.boss)
            return true;
        const bool converting = rules.mode != p.mode;
        if (converting) {
            auto candidate = p;
            candidate.boss = opponent;
            std::string result;
            if (!change_mode(candidate, rules.mode, result)) {
                rules.error = result;
                return false;
            }
            record("Change game mode");
            p = std::move(candidate);
            clear_modelling();
            clear_uv();
            drawMode = false;
            kind = object = gate = 0;
            clamp();
            message = result.empty() ? "Mode changed. Check the floor, objects and AI routes before testing." : result;
        } else {
            record("Choose vehicles");
            message = "Vehicles updated. Build a new ZIP to test your choices.";
        }
        p.boss = opponent;
        p.vehicles = allowed;
        p.defaultVehicle = primary;
        if (stage >= 6)
            inspectNow();
        return true;
    }
    void modal() {
        auto size = ui::GetIO().DisplaySize;
        if (dialog) {
            ui::OpenPopup("Track Lab tools");
        }
        ui::SetNextWindowPos(ui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, {.5F, .5F});
        ui::SetNextWindowSize({std::min(dialog == 6 ? 680.f : 630.f, size.x * .90f),
                               dialog == 9 || dialog == 6 ? std::min(620.f, size.y * .88f) : std::min(520.f, size.y * .8f)},
                              ImGuiCond_Appearing);
        if (!ui::BeginPopupModal("Track Lab tools", nullptr, ImGuiWindowFlags_NoSavedSettings))
            return;
        auto close = [&]() {
            dialog = 0;
            ui::CloseCurrentPopup();
        };
        if (button("Back", false, 0) || key(ImGuiKey_Escape) || key(ImGuiKey_GamepadFaceRight)) {
            close();
        }
        if (dialog == 9) {
            if (editRules())
                close();
        } else if (dialog == 1) {
            heading(fileKind == 3   ? "Choose an HD PNG"
                    : fileKind == 1 ? "Choose an image"
                    : fileKind == 2 ? "Choose a PCM WAV"
                                    : "Choose a .dkrmap folder");
            info(str(browser));
            if (button("Up one level", false, 0))
                folder(browser.parent_path());
            ui::SameLine();
            if (button("Projects", false, 0))
                folder(home);
            ui::SameLine();
            if (button("Game data", false, 0))
                folder(data);
#ifdef _WIN32
            for (char drive = 'C'; drive <= 'Z'; drive++) {
                auto root = std::string(1, drive) + ":/";
                std::error_code ec;
                if (!fs::is_directory(root, ec))
                    continue;
                ui::SameLine();
                if (button(root.c_str(), false, 0))
                    folder(root);
            }
#endif
            char search[128]{};
            std::snprintf(search, sizeof(search), "%s", filter.c_str());
            if (ui::InputTextWithHint("##Search", "Filter files", search, sizeof(search)))
                filter = search;
            ui::BeginChild("Files");
            if (choices.empty())
                info("No matching files. Go up one level to choose another folder.");
            for (auto& item : choices) {
                auto name = str(item.first.filename());
                if (!filter.empty() && name.find(filter) == std::string::npos)
                    continue;
                if (ui::Selectable(((item.second ? ">  " : "   ") + name).c_str())) {
                    auto path = item.first;
                    if (item.second && (fileKind || path.extension() != ".dkrmap"))
                        folder(path);
                    else {
                        getAsset(path);
                        close();
                    }
                    break;
                }
            }
            ui::EndChild();
        } else if (dialog == 2) {
            heading("Replace hand edits with the route?");
            info(
                "Generating the road replaces manual mesh edits and vertex colours. Your materials and objects stay. Save a copy first if you want to keep both.");
            if (action("Regenerate road")) {
                record("Rebuild from curve");
                regenerate(p);
                clamp();
                close();
            }
        } else if (dialog == 3) {
            heading("Controller map");
            info(
                "On Route press R3, then A for Mode & vehicles. Use the D-pad to reach each vehicle. Press A to tick it. Pick one default and choose Apply settings. B cancels.");
            info(
                "Click the left stick for tools or the right stick for the inspector. D-pad navigates tools. A chooses. LB and RB switch workspaces.");
            info(
                "Move the left stick to pan and the right stick to orbit. Use the triggers to zoom. Press X for the centre cursor, then A to pick, place or paint. Y frames the selection. B returns to panels.");
            info(
                "View undoes. Menu saves. Use the D-pad on sliders for precise values. You can also choose every camera control from the panels.");
            info(
                "With a mouse, drag to orbit, Shift-drag to pan, scroll to zoom and click to choose. Q and E change stages. Ctrl+Z and Ctrl+Y undo and redo.");
            if (button(guide ? "Hide guide" : "Show guide")) {
                guide = !guide;
                close();
            }
        } else if (dialog == 7) {
            heading("Prepare a course update");
            info(
                "Use the ID from the imported course. This creates another local project. It will not replace the installed course or any public release.");
            Project source;
            std::string why;
            if (action("Use original ID") && safeSwitch()) {
                if (!import_map(fs::u8path(p.base), source, why))
                    message = why;
                else if (!valid_slug(source.id))
                    message = "The original ID is incompatible.";
                else if (fs::exists(home / (source.id + ".tracklab")))
                    message = "This project already exists. Open it in Start.";
                else {
                    auto in = p;
                    in.id = source.id;
                    load(std::move(in), "Prepared an update. Playtest before submitting.", true);
                    save();
                }
                close();
            }
        } else if (dialog == 8) {
            heading("Enter a hex colour");
            info("Use six digits for RGB or eight for RGBA. The last two set opacity.");
            char value[12]{};
            std::snprintf(value, sizeof(value), "%s", hexText.c_str());
            ui::SetNextItemWidth(-1);
            if (ui::InputText("##hexInput", value, sizeof(value), ImGuiInputTextFlags_CharsUppercase))
                hexText = value;
            const float width = (ui::GetContentRegionAvail().x - 3 * ui::GetStyle().ItemSpacing.x) / 4;
            for (int i = 0; i < 16; i++) {
                if (i % 4)
                    ui::SameLine();
                char label[2]{"0123456789ABCDEF"[i], 0};
                if (button(label, false, width) && hexText.size() < 8)
                    hexText += label[0];
            }
            if (button("Clear", false, 0))
                hexText.clear();
            ui::SameLine();
            if (button("Delete", false, 0) && !hexText.empty())
                hexText.pop_back();
            std::uint32_t rgba;
            if (parse_colour(hexText, rgba)) {
                ui::SameLine();
                ui::ColorButton("##pending", ui::ColorConvertU32ToFloat4(rgba), ImGuiColorEditFlags_AlphaPreviewHalf);
                if (action("Use this colour")) {
                    setInk(rgba);
                    close();
                }
            } else
                info("Enter 6 or 8 digits to continue.", gold);
        } else if (dialog == 6) {
            heading("Track Lab text entry");
            info(target == 0 ? "Project name" : target == 1 ? "Author" : "Description");
            info(typing.empty() ? "Choose letters below." : typing, gold);
            const char* letters =
                uppercase ? "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM_.," : "1234567890qwertyuiopasdfghjkl-zxcvbnm_.,";
            float sizeKey = (ui::GetContentRegionAvail().x - 9 * ui::GetStyle().ItemSpacing.x) / 10;
            for (int i = 0; i < 40; i++) {
                if (i % 10)
                    ui::SameLine();
                char label[2]{letters[i], 0};
                if (button(label, false, sizeKey) && typing.size() < 154)
                    typing += letters[i];
            }
            if (button("Space", false, 0) && typing.size() < 154)
                typing += ' ';
            ui::SameLine();
            if (button("Shift", uppercase, 0))
                uppercase = !uppercase;
            ui::SameLine();
            if (button("Delete", false, 0) && !typing.empty()) {
                auto end = typing.size() - 1;
                while (end > 0 && (static_cast<unsigned char>(typing[end]) & 192) == 128)
                    --end;
                typing.resize(end);
            }
            ui::SameLine();
            if (button("Clear", false, 0))
                typing.clear();
            if (action("Done")) {
                record("Edit text");
                (target == 0 ? p.name : target == 1 ? p.author : p.description) = typing;
                close();
            }
        } else if (dialog == 4) {
            heading("Project history");
            if (button("Undo"))
                history(false);
            if (button("Redo"))
                history(true);
            for (auto it = undo.past.rbegin(); it != undo.past.rend(); ++it)
                info(it->name);
        } else if (dialog == 5) {
            heading("Save a new copy");
            info("The copy gets a new course ID. Use it for a separate version, experiment or arena.");
            if (action("Duplicate project") && safeSwitch()) {
                auto in = p;
                in.id = "lab-" + stamp();
                in.name += " copy";
                load(std::move(in), "Copy created.", true);
                save();
                close();
            }
        }
        ui::EndPopup();
    }
    void field(const char* label, std::string& value) {
        char text[256]{};
        std::snprintf(text, sizeof(text), "%s", value.c_str());
        ui::PushID(label);
        ui::TextUnformatted(label);
        ui::SameLine();
        if (button("Keys", false, 0)) {
            typing = value;
            target = &value == &p.name ? 0 : &value == &p.author ? 1 : 2;
            dialog = 6;
        }
        ui::SetNextItemWidth(-1);
        if (ui::InputText("##input", text, sizeof(text))) {
            if (ui::IsItemActivated() || !gesture) {
                record(label);
                gesture = true;
            }
            value = text;
            touch();
        }
        if (ui::IsItemDeactivated())
            gesture = false;
        ui::PopID();
    }
    bool slider(const char* label, float& value, float lo, float hi, const char* display = "%.1f") {
        float tmp = value;
        ui::PushID(label);
        ui::TextUnformatted(label);
        ui::SetNextItemWidth(-1);
        bool changedValue = ui::SliderFloat("##value", &tmp, lo, hi, display, ImGuiSliderFlags_AlwaysClamp);
        if (changedValue) {
            if (!gesture || ui::IsItemActivated()) {
                record(label);
                gesture = true;
            }
            value = tmp;
            touch();
        }
        if (ui::IsItemDeactivated())
            gesture = false;
        ui::PopID();
        return changedValue;
    }
    bool cycle(const char* label, int& i, int n) {
        if (n < 1)
            return false;
        int old = i;
        ui::PushID(label);
        auto step = ui::GetFrameHeight();
        if (button("<", false, step))
            i = (i + n - 1) % n;
        ui::SameLine();
        ui::Text("%s %d/%d", label, i + 1, n);
        ui::SameLine();
        if (button(">", false, step))
            i = (i + 1) % n;
        ui::PopID();
        return old != i;
    }
    bool surface(int& value) {
        const char* text = "Other";
        for (int i = 0; i < 14; i++)
            if (value == surfaces[i])
                text = surfaceNames[i];
        bool edited = false;
        ui::SetNextItemWidth(-1);
        if (ui::BeginCombo("##surface", text)) {
            for (int i = 0; i < 14; i++)
                if (ui::Selectable(surfaceNames[i], value == surfaces[i])) {
                    record("Change surface");
                    value = surfaces[i];
                    edited = true;
                }
            ui::EndCombo();
        }
        return edited;
    }
    bool precise(Vec3& pos) {
        ui::TextUnformatted("Position   /   game units");
        float vals[3]{pos.x, pos.y, pos.z};
        ui::SetNextItemWidth(-1);
        bool adjusted = ui::DragFloat3("##xyz", vals, snap, -30000, 30000, "%.0f", ImGuiSliderFlags_AlwaysClamp);
        if (adjusted) {
            if (!gesture || ui::IsItemActivated()) {
                record("Move");
                gesture = true;
            }
            pos = {vals[0], vals[1], vals[2]};
            touch();
        }
        if (ui::IsItemDeactivated())
            gesture = false;
        ui::SetNextItemWidth(-1);
        ui::SliderFloat("##snap", &snap, 1, 100, "Step %.0f");
        for (int i = 0; i < 6; i++) {
            if (i % 2)
                ui::SameLine();
            constexpr const char* labels[] = {"X -", "X +", "Height -", "Height +", "Z -", "Z +"};
            if (button(labels[i], false,
                       (ui::GetContentRegionAvail().x - (i % 2 ? 0 : ui::GetStyle().ItemSpacing.x)) /
                           (i % 2 ? 1 : 2))) {
                record("Nudge");
                float& target = i < 2 ? pos.x : i < 4 ? pos.y : pos.z;
                target = std::clamp(target + (i % 2 ? 1 : -1) * std::round(snap), -30000.f, 30000.f);
                adjusted = true;
            }
        }
        return adjusted;
    }
    void frame() {
        clamp();
        if (stage == 1 && point >= 0)
            view.frame(p.route[point].pos);
        else if (stage == 2 && vertex >= 0)
            view.frame(p.mesh.vertices[vertex].pos, 900);
        else if (stage == 4 && object >= 0)
            view.frame(p.objects[object].pos, 1050);
        else if (stage == 5 && gate >= 0)
            view.frame(targets.empty() ? p.samples[gate].pos : p.objects[targets[gate]].pos);
        else if (stage == 6 && face >= 0)
            view.frame(p.mesh.vertices[p.mesh.faces[face].a].pos, 950);
        else
            view.frame(p);
    }
    void editRoute() {
        if (p.route.empty()) {
            info("Open a course with route points.");
            return;
        }
        if (cycle("Point", point, int(p.route.size())))
            frame();
        if (p.customMesh) {
            info("Hand-edited surfaces are locked. Regenerate to edit the curve or use Mesh.", gold);
            if (button("Regenerate road"))
                dialog = 2;
            return;
        }
        auto& node = p.route[point];
        bool update = false;
        if (uses_gates(p)) {
            update = slider("Road width", node.width, 250, 2250, "%.0f");
            update |= slider("Bank angle", node.bank, -180, 180, "%.1f deg");
            update |= slider("Racing line", node.laneOffset, -node.width * .25f, node.width * .25f, "%.0f");
            update |= surface(node.surface);
        }
        update |= precise(node.pos);
        if (update)
            regenerate(p);
        if (button("Frame point"))
            frame();
    }
    bool sideOverride(const char* name, TextureSides& value, const char* historyName) {
        ui::TextUnformatted(name);
        ui::PushID(name);
        ui::SetNextItemWidth(-1);
        constexpr TextureSides options[] = {TextureSides::Inherit, TextureSides::Both, TextureSides::Front};
        constexpr const char* names[] = {"Inherit", "Both sides", "Front only"};
        bool edited = false;
        const int current = value == TextureSides::Both ? 1 : value == TextureSides::Front ? 2 : 0;
        if (ui::BeginCombo("##sides", names[current])) {
            for (int i = 0; i < 3; ++i) {
                if (ui::Selectable(names[i], i == current) && i != current) {
                    record(historyName);
                    value = options[i];
                    edited = true;
                }
                if (i == current)
                    ui::SetItemDefaultFocus();
            }
            ui::EndCombo();
        }
        ui::PopID();
        return edited;
    }
    void textureSides() {
        ui::TextUnformatted("Course default");
        ui::SetNextItemWidth(-1);
        constexpr const char* labels[] = {"Both sides", "Front only", "As imported"};
        if (ui::BeginCombo("##textureSides", labels[int(p.textureSides)])) {
            const bool imported = p.textureSides == TextureSides::Original ||
                                  std::any_of(p.mesh.faces.begin(), p.mesh.faces.end(),
                                              [](const Face& f) { return (f.renderFlags & originalTriangle) != 0; });
            for (int i = 0; i < (imported ? 3 : 2); ++i) {
                bool selected = i == int(p.textureSides);
                if (ui::Selectable(labels[i], selected) && !selected) {
                    record("Change texture sides");
                    p.textureSides = static_cast<TextureSides>(i);
                    message = "Course default changed. Texture and section overrides stay in place.";
                }
                if (selected)
                    ui::SetItemDefaultFocus();
            }
            ui::EndCombo();
        }
    }
    void routeTools() {
        heading("Road tools");
        textureSides();
        if (p.mode == "hub")
            info("Place the single start in Objects. Use Mesh for the ground.");
        else if (!uses_gates(p))
            info("The curve guides automatic starts and arena nodes. Shape the floor in Mesh.");
        if (p.customMesh) {
            info("Regenerating reverts direct mesh edits.");
            if (button("Rebuild from route"))
                dialog = 2;
            return;
        }
        if (point < 0)
            return;
        if (button("Add bend") && (p.route.size() + 1) * p.steps <= 127) {
            record("Add bend");
            Point in = p.route[point];
            in.pos = scale(add(in.pos, p.route[(point + 1) % p.route.size()].pos), .5f);
            p.route.insert(p.route.begin() + point + 1, in);
            ++point;
            regenerate(p);
        }
        if (button("Smooth bend")) {
            record("Smooth bend");
            auto& r = p.route;
            r[point].pos =
                add(scale(r[point].pos, .5f),
                    scale(add(r[(point + 1) % r.size()].pos, r[(point + r.size() - 1) % r.size()].pos), .25f));
            regenerate(p);
        }
        if (uses_gates(p) && button("Raise jump")) {
            record("Raise jump");
            p.route[point].pos.y += 220;
            regenerate(p);
        }
        if (button("Remove bend") && p.route.size() > 4) {
            record("Remove bend");
            p.route.erase(p.route.begin() + point);
            clamp();
            regenerate(p);
        }
        int steps = p.steps, across = p.across;
        ui::TextUnformatted(p.adaptive ? "Average per bend" : "Samples per bend");
        ui::SetNextItemWidth(-1);
        if (ui::SliderInt("##sample", &steps, 1, std::max(1, std::min(16, 127 / int(p.route.size()))), "%d",
                          ImGuiSliderFlags_AlwaysClamp)) {
            record("Change curve density");
            p.steps = steps;
            regenerate(p);
        }
        if (uses_gates(p)) {
            if (button("Adaptive spacing", p.adaptive)) {
                record("Redistribute road samples");
                p.adaptive = !p.adaptive;
                regenerate(p);
            }
            if (p.adaptive)
                info("More samples go to long, steep or twisting sections. The gate count stays the same.");
            ui::TextUnformatted("Across the road");
            ui::SetNextItemWidth(-1);
            if (ui::SliderInt("##across", &across, 1, 8, "%d", ImGuiSliderFlags_AlwaysClamp)) {
                record("Change width samples");
                p.across = across;
                regenerate(p);
            }
            if (button(p.rails ? "Remove rails" : "Add rails")) {
                record("Toggle rails");
                p.rails = !p.rails;
                regenerate(p);
            }
        }
        ui::Text("%d %s / 127", int(p.samples.size()), uses_gates(p) ? "gates" : "samples");
    }
    void meshTools() {
        heading("Mesh tools");
        textureSides();
        if (button(advanced ? "Basic inspector" : "Advanced modelling", advanced))
            advanced = !advanced;
        if (advanced) {
            info("Select faces in the view. Change the selection or add a primitive in the right panel.");
            if (button("Frame selection"))
                frame();
            if (button("Undo"))
                history(false);
            return;
        }
        ui::TextUnformatted("Depth / scale");
        ui::SetNextItemWidth(-1);
        ui::SliderFloat("##amount", &amount, 5, 600, "%.0f");
        constexpr const char* ops[] = {"Divide face",      "Extrude",    "Inset",  "Flip normal", "Delete face",
                                       "Add box at focus", "Weld seams", "Smooth", "Duplicate",   "Planar UV"};
        for (int i = 0; i < 10; i++)
            if (button(ops[i])) {
                auto before = p;
                if (operate(p, face, Operation(i), amount, view.focus())) {
                    undo.record(before, ops[i]);
                    touch();
                    clamp();
                    if (i == 5 || i == 8)
                        face = int(p.mesh.faces.size()) - 1;
                    if (face >= 0)
                        vertex = p.mesh.faces[face].a;
                } else
                    message = "Select a face first.";
            }
        info("Changes affect the exported mesh. Undo restores the previous shape.");
    }
    void meshPanel() {
        heading("Selection");
        if (face < 0) {
            info("Add a box at the view centre to start.");
            return;
        }
        if (cycle("Face", face, int(p.mesh.faces.size()))) {
            vertex = p.mesh.faces[face].a;
            frame();
        }
        auto& f = p.mesh.faces[face];
        for (int k : {f.a, f.b, f.c}) {
            ui::PushID(k);
            if (button(("Point " + std::to_string(k + 1)).c_str(), k == vertex, 0))
                vertex = k;
            ui::PopID();
            ui::SameLine();
        }
        ui::NewLine();
        if (surface(f.surface))
            p.customMesh = true;
        auto setting = face_sides(f);
        if (sideOverride("Face sides", setting, "Change face sides")) {
            set_face_sides(f, setting);
            p.customMesh = true;
            message = "Updated this face. Use Advanced modelling to change a section.";
        }
        auto from = face_sides(f) != TextureSides::Inherit ? "face"
                    : unsigned(f.material) < p.tiles.size() && p.tiles[f.material].textureSides != TextureSides::Inherit
                        ? "texture"
                        : "course";
        const auto flags = triangle_flags(f, effective_sides(f, p.tiles, p.textureSides));
        info(std::string(flags & drawBackface ? "Both sides" : "Front only") + "   /   " + from, mint);
        if (vertex >= 0) {
            auto& v = p.mesh.vertices[vertex];
            if (precise(v.pos))
                p.customMesh = true;
            if (slider("Texture U", v.u, -128, 128, "%.3f") | slider("Texture V", v.v, -128, 128, "%.3f"))
                p.customMesh = true;
        }
        if (button("Frame selection"))
            frame();
    }
    bool mixOpen{}, mixHSV{};
    float lastHue{.045f}, lastSaturation{.85f};
    std::string hexText;
    void setInk(std::uint32_t rgba) {
        const auto c = ui::ColorConvertU32ToFloat4(rgba);
        hue[0] = c.x;
        hue[1] = c.y;
        hue[2] = c.z;
        hue[3] = c.w;
    }
    std::string hex() const {
        auto col = ink();
        char buffer[12]{};
        std::snprintf(buffer, sizeof(buffer), "%02X%02X%02X%02X", col & 255, (col >> 8) & 255, (col >> 16) & 255,
                      col >> 24);
        return buffer;
    }
    void mixColour() {
        ImGuiColorEditFlags flags = ImGuiColorEditFlags_NoSidePreview | ImGuiColorEditFlags_NoInputs |
                                    ImGuiColorEditFlags_NoLabel | ImGuiColorEditFlags_NoOptions |
                                    ImGuiColorEditFlags_PickerHueBar;
        float space = ui::GetContentRegionAvail().x;
        ui::SetNextItemWidth(std::min(space, ui::GetFrameHeight() * (mixOpen ? 6.1f : 4.4f)));
        ui::ColorPicker3("##spectrum", hue, flags);
        ui::SameLine();
        ui::ColorButton("##preview", ui::ColorConvertU32ToFloat4(ink()), ImGuiColorEditFlags_AlphaPreviewHalf,
                        {std::max(12.f, ui::GetContentRegionAvail().x - 3), ui::GetFrameHeight() * 2.35f});
        if (focusPanel == 2) {
            mixOpen = true;
            ui::SetKeyboardFocusHere();
        }
        if (button(
                (std::string(mixOpen ? "Close mixer  #" : "Custom colour  #") + hex().substr(0, 6) + "###mix").c_str(),
                mixOpen)) {
            mixOpen = !mixOpen;
        }
        if (mixOpen) {
            if (button(mixHSV ? "Use RGB" : "Use hue and saturation"))
                mixHSV = !mixHSV;
            if (mixHSV) {
                float h = 0, s = 0, v = 0;
                ui::ColorConvertRGBtoHSV(hue[0], hue[1], hue[2], h, s, v);
                if (s == 0)
                    h = lastHue;
                if (v == 0)
                    s = lastSaturation;
                if (lastHue >= .9999f && h == 0)
                    h = 1;
                float degrees = h * 360, sat = s * 100, val = v * 100;
                ui::SetNextItemWidth(-1);
                bool edit = ui::SliderFloat("##h", &degrees, 0, 360, "Hue %.0f", ImGuiSliderFlags_AlwaysClamp);
                ui::SetNextItemWidth(-1);
                edit |= ui::SliderFloat("##s", &sat, 0, 100, "Saturation %.0f%%", ImGuiSliderFlags_AlwaysClamp);
                ui::SetNextItemWidth(-1);
                edit |= ui::SliderFloat("##v", &val, 0, 100, "Brightness %.0f%%", ImGuiSliderFlags_AlwaysClamp);
                if (edit)
                    ui::ColorConvertHSVtoRGB(lastHue = degrees / 360, lastSaturation = sat / 100, val / 100, hue[0],
                                             hue[1], hue[2]);
            }
            constexpr const char* labels[]{"Red %d", "Green %d", "Blue %d", "Alpha %d"};
            for (int i = mixHSV ? 3 : 0; i < 4; i++) {
                ui::PushID(50 + i);
                ui::SetNextItemWidth(-1);
                int byte = int(std::lround(hue[i] * 255));
                if (ui::SliderInt("##byte", &byte, 0, 255, labels[i], ImGuiSliderFlags_AlwaysClamp))
                    hue[i] = float(byte) / 255;
                ui::PopID();
            }
            if (button(("Hex  #" + hex() + "###hex").c_str())) {
                hexText = hex();
                dialog = 8;
            }
            info("A selects a slider. Use left and right to tune it, then A to finish.");
        }
        auto chip = [&](int id, std::uint32_t value) {
            const float gap = ui::GetStyle().ItemSpacing.x;
            if (id % 6)
                ui::SameLine();
            ui::PushID(id);
            const float edge = std::min(
                ui::GetFrameHeight(),
                std::floor((ui::GetWindowContentRegionMax().x - ui::GetWindowContentRegionMin().x - 5 * gap) / 6));
            if (ui::ColorButton("##swatch", ui::ColorConvertU32ToFloat4(value), ImGuiColorEditFlags_AlphaPreviewHalf,
                                {edge, edge}))
                setInk(value);
            if (value == ink())
                ui::GetWindowDrawList()->AddRect(ui::GetItemRectMin(), ui::GetItemRectMax(), 0xffffffff, 4, 0, 2);
            ui::PopID();
        };
        constexpr std::uint32_t swatches[] = {0xff3e79ff, 0xff6bcfff, 0xff56ed97, 0xffffff47, 0xffee8342, 0xffc440e9,
                                              0xff30364a, 0xffffffff, 0xff151318, 0xff70b8e5, 0xff5e347d, 0xffdbdee4};
        if (!mixOpen)
            for (int i = 0; i < 12; i++)
                chip(i, swatches[i]);
        auto it = std::find(p.palette.begin(), p.palette.end(), ink());
        if (it == p.palette.end()) {
            if (p.palette.size() < 256 && button("+ Save colour")) {
                record("Save swatch");
                p.palette.push_back(ink());
            }
        } else if (button("Remove saved colour")) {
            record("Remove swatch");
            p.palette.erase(it);
        }
        if (!p.palette.empty()) {
            ui::TextColored(mint, "Project colours");
            for (int i = 0; i < int(p.palette.size()); i++)
                chip(12 + i, p.palette[i]);
        }
    }
    void palette() {
        heading("Colour");
        mixColour();
        if (modeTile) {
            heading("Tile brush");
            ui::SetNextItemWidth(-1);
            ui::Combo("##tile tool", &tileTool, "Pencil\0Fill area\0Line\0Rectangle\0Eyedropper\0");
            ui::SetNextItemWidth(-1);
            ui::SliderInt("##pencil", &tileSize, 0, 5, "Size %d");
            ui::Checkbox("3 x 3 seam preview", &repeated);
            info("X enters the tile. Move with the D-pad. Hold A to draw. B returns here.");
            if (button("Undo stroke"))
                history(false);
            return;
        }
        ui::SetNextItemWidth(-1);
        ui::Combo("##brush mode", &paintTool, "Colour\0Blend nearby colours\0Erase to white\0");
        ui::SetNextItemWidth(-1);
        ui::SliderFloat("##radius", &radius, 10, 900, "Radius %.0f");
        ui::SetNextItemWidth(-1);
        ui::SliderFloat("##strength", &opacity, .01f, 1.f, "Strength %.2f");
        ui::Checkbox("Only this surface", &mask);
        if (vertex >= 0 && button("Sample vertex")) {
            auto c = ui::ColorConvertU32ToFloat4(p.mesh.vertices[vertex].color);
            hue[0] = c.x;
            hue[1] = c.y;
            hue[2] = c.z;
            hue[3] = c.w;
        }
        if (button("Undo stroke"))
            history(false);
    }
    void paintTools() {
        heading("Paint and textures");
        if (button("Vertex paint", !modeTile && !uvActive)) {
            uvActive = uvPicking = modeTile = false;
        }
        if (button("Tile studio", modeTile)) {
            modeTile = true;
            uvActive = uvPicking = false;
        }
        if (button("UV mapping", uvActive)) {
            modeTile = false;
            uvActive = true;
            uvPicking = false;
        }
        if (uvActive) {
            if (button(uvPicking ? "Edit UVs" : "Pick on model", uvPicking)) {
                uvPicking = !uvPicking;
                aim = false;
            }
            if (uvPicking) {
                info("Choose a face in the 3D view. Use X to aim and A to choose, then go back to Edit UVs.");
            } else if (draw_uv_left(p, undo, face, vertex, message)) {
                touch();
                clamp();
            }
            return;
        }
        if (button("Custom colour")) {
            modeTile = false;
            mixOpen = true;
            focusPanel = 2;
        }
        if (button("Section sides")) {
            advanced = true;
            move(2);
            focusPanel = 2;
            message = "Mark the faces in the section, then choose Section sides.";
            return;
        }
        if (button("Import texture"))
            browse(1);
        if (button("Attach HD PNG"))
            browse(3);
        if (material >= 0) {
            auto& tile = p.tiles[material];
            if (tile.sourceTexture.size() >= 32)
                ui::Text("Base %d x %d", int(tile.sourceTexture[0]), int(tile.sourceTexture[1]));
            if (modeTile && (!tile.hdPath.empty() || !tile.sourceTexture.empty()))
                info("Editing pixels makes a 32 x 32 tile and unlinks HD. Undo restores both.", gold);
        }
        if (material >= 0 && !p.tiles[material].hdPath.empty()) {
            info(str(fs::u8path(p.tiles[material].hdPath).filename()), mint);
            if (button("Remove HD")) {
                record("Remove HD");
                p.tiles[material].hdPath.clear();
            }
        }
        if (face >= 0 && unsigned(p.mesh.faces[face].material) < p.tiles.size() && button("Find selected face tile"))
            material = p.mesh.faces[face].material;
        cycle("Tile", material, int(p.tiles.size()));
        if (material >= 0) {
            auto& setting = p.tiles[material].textureSides;
            if (sideOverride("Texture sides", setting, "Change texture sides"))
                message = "Updated this tile everywhere except faces with their own setting.";
            info("Inherit uses the course default. Sections can override this tile.");
        }
        if (button("Create texture") && p.tiles.size() < 255) {
            record("New tile");
            p.tiles.emplace_back();
            p.tiles.back().pixels.fill(0xff393022);
            material = int(p.tiles.size()) - 1;
            modeTile = true;
        }
        if (button("Use on face") && face >= 0) {
            record("Apply material");
            p.mesh.faces[face].material = material;
            p.customMesh = true;
            modeTile = false;
        }
        if (button("Replace matching") && face >= 0) {
            record("Replace material");
            int old = p.mesh.faces[face].material;
            for (auto& f : p.mesh.faces)
                if (f.material == old)
                    f.material = material;
            p.customMesh = true;
            modeTile = false;
        }
        if (modeTile) {
            if (button("Rotate right")) {
                record("Rotate tile");
                auto& t = p.tiles[material];
                t.edit_pixels();
                const auto old = t.pixels;
                for (int y = 0; y < 32; y++)
                    for (int x = 0; x < 32; x++)
                        t.pixels[32 * x + 31 - y] = old[32 * y + x];
            }
            if (button("Flip tile")) {
                record("Flip tile");
                p.tiles[material].edit_pixels();
                auto& a = p.tiles[material].pixels;
                for (int y = 0; y < 32; y++)
                    std::reverse(a.begin() + 32 * y, a.begin() + 32 * (y + 1));
            }
            if (button("Clear to colour")) {
                record("Fill tile");
                p.tiles[material].edit_pixels();
                p.tiles[material].pixels.fill(ink());
            }
        }
    }
    void tileView(float width, float height) {
        auto start = ui::GetCursorScreenPos();
        const int repeats = repeated ? 3 : 1;
        float d = std::max(32.f, std::floor(std::min(width, height) / (32 * repeats)) * 32);
        float unitSize = d / 32;
        auto xy = ImVec2{start.x + (width - d) / 2, start.y + (height - d) / 2};
        auto* draw = ui::GetWindowDrawList();
        ui::InvisibleButton("##tile", {width, height});
        auto& tile = p.tiles[material];
        int border = repeated ? 1 : 0;
        for (int r = -border; r <= border; r++)
            for (int c = -border; c <= border; c++) {
                for (int i = 0; i < 1024; i++) {
                    float x = xy.x + c * d + unitSize * (i % 32), y = xy.y + r * d + unitSize * (i / 32);
                    draw->AddRectFilled({x, y}, {x + unitSize, y + unitSize}, tile.pixels[i]);
                }
            }
        if (repeated)
            draw->AddRect(xy, {xy.x + d, xy.y + d}, IM_COL32(127, 235, 203, 170));
        auto mouse = ui::GetMousePos();
        bool drag = ui::IsItemActive() && ui::IsMouseDown(0) && mouse.x >= xy.x && mouse.x < xy.x + d &&
                    mouse.y >= xy.y && mouse.y < xy.y + d;
        if (drag) {
            px = int((mouse.x - xy.x) / unitSize);
            py = int((mouse.y - xy.y) / unitSize);
        }
        if (aim) {
            px = (px + 32 + ui::IsKeyPressed(ImGuiKey_GamepadDpadRight) - ui::IsKeyPressed(ImGuiKey_GamepadDpadLeft)) %
                 32;
            py = (py + 32 + ui::IsKeyPressed(ImGuiKey_GamepadDpadDown) - ui::IsKeyPressed(ImGuiKey_GamepadDpadUp)) % 32;
        }
        if (drag || (aim && ui::IsKeyDown(ImGuiKey_GamepadFaceDown))) {
            if (tileTool == 4) {
                const auto c = ui::ColorConvertU32ToFloat4(tile.pixels[py * 32 + px]);
                hue[0] = c.x;
                hue[1] = c.y;
                hue[2] = c.z;
                hue[3] = c.w;
                gesture = false;
            } else {
                if (!gesture) {
                    record("Paint tile");
                    tileStart = tile;
                    anchorX = px;
                    anchorY = py;
                    gesture = true;
                }
                if (tileTool == 0) {
                    if (aim && (std::abs(px - anchorX) == 31 || std::abs(py - anchorY) == 31))
                        paint_tile(tile, px, py, tileSize, ink());
                    else
                        tile_line(tile, anchorX, anchorY, px, py, tileSize, ink());
                    anchorX = px;
                    anchorY = py;
                } else if (tileTool == 1)
                    paint_tile(tile, px, py, tileSize, ink(), true);
                else {
                    tile = tileStart;
                    if (tileTool == 2)
                        tile_line(tile, anchorX, anchorY, px, py, tileSize, ink());
                    else {
                        tile_line(tile, anchorX, anchorY, px, anchorY, tileSize, ink());
                        tile_line(tile, anchorX, anchorY, anchorX, py, tileSize, ink());
                        tile_line(tile, anchorX, py, px, py, tileSize, ink());
                        tile_line(tile, px, anchorY, px, py, tileSize, ink());
                    }
                }
                touch();
            }
        } else
            gesture = false;
        draw->AddRect({xy.x + px * unitSize, xy.y + py * unitSize},
                      {xy.x + (px + 1) * unitSize, xy.y + (py + 1) * unitSize}, 0xffffffff, 1, 0, 2);
    }
    bool canPlace(std::string_view type) const {
        if (type == "egg" || type == "nest")
            return p.mode == "eggs";
        if (type == "deposit")
            return p.mode == "bananas";
        if (type == "node")
            return arena_nodes(p);
        if (type == "loop_in" || type == "loop_out")
            return uses_gates(p);
        return true;
    }
    int slotCount(std::string_view type) const {
        if (type == "start")
            return start_slots(p);
        return type == "nest" || type == "deposit" ? 4 : 0;
    }
    int freeSlot(std::string_view type) const {
        if (!slotCount(type))
            return 0;
        for (int i = 0; i < slotCount(type); ++i)
            if (std::none_of(p.objects.begin(), p.objects.end(),
                             [&](const auto& o) { return o.type == type && o.value == i; }))
                return i;
        return -1;
    }
    void snapBank(Object& bank) {
        const auto nodes = arena_route(p);
        const Vec3* best{};
        for (const auto& point : nodes) {
            const auto& node = point.pos;
            bool occupied = std::any_of(p.objects.begin(), p.objects.end(), [&](const auto& o) {
                return &o != &bank && (o.type == "deposit" || o.type == "balloon") &&
                       length(sub(node, o.pos)) < depositRadius;
            });
            if (!occupied && (!best || length(sub(node, bank.pos)) < length(sub(*best, bank.pos))))
                best = &node;
        }
        if (!best) {
            message = "No free node. Move a chest or balloon, or add more AI nodes.";
            return;
        }
        if (length(sub(bank.pos, *best)) == 0) {
            message = "This chest is already on a free AI node.";
            return;
        }
        record("Snap chest to AI node");
        bank.pos = *best;
        message = "Chest moved to the nearest free node. Check it from the ground.";
        frame();
    }
    int zipperKind{};
    bool zipperPicker(int& value) {
        ui::TextUnformatted("Zipper type");
        ui::SetNextItemWidth(-1);
        return ui::Combo("##zipType", &value, "Ground\0Water\0Air\0");
    }
    void objectTools() {
        heading("Place objects");
        for (int i = 0; i < int(std::size(tools)); i++) {
            if (!canPlace(kinds[i]))
                continue;
            if (button(tools[i], drawMode && kind == i)) {
                kind = i;
                drawMode = true;
            }
            if (drawMode && kind == i && i == 2)
                zipperPicker(zipperKind);
        }
        if (button("Select only", !drawMode))
            drawMode = false;
        if (p.mode == "bananas") {
            auto banks =
                std::count_if(p.objects.begin(), p.objects.end(), [](const auto& o) { return o.type == "deposit"; });
            ui::TextColored(banks == 4 ? mint : gold, "Chests    %d / 4", int(banks));
            info("Choose a chest and press R3 for Snap to free node.");
        }
        if (drawMode && kind == 4)
            info("Placing nodes replaces the automatic path. Use at least four in travel order.", gold);
        heading("Landscape");
        ui::SetNextItemWidth(-1);
        ui::Combo("##theme", &style, "Lagoon\0Glacier\0Sunset\0Forest\0");
        if (!p.scenery && button("Add scenery")) {
            Project before = p;
            if (add_scenery(p, style)) {
                undo.record(before, "Add scenery");
                p.theme = style;
                p.scenery = true;
                touch();
            } else
                message = "This mesh has no room for a landscape.";
        } else if (p.scenery && !p.customMesh && button("Remove scenery")) {
            record("Remove scenery");
            p.scenery = false;
            regenerate(p);
        }
        info("Pick a tool and tap the road to place it. Use Select only to move an existing object.");
    }
    void objectPanel() {
        heading("Object details");
        if (object < 0) {
            info("Choose an object and point at the road.");
            return;
        }
        if (cycle("Item", object, int(p.objects.size())))
            frame();
        auto& obj = p.objects[object];
        badge(obj.type == "deposit" ? "Treasure chest" : obj.type);
        if (obj.type == "zipper" || obj.type == "start" || obj.type == "nest" || obj.type == "deposit" ||
            obj.type == "loop_in" || obj.type == "loop_out")
            slider("Heading", obj.yaw, -180, 180);
        if (obj.type == "zipper") {
            int value = std::clamp(obj.value, 0, 2);
            if (zipperPicker(value)) {
                record("Change zipper type");
                obj.value = value;
            }
            info(value == 2   ? "Raise the ring to the flight path. Try 150 above the floor."
                 : value == 1 ? "Line the ring up with the water surface."
                              : "Place this pad just above the road.");
        }
        const int slots = slotCount(obj.type);
        if (slots > 1) {
            int selected = std::clamp(obj.value, 0, slots - 1) + 1;
            ui::SetNextItemWidth(-1);
            if (ui::SliderInt("##player", &selected, 1, slots, "Player %d", ImGuiSliderFlags_AlwaysClamp)) {
                record("Assign player");
                for (auto& other : p.objects)
                    if (&other != &obj && other.type == obj.type && other.value == selected - 1) {
                        other.value = obj.value;
                        message = "Swapped player assignments.";
                        break;
                    }
                obj.value = selected - 1;
            }
            if (obj.type == "deposit") {
                if (button("Snap to free node"))
                    snapBank(obj);
                info("Use a different AI node for each chest. Keep a separate node free for balloons.");
            } else if (obj.type == "nest")
                info("Match the surface in Mesh to the same nest number.");
        } else if (obj.type == "balloon") {
            int n = obj.value;
            ui::SetNextItemWidth(-1);
            if (ui::SliderInt("##value", &n, 0, 4, "Type %d", ImGuiSliderFlags_AlwaysClamp)) {
                record("Object setting");
                obj.value = n;
            }
        }
        precise(obj.pos);
        int available = freeSlot(obj.type);
        if (available >= 0 && p.objects.size() < 512 && button("Duplicate")) {
            record("Copy object");
            auto next = obj;
            if (slots)
                next.value = available;
            next.pos.x += 90;
            p.objects.push_back(next);
            object = int(p.objects.size()) - 1;
            return;
        }
        if (button("Delete object")) {
            record("Delete object");
            p.objects.erase(p.objects.begin() + object);
            clamp();
        }
    }
    void aiPanel() {
        if (p.mode == "hub") {
            heading("Free drive");
            info("No rivals or AI routes. Check the start and make sure you can get back to it.");
            if (button("Open Objects"))
                move(4);
            return;
        }
        heading(uses_gates(p) ? "Drive line" : arena_nodes(p) ? "Arena path" : "Egg targets");
        if (gate < 0) {
            info("No AI targets found.");
            return;
        }
        if (p.mode == "eggs" && targets.empty()) {
            info("Add an egg source and four nests in Objects.");
            return;
        }
        if (cycle(uses_gates(p) ? "Gate" : arena_nodes(p) ? "Node" : "Target", gate, targetCount()))
            frame();
        if (!targets.empty()) {
            auto& target = p.objects[targets[gate]];
            if (target.type == "nest")
                badge("Nest " + std::to_string(target.value + 1));
            else if (target.type == "egg")
                badge("Egg source");
            else
                badge("Hand-placed node");
            precise(target.pos);
            if (button("Edit in Objects")) {
                object = targets[gate];
                move(4);
                frame();
            }
            return;
        }
        auto& g = p.samples[gate];
        if (uses_gates(p)) {
            slider("Gate width", g.width, 150, 2100);
            slider("Lane offset", g.laneOffset, -g.width * .25f, g.width * .25f);
        }
        precise(g.pos);
        if (button(uses_gates(p) ? "Frame gate" : "Frame node"))
            frame();
        info("Edit after shaping the route. Regenerating replaces this path.");
    }
    void left() {
        switch (stage) {
        case 0: {
            heading("New project");
            for (int i = 0; i < int(std::size(templates)); i++)
                if (button(templates[i], preset == i))
                    preset = i;
            if (action("Create a copy"))
                create(preset);
            if (button("Open .dkrmap"))
                browse(0);
            if (button("Copy this project"))
                dialog = 5;
            if (!p.base.empty() && button("Update original ID"))
                dialog = 7;
            break;
        }
        case 1:
            routeTools();
            break;
        case 2:
            meshTools();
            break;
        case 3:
            paintTools();
            break;
        case 4:
            objectTools();
            break;
        case 5:
            heading("AI tools");
            if (p.mode == "hub") {
                info("Free drive uses a single start.");
                if (action("Go to Check"))
                    move(6);
                break;
            }
            info(uses_gates(p)         ? "Follow all four lanes through each bend."
                 : p.mode == "eggs"    ? "Check that racers can reach the egg source and all four nests."
                 : p.mode == "bananas" ? "Check that each chest has its own node and the AI can reach the bananas."
                                       : "Check arena paths and keep every pickup reachable.");
            if (button(uses_gates(p) ? "Next gate" : "Next target") && gate >= 0) {
                gate = (gate + 1) % targetCount();
                frame();
            }
            if (button(uses_gates(p) ? "Previous gate" : "Previous target") && gate >= 0) {
                gate = (gate + targetCount() - 1) % targetCount();
                frame();
            }
            if (uses_gates(p) && button("Centre all lanes")) {
                record("Centre lanes");
                for (auto& g : p.samples)
                    g.laneOffset = 0;
            }
            if (button("Top view"))
                view.top();
            if (arena_nodes(p) && button("Add AI node")) {
                move(4);
                kind = 4;
                drawMode = true;
            }
            break;
        case 6:
            heading("Course check");
            if (action("Run checks")) {
                inspectNow();
                tourTask = true;
            }
            if (fixes.candidate)
                info("Review fixes on the right. Press R3 to jump there.", mint);
            else if (issues.empty())
                info("No issues found in these checks. Try a drive.", mint);
            for (size_t i = 0; i < issues.size(); i++) {
                ui::PushID(int(i));
                auto& issue = issues[i];
                info(issue.text, issue.blocking ? red : gold);
                if (issue.face >= 0 && button("Show face")) {
                    face = issue.face;
                    vertex = p.mesh.faces[face].a;
                    frame();
                }
                ui::PopID();
            }
            if (button("Edit geometry")) {
                move(2);
                frame();
            }
            break;
        case 7:
            heading("Private test");
            info("Build a new ZIP to check it in the game. Existing tracks and your working folder stay in place.");
            if (action(tasks.building() ? "Building..." : "Build track ZIP"))
                build();
            rulesButton();
            if (!offline_only(p) && valid_vehicles(p) && (p.vehicles & (p.vehicles - 1))) {
                heading("Next drive");
                for (int i = 0; i < 3; ++i) {
                    if (!(p.vehicles & (1 << i)))
                        continue;
                    const int choice = i == p.defaultVehicle ? -1 : i;
                    const std::string label = std::string(vehicle_name(i)) + (choice == -1 ? "  (default)" : "");
                    if (button(label.c_str(), testVehicle == choice))
                        testVehicle = choice;
                }
                info("Try a vehicle once. The ZIP and course default stay the same.");
            }
            if (!zip.empty())
                info(str(zip), mint);
            if (!offline_only(p) && button("Open Share"))
                move(8);
            if (button("Back to checks"))
                move(6);
            break;
        }
        ui::Spacing();
        ui::Separator();
        if (stage == 3 && uvActive)
            info("Pick on model to choose another face. Use X and the D-pad to adjust the mapping.");
        else
            info(stageTip());
        if (button(guide ? "Hide guide" : "Show guide")) {
            guide = !guide;
            objective();
        }
        if (stage == 0 && p.lesson > 0 && p.lesson < 9 && button("Resume guide")) {
            guide = true;
            move(p.lesson);
        }
    }
    void right(bool playable) {
        switch (stage) {
        case 0: {
            heading("Project details");
            field("Course name", p.name);
            field("Author", p.author);
            field("Description", p.description);
            info(p.id);
            if (button("Save project")) {
                save();
                tourTask = !dirty && savedOnce;
            }
            if (button("Recover last save"))
                open(opened.string() + ".previous", true);
            heading("Current course");
            rulesButton();
            showRules();
            break;
        }
        case 1:
            rulesButton();
            showRules();
            heading("Road settings");
            editRoute();
            break;
        case 2:
            if (advanced) {
                if (draw_modelling(p, undo, face, vertex, view.focus(), message)) {
                    clamp();
                    touch();
                }
            } else
                meshPanel();
            break;
        case 3:
            if (uvActive) {
                if (uvPicking) {
                    heading("Selected face");
                    if (cycle("Face", face, int(p.mesh.faces.size())))
                        vertex = p.mesh.faces[face].a;
                    if (face >= 0) {
                        ui::Text("Tile %d", p.mesh.faces[face].material + 1);
                        if (action("Map this face"))
                            uvPicking = false;
                    }
                } else if (draw_uv_right(p, undo, face, vertex, message)) {
                    touch();
                    clamp();
                }
            } else
                palette();
            break;
        case 4:
            objectPanel();
            break;
        case 5:
            aiPanel();
            break;
        case 6:
            fixPanel();
            heading("Geometry");
            ui::Text("%d triangles", int(p.mesh.faces.size()));
            ui::Text("%d vertices", int(p.mesh.vertices.size()));
            ui::Text("%d route samples", int(p.samples.size()));
            ui::Text("%d objects", int(p.objects.size()));
            ui::Text("%d tile slots", int(p.tiles.size()));
            info("Test every allowed vehicle through a full race or game before sharing.");
            if (action("Go to Test"))
                move(7);
            break;
        case 7: {
            heading("Play settings");
            showRules();
            if (uses_gates(p)) {
                int laps = p.laps;
                ui::SetNextItemWidth(-1);
                if (ui::SliderInt("##laps", &laps, 1, 5, "%d laps", ImGuiSliderFlags_AlwaysClamp)) {
                    record("Set laps");
                    p.laps = laps;
                }
            }
            if (p.music.empty()) {
                int id = p.musicId;
                ui::SetNextItemWidth(-1);
                if (ui::SliderInt("##song", &id, 0, 65, "Song %d", ImGuiSliderFlags_AlwaysClamp)) {
                    record("Set song");
                    p.musicId = id;
                }
                info("0 is silence. 37 is the starter song.");
            } else {
                info(str(fs::u8path(p.music).filename()));
                if (button("Use game music")) {
                    record("Use game music");
                    p.music.clear();
                }
            }
            if (button("Load PCM WAV"))
                browse(2);
            if (!playable)
                info("Choose a ROM and finish pending jobs in the launcher before testing.", gold);
            ui::BeginDisabled(!playable);
            if (testVehicle >= 0)
                info(std::string("Next drive   /   ") + vehicle_name(testVehicle), gold);
            if (action(tasks.building() ? (driveOnReady ? "Cancel auto-start" : "Drive when ready")
                       : zip.empty()    ? "Build and drive"
                                        : "Drive this build")) {
                if (zip.empty())
                    build(true);
                else
                    requestDrive();
            }
            ui::EndDisabled();
            info("Use Exit ROM to return. Local play only.");
            ui::Separator();
            textureSides();
            info(
                "Orbit below the road to check it. Section settings take priority over a texture, then the course default.");
            break;
        }
        }
    }
    void pickScene(Pick hit, bool dragging) {
        if (!hit.valid)
            return;
        if (hit.face >= 0) {
            face = hit.face;
            vertex = hit.vertex;
        }
        if (stage == 1 && hit.point >= 0)
            point = hit.point;
        if (stage == 5) {
            if (!targets.empty()) {
                auto index = std::find(targets.begin(), targets.end(), hit.object);
                if (index != targets.end())
                    gate = int(index - targets.begin());
            } else if (hit.gate >= 0)
                gate = hit.gate;
        }
        if (stage == 4) {
            if (!drawMode) {
                if (hit.object >= 0)
                    object = hit.object;
                return;
            }
            if (hit.face < 0) {
                message = "Choose a road surface first.";
                return;
            }
            if (p.objects.size() >= 512 || !canPlace(kinds[kind])) {
                message = "Check the selected mode and the 512 object limit.";
                return;
            }
            float lift = kind == 2                                   ? (zipperKind == 2   ? 150
                                                                        : zipperKind == 1 ? 15
                                                                                          : 6)
                         : kind == 3                                 ? (p.vehicles == 4 ? 150 : 15)
                         : kind == 4                                 ? 16
                         : kind == 5                                 ? 25
                         : kind == 6                                 ? 20
                         : kind == 9                                 ? 12
                         : (p.mode == "bananas" || p.mode == "eggs") ? 27
                                                                     : 42;
            auto at = hit.pos;
            at.y += lift;
            int slot = kind == 2 ? zipperKind : freeSlot(kinds[kind]);
            if (slot < 0) {
                message = "Every slot is assigned. Select the existing object to move it.";
                return;
            }
            record("Place object");
            p.objects.push_back({kinds[kind], at, kind == 2 ? 180.f : 0.f, slot});
            object = int(p.objects.size()) - 1;
            message = std::string("Placed ") + tools[kind];
        }
        if (stage == 3 && !uvActive && hit.face >= 0) {
            if (!gesture) {
                undo.record(p, "Vertex stroke");
                gesture = true;
            }
            std::uint32_t targetInk = ink();
            if (paintTool == 1) {
                auto& f = p.mesh.faces[face];
                targetInk = 0;
                for (int shift = 0; shift < 32; shift += 8) {
                    unsigned sum = 0;
                    for (int v : {f.a, f.b, f.c})
                        sum += (p.mesh.vertices[v].color >> shift) & 255;
                    targetInk |= ((sum + 1) / 3) << shift;
                }
            } else if (paintTool == 2)
                targetInk = 0xffffffff;
            if (brush(p, face, hit.pos, radius, opacity, targetInk, mask))
                touch();
            else if (!dragging)
                message = "Try a larger brush to reach a vertex.";
        }
    }
    void canvas(SDL_Renderer* renderer, float w, float h) {
        if (stage == 3 && modeTile) {
            tileView(w, h);
            return;
        }
        ViewOptions opts{};
        opts.objects = stage == 4 || (stage == 5 && !uses_gates(p));
        opts.wire = wire;
        opts.grid = grid;
        opts.route = stage == 1;
        opts.ai = (stage == 5 && p.mode != "hub") || (stage == 4 && p.mode == "bananas");
        opts.collision = stage == 6;
        opts.gameSides = stage == 7;
        opts.selectedPoint = stage == 1 ? point : -1;
        opts.selectedFace = (stage == 2 || stage == 6) ? face : -1;
        opts.selectedVertex = stage == 2 ? vertex : -1;
        opts.selectedObject = stage == 4 ? object : stage == 5 && !targets.empty() ? targets[gate] : -1;
        opts.selectedGate = stage == 5 && targets.empty() ? gate : -1;
        if (stage == 2 && advanced)
            show_selection(opts);
        opts.reticle = aim;
        opts.brushRadius = stage == 3 && !uvActive ? radius : 0;
        if (stage == 3 && uvActive)
            opts.selectedFace = face;
        ImVec2 origin = ui::GetCursorScreenPos();
        view.draw(renderer, p, opts, w, h);
        auto& io = ui::GetIO();
        bool hovered = ui::IsItemHovered(), held = ui::IsItemActive();
        if (hovered && io.MouseWheel)
            view.zoom(io.MouseWheel);
        bool stroke = stage == 3 && !uvActive && !io.KeyShift;
        if (stage == 1 && hovered && ui::IsMouseClicked(0) && !p.customMesh && uses_gates(p) && !io.KeyShift) {
            auto hit = view.pick(io.MousePos.x, io.MousePos.y);
            dragIndex = fit(hit.point, p.route);
            if (hit.point < 0)
                dragIndex = -1;
            if (dragIndex >= 0) {
                point = dragIndex;
                original = p.route[point].pos;
                grabX = io.MousePos.x;
                grabY = io.MousePos.y;
            }
        }
        if (dragIndex >= 0 && held && ui::IsMouseDragging(0) && dragIndex < int(p.route.size())) {
            auto pos = original;
            if (io.KeyCtrl)
                pos.y -= std::round((io.MousePos.y - grabY) * view.distance() / (h * snap)) * snap;
            else
                for (int i = 0; i < 4; i++) {
                    auto o = view.project(pos), x = view.project(add(pos, {10, 0, 0})),
                         z = view.project(add(pos, {0, 0, 10}));
                    auto ref = view.project(original);
                    float ax = x.x - o.x, az = z.x - o.x, bx = x.y - o.y, bz = z.y - o.y;
                    float dx = io.MousePos.x - grabX + ref.x - o.x, dy = io.MousePos.y - grabY + ref.y - o.y,
                          det = ax * bz - az * bx;
                    if (!std::isfinite(det) || std::abs(det) < .0001f)
                        break;
                    pos.x += 10 * (dx * bz - dy * az) / det;
                    pos.z += 10 * (dy * ax - dx * bx) / det;
                }
            if (length(pos) < 30000 && length(sub(pos, original)) < 12000) {
                if (!draggingPoint) {
                    record("Drag road point");
                    draggingPoint = true;
                }
                pos.x = std::round(pos.x / snap) * snap;
                pos.z = std::round(pos.z / snap) * snap;
                p.route[dragIndex].pos = pos;
                regenerate(p);
                touch();
            }
        } else if (held && ui::IsMouseDragging(ImGuiMouseButton_Left) && !stroke) {
            if (io.KeyShift)
                view.pan(io.MouseDelta.x, io.MouseDelta.y);
            else
                view.orbit(io.MouseDelta.x, io.MouseDelta.y);
        }
        if (!ui::IsMouseDown(0)) {
            dragIndex = -1;
            draggingPoint = false;
        }
        bool click = hovered && ui::IsMouseReleased(0) && !ui::IsMouseDragPastThreshold(0);
        if (!aim && ((held && stroke && ui::IsMouseDown(0)) || (click && !stroke)))
            pickScene(view.pick(io.MousePos.x, io.MousePos.y), !click);
        if (aim && (key(ImGuiKey_GamepadFaceDown) || (stroke && ui::IsKeyDown(ImGuiKey_GamepadFaceDown))))
            pickScene(view.pick(origin.x + w / 2, origin.y + h / 2), false);
        if (!ui::IsMouseDown(0) && !ui::IsKeyDown(ImGuiKey_GamepadFaceDown) && !ui::IsAnyItemActive())
            gesture = false;
    }
    void middle(SDL_Renderer* renderer) {
        if (stage == 0) {
            heading(guide ? "Guided first lap" : "Choose a starting point");
            info(descriptions[preset], gold);
            if (sampleId != preset) {
                sample = starter(preset, "preview");
                sampleId = preset;
                thumbnail.frame(sample, true);
                if (preset == 6)
                    thumbnail.frame(sample.route[6].pos, 4700);
            }
            if (!sample.mesh.faces.empty()) {
                ViewOptions sampleOpts;
                sampleOpts.objects = false;
                thumbnail.draw(renderer, sample, sampleOpts, ui::GetContentRegionAvail().x,
                               std::clamp(ui::GetContentRegionAvail().y * .54f, 100.f, 280.f));
            }
            heading("Your projects");
            if (button("Refresh list", false, 0))
                list();
            if (files.empty())
                info("Save a project to find it here.");
            for (auto& path : files) {
                ui::PushID(str(path).c_str());
                if (button((fileNames.contains(path) ? fileNames.at(path) : str(path.stem())).c_str(),
                           opened == path)) {
                    auto source = path;
                    open(source);
                    ui::PopID();
                    return;
                }
                ui::PopID();
            }
            info("Saved under " + str(home));
            return;
        }
        if (stage == 3 && uvActive && !uvPicking) {
            auto space = ui::GetContentRegionAvail();
            if (space.x > 40 && space.y > 40 &&
                draw_uv(p, undo, face, vertex, message, aim, space.x, space.y, renderer)) {
                touch();
                clamp();
            }
            return;
        }
        if (button("Frame", false, 0))
            frame();
        ui::SameLine();
        if (button("Top", false, 0))
            view.top();
        ui::SameLine();
        if (button("Wire", wire, 0))
            wire = !wire;
        ui::SameLine();
        if (button("Grid", grid, 0))
            grid = !grid;
        ui::SameLine();
        if (button(wide ? "Panels" : "Focus", wide, 0))
            wide = !wide;
        if (ui::GetContentRegionAvail().x > 485) {
            ui::SameLine();
            if (button("Fit all", false, 0))
                view.frame(p);
        }
        if (guide) {
            int before = stage;
            lesson();
            if (before != stage)
                return;
        }
        auto rem = ui::GetContentRegionAvail();
        if (rem.x > 36 && rem.y > 36)
            canvas(renderer, rem.x, rem.y - 9);
    }
    void keys() {
        if (ui::GetIO().WantTextInput || ui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId))
            return;
        if (stage < 8 && (key(ImGuiKey_GamepadL3) || key(ImGuiKey_GamepadR3))) {
            focusPanel = key(ImGuiKey_GamepadL3) ? 1 : 2;
            // SetKeyboardFocusHere keeps the cursor hidden if a mouse was
            // used last. A stick click must immediately enable the A button.
            auto& nav = *ui::GetCurrentContext();
#if IMGUI_VERSION_NUM >= 19140
            ui::SetNavCursorVisible(true);
#else
            nav.NavDisableHighlight = false;
#endif
            nav.NavDisableMouseHover = true;
            aim = false;
            wide = false;
            gesture = false;
        }
        if ((key(ImGuiKey_Q) && !ui::GetIO().KeyCtrl) || key(ImGuiKey_GamepadL1))
            move(stage - 1);
        if (key(ImGuiKey_E) || key(ImGuiKey_GamepadR1))
            move(stage + 1);
        if (key(ImGuiKey_GamepadBack) || (ui::GetIO().KeyCtrl && key(ImGuiKey_Z)))
            history(false);
        if (key(ImGuiKey_H))
            dialog = 4;
        if (ui::GetIO().KeyCtrl && key(ImGuiKey_Y))
            history(true);
        if (key(ImGuiKey_GamepadStart) || (ui::GetIO().KeyCtrl && key(ImGuiKey_S)))
            save();
        if (key(ImGuiKey_GamepadFaceLeft) && stage > 0 && stage < 8)
            aim = !aim;
        if (key(ImGuiKey_GamepadFaceUp) || key(ImGuiKey_F))
            frame();
        if (key(ImGuiKey_Escape) || key(ImGuiKey_GamepadFaceRight)) {
            if (aim || wide) {
                aim = wide = false;
            } else if (stage > 0)
                move(0);
            else
                pendingClose = true;
        }
        if (camera_input() && !ui::GetIO().AppFocusLost && !draggingPoint && !gesture && !ui::IsMouseDown(0) &&
            !ui::IsMouseDown(1) && !ui::IsMouseDown(2) &&
            dkr::library_ui::navigation_connected.load(std::memory_order_relaxed) == 1) {
            const auto& sticks = dkr::library_ui::navigation_axes;
            const auto& triggers = dkr::library_ui::navigation_triggers;
            drive_camera(view, {sticks[0], sticks[1], sticks[2], sticks[3], triggers[0], triggers[1]},
                         ui::GetIO().DeltaTime);
        }
    }
    bool avail_history() const {
        return ui::GetWindowWidth() > 1130;
    }
    void draw(SDL_Renderer* renderer, bool playable) {
        pollJobs(playable);
        if (!active)
            return;
        clamp();
        keys();
        if (!active)
            return;
        auto size = ui::GetContentRegionAvail();
        float s = std::clamp(std::min(size.x / 1340.f, size.y / 840.f), .68f, 1.24f);
        ui::PushStyleVar(ImGuiStyleVar_ChildRounding, 11 * s);
        ui::PushStyleVar(ImGuiStyleVar_FrameRounding, 7 * s);
        ui::PushStyleVar(ImGuiStyleVar_FramePadding, {9 * s, 7 * s});
        ui::PushStyleVar(ImGuiStyleVar_ItemSpacing, {7 * s, 6 * s});
        ui::PushStyleVar(ImGuiStyleVar_WindowPadding, {11 * s, 10 * s});
        ui::PushStyleColor(ImGuiCol_ChildBg, ImVec4{.045f, .129f, .175f, .98f});
        ui::PushStyleColor(ImGuiCol_Border, ImVec4{.15f, .34f, .4f, 1});
        ui::PushStyleColor(ImGuiCol_Button, ImVec4{.07f, .235f, .315f, 1});
        ui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4{.08f, .42f, .48f, 1});
        ui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4{.1f, .5f, .46f, 1});
        ui::PushStyleColor(ImGuiCol_FrameBg, ImVec4{.025f, .091f, .135f, 1});
        ui::PushStyleColor(ImGuiCol_SliderGrab, ImVec4{.05f, .42f, .41f, 1});
        ui::PushStyleColor(ImGuiCol_CheckMark, mint);
        ui::BeginChild("TrackLabArea", {0, 0}, true, ImGuiWindowFlags_NavFlattened);
        ui::SetWindowFontScale(1);
        float font = std::clamp((19 * s) / ui::GetFontSize(), .48f, 1.36f);
        ui::SetWindowFontScale(font);
        if (button("< Installed mods", false, 0))
            pendingClose = true;
        ui::SameLine();
        if (logoFont) {
            auto pos = ui::GetCursorScreenPos();
            float h = ui::GetFrameHeight();
            float size = h * .97f;
            auto* draw = ui::GetWindowDrawList();
            const auto logo = "TRACK LAB";
            float w = logoFont->CalcTextSizeA(size, 10000.f, 0, logo).x;
            draw->AddText(logoFont, size, {pos.x + 1, pos.y + 2}, IM_COL32(128, 33, 16, 255), logo);
            draw->AddText(logoFont, size, {pos.x, pos.y}, IM_COL32(255, 177, 46, 255), logo);
            ui::Dummy({w + 1, h});
        } else
            ui::TextColored(gold, "TRACK LAB");
        ui::SameLine();
        ui::AlignTextToFramePadding();
        ui::TextColored(mint, ui::GetWindowWidth() > 1100 ? "Track creator" : "CREATE");
        if (ui::GetContentRegionAvail().x > 935) {
            ui::SameLine();
            ui::Text("  %.26s", p.name.c_str());
        }
        float controlW = ui::GetFontSize() * (avail_history() ? 25 : 20);
        ui::SameLine(std::max(ui::GetCursorPosX(), ui::GetWindowWidth() - controlW));
        if (button("Undo", false, 0))
            history(false);
        ui::SameLine();
        if (button("Redo", false, 0))
            history(true);
        ui::SameLine();
        if (avail_history() && button("History", false, 0))
            dialog = 4;
        if (avail_history())
            ui::SameLine();
        if (button("Help", false, 0))
            dialog = 3;
        ui::SameLine();
        if (button(tasks.saving() ? "Saving..." : dirty ? "Save *" : "Save", false, 0) && !tasks.saving())
            save();
        ui::SameLine();
        ui::PushStyleColor(ImGuiCol_Button, gold);
        ui::PushStyleColor(ImGuiCol_Text, ImVec4{.045f, .117f, .15f, 1});
        if (button("Test", false, 0))
            move(7);
        ui::PopStyleColor(2);
        ui::Separator();
        float avail = ui::GetContentRegionAvail().x, gap = ui::GetStyle().ItemSpacing.x;
        float tabWidth = std::floor((avail - 8 * gap) / 9);
        const bool useSign = signFont && avail > 900;
        if (useSign)
            ui::PushFont(signFont);
        for (int i = 0; i < 9; i++) {
            if (i)
                ui::SameLine();
            std::string text = (tabWidth > ui::GetFontSize() * 5.5f ? std::to_string(i + 1) + "  " : "") + stages[i];
            ui::PushID(100 + i);
            ui::PushStyleColor(ImGuiCol_Button,
                               i == stage ? ImVec4{.68f, .205f, .109f, 1} : ImVec4{.02f, .29f, .4f, 1});
            if (button(text.c_str(), false, tabWidth, ui::GetFrameHeight() * 1.16f))
                move(i);
            ui::PopStyleColor();
            ui::PopID();
        }
        if (useSign)
            ui::PopFont();
        float height = std::max(130.f, ui::GetContentRegionAvail().y - ui::GetTextLineHeightWithSpacing() * 2.6f);
        if (stage == 8) {
            ui::BeginChild("ShareLab", {avail, height}, true, ImGuiWindowFlags_NavFlattened);
            ui::SetWindowFontScale(1.f);
            if (guide) {
                info("Step 9 of 9. Review the package and credits. Sending it is optional.", gold);
                if (button("Finish guide", false, 0)) {
                    guide = false;
                    p.lesson = 9;
                    dirty = true;
                    lastChange = ui::GetTime();
                    message = "Guide complete. Keep building or submit a private draft.";
                }
            }
            if (button(tasks.building() ? "Building..." : "Build ZIP", false, 0))
                build();
            ui::SameLine();
            info(zip.empty() ? "Build before submitting. Your project stays private." : str(zip.filename()), mint);
            if (stage == 8)
                draw_library(p, zip, [&](const fs::path& file) {
                    if (playable && safeSwitch())
                        request = {file, -1};
                    else
                        message = "Select a ROM and finish pending jobs before testing.";
                });
            ui::EndChild();
        } else {
            bool panels = !wide;
            auto l = std::floor(avail * .20f), r = std::floor(avail * .238f);
            auto child = [&](const char* id, float width) {
                ui::BeginChild(id, {width, height}, true, ImGuiWindowFlags_NavFlattened);
                ui::SetWindowFontScale(1.f);
                if (lastStage != stage)
                    ui::SetScrollY(0);
            };
            if (panels) {
                child("Tools", l);
                if (focusPanel == 1) {
                    ui::SetWindowFocus();
                    ui::SetKeyboardFocusHere();
                }
                left();
                ui::EndChild();
                ui::SameLine();
            }
            clamp();
            child("Canvas", panels ? avail - l - r - 2 * gap : avail);
            middle(renderer);
            ui::EndChild();
            clamp();
            if (panels) {
                ui::SameLine();
                child("Details", r);
                if (focusPanel == 2) {
                    ui::SetWindowFocus();
                    if ((stage != 3 || uvActive) && !(stage == 6 && fixes.candidate))
                        ui::SetKeyboardFocusHere();
                }
                right(playable);
                ui::EndChild();
            }
        }
        focusPanel = 0;
        lastStage = stage;
        if (dirty && !saveFailed && !gesture && !ui::IsAnyItemActive() && ui::GetTime() - lastChange > 2)
            save(true);
        if (!message.empty()) {
            ui::TextColored(gold, "%s", message.c_str());
            if (dkr::runtime::ui::tooltip_target())
                dkr::runtime::ui::show_tooltip(message);
        }
        ui::TextColored(
            mint, "%s",
            (aim && stage == 3 && uvActive && !uvPicking)
                ? "UV    D-pad Move    A Select    B Panels    View Undo    Menu Save"
            : (aim && stage == 3 && modeTile) ? "TILE   D-pad Move    A Draw / sample    B Panels"
            : aim ? "VIEW   A Pick / apply    B Panels    LS Pan    RS Orbit    LT RT Zoom    Y Frame"
            : camera_input()
                ? "LS Pan   RS Orbit   LT RT Zoom   X Cursor   A Choose   Y Frame   LB RB Stage   B Back"
                : "A Choose   B Back   X View   Y Frame   LB RB Stage   L3 Tools   R3 Inspector   View Undo   Menu Save");
        modal();
        ui::EndChild();
        ui::PopStyleColor(8);
        ui::PopStyleVar(5);
        if (pendingClose) {
            pendingClose = false;
            if (safeSwitch([this] { active = false; }))
                active = false;
        }
    }
};
std::unique_ptr<Editor> studio;
} // namespace
bool editing() {
    return studio && studio->active;
}
bool canvas_input() {
    return editing() && studio->aim && !studio->dialog;
}
bool camera_input() {
    return editing() &&
           camera_stage(studio->stage, studio->dialog != 0, studio->modeTile, studio->uvActive, studio->uvPicking);
}
bool owns_editor(const std::string& account, std::uint64_t session) {
    return editing() && account == studio->account && session == studio->session;
}
void enter(const fs::path& data, const std::string& account, std::uint64_t session, bool tutorial) {
    if (account.empty())
        return;
    if (!studio || studio->account != account || studio->session != session) {
        studio = std::make_unique<Editor>();
        auto& e = *studio;
        e.account = account;
        e.session = session;
        e.data = data;
        std::string safe;
        constexpr const char* digits = "0123456789abcdef";
        for (unsigned char c : account) {
            safe += digits[c >> 4];
            safe += digits[c & 15];
        }
        e.home = data / "track-lab" / safe;
        e.p = starter(0, "lab-" + stamp());
        e.list();
        e.view.frame(e.p);
        e.opened = e.home / (e.p.id + ".tracklab");
    }
    studio->active = true;
    studio->request = {};
    studio->lastChange = ui::GetTime();
    studio->dialog = 0;
    if (tutorial)
        studio->create(0);
    else
        studio->move(0);
}
void leave() {
    clear_library_state();
    clear_modelling();
    clear_uv();
    if (!studio)
        return;
    if (studio->dirty)
        studio->save(true);
    studio->afterSave = {};
    studio->driveOnReady = false;
    studio->active = false;
    studio->request = {};
    studio->aim = false;
    studio->gesture = false;
}
void interrupt() {
    if (!studio)
        return;
    if (studio->draggingPoint)
        studio->history(false);
    studio->aim = false;
    studio->gesture = false;
    studio->dragIndex = -1;
    studio->draggingPoint = false;
}
void release_renderer() {
    clear_uv();
    if (studio) {
        studio->view.release();
        studio->thumbnail.release();
    }
}
DriveRequest draw_editor(SDL_Renderer* renderer, bool playable, ImFont* display, ImFont* logo) {
    signFont = display;
    logoFont = logo;
    if (!editing())
        return {};
    auto& e = *studio;
    try {
        e.draw(renderer, playable);
    } catch (const std::filesystem::filesystem_error& ex) {
        e.message = ex.what();
    }
    return std::exchange(e.request, DriveRequest{});
}
void report_test(const fs::path& file, bool started, const std::string& reason) {
    if (!studio)
        return;
    if (studio->stage == 8)
        library_test_returned(file, started);
    else
        studio->didDrive = started;
    studio->message =
        reason.empty() ? (started ? "Test completed. Your project is still here." : "Test did not start.") : reason;
}
} // namespace dkr::track_lab
