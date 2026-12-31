#pragma once
#include "residency.hpp"
#include "rotor_motion.hpp"
#include "../live_fov/billboard.hpp"
#include "../native_draw_scope_rt64.hpp"
#include "../vehicle_lighting/lighting.hpp"
#include "render/rt64_texture_cache.h"
#include <cstdio>

namespace dkr::visual {
// A paint-only rule must stay active until the original call is flushed.
struct MaterialScope {
    RT64::State* state = nullptr;
    unsigned tile = 0;
    std::uint64_t saved = 0;
    void apply(RT64::State& s, unsigned t, std::uint64_t hash) {
        s.flush();
        state = &s;
        tile = t;
        saved = s.rdp->tileReplacementHashes[t];
        s.rdp->setTileReplacementHash(t, hash);
    }
    ~MaterialScope() {
        if (state) {
            state->flush();
            state->rdp->setTileReplacementHash(tile, saved);
        }
    }
};
class Pass {
    std::shared_ptr<const Catalogue> assets;
    Residency residency;
    std::array<EmblemSelection, 2> emblem_selection{};
    int map = -1;
    unsigned remaining = 450000;
    const Rule* admitted = nullptr;
    unsigned next = 0;
    std::vector<std::uint32_t> indices;
    static bool available(RT64::State& s, std::uint64_t hash) {
        return !hash || (s.ext.textureCache && s.ext.textureCache->hasReplacement(hash));
    }
    static float length(const hlslpp::float4& row) {
        return std::sqrt(float(row.x) * float(row.x) + float(row.y) * float(row.y) + float(row.z) * float(row.z));
    }
    static float units(const Mesh& mesh) {
        float extent = 1;
        for (const auto& v : mesh.vertices)
            extent = std::max({extent, std::abs(v.x), std::abs(v.y), std::abs(v.z)});
        return std::min(64.F, std::floor(32767.F / extent));
    }
    void submit(RT64::State& s, unsigned scratch, const Mesh& mesh, hlslpp::float4x4 transform, unsigned tile, float u,
                float v, unsigned opacity = 255) {
        auto& rsp = *s.rsp;
        auto& rdp = *s.rdp;
        const auto hash = rdp.tileReplacementHashes[tile];
        const auto tint = rdp.primColorStack[rdp.primColorStackSize - 1];
        runtime::NativeDrawScope restore(s);
        if (opacity != 255) {
            rdp.setPrimColor(0, 0, 0xffffff00U | lit_channel(opacity, float(tint.w)));
            // Transparent shields, traps and rotor trails test depth without writing it.
            rdp.setOtherMode(G_CYC_2CYCLE | G_TF_POINT | G_TP_PERSP, 0x005049d8U);
        }
        const float precision = units(mesh);
        for (unsigned i = 0; i < 3; ++i)
            transform[i] *= 1.F / precision;
        rsp.modelMatrixStack[2] = transform;
        rsp.modelMatrixStackSize = 3;
        rsp.modelViewProjChanged = true;
        rsp.modelViewProjInserted = false;
        // Include the original tile path (tyres and generated scenery).
        rdp.setCombine(runtime::vehicles::lighting::combine(!mesh.solid));
        if (mesh.texture || mesh.solid) {
            rsp.setTexture(0, 0, mesh.solid ? 0 : 1, 0xffff, 0xffff);
            if (mesh.texture) {
                // Only the UV domain is virtual. RT64 samples the preloaded
                // full resolution image without a guest TMEM upload.
                rdp.setTile(0, G_IM_FMT_RGBA, G_IM_SIZ_16b, 8, 0, 0, G_TX_CLAMP, G_TX_CLAMP, 5, 5, 0, 0);
                rdp.setTileSize(0, 0, 0, 31 * 4, 31 * 4);
                const auto key = mesh.rice_alias
                                     ? emblem_selection[mesh.rice_alias & 1U].resolve(mesh, s.ext.textureCache)
                                     : mesh.texture;
                rdp.setTileReplacementHash(0, key);
                u = v = 32 * 31;
            }
        } else {
            rsp.setTexture(tile, 0, 1, 0xffff, 0xffff);
            rdp.setTileReplacementHash(tile, hash);
        }
        constexpr unsigned chunk = 64;
        std::array<std::uint8_t, chunk * sizeof(RT64::RSP::Vertex)> saved;
        std::memcpy(saved.data(), s.RDRAM + scratch, saved.size());
        for (unsigned offset = 0; offset < mesh.vertices.size(); offset += chunk) {
            unsigned count = std::min(chunk, unsigned(mesh.vertices.size()) - offset);
            for (unsigned i = 0; i < count; ++i) {
                const auto& p = mesh.vertices[offset + i];
                RT64::RSP::Vertex out{};
                out.x = std::lround(p.x * precision);
                out.y = std::lround(p.y * precision);
                out.z = std::lround(p.z * precision);
                if (mesh.solid) {
                    // Vehicle components are vertex-painted. Keep their UVs
                    // without enabling sampling from the original sprite.
                    out.s = std::lround(p.u * 32 * 31);
                    out.t = std::lround(p.v * 32 * 31);
                }
                out.color.r = lit_channel(p.color >> 16, float(tint.x));
                out.color.g = lit_channel(p.color >> 8, float(tint.y));
                out.color.b = lit_channel(p.color, float(tint.z));
                out.color.a = 255;
                std::memcpy(s.RDRAM + scratch + i * sizeof(out), &out, sizeof(out));
            }
            rsp.setVertex(scratch, count, 0);
            for (unsigned i = 0; i < count; ++i) {
                const auto& p = mesh.vertices[offset + i];
                if (!mesh.solid)
                    rsp.modifyVertex(i, G_MWO_POINT_ST,
                                     (std::uint32_t(std::lround(u * p.u)) << 16) | std::uint16_t(std::lround(v * p.v)));
                indices[offset + i] = rsp.indices[i];
            }
        }
        std::memcpy(s.RDRAM + scratch, saved.data(), saved.size());
        for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
            rsp.drawIndexedTri(indices[mesh.indices[i]], indices[mesh.indices[i + 1]], indices[mesh.indices[i + 2]],
                               true);
    }

  public:
    RotorMotion rotors;
    std::uint32_t attachment_owner = 0;
    std::int16_t attachment_yaw = 0;
    std::array<int, 3> anchor{};
    void prepare(const std::uint8_t* ram, int level, unsigned scene, double time) {
        assets = active.load();
        map = level;
        if (assets) {
            rotors.sample(ram, runtime::revision_addresses::current(), scene, time);
            residency.scan(ram, *assets);
        } else {
            rotors = {};
        }
    }
    bool enabled() const {
        return bool(assets);
    }
    bool draw(RT64::State& state, unsigned source, unsigned count, bool billboard, bool wheel, unsigned selected,
              unsigned scratch, float u, float v, MaterialScope& material, float sprite_scale) {
        const auto it = residency.batches.find(source);
        if (it == residency.batches.end())
            return false;
        const auto& b = it->second;
        // The retail directional tyre has sixteen single-tile views. Its
        // empty anchor and private matrix are present even on tasks without
        // interpolation tokens (including the initial race camera).
        if (b.sprite && !billboard && selected == 2 && b.frames == 16 && b.total == 1 && anchor == std::array<int, 3>{})
            wheel = true;
        if (b.count != count || b.sprite != (billboard || wheel) || selected > 2)
            return false;
        auto& rsp = *state.rsp;
        auto& rdp = *state.rdp;
        const auto tile = rsp.textureState.tile;
        if (tile >= RDP_TILES)
            return false;
        const auto* r = assets->find(b.sprite, b.index, map, anchor);
        if (!r && !b.sprite && assets->diagnostics && b.part == 0) {
            static thread_local std::array<bool, 1024> seen{};
            if (b.index < seen.size() && !seen[b.index]) {
                seen[b.index] = true;
                std::fprintf(stderr, "[visual-assets] rigid model=%u batches=%u slot=%u map=%d\n", b.index, b.total,
                             b.slot, map);
            }
        }
        if (!r) {
            const auto* paint = assets->find(b.sprite, b.index, map, anchor, b.slot);
            if (paint && available(state, paint->paint)) {
                material.apply(state, tile, paint->paint);
                if (assets->diagnostics)
                    std::fprintf(stderr, "[visual-assets] repaint %s slot=%u map=%d\n", paint->source.c_str(), b.slot,
                                 map);
            }
            return false;
        }
        if (b.part == 0)
            admitted = nullptr;
        else if (admitted != r || b.part != next)
            return false;
        auto matrix = rsp.modelMatrixStack[selected];
        if (b.sprite) {
            if ((r->shape == Shape::Wheel || rotor(r->shape)) && !wheel)
                return false;
            if (wheel) {
                const auto parent = rsp.modelMatrixStack[1];
                auto local = hlslpp::mul(matrix, hlslpp::inverse(parent));
                float size = length(local[0]);
                if (!(size > 0 && size < 1000))
                    return false;
                constexpr float tau = 2 * std::numbers::pi_v<float>;
                float yaw = -float(attachment_yaw) * tau / 65536.F;
                // The stock fan/prop transform carries a quarter turn for
                // a directional sprite. Remove it for the local XY disc.
                // The initial grid camera can lack presentation tokens.
                if (rotor(r->shape) && attachment_yaw != 0)
                    yaw += tau * .25F;
                auto axle = parent[0] * std::cos(yaw) - parent[2] * std::sin(yaw);
                auto forward = parent[0] * std::sin(yaw) + parent[2] * std::cos(yaw);
                // The game cycles four tyre sources as the car advances.
                // Directional sprite frames describe camera angle, not spin.
                float roll = r->shape == Shape::Wheel ? r->phase * tau / 28.F : 0.F;
                matrix[0] = axle * size;
                matrix[1] = (parent[1] * std::cos(roll) + forward * std::sin(roll)) * size;
                matrix[2] = (forward * std::cos(roll) - parent[1] * std::sin(roll)) * size;
            } else {
                const auto& q = *state.ext.workloadQueue;
                const auto& positions = q.workloads[q.writeCursor].drawData.posTransformed;
                if (rsp.indices[0] >= positions.size())
                    return false;
                const float size = length(matrix[0]);
                if (!(size > 0 && size < 1000))
                    return false;
                const bool sculpted = r->shape == Shape::Model && r->owner == "billboard-sculpted";
                const bool buoy = sculpted && r->source == "ASSET_SPRITE_OBJECTS_BUOY";
                const bool coin = sculpted && r->source == "ASSET_SPRITE_OBJECTS_SILVERCOIN";
                const bool flag = sculpted && r->source == "ASSET_SPRITE_OBJECTS_CHECKPOINTFLAG";
                const bool string = sculpted && r->source == "ASSET_SPRITE_OBJECTS_BALLOONSTRING";
                const bool eyes = sculpted && r->source == "ASSET_SPRITE_OBJECTS_EYESINDARK";
                if (foliage(r->shape) || r->shape == Shape::Balloon || coin || flag || string || eyes) {
                    // Vertex() restored this affine matrix after the native
                    // append. The world-MVP path below already has the lens.
                    runtime::presentation::project_billboard(matrix, sprite_scale);
                    if (!runtime::presentation::perspective_anchor(matrix))
                        project_sprite_depth(matrix, rsp.modelMatrixStack[0], size);
                    // Keep the authored billboard basis (including camera roll).
                    // Use the same transformed anchor as the native append draw.
                    matrix[3] += positions[rsp.indices[0]];
                    // Keep sprite animation tied to the original frame index.
                    // Pivot the pennant about its pole and the cord about its knot.
                    if ((coin || flag || string) && b.frames) {
                        const auto phase = 2.F * std::numbers::pi_v<float> * float(b.frame) / float(b.frames);
                        if (string) {
                            matrix[1] += matrix[0] * (.09F * std::sin(phase));
                        } else {
                            const float angle = coin ? phase : .31F * std::sin(phase);
                            const auto x = matrix[0], z = matrix[2];
                            matrix[0] = x * std::cos(angle) - z * std::sin(angle);
                            matrix[2] = z * std::cos(angle) + x * std::sin(angle);
                            if (flag)
                                matrix[3] += (matrix[0] - x) * 13.5F;
                        }
                    }
                } else {
                    matrix = rsp.modelMatrixStack[0];
                    for (unsigned i = 0; i < 3; ++i)
                        matrix[i] *= size;
                    matrix[3] = positions[rsp.indices[0]];
                    if (r->vegetation)
                        matrix[2] *= r->settings.depth;
                    if (buoy || (sculpted && r->source == "ASSET_SPRITE_OBJECTS_BUBBLEWEAPON")) {
                        // The wave code already supplies a moving anchor.
                        // Turn the face towards the camera in the horizontal
                        // plane. The base must stay on that world plane even
                        // with a banked camera or a changed lens.
                        const auto x = matrix[0], z = matrix[2];
                        const float wx = float(x.w), wz = float(z.w);
                        const float norm = std::hypot(wx, wz);
                        if (norm > 1e-6F) {
                            matrix[0] = x * (wz / norm) - z * (wx / norm);
                            matrix[2] = x * (-wx / norm) - z * (wz / norm);
                        }
                    }
                    if (sculpted && b.frames > 1) {
                        const auto phase = 2.F * std::numbers::pi_v<float> * float(b.frame) / float(b.frames);
                        if (r->source == "ASSET_SPRITE_OBJECTS_FLAMINGTORCH" ||
                            r->source == "ASSET_SPRITE_OBJECTS_FIREBALL" ||
                            r->source == "ASSET_SPRITE_UNKNOWN_FIREBALLUNKNOWN") {
                            matrix[1] *= 1.F + .10F * std::cos(phase * 2.F);
                            matrix[1] += matrix[0] * (.11F * std::sin(phase));
                        } else if (r->source == "ASSET_SPRITE_OBJECTS_BUBBLEWEAPON" ||
                                   r->source == "ASSET_SPRITE_OBJECTS_SMOKECLOUD") {
                            const auto squeeze = .0625F * std::sin(phase);
                            matrix[0] *= 1.F + squeeze;
                            matrix[1] *= 1.F - squeeze;
                        }
                    }
                }
            }
        }
        const auto depth = std::abs(float(matrix[3].w)) / detail_distance(*r);
        const unsigned lod = std::min(unsigned(r->lods.size() - 1), depth > 1900 ? 2U : depth > 750 ? 1U : 0U);
        const auto& parts = r->lods[lod];
        const bool animated = r->shape == Shape::Prop || r->shape == Shape::Relief;
        const bool whole = single_mesh(r->shape);
        std::span<const Mesh> frame(parts);
        if (animated) {
            const auto start = b.slot - b.part;
            if (start > parts.size() || b.total > parts.size() - start)
                return false;
            frame = frame.subspan(start, b.total);
        }
        const bool blur = rotor(r->shape) && lod == 0 && !frame.empty();
        if (b.part == 0) {
            if (!rdp.primColorStackSize || (!whole && frame.size() != b.total) ||
                rdp.colorCombinerStackSize >= RDP_EXTENDED_STACK_SIZE ||
                rdp.primColorStackSize >= RDP_EXTENDED_STACK_SIZE || rdp.envColorStackSize >= RDP_EXTENDED_STACK_SIZE)
                return false;
            unsigned faces = 0;
            std::size_t capacity = 0;
            for (const auto& m : frame) {
                faces += unsigned(m.indices.size() / 3);
                capacity = std::max(capacity, m.vertices.size());
                if (!available(state, m.texture))
                    return false;
            }
            if (blur)
                faces += 2 * unsigned(frame.front().indices.size() / 3);
            if (faces > remaining || !faces)
                return false;
            indices.resize(capacity);
            remaining -= faces;
            admitted = r;
            if (assets->diagnostics)
                std::fprintf(stderr, "[visual-assets] map=%d %s frame=%u pos=%d,%d,%d lod=%u faces=%u owner=%s\n",
                             map, r->source.c_str(), b.frame, anchor[0], anchor[1], anchor[2], lod, faces,
                             r->owner.c_str());
        }
        if (!whole)
            submit(state, scratch, frame[b.part], matrix, tile, u, v);
        else if (!b.part) {
            if (rotor(r->shape)) {
                const auto& pose = rotors.pose(attachment_owner);
                const auto blades = [&](float angle, unsigned opacity) {
                    const float c = std::cos(angle), s = std::sin(angle);
                    auto spinning = matrix;
                    spinning[0] = matrix[0] * c + matrix[1] * s;
                    spinning[1] = matrix[1] * c - matrix[0] * s;
                    submit(state, scratch, frame.front(), spinning, tile, u, v, opacity);
                };
                if (blur) {
                    blades(pose.angle - 2 * pose.trail_step(), 38);
                    blades(pose.angle - pose.trail_step(), 76);
                }
                blades(pose.angle, 255);
                frame = frame.subspan(1);
                if (assets->diagnostics)
                    std::fprintf(stderr, "[visual-assets] rotor owner=%08X angle=%.4f rpm=%.1f\n", attachment_owner,
                                 pose.angle, pose.turns_per_second * 60);
            }
            for (const auto& m : frame)
                submit(state, scratch, m, matrix, tile, u, v, m.opacity);
        }
        next = b.part + 1;
        if (next == b.total)
            admitted = nullptr;
        return true;
    }
};
} // namespace dkr::visual
