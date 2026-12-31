#pragma once
#include "project.hpp"
#include "../mods/legacy_asset_bank.hpp"
#include "../mods/legacy_mod_dependencies.hpp"
#include <array>
#include <cmath>

namespace dkr::track_lab {
// Camera-facing in local +Z. Billboards are single quads: draw the reverse
// side through the surface override instead of duplicating coplanar faces.
inline Mesh billboard_mesh(float width, float height) {
    auto valid = [](float n) { return std::isfinite(n) && n >= 1 && n <= 30000; };
    if (!valid(width) || !valid(height))
        return {};
    const float x = width * .5f;
    Mesh m;
    m.vertices = {{{-x, 0, 0}, 0, 1}, {{x, 0, 0}, 1, 1}, {{x, height, 0}, 1, 0}, {{-x, height, 0}, 0, 0}};
    m.faces = {{0, 1, 2}, {0, 2, 3}};
    for (auto& face : m.faces)
        set_face_sides(face, TextureSides::Both);
    return m;
}

// Logical IDs use the US v77 order from modding/schema/visual-targets.json.
// Labels only. Sprite imagery stays entirely in the local preview cache.
namespace sprite_catalog {
inline constexpr std::array<const char*, 193> names{
    // 0-9
    "Minimap fossilcanyon",
    "Minimap ancientlake",
    "Minimap piratelagoon",
    "Minimap whalebay",
    "Minimap snowballvalley",
    "Minimap hottopvolcano",
    "Minimap crescentisland",
    "Minimap unused",
    "Minimap everfrostpeak",
    "Minimap unused2",
    // 10-19
    "Minimap walruscove",
    "Minimap unused3",
    "Minimap bouldercanyon",
    "Minimap smokeycastle",
    "Minimap centralarea",
    "Minimap firemountain",
    "Minimap spaceportalpha",
    "Minimap spacedustalley",
    "Minimap treasurecaves",
    "Minimap greenwoodvillage",
    // 20-29
    "Minimap darkmooncaverns",
    "Minimap starcity",
    "Minimap windmillplains",
    "Minimap frostyvillage",
    "Minimap darkwaterbeach",
    "Minimap junglefalls",
    "Minimap iciclepyramid",
    "Minimap hauntedwoods",
    "Minimap bluey",
    "Minimap bubbler",
    // 30-39
    "Minimap smokey",
    "Minimap trickytops",
    "Minimap wizpig1",
    "Minimap wizpig2",
    "Weather raindrop",
    "Weather snowflake",
    "Objects lensflare1",
    "Objects lensflare2",
    "Objects lensflare3",
    "Unknown brownegg",
    // 40-49
    "Particles smoke",
    "Particles smoke2",
    "Particles bubblessmall",
    "Particles smoke3",
    "Objects bubbleweapon",
    "Objects sparkle",
    "Objects bombexplosionblue",
    "Objects bombexplosionyellow",
    "Objects bombexplosionred",
    "Objects bombexplosiongreen",
    // 50-59
    "Objects bombexplosioncyan",
    "Objects bombexplosionwhite",
    "Objects bombexplosionorange",
    "Objects bombexplosionpurple",
    "Objects rainbow",
    "Objects egg",
    "Objects bomb",
    "Objects oilslick",
    "Objects eyesindark",
    "HUD timercolon",
    // 60-69
    "HUD reticalhoming",
    "Objects debugredsphere",
    "HUD finish",
    "HUD getready",
    "HUD go",
    "HUD lap",
    "HUD forwardslash",
    "HUD time",
    "HUD placenumbers",
    "HUD timernumbers",
    // 70-79
    "HUD timercolorsmall",
    "HUD timernumberssmall",
    "HUD gosmall",
    "HUD lapsmall",
    "HUD getready2",
    "HUD finalsmall",
    "HUD finishsmall",
    "HUD lap2small",
    "HUD waysmall",
    "HUD wrongsmall",
    // 80-89
    "Objects positionarrow",
    "HUD goldenballoonicon",
    "HUD silverballoonicon",
    "Objects levelname",
    "Minimap npc",
    "Minimap player",
    "HUD weaponicons",
    "HUD weaponiconnumbers",
    "Unused betacharactericon",
    "HUD finallapflag",
    // 90-99
    "HUD final",
    "HUD laplarge",
    "HUD lap22",
    "HUD way",
    "HUD wrong",
    "Unused proamlogo",
    "HUD speedometerarrow",
    "HUD firstplaceone",
    "HUD firstplacest",
    "Objects balloonstring",
    // 100-109
    "Unknown fireballunknown",
    "Objects fireball",
    "Objects wizghost",
    "Unknown unknownlight",
    "Unknown smallstar",
    "Objects buoy",
    "Objects smartietree",
    "Objects beachtree",
    "Objects blueberrybush",
    "Objects rubbersnowtree",
    // 110-119
    "Objects skinnysnowtree",
    "Objects xmastree",
    "Objects alpinesnowtree",
    "Objects rubbertree",
    "Objects palmtreetop",
    "Objects palmplant",
    "Objects palmtreetopchea",
    "Objects firtree",
    "Objects spacetree",
    "Objects lamppost",
    // 120-129
    "Flowers whitebuttercup",
    "Flowers yellowbellflower",
    "Flowers yellowbuttercup",
    "Flowers bluebuttercup",
    "Flowers waterlily",
    "Objects reednoleaf",
    "Objects reedleaves",
    "Objects readoneleaf",
    "Objects snowmantophat",
    "Objects bell",
    // 130-139
    "Objects snowman",
    "Unused torchwitheyes",
    "Objects debugorbred",
    "Objects debugorbyellow",
    "Unused betaancientlakesign",
    "Objects debugfogchanger",
    "Objects debuganimcar",
    "Objects debugskycontrol",
    "Objects debugcameracontrol",
    "Unused debugunknownexit",
    // 140-149
    "Unused debugunknowntrafficlight",
    "Objects debuganimator",
    "Objects debugaudio",
    "Objects debugaudioline",
    "Objects debugaudioseqline",
    "Objects debugaudioseq",
    "Objects debugaudioreverb",
    "Objects balloonboost",
    "Objects balloonmissle",
    "Objects balloontrap",
    // 150-159
    "Objects balloonshield",
    "Objects balloonmagnet",
    "Unused balloonmisslegift",
    "Unused balloonboostgift",
    "Objects balloongold",
    "Objects balloonsilver",
    "Objects banana",
    "Objects silvercoin",
    "Objects checkpointflag",
    "Unused rarewarecoin",
    // 160-169
    "Unused silvercoinvertical",
    "HUD bananaicon",
    "Particles sparkle",
    "Objects debugeggcreator",
    "Unused bonusgem",
    "HUD indicatoriconcaution",
    "HUD indicatoricondown",
    "HUD indicatoriconuturn",
    "HUD indicatoriconturn",
    "HUD indicatoriconslightturn",
    // 170-179
    "Objects smokeobject",
    "Objects smokecloud",
    "Objects smokegrass",
    "Objects mist",
    "Objects flamingtorch",
    "Unused splash",
    "Unused weaponballoonpop",
    "Objects lavaspurt",
    "Unknown unknownsmallpop",
    "Vehicle parts tyre0",
    // 180-189
    "Vehicle parts tyre1",
    "Vehicle parts tyre2",
    "Vehicle parts tyre3",
    "Vehicle parts fan0",
    "Vehicle parts fan1",
    "Vehicle parts propeller0",
    "Vehicle parts propeller1",
    "Unused rareletters",
    "Objects boltglow",
    "Menu icontrophy",
    // 190-192
    "Menu iconkey",
    "Menu iconwizpigamulet",
    "Menu iconttamulet",
};
} // namespace sprite_catalog
inline const auto& sprite_names() {
    return sprite_catalog::names;
}
namespace sprite_catalog {
inline bool newer(const mods::AssetBank& bank) {
    if ((bank.revision() != "us.v77" && bank.revision() != "us.v80") || bank.record_count(12) != sprite_names().size())
        throw mods::Error("Select a verified US v77 or US v80 ROM to browse sprites.");
    return bank.revision() == "us.v80";
}
inline constexpr auto v80 = [] {
    std::array<unsigned, 193> ids{};
    for (unsigned i = 0; i < ids.size(); ++i)
        ids[i] = i;
    ids[132] = 138;
    ids[133] = 139;
    ids[135] = 140;
    ids[138] = 132;
    ids[139] = 133;
    ids[140] = 145;
    ids[145] = 135;
    ids[191] = 192;
    ids[192] = 191;
    return ids;
}();
} // namespace sprite_catalog

inline unsigned sprite_record(const mods::AssetBank& bank, unsigned logical) {
    if (logical >= sprite_names().size())
        throw mods::Error("Choose a sprite from the local catalogue.");
    return sprite_catalog::newer(bank) ? sprite_catalog::v80[logical] : logical;
}

// Use this overload for browsing raw record IDs. Nine labels move between revisions.
inline const auto& sprite_names(const mods::AssetBank& bank) {
    static constexpr auto names80 = [] {
        auto names = sprite_catalog::names;
        for (unsigned i = 0; i < names.size(); ++i)
            names[sprite_catalog::v80[i]] = sprite_catalog::names[i];
        return names;
    }();
    return sprite_catalog::newer(bank) ? names80 : sprite_names();
}

// Accept a physical record ID from sprite_names(bank), or map the project's
// stable ID with sprite_record first. Only return a checked local texture ID.
inline unsigned sprite_texture(const mods::AssetBank& bank, unsigned sprite) {
    if (sprite >= sprite_names(bank).size())
        throw mods::Error("Choose a sprite from the local catalogue.");
    auto data = bank.record(12, sprite);
    auto frames = mods::inspect_sprite_textures(data);
    if (frames.empty() || !data[13] || frames.back() >= bank.record_count(4))
        throw mods::Error("This sprite has no usable first frame in this ROM.");
    mods::validate_texture_record(bank.record(4, frames.front()));
    return frames.front();
}
} // namespace dkr::track_lab
