#pragma once

#include "project.hpp"
#include "prop_rom_tile.hpp"
#include <map>
#include <tuple>
#include "../mods/legacy_asset_bank.hpp"
#include "../mods/legacy_mod_dependencies.hpp"

namespace dkr::track_lab {
struct RomEntry {
    std::string name;
    unsigned index{};
};
struct RomShelf {
    std::string revision;
    std::vector<RomEntry> rows;
    std::shared_ptr<const mods::AssetBank> bank;
};

inline RomShelf read_shelf(const std::filesystem::path& file) {
    // Labels only, in section 29 order. Both reviewed revisions have identical
    // model bindings in modding/schema/visual-targets.json. The ROM itself must
    // pass the stock bank's full-image verification before we expose any names.
    static constexpr const char* labels[] = {
        // 0-9
        "Dome",
        "Dome1",
        "Dome2",
        "Dome3",
        "Dome4",
        "Dome5",
        "Dome6",
        "Dome7",
        "Dome8",
        "Dome9",
        // 10-19
        "Dome10",
        "Dome11",
        "Dome12",
        "Dome13",
        "Dome14",
        "Dome15",
        "Dome16",
        "Dome17",
        "Firstplace",
        "Diddycar 0",
        // 20-29
        "Diddycar 1",
        "Diddycar 2",
        "Diddycar 3",
        "Diddycar 4",
        "Diddycar 5",
        "Swcar 0",
        "Swcar 1",
        "Swcar 2",
        "Swcar 3",
        "Swcar 4",
        // 30-39
        "Swcar 5",
        "Badgercar 0",
        "Badgercar 1",
        "Badgercar 2",
        "Badgercar 3",
        "Badgercar 4",
        "Badgercar 5",
        "Tortcar 0",
        "Tortcar 1",
        "Tortcar 2",
        // 40-49
        "Tortcar 3",
        "Tortcar 4",
        "Tortcar 5",
        "Kremcar 0",
        "Kremcar 1",
        "Kremcar 2",
        "Kremcar 3",
        "Kremcar 4",
        "Kremcar 5",
        "Tigercar 0",
        // 50-59
        "Tigercar 1",
        "Tigercar 2",
        "Tigercar 3",
        "Tigercar 4",
        "Tigercar 5",
        "Conkacar 0",
        "Conkacar 1",
        "Conkacar 2",
        "Conkacar 3",
        "Conkacar 4",
        // 60-69
        "Conkacar 5",
        "Banjocar 0",
        "Banjocar 1",
        "Banjocar 2",
        "Banjocar 3",
        "Banjocar 4",
        "Banjocar 5",
        "Chickencar 0",
        "Chickencar 1",
        "Chickencar 2",
        // 70-79
        "Chickencar 3",
        "Chickencar 4",
        "Chickencar 5",
        "Mousecar 0",
        "Mousecar 1",
        "Mousecar 2",
        "Mousecar 3",
        "Mousecar 4",
        "Mousecar 5",
        "Ticktockhover 0",
        // 80-89
        "Ticktockhover 1",
        "Ticktockhover 2",
        "Ticktockhover 3",
        "Ticktockhover 4",
        "Ticktockhover 5",
        "Kremlinhover 0",
        "Kremlinhover 1",
        "Kremlinhover 2",
        "Kremlinhover 3",
        "Kremlinhover 4",
        // 90-99
        "Kremlinhover 5",
        "Badgerhover 0",
        "Badgerhover 1",
        "Badgerhover 2",
        "Badgerhover 3",
        "Badgerhover 4",
        "Badgerhover 5",
        "Conkahover 0",
        "Conkahover 1",
        "Conkahover 2",
        // 100-109
        "Conkahover 3",
        "Conkahover 4",
        "Conkahover 5",
        "Torthover 0",
        "Torthover 1",
        "Torthover 2",
        "Torthover 3",
        "Torthover 4",
        "Torthover 5",
        "Banjohover 0",
        // 110-119
        "Banjohover 1",
        "Banjohover 2",
        "Banjohover 3",
        "Banjohover 4",
        "Banjohover 5",
        "Tigerhover 0",
        "Tigerhover 1",
        "Tigerhover 2",
        "Tigerhover 3",
        "Tigerhover 4",
        // 120-129
        "Tigerhover 5",
        "Chickenhover 0",
        "Chickenhover 1",
        "Chickenhover 2",
        "Chickenhover 3",
        "Chickenhover 4",
        "Chickenhover 5",
        "Mousehover 0",
        "Mousehover 1",
        "Mousehover 2",
        // 130-139
        "Mousehover 3",
        "Mousehover 4",
        "Mousehover 5",
        "Diddyhover 0",
        "Diddyhover 1",
        "Diddyhover 2",
        "Diddyhover 3",
        "Diddyhover 4",
        "Diddyhover 5",
        "Diddyplane 0",
        // 140-149
        "Diddyplane 1",
        "Diddyplane 2",
        "Diddyplane 3",
        "Diddyplane 4",
        "Diddyplane 5",
        "Tigeranimplane",
        "Ticktockplane 0",
        "Ticktockplane 1",
        "Ticktockplane 2",
        "Ticktockplane 3",
        // 150-159
        "Ticktockplane 4",
        "Ticktockplane 5",
        "Kremplane 0",
        "Kremplane 1",
        "Kremplane 2",
        "Kremplane 3",
        "Kremplane 4",
        "Kremplane 5",
        "Badgerplane 0",
        "Badgerplane 1",
        // 160-169
        "Badgerplane 2",
        "Badgerplane 3",
        "Badgerplane 4",
        "Badgerplane 5",
        "Tortplane 0",
        "Tortplane 1",
        "Tortplane 2",
        "Tortplane 3",
        "Tortplane 4",
        "Tortplane 5",
        // 170-179
        "Conka 0",
        "Conka 1",
        "Conka 2",
        "Conka 3",
        "Conka 4",
        "Conka 5",
        "Tigplane 0",
        "Tigplane 1",
        "Tigplane 2",
        "Tigplane 3",
        // 180-189
        "Tigplane 4",
        "Tigplane 5",
        "Banjoplane 0",
        "Banjoplane 1",
        "Banjoplane 2",
        "Banjoplane 3",
        "Banjoplane 4",
        "Banjoplane 5",
        "Chickenplane 0",
        "Chickenplane 1",
        // 190-199
        "Chickenplane 2",
        "Chickenplane 3",
        "Chickenplane 4",
        "Chickenplane 5",
        "Mouseplane 0",
        "Mouseplane 1",
        "Mouseplane 2",
        "Mouseplane 3",
        "Mouseplane 4",
        "Mouseplane 5",
        // 200-209
        "Emptyplane",
        "Emptycar",
        "Emptyhover",
        "Magiccarpet",
        "Polygoldbaloon 0",
        "Polygoldbaloon 1",
        "Stopwatchman",
        "Stopwatchselect",
        "Parkwarden",
        "Animgenie2",
        // 210-219
        "Geniehead",
        "Pigboss",
        "Pigboss2",
        "Wizpig",
        "Pigrocketeer",
        "Wizpigrocket",
        "Rocketbit1",
        "Rocketbit2",
        "Pigboulder",
        "Pigboulder2",
        // 220-229
        "Pigboulder3",
        "Pigboulder4",
        "Pigboulder5",
        "Bigplanet",
        "Wizpigship",
        "Trickytops",
        "Trickyanim",
        "Trickyanim2",
        "Trickyanim3",
        "Dragonboss",
        // 230-239
        "Dragonanim",
        "Terryboss",
        "Walrus",
        "Walrus Anim",
        "Octopus",
        "Stopwatchicon",
        "Stopwatchhand",
        "Snowball",
        "Snowball2",
        "Dinosaur1",
        // 240-249
        "Dinosaur2",
        "Dinosaur3",
        "Seamonster",
        "Woodblock",
        "Whale",
        "Leveldoor 2",
        "Leveldoor 3",
        "Leveldoor 0",
        "Leveldoor 4",
        "Leveldoor 1",
        // 250-259
        "Leveldoor 7",
        "Leveldoor 8",
        "Leveldoor 5",
        "Leveldoor 6",
        "Signs 0",
        "Signs 1",
        "Signs 2",
        "Signs 3",
        "Log",
        "Boulder",
        // 260-269
        "Airzippers",
        "Waterzippers",
        "Groundzipper2",
        "Betaairzipper",
        "Dinoisle",
        "Betabumpericon",
        "Betadrumstickicon",
        "Betakrunchicon",
        "Betapipsyicon",
        "Betatiptupicon",
        // 270-279
        "Betakrunchballoon",
        "Betabumperballoon",
        "Betatiptupballoon",
        "Betatimberballoon",
        "Betabanjoballoon",
        "Betadrumstickballoon",
        "Betapipsyballoon",
        "Selectionshadow",
        "Betaplayer1Balloon",
        "Betaplayer2Balloon",
        // 280-289
        "Betaplayer3Balloon",
        "Betaplayer4Balloon",
        "Badgeranimwalk",
        "Timberdancer",
        "Tiptupdancer",
        "Rarewarelogo",
        "Frog 0",
        "Frog 1",
        "Checkpoint",
        "Midifade",
        // 290-299
        "Modechange",
        "Exit",
        "Bonus",
        "Animcamera",
        "Animation",
        "Rgbalight 0",
        "Rgbalight 1",
        "Rgbalight 2",
        "Rgbalight 3",
        "N64Logo",
        // 300-309
        "Widescreen",
        "Animdome",
        "Diddyselect",
        "Electricity",
        "Kremselect",
        "Badgerselect",
        "Tortselect",
        "Banjoselect",
        "Tigerselect",
        "Chickselect",
        // 310-319
        "Mouseselect",
        "Conkselect",
        "Postforparty",
        "Lighthouse",
        "Lighthouse1",
        "Selectionhill",
        "Rarelogo",
        "Worldkey",
        "Animkey",
        "Rocketsignpost 0",
        // 320-329
        "Rocketsignpost 1",
        "Rocketsignpost 2",
        "Rocketsignpost 3",
        "Rocketsignpost 4",
        "Magicring",
        "Leefan",
        "Spaceship1",
        "Spaceship2",
        "Spaceship3",
        "Monorail",
        // 330-339
        "Bridge",
        "Pirateship",
        "Worldgate 0",
        "Worldgate 1",
        "Worldgate 2",
        "Worldgate 3",
        "Bigbossdoor 0",
        "Bigbossdoor 1",
        "Chaldoor 0",
        "Chaldoor 1",
        // 340-349
        "Bossdoor 0",
        "Bossdoor 1",
        "Bossdoor 2",
        "Spacecolumn1",
        "Spacecolumn2",
        "Spacecolumn3",
        "Trackselectframe",
        "Windsail",
        "Effectbox",
        "Asteroid",
        // 350-359
        "Trophycab",
        "Laserbolt",
        "Trackselectframeunknown",
        "Trackselectframechallenge",
        "Trackselectframetrophyrace",
        "Letter",
        "Pigheadcolours 0",
        "Pigheadcolours 1",
        "Pigheadcolours 2",
        "Pigheadcolours 3",
        // 360-369
        "Pigheadcolours 4",
        "Pterodactyl",
        "Amuletpiece1",
        "Amuletpiece2",
        "Amuletpiece3",
        "Amuletpiece4",
        "Swamulet1",
        "Swamulet2",
        "Swamulet3",
        "Swamulet4",
        // 370-379
        "Pigfaceanimator",
        "Pillar",
        "Boulderanim",
        "Haystack",
        "Betaproam64Hotairballoon",
        "Miniship",
        "Goldtrophy",
        "Parktrophy",
        "Ticktrophy",
        "Spacedome",
        // 380-389
        "Missile",
        "Shield 1",
        "Shield 0",
        "Shield 2",
        "Ttdoor 0",
        "Ttdoor 1",
        "Ttdoor 2",
        "Piglog",
        "Keithpigdoor",
        "Magnetfx",
    };
    RomShelf shelf;
    shelf.bank = mods::AssetBank::stock(mods::read_file(file, mods::MaxImage));
    shelf.revision = shelf.bank->revision();
    if ((shelf.revision != "us.v77" && shelf.revision != "us.v80") || shelf.bank->record_count(29) != std::size(labels))
        throw mods::Error("This ROM does not match the supported object model catalogue.");
    shelf.rows.reserve(std::size(labels));
    for (unsigned i = 0; i < std::size(labels); ++i)
        shelf.rows.push_back({labels[i], i});
    return shelf;
}

// Local references keep slot numbers and relative edits. Decoded pixels, UVs and
// colours stay in the editor and are always reconstructed from the verified bank.
namespace rom_detail {
struct PreviewSource {
    mods::Bytes raw;
    std::vector<unsigned> textures;
};

inline PreviewSource preview_source(const RomShelf& shelf, unsigned index) {
    using namespace dkr::mods;
    if (!shelf.bank || index >= shelf.rows.size() || shelf.rows[index].index != index)
        throw Error("Choose a model from the loaded ROM.");
    const auto packed = shelf.bank->record(29, index);
    const auto textures = inspect_model_textures(packed);
    auto raw = inflate_asset(packed, 4 * MiB);
    const auto batches = be32(raw, 0x38);
    const int nb = be16(raw, 0x28);
    // Model texture table entries are local. Collapse repeated source IDs
    // in first-used order, with one shared white slot for untextured batches.
    std::vector<unsigned> ids;
    for (int i = 0; i < nb; ++i) {
        const auto at = batches + i * 12;
        const unsigned slot = raw[at];
        const unsigned id = slot == 255 ? 0xffffu : textures.at(slot);
        const auto it = std::find(ids.begin(), ids.end(), id);
        raw[at] = std::uint8_t(it - ids.begin());
        if (it == ids.end())
            ids.push_back(id);
    }
    return {std::move(raw), std::move(ids)};
}
} // namespace rom_detail

inline std::vector<Tile> rom_tiles(const RomShelf& shelf, unsigned index) {
    const auto source = rom_detail::preview_source(shelf, index);
    std::vector<Tile> tiles;
    tiles.reserve(source.textures.size());
    for (auto id : source.textures) {
        if (id == 0xffffu)
            tiles.emplace_back().pixels.fill(0xffffffffu);
        else
            tiles.push_back(rom_tile(*shelf.bank, id));
    }
    return tiles;
}

inline Mesh rom_preview(const RomShelf& shelf, unsigned index) {
    using namespace dkr::mods;
    const auto source = rom_detail::preview_source(shelf, index);
    const View raw = source.raw;
    const auto vertices = be32(raw, 4), faces = be32(raw, 8), batches = be32(raw, 0x38);
    const int nv = be16(raw, 0x24), nf = be16(raw, 0x26), nb = be16(raw, 0x28);
    Mesh mesh;
    mesh.vertices.reserve(nv);
    mesh.faces.reserve(nf);
    for (int i = 0; i < nv; ++i) {
        const auto at = vertices + i * 10;
        auto axis = [&](unsigned offset) { return float(std::int16_t(be16(raw, at + offset))); };
        const auto color = unsigned(raw[at + 6]) | (unsigned(raw[at + 7]) << 8) | (unsigned(raw[at + 8]) << 16) |
                           (unsigned(raw[at + 9]) << 24);
        mesh.vertices.push_back({{axis(0), axis(2), axis(4)}, 0, 0, color});
    }
    // Stock UVs are per corner, in signed 1/32 texels. Keep original vertex
    // slots for edits, splitting only at seams or a change in texture size.
    std::vector<bool> assigned(nv);
    std::map<std::tuple<int, int, int, int, int>, int> corners;
    for (int i = 0; i < nb; ++i) {
        const auto at = batches + i * 12;
        const int base = be16(raw, at + 2), first = be16(raw, at + 4), end = be16(raw, at + 16);
        const int material = raw[at];
        const unsigned id = source.textures.at(material);
        int width = 32, height = 32;
        if (id != 0xffffu) {
            const auto header = slice(shelf.bank->record(2, id), 0, 32);
            width = header[0];
            height = header[1];
            if (!width || !height)
                throw Error("Invalid local preview texture dimensions.");
        }
        for (int t = first; t < end; ++t) {
            const auto triangle = faces + 16 * t;
            int corner[3]{};
            for (int k = 0; k < 3; ++k) {
                const int local = base + raw[triangle + 1 + k];
                const int u = std::int16_t(be16(raw, triangle + 4 + 4 * k));
                const int v = std::int16_t(be16(raw, triangle + 6 + 4 * k));
                auto key = std::tuple{local, u, v, width, height};
                auto [it, added] = corners.try_emplace(key, local);
                if (added) {
                    if (assigned[local]) {
                        it->second = int(mesh.vertices.size());
                        mesh.vertices.push_back(mesh.vertices[local]);
                    }
                    assigned[local] = true;
                    auto& vert = mesh.vertices[it->second];
                    vert.u = float(u) / (32 * width);
                    vert.v = float(v) / (32 * height);
                }
                corner[k] = it->second;
            }
            mesh.faces.push_back({corner[0], corner[1], corner[2], material, 0,
                                  localPropTexture | originalTriangle | (unsigned(raw[triangle]) << 24) |
                                      (be32(raw, at + 8) & 0x4010u)});
        }
    }
    return mesh;
}
} // namespace dkr::track_lab
