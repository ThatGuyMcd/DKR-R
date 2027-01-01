#include "../src/game/platform/mobile_graphics_preset.hpp"
#include <iostream>

int main() {
    using namespace ultramodern::renderer;
    namespace display = dkr::display;
    GraphicsConfig accurate{};
    accurate.ar_option = AspectRatio::Expand;
    accurate.hr_option = HUDRatioMode::Original;
    accurate.api_option = GraphicsApi::Vulkan;
    accurate.rr_option = RefreshRate::Manual;
    accurate.rr_manual_value = 30;
    accurate.res_option = Resolution::Auto;
    accurate.hpfb_option = HighPrecisionFramebuffer::Auto;
    accurate.ds_option = 4;
    accurate.msaa_option = Antialiasing::MSAA8X;
    dkr::runtime::mobile_graphics::apply_accurate_budget(accurate);
    if (accurate.res_option != Resolution::Original2x || accurate.ds_option != 1 ||
        accurate.hpfb_option != HighPrecisionFramebuffer::Off || accurate.msaa_option != Antialiasing::None ||
        accurate.rr_manual_value != 30 || accurate.rr_option != RefreshRate::Manual ||
        accurate.ar_option != AspectRatio::Expand || accurate.hr_option != HUDRatioMode::Original ||
        accurate.api_option != GraphicsApi::Vulkan)
        return 5;
    for (const auto precision :
         {HighPrecisionFramebuffer::Auto, HighPrecisionFramebuffer::On, HighPrecisionFramebuffer::Off}) {
        for (const auto aspect : {AspectRatio::Original, AspectRatio::Expand}) {
            GraphicsConfig config{};
            config.res_option = Resolution::Auto;
            config.msaa_option = Antialiasing::MSAA8X;
            config.ds_option = 4;
            config.rr_option = RefreshRate::Display;
            config.rr_manual_value = 120;
            config.hpfb_option = precision;
            config.ar_option = aspect;
            config.hr_option = HUDRatioMode::Original;
            config.api_option = GraphicsApi::Vulkan;
            config.wm_option = WindowMode::Fullscreen;
            for (int repeat = 0; repeat != 2; ++repeat) {
                dkr::runtime::mobile_graphics::apply_60_fps_preset(config);
                if (config.res_option != Resolution::Original2x || config.msaa_option != Antialiasing::None ||
                    config.ds_option != 1 || config.rr_option != RefreshRate::Manual || config.rr_manual_value != 60)
                    return 1;
                if (config.hpfb_option != precision || config.ar_option != aspect ||
                    config.hr_option != HUDRatioMode::Original || config.api_option != GraphicsApi::Vulkan ||
                    config.wm_option != WindowMode::Fullscreen)
                    return 2;
            }
        }
    }
    for (auto preset : {dkr::runtime::mobile_graphics::Preset::Battery, dkr::runtime::mobile_graphics::Preset::Balanced,
                        dkr::runtime::mobile_graphics::Preset::Quality}) {
        GraphicsConfig config{};
        config.ar_option = AspectRatio::Expand;
        config.hr_option = HUDRatioMode::Original;
        config.api_option = GraphicsApi::Vulkan;
        display::Settings screen{display::Aspect::Window, -1, 4};
        dkr::runtime::mobile_graphics::apply_preset(config, screen, preset);
        if (config.ar_option != AspectRatio::Expand || config.hr_option != HUDRatioMode::Original ||
            config.api_option != GraphicsApi::Vulkan || config.ds_option != 1 ||
            config.msaa_option != Antialiasing::None)
            return 3;
        const bool quality = preset == dkr::runtime::mobile_graphics::Preset::Quality;
        if (screen.height != (quality ? 0 : 480) || screen.legacy_downsample != 1)
            return 11;
        if (quality) {
            for (const auto size : {display::Size{1280, 800}, display::Size{1196, 800}, display::Size{1600, 1000},
                                    display::Size{1920, 1080}, display::Size{2400, 1080}}) {
                const auto resolved = display::resolve(screen, size.width, size.height);
                if (resolved.render != size || resolved.integer)
                    return 12;
            }
        }
        if (config.res_option != (quality ? Resolution::Auto : Resolution::Original2x) ||
            config.hpfb_option != (quality ? HighPrecisionFramebuffer::On : HighPrecisionFramebuffer::Off) ||
            config.rr_manual_value != (preset == dkr::runtime::mobile_graphics::Preset::Battery ? 30 : 60))
            return 4;
    }
    for (auto preset :
         {dkr::runtime::mobile_graphics::Preset::LowLoad30, dkr::runtime::mobile_graphics::Preset::LowLoad60}) {
        GraphicsConfig config{};
        config.ar_option = AspectRatio::Expand;
        config.hr_option = HUDRatioMode::Original;
        display::Settings screen{display::Aspect::Window, 1080, 4};
        dkr::runtime::mobile_graphics::apply_preset(config, screen, preset);
        if (screen.height != 240 || screen.legacy_downsample != 1)
            return 13;
        if (config.res_option != Resolution::Original || config.ds_option != 1 ||
            config.msaa_option != Antialiasing::None || config.hpfb_option != HighPrecisionFramebuffer::Off ||
            config.ar_option != AspectRatio::Expand || config.hr_option != HUDRatioMode::Original ||
            config.rr_manual_value != (preset == dkr::runtime::mobile_graphics::Preset::LowLoad30 ? 30 : 60))
            return 5;
    }
    {
        using dkr::runtime::mobile_graphics::matching_preset;
        using dkr::runtime::mobile_graphics::Preset;
        using dkr::runtime::mobile_graphics::preset_anisotropy;
        for (auto preset : {Preset::Battery, Preset::Balanced, Preset::Quality, Preset::LowLoad30, Preset::LowLoad60}) {
            const bool low_load = preset == Preset::LowLoad30 || preset == Preset::LowLoad60;
            GraphicsConfig config{};
            config.res_option = Resolution::Auto;
            config.msaa_option = Antialiasing::MSAA8X;
            const display::Stereo stereo{display::StereoMode::SideBySide, 6, 512};
            display::Settings screen{display::Aspect::Wide, 2160, 2, stereo};
            dkr::runtime::mobile_graphics::apply_preset(config, screen, preset);
            if (screen.aspect != display::Aspect::Wide || screen.stereo != stereo)
                return 14;
            const int anisotropy = preset_anisotropy(preset);
            if (matching_preset(config, screen, anisotropy, true) != preset)
                return 6;
            if (matching_preset(config, screen, anisotropy, false) != (low_load ? std::nullopt : std::optional{preset}))
                return 7;
            if (matching_preset(config, screen, anisotropy == 16 ? 4 : 16, true))
                return 8;
            auto tuned = config;
            tuned.msaa_option = Antialiasing::MSAA4X;
            if (matching_preset(tuned, screen, anisotropy, true))
                return 9;
            tuned = config;
            tuned.rr_manual_value = 120;
            if (matching_preset(tuned, screen, anisotropy, true))
                return 10;
            screen.legacy_downsample = 2;
            if (matching_preset(config, screen, anisotropy, true))
                return 15;
            screen.legacy_downsample = 1;
            for (const int height : {-1, 800, 2160}) {
                screen.height = height;
                if (matching_preset(config, screen, anisotropy, true) || screen.height != height)
                    return 16;
            }
        }
    }
    std::cout << "PASS: explicit performance budgets and HUD/API/aspect preservation\n";
}
