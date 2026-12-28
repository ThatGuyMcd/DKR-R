#include "../guest_call_context.hpp"
#include "legacy_character_stage.hpp"
#include "../netplay/eight_racer_block.h"
#include <algorithm>
#include <bit>
#include <cmath>

namespace dkr::mods {
namespace {
gpr ptr(std::uint32_t v) {
    return static_cast<gpr>(static_cast<std::int32_t>(v));
}
std::uint32_t invoke(OriginalPiHandler fn, std::span<std::uint8_t> memory, const recomp_context& saved, std::uint32_t a,
                     std::uint32_t b = 0) {
    if (!fn)
        throw Error("Native stage callback is missing.");
    dkr::runtime::GuestCallContext ctx(saved);
    ctx->r4 = ptr(a);
    ctx->r5 = ptr(b);
    fn(memory.data(), ctx.get());
    return static_cast<std::uint32_t>(ctx->r2);
}
void face_camera(CharacterMenuMemory& g, std::uint32_t object, std::uint32_t camera) {
    // Keep the additions parallel to the stage's frontal plane. A positional
    // look-at toes the outer actors inward and exaggerates that angle as the
    // camera moves; the upper/lower shelves should share one forward direction.
    // The previous half-turn offset presented the admitted models' backs.
    // Matching camera yaw reverses only these custom selection actors by 180 degrees.
    g.write(object, g.read(camera, 2), 2);
}
} // namespace
void CharacterStage::initialize(std::span<std::uint8_t> memory, const CharacterMenuFields& fields, recomp_context& ctx,
                                const CharacterStageCalls& calls, const std::vector<AllocatedCharacter>& entries) {
    if (!actors_.empty() || pending_entry_)
        throw Error("Selection stage already owns actors.");
    if (entries.empty() || entries.size() > CustomCharacterLimit)
        throw Error("Invalid selection stage library size.");
    CharacterMenuMemory g(memory, fields);
    fields_ = fields;
    retiring_.clear();
    const auto visible = std::min<std::size_t>(entries.size(), CustomStageSlots);
    if (g.get(CharacterMenuField::ObjectCount) > 512 - visible)
        throw Error("Not enough native object-list slots for the selection actors.");
    try {
        for (unsigned i = 0; i < visible; ++i)
            actors_.push_back(spawn(memory, ctx, calls, entries[i], i, i));
    } catch (const Error&) {
        pending_entry_ = pending_header_ = 0;
        release(memory, ctx, calls);
        throw;
    }
}
CharacterStage::Actor CharacterStage::spawn(std::span<std::uint8_t> memory, recomp_context& ctx,
                                            const CharacterStageCalls& calls, const AllocatedCharacter& c,
                                            std::size_t entry, unsigned slot) {
    CharacterMenuMemory g(memory, fields_);
    Actor actor;
    actor.entry = entry;
    actor.slot = slot;
    const auto sp = static_cast<std::uint32_t>(ctx.r29);
    if (sp % 8 || (sp & 0x1fffffffU) < 0x400)
        throw Error("Invalid stage spawn stack.");
    const auto scratch = sp - 0x100;
    g.bytes(scratch, Bytes(16));
    auto nested = ctx;
    nested.r29 = ptr(sp - 0x200);
    try {
        if (c.stage_source_header >= 512 || !c.stage_header || c.stage_header == c.stage_source_header ||
            c.stage_header >= 32768)
            throw Error("Selection actor has invalid isolated header IDs.");
        const auto anchor = CustomStageAnchors.at(slot);
        g.write(scratch, c.stage_source_header & 255, 1);
        g.write(scratch + 1, 8 | ((c.stage_source_header >> 1) & 128), 1);
        g.write(scratch + 2, static_cast<unsigned>(anchor.x), 2);
        g.write(scratch + 4, static_cast<unsigned>(anchor.y), 2);
        g.write(scratch + 6, anchor.z, 2);
        pending_entry_ = scratch;
        pending_header_ = c.stage_header;
        pending_source_ = c.stage_source_header;
        const auto object = invoke(calls.spawn, memory, nested, scratch, 3); // direct header + original object list
        pending_entry_ = pending_header_ = 0;
        if (!object)
            throw Error("Not enough native object/model memory for the selection actor.");
        actor.object = object;
        std::erase(retiring_, object); // Native allocator may reuse a retired address.
        g.write(object + 0x3c, 0);     // stack entry must never survive its call
        g.write(object, 0, 2);
        g.write(object + 2, 0, 2);
        g.write(object + 4, 0, 2);
        const auto header = g.read(object + 0x40);
        const float base_scale = std::bit_cast<float>(g.read(header + 0x0c));
        if (!std::isfinite(base_scale) || base_scale <= 0 || base_scale > 10)
            throw Error("Invalid selection model scale.");
        const float entry_scale = c.base_character == 3 ? 0.71875f : 0.671875f;
        g.write(object + 8, std::bit_cast<std::uint32_t>(base_scale * entry_scale));
        g.write(object + 0x3b, 1, 1);
        g.write(object + 0x18, 0, 2);
        const auto animated = g.read(object + 0x64);
        if (!animated)
            throw Error("Selection actor has no native animated behaviour allocation.");
        g.write(animated + 0x28, 100 + slot, 2);
        g.write(animated + 0x2c, 1, 1);
        g.write(animated + 0x42, 255, 1);
        const auto model = g.read(g.read(g.read(object + 0x68)));
        const auto batches = g.read(model + 0x38), count = g.read(model + 0x28, 2);
        if (count > 4096 || g.read(model + 0x48, 2) < 2)
            throw Error("Invalid selection model animation/batch counts.");
        for (unsigned b = 0; b < count; ++b)
            if (g.read(batches + 12 * b, 1) < 4)
                actor.sign_batches.push_back(b);
        if (actor.sign_batches.empty())
            throw Error("Selection actor has no validated sign geometry.");
        return actor;
    } catch (const Error&) {
        pending_entry_ = pending_header_ = 0;
        if (actor.object)
            retire(memory, ctx, calls, actor);
        throw;
    }
}
void CharacterStage::retire(std::span<std::uint8_t> memory, recomp_context& ctx, const CharacterStageCalls& calls,
                            const Actor& actor) {
    if (std::ranges::find(retiring_, actor.object) == retiring_.end())
        retiring_.push_back(actor.object);
    invoke(calls.free, memory, ctx, actor.object);
}
bool CharacterStage::synchronize(std::span<std::uint8_t> memory, recomp_context& ctx, const CharacterStageCalls& calls,
                                 const std::vector<AllocatedCharacter>& entries, const CharacterMenuView& view) {
    CharacterMenuMemory g(memory, fields_);
    std::vector<Actor> replacements;
    unsigned changes = 0;
    for (const auto& actor : actors_)
        if (view.displayed[actor.slot] != actor.entry)
            ++changes;
    if (!changes)
        return true;
    // Replacement is transactional: retain all old actors until every new
    // model has loaded. Temporary overlap is bounded to four actors, not 16.
    if (g.get(CharacterMenuField::ObjectCount) > 512 - changes ||
        g.get(CharacterMenuField::FreeListCount) > 200 - 2 * changes)
        return false;
    try {
        for (const auto& actor : actors_)
            if (view.displayed[actor.slot] != actor.entry) {
                if (!view.displayed[actor.slot])
                    throw Error("A live custom stage slot cannot disappear during browsing.");
                const auto entry = *view.displayed[actor.slot];
                replacements.push_back(spawn(memory, ctx, calls, entries.at(entry), entry, actor.slot));
            }
    } catch (const Error&) {
        for (const auto& actor : replacements)
            retire(memory, ctx, calls, actor);
        return false;
    }
    for (auto& replacement : replacements) {
        auto found = std::find_if(actors_.begin(), actors_.end(),
                                  [&](const auto& actor) { return actor.slot == replacement.slot; });
        retire(memory, ctx, calls, *found);
        *found = std::move(replacement);
    }
    return true;
}
void CharacterStage::measure_wide(std::span<std::uint8_t> memory, CharacterStageWideScene& scene) const {
    scene = {};
    if (actors_.size() != scene.objects.size())
        return;
    CharacterMenuMemory g(memory, fields_);
    for (const auto& actor : actors_) {
        if (actor.slot >= scene.objects.size() || actor.entry != actor.slot)
            return;
        const auto obj = actor.object, model = g.read(g.read(g.read(obj + 0x68)));
        const auto vertices = g.read(model + 4), count = g.read(model + 0x24, 2);
        const auto scale = std::bit_cast<float>(g.read(obj + 8));
        if (!count || count > 32767 || !std::isfinite(scale) || scale <= 0)
            return;
        int low = 32767, high = -32768;
        unsigned radius2 = 0;
        for (unsigned i = 0; i < count; ++i) {
            const auto vertex = vertices + 10 * i;
            const auto axis = [&](unsigned offset) { return int(std::int16_t(g.read(vertex + offset, 2))); };
            const int x = axis(0), y = axis(2), z = axis(4);
            low = std::min(low, y);
            high = std::max(high, y);
            radius2 = std::max(radius2, unsigned(x * x) + unsigned(z * z));
        }
        scene.bounds[actor.slot] = {scale * low, scale * high, scale * std::sqrt(float(radius2))};
        scene.objects[actor.slot] = obj;
    }
}

bool CharacterStage::present_wide(std::span<std::uint8_t> memory, CharacterStageWideScene& scene,
                                  const CharacterStageWideTrialInput& input,
                                  const CharacterStageWideScene::Matrices& addresses, std::uint32_t camera) const {
    if (!scene.armed || scene.changed || actors_.size() != 3 || !mixed_stage_bounds(scene.bounds))
        return false;
    scene.armed = false;
    CharacterMenuMemory g(memory, fields_);
    const auto scalar = [&](std::uint32_t address) { return std::bit_cast<float>(g.read(address)); };
    const auto matrix = [&](std::uint32_t address) {
        CharacterLabelMatrix values{};
        for (unsigned i = 0; i < 16; ++i)
            values[i] = scalar(address + i * 4);
        return values;
    };
    if (g.read(camera + 4, 2) != 0)
        return false;
    auto trial = make_character_stage_wide_trial(input, matrix(addresses[0]), matrix(addresses[2]));
    if (!trial)
        return false;
    const auto& view = trial->view;
    const auto& projection = trial->projection;
    // The guest uses row vectors. Transpose the unrolled rigid basis and
    // apply the inverse translation. Reject a degenerate or scaled camera.
    CharacterLabelMatrix inverse{}, combined{};
    inverse[15] = 1;
    for (unsigned i = 0; i < 3; ++i) {
        for (unsigned j = 0; j < 3; ++j) {
            float dot = 0;
            for (unsigned k = 0; k < 3; ++k)
                dot += view[4 * i + k] * view[4 * j + k];
            if (!std::isfinite(dot) || std::fabs(dot - (i == j ? 1.F : 0.F)) > .002F)
                return false;
            inverse[4 * j + i] = view[4 * i + j];
            inverse[12 + i] -= view[12 + j] * view[4 * i + j];
        }
    }
    for (unsigned i = 0; i < 16; ++i) {
        for (unsigned k = 0; k < 4; ++k)
            combined[i] += view[(i & ~3U) + k] * projection[4 * k + i % 4];
        const auto fits = [](float v) { return v >= -32768.F && v < 32768.F; };
        if (!fits(inverse[i]) || !fits(projection[i]) || !fits(combined[i]))
            return false;
    }
    // All bounds and reads precede the first write. The stage owns only
    // these transforms until render_scene has emitted the world matrices.
    unsigned count = 0;
    const auto save = [&](std::uint32_t address, std::uint32_t value) {
        scene.changes.at(count++) = {address, g.read(address), value};
    };
    const auto bits = [](float v) { return std::bit_cast<std::uint32_t>(v); };
    constexpr int yaw_delta = -1456, pitch_delta = 728; // -8 and +4 degrees in binary angles
    const auto yaw = (g.read(camera, 2) + yaw_delta) & 0xffffU;
    save(camera, (yaw << 16) | ((g.read(camera + 2, 2) + pitch_delta) & 0xffffU));
    for (unsigned i = 0; i < 3; ++i) {
        const auto at = camera + 12 + 4 * i;
        const float delta = scalar(at) - scalar(addresses[1] + 48 + 4 * i);
        if (!std::isfinite(delta) || std::fabs(delta) > .01F)
            return false;
        save(at, bits(inverse[12 + i] + delta));
    }
    for (const auto& actor : actors_) {
        const auto slot = actor.slot;
        if (slot >= 3 || actor.entry != slot || actor.object != scene.objects[slot])
            return false;
        const auto& anchor = CustomStageAnchors[slot];
        const float x = float(anchor.x + trial->custom_x_delta[slot]);
        const float y = scalar(actor.object + 16), z = scalar(actor.object + 20);
        if (y != float(anchor.y) || z != float(anchor.z))
            return false;
        const auto& shape = scene.bounds[slot];
        trial->label_anchors[slot] = {x, y + (anchor.row ? shape.bottom : shape.top + 2.F), z};
        // Reject models outside the reviewed canvas, including the
        // outermost corner when a sign turns to face the camera.
        constexpr float margin = 120.F * (16.F / 9.F) - 160.F;
        for (const float dx : {-shape.radius, shape.radius})
            for (const float dy : {shape.bottom, shape.top})
                for (const float dz : {-shape.radius, shape.radius}) {
                    const auto p = project_character_label({x + dx, y + dy, z + dz}, view, projection);
                    if (!p || p->x < -margin || p->x > 320.F + margin || p->y < 0 || p->y > 240)
                        return false;
                }
        save(actor.object + 12, bits(x));
        save(actor.object, (yaw << 16) | g.read(actor.object + 2, 2));
    }
    for (unsigned i = 0; i < 16; ++i) {
        save(addresses[0] + 4 * i, bits(view[i]));
        save(addresses[1] + 4 * i, bits(inverse[i]));
        save(addresses[2] + 4 * i, bits(projection[i]));
        save(addresses[3] + 4 * i, bits(combined[i]));
    }
    // Retail mtxf_to_mtx packs adjacent integer halves and then fractions.
    const auto fixed = [](float v) { return std::uint32_t(std::int32_t(v * 65536.F)); };
    for (unsigned m = 4; m < 6; ++m) {
        const auto& values = m == 4 ? inverse : projection;
        for (unsigned i = 0; i < 16; i += 2) {
            const auto a = fixed(values[i]), b = fixed(values[i + 1]);
            save(addresses[m] + 2 * i, (a & 0xffff0000U) | (b >> 16));
            save(addresses[m] + 2 * i + 32, (a << 16) | (b & 0xffffU));
        }
    }
    for (unsigned i = 0; i < count; ++i)
        g.write(scene.changes[i].address, scene.changes[i].after);
    scene.changed = count;
    scene.labels = trial;
    return true;
}

void CharacterStage::restore_wide(std::span<std::uint8_t> memory, CharacterStageWideScene& scene) const {
    scene.armed = false;
    if (!scene.changed)
        return;
    CharacterMenuMemory g(memory, fields_);
    while (scene.changed) {
        const auto& word = scene.changes[--scene.changed];
        g.write(word.address, word.before);
    }
}

void CharacterStage::label_anchors(std::span<std::uint8_t> memory, CharacterMenuView& view) const {
    CharacterMenuMemory g(memory, fields_);
    for (const auto& actor : actors_) {
        bool selected = false;
        for (unsigned p = 0; p < view.active.size(); ++p)
            selected |= view.active[p] && view.custom[p] == actor.entry;
        if (!selected || view.displayed[actor.slot] != actor.entry)
            continue;
        const auto object = actor.object;
        const auto model = g.read(g.read(g.read(object + 0x68)));
        const auto vertices = g.read(model + 4), count = g.read(model + 0x24, 2);
        if (!count || count > 32767)
            continue;
        const bool below = CustomStageAnchors[actor.slot].row != 0;
        int edge = below ? 32767 : -32768;
        for (unsigned i = 0; i < count; ++i) {
            const int y = static_cast<std::int16_t>(g.read(vertices + i * 10 + 2, 2));
            edge = below ? std::min(edge, y) : std::max(edge, y);
        }
        const auto scale = std::bit_cast<float>(g.read(object + 8));
        CharacterLabelWorld point;
        for (unsigned axis = 0; axis < 3; ++axis)
            point[axis] = std::bit_cast<float>(g.read(object + 0x0c + axis * 4));
        point[1] += float(edge) * scale + (below ? 0 : 2);
        if (std::isfinite(scale) && scale > 0 &&
            std::ranges::all_of(point, [](float value) { return std::isfinite(value); }))
            view.label_anchors[actor.slot] = point;
    }
}
bool CharacterStage::redirect_spawn(std::span<std::uint8_t> memory, recomp_context& ctx) {
    if (!pending_entry_)
        return false;
    const auto sp = static_cast<std::uint32_t>(ctx.r29);
    // A blank fields array is not needed here: read the checked spawn ABI only.
    const auto offset = (sp & 0x1fffffffU) + 0x68;
    if ((sp & 0xe0000000U) != 0x80000000U || offset > memory.size() || 4 > memory.size() - offset)
        throw Error("Invalid stage spawn entry lifetime.");
    std::uint32_t entry = 0;
    for (unsigned i = 0; i < 4; ++i)
        entry = (entry << 8) | memory[(offset + i) ^ 3];
    if (entry != pending_entry_ || static_cast<unsigned>(ctx.r4) != pending_source_)
        return false;
    ctx.r4 = pending_header_;
    return true;
}
void CharacterStage::release(std::span<std::uint8_t> memory, recomp_context& ctx, const CharacterStageCalls& calls) {
    if (actors_.empty())
        return;
    CharacterMenuMemory g(memory, fields_);
    if (g.get(CharacterMenuField::FreeListCount) > 200 - actors_.size())
        throw Error("Native selection object cleanup queue is full.");
    for (const auto& actor : actors_) {
        // Native free_object queues destruction. Suppress any intervening
        // loop without dereferencing the retired actor or entering fixed tables.
        retire(memory, ctx, calls, actor);
    }
    actors_.clear();
}
bool CharacterStage::update(std::span<std::uint8_t> memory, const CharacterMenuFields& fields, recomp_context& ctx,
                            const CharacterStageCalls& calls, const CharacterMenuView& view) {
    const auto object = static_cast<std::uint32_t>(ctx.r4);
    auto found = std::find_if(actors_.begin(), actors_.end(), [&](const auto& a) { return a.object == object; });
    if (found == actors_.end())
        return std::ranges::find(retiring_, object) != retiring_.end();
    auto& actor = *found;
    const auto id = actor.entry;
    CharacterMenuMemory g(memory, fields, view.wide ? CharacterMenuPlayers : 4);
    const auto camera = invoke(calls.camera, memory, ctx, 0);
    // Validate the complete transform before offset arithmetic/read access.
    g.read(camera, 4);
    g.read(camera + 0x17, 1);
    face_camera(g, object, camera);
    std::vector<unsigned> players;
    for (unsigned p = 0; p < view.active.size(); ++p)
        if (view.active[p] && view.custom[p] == id)
            players.push_back(p);
    const auto dt = std::min(static_cast<unsigned>(ctx.r5), 8U);
    actor.sign_ticks += dt;
    if (actor.sign_ticks >= 16) {
        actor.sign_ticks &= 15;
        ++actor.sign_index;
    }
    if (actor.sign_index >= players.size())
        actor.sign_index = 0;
    const unsigned animation = players.empty() ? 1 : 0;
    const auto model = g.read(g.read(g.read(object + 0x68)));
    const auto batches = g.read(model + 0x38);
    g.write(object + 0x74, 0);
    if (!players.empty()) {
        auto number = players[actor.sign_index];
        if (view.wide)
            number = dkr_eight_sign_record(memory.data(), model, number);
        for (const auto b : actor.sign_batches)
            g.write(batches + 12 * b, number, 1);
        for (const auto p : players)
            if (g.get(CharacterMenuField::Status, p, 1) == 1) {
                g.write(object + 0x74, 1);
                invoke(calls.particles, memory, ctx, object, 2);
            }
    }
    g.write(object + 0x3b, animation, 1);
    const auto animations = g.read(model + 0x44);
    const auto frames = g.read(animations + 8 * animation + 4);
    if (!frames || frames > 2048)
        throw Error("Selection animation exceeds native frame range.");
    if (!calls.animation_fraction || !calls.animation_override)
        throw Error("Selection music clock is unavailable.");
    dkr::runtime::GuestCallContext music(ctx);
    calls.animation_fraction(memory.data(), music.get());
    // The retail obj_loop_char_select call site applies this existing override
    // after audio-clock bookkeeping. Custom actors return before that call
    // site, so explicitly reuse it here: one shared phase, not a per-actor clock.
    calls.animation_override(memory.data(), music.get());
    const float phase = music->f0.fl;
    if (!std::isfinite(phase) || phase < 0 || phase > 1)
        throw Error("Invalid selection music phase.");
    const float pingpong = phase > 0.5f ? 2.0f * (1.0f - phase) : 2.0f * phase;
    g.write(object + 0x18, static_cast<unsigned>((frames - 1) * 16 * pingpong), 2);
    return true;
}
} // namespace dkr::mods
