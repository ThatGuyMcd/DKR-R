#pragma once
#include <cstdint>
#include <filesystem>
#include <string>
struct SDL_Renderer;
struct ImFont;

namespace dkr::track_lab {
// The launcher owns authorisation, the account lifetime and the game handoff.
bool editing();
bool canvas_input();
bool camera_input();
bool owns_editor(const std::string& account, std::uint64_t session);
void enter(const std::filesystem::path& data, const std::string& account, std::uint64_t session, bool tutorial);
void browse_included_course();
void leave();
void interrupt();
void release_renderer();
struct DriveRequest {
    std::filesystem::path file;
    int vehicle{-1}; // -1 uses the unmodified package, including every review drive.
    bool included{};
};
DriveRequest draw_editor(SDL_Renderer* renderer, bool playable, ImFont* display = nullptr, ImFont* logo = nullptr,
                         const std::filesystem::path& selectedRom = {});
void report_test(const std::filesystem::path& file, bool started, const std::string& reason);
} // namespace dkr::track_lab
