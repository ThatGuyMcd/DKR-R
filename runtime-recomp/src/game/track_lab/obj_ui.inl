// Part of Editor. Preview uses a detached document until the user chooses Import.
Viewport objView;
std::optional<obj_scene::Scene> pendingScene;
std::string objError;
bool objZUp{}, objAuto{true};
float objScale{100};

void inspectObj(const fs::path& path) {
    pendingScene.reset();
    objError.clear();
    try {
        pendingScene.emplace(
            obj_scene::load(path, "lab-" + stamp(), objAuto ? 0.f : objScale, objZUp, obj_scene::Painter{}));
        objView.frame(pendingScene->project, true);
    } catch (const std::exception& e) {
        objError = e.what();
    }
    dialog = 11;
}

bool reviewObj(SDL_Renderer* renderer) {
    if (!objError.empty()) {
        heading("Check scene files");
        info(objError, red);
        info("Your current project has not changed. Keep the OBJ, MTL and all texture folders together.");
        if (button("Choose another scene"))
            browse(6);
        return false;
    }
    if (!pendingScene)
        return true;
    auto& scene = *pendingScene;
    heading("Review OBJ scene");
    info(scene.project.name, mint);
    ui::TextWrapped("%zu triangles   /   %zu object or group tags   /   %zu materials   /   %zu HD tiles",
                    scene.project.mesh.faces.size(), scene.groups, scene.names.size(), scene.images);
    ViewOptions options;
    options.objects = false;
    objView.draw(renderer, scene.project, options, ui::GetContentRegionAvail().x, ui::GetFontSize() * 11);
    if (ui::IsItemHovered() && ui::IsMouseDragging(0))
        objView.orbit(ui::GetIO().MouseDelta.x, ui::GetIO().MouseDelta.y);
    info("Drag to orbit. The preview uses game tiles. HD artwork is saved alongside the new project.");
    if (scene.unsupported)
        info(std::to_string(scene.unsupported) +
                 " extra material maps or options cannot be rendered. Only colour and opacity are baked.",
             gold);
    info(scene.route ? "Racing line from OBJ. Verify your gates in AI."
                     : "Provisional racing line. Position the gates in AI before racing.",
         gold);
    if (action("Import as a new project")) {
        if (tasks.saving() || pendingWrite || dirty) {
            objError = "Finish saving your current project and try again.";
            return false;
        }
        try {
            obj_scene::store_art(scene, home);
            load(std::move(scene.project), "Imported scene. Use AI to adjust gates and Objects to place starts.", true);
            guide = false;
            save(true);
            move(2);
            pendingScene.reset();
            return true;
        } catch (const std::exception& e) {
            objError = e.what();
            return false;
        }
    }
    if (ui::CollapsingHeader("Material list"))
        for (size_t i = 0; i < scene.names.size(); ++i)
            ui::TextWrapped("%zu. %s   /   %s", i + 1, scene.names[i].c_str(),
                            scene.png[i].empty() ? "Colour" : "Texture");
    return false;
}
std::future<fs::path> scenePicker;
bool discardPicker{};
void chooseScene() {
    heading("Import OBJ scene");
    info("Choose one .obj file or a ZIP containing one OBJ.", mint);
    info("Keep the MTL file and texture folders beside the model. Track Lab reads them automatically.");
    ui::Separator();
    ui::Checkbox("Fit to track size", &objAuto);
    if (!objAuto) {
        ui::SetNextItemWidth(-1);
        ui::DragFloat("##sceneScale", &objScale, .1f, .001f, 10000.f, "%.3f game units per OBJ unit",
                      ImGuiSliderFlags_AlwaysClamp);
    }
    ui::Checkbox("Z is up (for Z-up exports)", &objZUp);
    ui::Separator();
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    if (scenePicker.valid()) {
        if (scenePicker.wait_for(std::chrono::seconds(0)) != std::future_status::ready) {
            info("Choose a file in the system window, or cancel there to return.", gold);
            return;
        }
        try {
            auto path = scenePicker.get();
            if (!discardPicker && !path.empty()) {
                inspectObj(path);
                return;
            }
        } catch (const std::exception&) {
            objError = "System picker unavailable. Use the Track Lab browser below.";
        }
    }
#ifdef _WIN32
    if (action("Choose file in Windows Explorer")) {
#else
    if (action("Choose file with system picker")) {
#endif
        objError.clear();
        discardPicker = false;
        try {
            scenePicker = std::async(std::launch::async, []() -> fs::path {
                nfdu8char_t* result = nullptr;
                const nfdu8filteritem_t filters[] = {{"OBJ scene or ZIP", "obj,zip"}};
                auto status = dkr::file_picker::open(&result, filters, 1, nullptr);
                std::unique_ptr<nfdu8char_t, decltype(&dkr::file_picker::release)> ptr(result,
                                                                                       dkr::file_picker::release);
                if (status == NFD_ERROR)
                    throw std::runtime_error("Picker unavailable");
                return status == NFD_OKAY && result ? fs::u8path(result) : fs::path{};
            });
        } catch (const std::exception&) {
            objError = "System picker unavailable. Use the Track Lab browser below.";
        }
        return;
    }
#endif
    if (!objError.empty())
        info(objError, gold);
    if (button("Browse in Track Lab")) {
        try {
            folder(home);
            dialog = 1;
        } catch (const std::exception&) {
            objError = "Cannot read the projects folder.";
        }
    }
    info("Next you can orbit the preview and check materials before creating a new project.");
    if (button("How to import a scene"))
        dialog = 10;
}
void sceneHelp() {
    heading("How to import a scene");
    info(
        "1. Export one Wavefront OBJ containing all your objects. Include UVs, faces and materials. Apply your transforms first.");
    info(
        "2. Put the MTL beside the OBJ. Use relative paths to the images, for example Textures/grass.png. You can also ZIP the folder with one OBJ.");
    info(
        "3. Choose Import OBJ scene and select the OBJ or ZIP. Review the model and materials, then import a new project.");
    info(
        "4. Set driving surfaces in Mesh. Adjust the provisional gates in AI and add starts in Objects. An optional closed OBJ line can supply the racing line.");
    info(
        "All objects become one editable mesh. Diffuse and opacity maps use PNG, JPEG, BMP or TGA. Normals are recalculated. Shader effects are not imported.");
    info(
        "Limits: 24,576 triangles, 255 material / surface pairs, 4096 px per image. The game uses 32 px tiles plus separate HD artwork. Keep the project art folder.",
        gold);
}
