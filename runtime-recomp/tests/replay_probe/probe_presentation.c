#include "recomp.h"
#include "probe_eight.h"
#include "probe_bridge.h"
#include "probe_presentation.h"
#include "../../src/game/camera_clearance_metadata.h"
#include <string.h>
#include <math.h>
#if DKR_PROBE_REVISION == 77
#define DKR_MAP_OBSERVE dkr_map_observe_77
#else
#define DKR_MAP_OBSERVE dkr_map_observe_80
#endif
extern void DKR_MAP_OBSERVE(unsigned port, float x, float y, int local, int grouped);

/* Patch Pipeline hook adapter. Observations are private/checkpoint-owned;
   no local setting, native submission registry, scheduler or device is read. */
static uint32_t a[24];
static uint32_t presentation_addresses[8];
static unsigned depth, overflow, camera_identity, sky;
static struct {
    uint32_t object, identity, first, camera, projection[3];
    dkr_owned_lifetime* life;
} objects[DKR_OWNED_OBJECT_DEPTH];
static unsigned wave, viewport, block, selection, selection_valid;
static uint32_t transition_matrix;
static uint32_t segment = UINT32_MAX, segment_pass;
static int segment_active, surface_active, shadow_active, billboard_active;
static unsigned hud_group, hud_layout, hud_owner, hud_element, hud_widget, hud_slide, hud_type, hud_trial, hud_general;
static uint32_t widget_holder, map_holder, rect_holder, pass_holder[2], text_holder, text_box;
static int widget_active, map_active, rect_active, pass_active[2], colour_changed, text_active, text_bias;
static uint32_t timer_widget = UINT32_MAX;
static struct online_hud_delta {
    uint32_t owner, element;
    float x, y, scale, scale_y;
    int valid;
} online_widget, online_batch[128];
static unsigned online_batch_before;
static int online_player_hud, online_widget_active;
static struct online_hud_delta online_text;
static int online_text_active;
static struct online_hud_delta online_map, online_timer;
static int online_map_active, online_timer_active;
static unsigned online_timer_glyph;
/* Display-list addresses where retail hud_render_general began and ended this
   tick (local presentation pass: the presented frame draws its own). */
static uint32_t general_range[2];
#if DKR_PROBE_REVISION == 77
enum {
    ONLINE_HUD_BASE = 0x800E1E64U,
    ONLINE_HUD_PRESET2 = 0x800E25C4U,
    ONLINE_HUD_PRESET4 = 0x800E2684U,
    ONLINE_HUD_ASSETS = 0x80126CF0U,
    ONLINE_HUD_SPRITES = 0x80126D80U,
    ONLINE_HUD_BATCH_COUNT = 0x80127180U
};
#else
enum {
    ONLINE_HUD_BASE = 0x800E23E4U,
    ONLINE_HUD_PRESET2 = 0x800E2B44U,
    ONLINE_HUD_PRESET4 = 0x800E2C04U,
    ONLINE_HUD_ASSETS = 0x801272B0U,
    ONLINE_HUD_SPRITES = 0x80127340U,
    ONLINE_HUD_BATCH_COUNT = 0x80127740U
};
#endif
/* Local presentation pass (probe_native.c dkr_probe_draw_sidecar_*): the
   observation scopes and HUD deltas, saved and loaded byte for byte. */
// clang-format off
#define DKR_PARITY_STATICS(X) \
    X(depth) X(overflow) X(camera_identity) X(sky) \
    X(objects) X(wave) X(viewport) X(block) \
    X(selection) X(selection_valid) X(transition_matrix) X(segment) \
    X(segment_pass) X(segment_active) X(surface_active) X(shadow_active) \
    X(billboard_active) X(hud_group) X(hud_layout) X(hud_owner) \
    X(hud_element) X(hud_widget) X(hud_slide) X(hud_type) \
    X(hud_trial) X(hud_general) X(widget_holder) X(map_holder) \
    X(rect_holder) X(pass_holder) X(text_holder) X(text_box) \
    X(widget_active) X(map_active) X(rect_active) X(pass_active) \
    X(colour_changed) X(text_active) X(text_bias) X(timer_widget) \
    X(online_widget) X(online_batch) X(online_batch_before) X(online_player_hud) \
    X(online_widget_active) X(online_text) X(online_text_active) X(online_map) \
    X(online_timer) X(online_map_active) X(online_timer_active) X(online_timer_glyph) \
    X(general_range)
// clang-format on
#define DKR_PARITY_SIZE(v) +sizeof(v)
#define DKR_PARITY_SAVE(v)                                                                                             \
    memcpy(out, &(v), sizeof(v));                                                                                      \
    out += sizeof(v);
#define DKR_PARITY_LOAD(v)                                                                                             \
    memcpy(&(v), in, sizeof(v));                                                                                       \
    in += sizeof(v);
void dkr_probe_hud_general_range(uint32_t out[2]) {
    out[0] = general_range[0];
    out[1] = general_range[1];
}
size_t dkr_probe_parity_sidecar_bytes(void) {
    return 0 DKR_PARITY_STATICS(DKR_PARITY_SIZE);
}
void dkr_probe_parity_sidecar_save(uint8_t* out) {
    DKR_PARITY_STATICS(DKR_PARITY_SAVE)
}
void dkr_probe_parity_sidecar_load(const uint8_t* in) {
    DKR_PARITY_STATICS(DKR_PARITY_LOAD)
}
#undef DKR_PARITY_SIZE
#undef DKR_PARITY_SAVE
#undef DKR_PARITY_LOAD
static gpr addr(uint32_t p) {
    return (gpr)(int32_t)p;
}
static int valid(uint32_t p, unsigned bytes, unsigned alignment) {
    return p >= 0x80000000U && p <= 0x80800000U - bytes && (p & (alignment - 1)) == 0;
}
static uint32_t read32(uint8_t* rdram, uint32_t p) {
    return (uint32_t)MEM_W(0, addr(p));
}
static uint32_t command(uint8_t* rdram, uint32_t holder) {
    if (!valid(holder, 4, 4))
        return 0;
    const uint32_t p = read32(rdram, holder);
    return valid(p, 8, 8) ? p : 0;
}
static float online_real(uint8_t* ram, uint32_t address) {
    const uint32_t bits = read32(ram, address);
    float v;
    memcpy(&v, &bits, 4);
    return v;
}
static struct online_hud_delta online_hud_reference(uint8_t* rdram, unsigned element, unsigned owner, unsigned layout) {
    struct online_hud_delta d = {0};
    if (element >= 59 || owner >= 4 || layout < 1 || layout > 3)
        return d;
    const uint32_t base = ONLINE_HUD_BASE + element * 32, assets = read32(rdram, ONLINE_HUD_ASSETS);
    const unsigned sprite = MEM_HU(6, addr(base));
    if (sprite > 127 || !valid(assets, 256, 2))
        return d;
    const int texture = (MEM_HU(sprite * 2, addr(assets)) & 0xC000) == 0xC000;
    const float target_x = online_real(rdram, base + 12), target_y = online_real(rdram, base + 16);
    float source_x = target_x, source_y = target_y;
    const unsigned size = layout == 1 ? 6 : 8;
    for (unsigned i = 0; i < 64; ++i) {
        const uint32_t row = (layout == 1 ? ONLINE_HUD_PRESET2 : ONLINE_HUD_PRESET4) + i * size;
        const int id = (int16_t)MEM_H(0, addr(row));
        if (id < 0)
            break;
        if (id != (int)element)
            continue;
        const int left = (int16_t)MEM_H(2, addr(row)), y = (int16_t)MEM_H(4, addr(row));
        if (layout == 1) {
            source_x = (float)left;
            source_y = (float)(y + (texture ? (owner ? 108 : 0) : (owner ? -48 : 60)));
        } else {
            const int right = (int16_t)MEM_H(6, addr(row));
            source_x = (float)(texture ? ((owner & 1) ? right + 160 : left) : ((owner & 1) ? right + 80 : left - 80));
            source_y = (float)(y + (texture ? (owner >= 2 ? 108 : 0) : (owner >= 2 ? -48 : 60)));
        }
        break;
    }
    // Undo only the native multiplayer preset, not the element's live spin,
    // bounce or collection animation. Scale around its RESTING anchor rather
    // than the screen origin (which displaced the banana below the digits).
    float scale = 1.F;
    if (sprite == 9 || sprite == 4 || sprite == 11 || sprite == 18)
        scale = 1.25F; // compact counter font
    else if (sprite == 54)
        scale = 1.F / .6F;
    else if (element != 0 && element != 1 && element != 2 && element != 37 && element != 47 && element != 48 &&
             element != 3 && element != 50 && element != 51 && !(element >= 52 && element <= 55))
        scale = 1.F / .75F;
    if (element == 2)
        scale = 2.F; // hud_weapon halves the icon at the draw call
    if (layout >= 2 && (element == 12 || element == 13 || element == 14 || element == 29 || element == 30 ||
                        element == 31 || element == 35 || element == 36))
        scale = 1.5F;
    const float sx = texture ? source_x : 160.F + source_x, sy = texture ? source_y : 120.F - source_y;
    const float tx = texture ? target_x : 160.F + target_x, ty = texture ? target_y : 120.F - target_y;
    const float scale_y = (sprite == 9 || sprite == 11) ? 1.F : scale;
    d.owner = owner;
    d.element = element;
    d.scale = scale;
    d.scale_y = scale_y;
    d.x = tx - scale * sx;
    d.y = ty - scale_y * sy;
    d.valid = isfinite(d.x) && isfinite(d.y) && fabsf(d.x) <= 1024 && fabsf(d.y) <= 1024;
    return d;
}
static void online_hud_marker(uint32_t p, int begin, const struct online_hud_delta* d, dkr_owned_emit emit) {
    if (!p || !d->valid)
        return;
    dkr_owned_draw_event e = {
        begin ? DKR_OWNED_ONLINE_HUD_WIDGET_BEGIN : DKR_OWNED_ONLINE_HUD_WIDGET_END, p, d->owner, {0}};
    if (begin) {
        memcpy(e.parameters, &d->x, 4);
        memcpy(e.parameters + 1, &d->y, 4);
        e.parameters[2] = d->element;
        memcpy(e.parameters + 3, &d->scale, 4);
        memcpy(e.parameters + 4, &d->scale_y, 4);
    }
    emit(&e);
}
void dkr_probe_online_hud_function(const char* name, int leaving, uint8_t* rdram, recomp_context* ctx,
                                   dkr_owned_emit emit) {
    if (strcmp(name, "hud_render_general") == 0) {
        if (leaving && online_map_active)
            online_hud_marker(command(rdram, a[2]), 0, &online_map, emit);
        online_map_active = 0;
        return;
    }
    if (strcmp(name, "hud_timer_render") != 0)
        return;
    if (leaving) {
        online_timer_active = 0;
        return;
    }
    online_timer_active = 0;
    if (!online_player_hud || hud_owner >= 4 || hud_layout < 1 || hud_layout > 3)
        return;
    unsigned f[4];
    dkr_probe_hud_element(10, f);
    const unsigned element = timer_widget == f[0] ? 11 : 23;
    online_timer = online_hud_reference(rdram, element, hud_owner, hud_layout);
    if (!online_timer.valid)
        return;
    online_timer.x = online_real(rdram, ONLINE_HUD_BASE + element * 32 + 12);
    online_timer.y = online_real(rdram, ONLINE_HUD_BASE + element * 32 + 16);
    online_timer_glyph = 0;
    online_timer_active = 1;
}
void dkr_probe_online_hud_texture(uint8_t* rdram, recomp_context* ctx, unsigned event, dkr_owned_emit emit) {
    /* The existing checked texrect_draw loop calls events 5/6 for every
       texture. Its retained t2 is the exact DrawTexture entry, not a guess
       from texture hashes or on-screen coordinates. Observe only the HUD's
       own bounded batch; ordinary fonts, menus and world textures stay native. */
    if (event != 6 || !online_player_hud)
        return;
    const uint32_t entry = (uint32_t)ctx->r10;
    if (entry < ONLINE_HUD_SPRITES || entry >= ONLINE_HUD_SPRITES + 128 * 8 || (entry - ONLINE_HUD_SPRITES) % 8)
        return;
    const unsigned slot = (entry - ONLINE_HUD_SPRITES) / 8;
    const uint32_t end = command(rdram, (uint32_t)ctx->r16);
    if (!online_batch[slot].valid || end < 0x80000018U || end > 0x807FFFD8U)
        return;
    const uint32_t packet = end - 24;
    if ((read32(rdram, packet) >> 24) != 0xE4U)
        return;
    online_hud_marker(packet, 1, &online_batch[slot], emit);
    online_hud_marker(end, 0, &online_batch[slot], emit);
}
void dkr_probe_online_view(uint8_t* rdram, uint32_t holder, dkr_owned_emit emit) {
    const uint32_t p = command(rdram, holder), camera = read32(rdram, presentation_addresses[7]);
    const uint32_t header = read32(rdram, a[8]);
    if (!p || camera > 3 || !valid(header, 0x50, 4))
        return;
    dkr_owned_draw_event e = {DKR_OWNED_ONLINE_VIEW, p, camera, {0}};
    e.parameters[0] = read32(rdram, presentation_addresses[5]);
    e.parameters[1] = read32(rdram, presentation_addresses[1]);
    e.parameters[2] = MEM_BU(0x4C, addr(header));
    // One shared-scene veto covers cutscenes, the post-race framed viewport
    // and track-menu previews. Race type alone cannot distinguish these.
    e.parameters[3] = MEM_BU(0, addr(a[16])) != 0 || MEM_BU(0, addr(presentation_addresses[2])) != 0 ||
                      read32(rdram, presentation_addresses[6]) != 0;
    e.parameters[4] = read32(rdram, presentation_addresses[3]);
    /* Shared/menu/cutscene frames still carry their real observations so the
       decoder rejects the WHOLE focus transaction rather than guessing. */
    emit(&e);
}
void dkr_probe_online_racers(uint8_t* rdram, uint32_t holder, dkr_owned_emit emit) {
    const uint32_t p = command(rdram, holder), view = read32(rdram, presentation_addresses[7]);
    if (!p || view > 3)
        return;
    uint32_t r[3];
    dkr_probe_online_addresses(r);
    const uint32_t list = read32(rdram, r[0]), count = read32(rdram, r[1]);
    const int viewer = dkr_probe_local_pass_viewer();
    const int adventure = viewer >= 0 && dkr_probe_jv_scene(rdram);
    const uint32_t header = read32(rdram, a[8]);
    const int hub = adventure && valid(header, 0x50, 4) && MEM_BU(0x4C, addr(header)) == 5;
    if (count > 8 || !valid(list, count * 4, 4) || (viewer >= 0 && view != 0))
        return;
    for (unsigned i = viewer >= 0 ? 1 : 0; i < count; ++i) { /* Own view: entry 0 is the viewer. */
        const uint32_t obj = read32(rdram, list + i * 4);
        if (!valid(obj, 0x68, 4))
            continue;
        const uint32_t racer = read32(rdram, obj + 0x64);
        if (!valid(racer, 0x1B0, 4))
            continue;
        int owner = (int16_t)MEM_H(0, addr(racer));
        /* Hubs have no standings. Keep the bounded event shape with a
           placeholder that the hub's name-only label never displays. */
        const int rank = hub ? 1 : (int16_t)MEM_H(0x1AE, addr(racer));
        /* A negative player index is a computer racer. The own view knows all
           eight ports; the split screen has four. */
        /* The confirmed replacement lookup uses object + racer data and
           returns a physical port. Never translate that port a second time. */
        const int replacement = adventure && owner < 0 ? dkr_probe_replaced_port(rdram, obj) : -1;
        if (replacement >= 0)
            owner = replacement;
        else if (viewer >= 0 && owner >= 0)
            owner = (int)dkr_own_view_port(i, (unsigned)viewer);
        if (owner < 0 || owner > (viewer >= 0 ? 7 : 3) || rank < 1 || rank > 8 || (MEM_H(6, addr(obj)) & 0x5000))
            continue;
        /* Split-screen views use Settings slots. Own-view observations
           retain physical owners across Adventure's post-race reorder. */
        if (adventure && replacement < 0)
            owner = (int)dkr_probe_jv_slot_port(rdram, (unsigned)owner);
        dkr_owned_draw_event e = {DKR_OWNED_ONLINE_RACER, p, view, {0}};
        e.parameters[0] = (uint32_t)owner;
        e.parameters[1] = (uint32_t)rank;
        for (unsigned j = 0; j < 3; ++j)
            e.parameters[2 + j] = read32(rdram, obj + 12 + j * 4);
        e.parameters[5] = read32(rdram, obj + 8);
        e.parameters[6] = adventure ? dkr_probe_jv_slot_port(rdram, (unsigned)viewer) + 1U : (uint32_t)(viewer + 1);
        if (replacement >= 0 && e.parameters[6] == (uint32_t)replacement + 1U)
            continue;
        e.parameters[7] = replacement >= 0;
        emit(&e);
    }
}
static void marker(uint8_t* rdram, uint32_t holder, unsigned mode, unsigned token, unsigned variant,
                   dkr_owned_emit emit) {
    uint32_t p = command(rdram, holder);
    if (!p)
        return;
    dkr_owned_draw_event e = {DKR_OWNED_GEOMETRY, p, token, {0}};
    e.parameters[0] = mode;
    e.parameters[1] = variant;
    emit(&e);
}
static void world_projection(uint8_t* rdram, uint32_t out[3]) {
    memset(out, 0, 3 * sizeof(*out));
    const uint32_t header = read32(rdram, a[8]);
    if (!valid(header, 0xA0, 4))
        return;
    float w[3];
    for (unsigned i = 0; i < 3; ++i) {
        const uint32_t bits = read32(rdram, a[23] + i * 16 + 12);
        memcpy(&w[i], &bits, 4);
    }
    const int perspective =
        isfinite(w[0]) && isfinite(w[1]) && isfinite(w[2]) && (w[0] * w[0] + w[1] * w[1] + w[2] * w[2]) > 0.01f;
    const uint32_t layout = read32(rdram, a[4]);
    if (!dkr_world_projection_eligible((int32_t)read32(rdram, presentation_addresses[1]), MEM_BU(0x4C, addr(header)),
                                       layout, perspective))
        return;
    const uint32_t authored = MEM_BU(0x9C, addr(header)), effective = read32(rdram, a[15]);
    if (!authored || !dkr_world_projection_metadata_valid(authored, effective, layout))
        return;
    out[0] = authored;
    out[1] = effective;
    out[2] = layout;
}
static void matrix(uint32_t p, uint32_t identity, unsigned flags, unsigned weak, uint32_t scene, unsigned tag,
                   const uint32_t projection[3], dkr_owned_emit emit) {
    if (!valid(p, 64, 8))
        return;
    dkr_owned_draw_event e = {DKR_OWNED_MATRIX, p, identity, {0}};
    e.parameters[0] = flags;
    e.parameters[1] = weak;
    e.parameters[2] = scene;
    e.parameters[3] = tag;
    if (projection)
        memcpy(e.parameters + 4, projection, 3 * sizeof(*projection));
    emit(&e);
    if (sky) {
        e.kind = DKR_OWNED_SKY_MATRIX;
        e.token = 0;
        memset(e.parameters, 0, sizeof(e.parameters));
        emit(&e);
    }
}
void dkr_probe_parity_begin(void) {
    dkr_probe_parity_addresses(a);
    dkr_probe_presentation_addresses(presentation_addresses);
    depth = overflow = camera_identity = sky = 0;
    wave = viewport = block = selection = selection_valid = 0;
    segment = UINT32_MAX;
    transition_matrix = 0;
    segment_active = surface_active = shadow_active = billboard_active = 0;
    widget_active = map_active = rect_active = colour_changed = text_active = text_bias = 0;
    pass_active[0] = pass_active[1] = 0;
    hud_general = 0;
    timer_widget = UINT32_MAX;
    hud_group = 0;
    online_player_hud = online_widget_active = online_text_active = 0;
    memset(online_batch, 0, sizeof(online_batch));
    online_map_active = online_timer_active = 0;
}
void dkr_probe_parity_scene(dkr_owned_identity_state* s) {
    uint32_t scene = s->scene + 1;
    if (!scene)
        scene = 1;
    memset(s, 0, sizeof(*s));
    s->scene = scene;
    s->next_generation = s->next_token = 1;
}
static dkr_owned_lifetime* life(dkr_owned_identity_state* s, uint32_t object, int create) {
    if (!valid(object, 0x68, 4))
        return 0;
    dkr_owned_lifetime* empty = 0;
    const unsigned start = ((object >> 3) * 2654435761U) & (DKR_OWNED_LIFETIMES - 1);
    for (unsigned probe = 0; probe < DKR_OWNED_LIFETIMES; ++probe) {
        dkr_owned_lifetime* entry = &s->lifetimes[(start + probe) & (DKR_OWNED_LIFETIMES - 1)];
        if (entry->object == object) {
            if (entry->generation)
                return entry;
            empty = entry;
            break;
        }
        if (!entry->generation && !empty)
            empty = entry;
        if (!entry->object)
            break; // Freed entries keep a tombstone for the probe chain.
    }
    if (!create || !empty)
        return 0; // Unknown owners remain discrete; never halt gameplay.
    if (!s->next_generation)
        s->next_generation = 1;
    if (!s->next_token)
        s->next_token = 1;
    memset(empty, 0, sizeof(*empty));
    empty->object = object;
    empty->generation = s->next_generation++;
    empty->token = s->next_token <= 65535 ? s->next_token++ : 0;
    return empty;
}
void dkr_probe_parity_lifetime(dkr_owned_identity_state* s, uint32_t object, int spawn) {
    dkr_owned_lifetime* l = life(s, object, spawn);
    if (!l)
        return;
    if (!spawn) {
        l->generation = l->token = 0;
        memset(l->attachments, 0, sizeof(l->attachments));
        return;
    }
    /* Some render paths first observe an object after its spawn callback.
       A real spawn always starts a new lifetime, even when RAM was reused. */
    memset(l->attachments, 0, sizeof(l->attachments));
    l->generation = s->next_generation++;
    l->token = s->next_token <= 65535 ? s->next_token++ : 0;
}
static void camera(uint8_t* rdram, uint32_t ref, unsigned role, dkr_owned_identity_state* s, uint32_t frame,
                   dkr_owned_emit emit) {
    if (!valid(ref, 4, 4))
        return;
    uint32_t p = read32(rdram, ref);
    if (!valid(p, 64, 8))
        return;
    int slot = (int32_t)read32(rdram, a[14]);
    if (slot < 0 || slot > 7)
        return;
    if (MEM_BU(0, addr(a[16]))) {
        if (slot > 3)
            return;
        slot += 4;
    }
    uint32_t base = a[13] + (unsigned)slot * 0x44;
    dkr_owned_camera* c = &s->cameras[slot];
    uint32_t sample[4] = {read32(rdram, base + 0xC), read32(rdram, base + 0x10), read32(rdram, base + 0x14),
                          read32(rdram, a[15])};
    uint32_t mode = (uint32_t)(int32_t)MEM_H(0x36, addr(base));
    /* Own-view render: the viewer's camera stands in this slot, but the slot's
       history is the canonical camera's (player 1's for slot 0). Comparing the
       two would change the epoch whenever the viewer comes within one camera
       step of that player, and the picture would lose a frame of
       interpolation each time. Continue the viewer's own history instead. It
       is presentation only: not checkpointed, and the slot returns to the
       canonical state with the rest of the native state after the pass. */
    static struct {
        uint32_t scene;
        int viewer;
        dkr_owned_camera camera;
    } own_view[8];
    const int viewer = dkr_probe_local_pass_viewer();
    if (viewer >= 0) {
        dkr_owned_camera* own = &own_view[slot].camera;
        if (own->valid && (own_view[slot].scene != s->scene || own_view[slot].viewer != viewer)) {
            if (!++own->epoch) /* Another racer or scene: never continuous. */
                own->epoch = 1;
            memcpy(own->position, sample, sizeof(sample));
            own->frame = frame;
            own->shot_owner = own->shot_node = 0;
            own->mode = mode;
        }
        own_view[slot].scene = s->scene;
        own_view[slot].viewer = viewer;
        own->owner = c->owner; /* This render's finish-camera observation. */
        own->node = c->node;
        *c = *own;
    }
    if (!c->valid) {
        c->valid = 1;
        c->epoch = 1;
    } else if (dkr_probe_finish_shot(mode, c->mode, c->owner, c->node, c->shot_owner, c->shot_node) ||
               (frame != c->frame && dkr_probe_camera_discontinuous(c->position, sample))) {
        if (!++c->epoch)
            c->epoch = 1;
    }
    memcpy(c->position, sample, sizeof(sample));
    c->frame = frame;
    /* FinishCameraShot stores zero observations outside its finish camera. */
    c->shot_owner = mode == 7 ? c->owner : 0;
    c->shot_node = mode == 7 ? c->node : 0;
    c->mode = mode;
    if (viewer >= 0)
        own_view[slot].camera = *c;
    camera_identity = dkr_probe_camera_identity(s->scene, (unsigned)slot, c->epoch, 2);
    uint32_t projection[3] = {0};
    if (role == 1)
        world_projection(rdram, projection);
    matrix(p, dkr_probe_camera_identity(s->scene, (unsigned)slot, c->epoch, role), role == 1 ? 256U : 0U, 0, s->scene,
           0, projection, emit);
}
static void hud_frame(uint8_t* rdram) {
    hud_layout = read32(rdram, a[5]);
    unsigned players = MEM_BU(0, addr(a[6])), session = read32(rdram, a[7]);
    /* A personal online pass is a single full-screen canvas even when
       the simulation still has eight drivers. Use its independent HUD
       projection and anchors. Keep the shared split-screen rules intact. */
    const int personal = dkr_probe_local_pass_viewer() >= 0 && hud_layout == 0;
    hud_group = personal ||
                ((players || session) && players <= 2 && session <= 2 && hud_layout <= 1 && read32(rdram, a[4]) <= 1);
    uint32_t header = read32(rdram, a[8]);
    if (!valid(header, 0x50, 4)) {
        hud_group = 0;
        return;
    }
    hud_type = MEM_BU(0x4C, addr(header));
    hud_trial = MEM_BU(0, addr(a[10])) != 0;
    hud_slide = read32(rdram, a[9]);
}
static unsigned element_index(uint8_t* rdram, uint32_t element, unsigned* owner) {
    *owner = UINT32_MAX;
    for (unsigned i = 0; i < 4; ++i) {
        uint32_t base = read32(rdram, a[0] + i * 4);
        if (valid(base, 59 * 32, 4) && element >= base && element < base + 59 * 32 && (element - base) % 32 == 0) {
            *owner = i;
            return (element - base) / 32;
        }
    }
    uint32_t base = read32(rdram, a[1]);
    if (valid(base, 59 * 32, 4) && element >= base && element < base + 59 * 32 && (element - base) % 32 == 0)
        return (element - base) / 32;
    return 59;
}
static int widget_begin(uint8_t* rdram, uint32_t holder, unsigned widget, unsigned owner, unsigned element, uint32_t x,
                        unsigned slides, unsigned quadrant, dkr_owned_emit emit) {
    uint32_t p = command(rdram, holder);
    if (!p || owner >= 4)
        return 0;
    float authored_x;
    memcpy(&authored_x, &x, sizeof(authored_x));
    if (!isfinite(authored_x))
        return 0;
    dkr_owned_draw_event e = {DKR_OWNED_HUD_WIDGET, p, 1, {0}};
    e.parameters[0] = hud_layout;
    e.parameters[1] = owner;
    e.parameters[2] = element;
    e.parameters[3] = widget;
    e.parameters[4] = hud_type;
    e.parameters[5] = hud_trial;
    e.parameters[6] = hud_general;
    e.parameters[7] = x;
    e.parameters[8] = hud_slide;
    e.parameters[9] = slides;
    e.parameters[10] = quadrant;
    emit(&e);
    return 1;
}
static void widget_end(uint8_t* rdram, uint32_t holder, int* active, dkr_owned_emit emit) {
    if (*active) {
        uint32_t p = command(rdram, holder);
        if (p) {
            dkr_owned_draw_event e = {DKR_OWNED_HUD_WIDGET, p, 0, {0}};
            emit(&e);
        }
    }
    *active = 0;
}
static void hud_pass(uint8_t* rdram, uint32_t holder, unsigned begin, unsigned variant, dkr_owned_emit emit) {
    uint32_t p = command(rdram, holder);
    if (!p)
        return;
    dkr_owned_draw_event e = {DKR_OWNED_HUD_PASS, p, variant, {0}};
    e.parameters[0] = begin;
    emit(&e);
}
static int rect_mark(uint8_t* rdram, uint32_t holder, unsigned begin, unsigned axes, dkr_owned_emit emit) {
    uint32_t p = command(rdram, holder);
    if (!p)
        return 0;
    dkr_owned_draw_event e = {DKR_OWNED_HUD_RECT, p, begin, {0}};
    e.parameters[0] = axes;
    emit(&e);
    return 1;
}
int dkr_probe_parity_hook(const char* name, uint8_t* rdram, recomp_context* ctx, dkr_owned_identity_state* s,
                          uint32_t frame, dkr_owned_emit emit) {
    if (strcmp(name, "dkr_transition_cover_begin") == 0) {
        const uint32_t ref = (uint32_t)ctx->r17;
        transition_matrix = valid(ref, 4, 4) ? read32(rdram, ref) : 0;
        marker(rdram, (uint32_t)ctx->r16, 1, 0, 0, emit);
        return 1;
    }
    if (strcmp(name, "dkr_transition_cover_end") == 0) {
        if (valid(transition_matrix, 64, 8)) {
            dkr_owned_draw_event e = {DKR_OWNED_TRANSITION, transition_matrix, 0, {0}};
            emit(&e);
        }
        transition_matrix = 0;
        return 1;
    }
    if (strcmp(name, "dkr_transition_interpolation_end") == 0) {
        marker(rdram, (uint32_t)ctx->r16, 0, 0, 0, emit);
        return 1;
    }
    if (strcmp(name, "dkr_presentation_perspective_matrix") == 0) {
        camera(rdram, (uint32_t)ctx->r4, 0, s, frame, emit);
        return 1;
    }
    if (strcmp(name, "dkr_presentation_world_origin_matrix") == 0) {
        camera(rdram, (uint32_t)ctx->r16, 1, s, frame, emit);
        return 1;
    }
    if (strcmp(name, "dkr_presentation_finish_camera_node") == 0) {
        uint32_t ref = (uint32_t)ctx->r16;
        if (valid(ref, 4, 4)) {
            uint32_t p = read32(rdram, ref);
            if (p >= a[13] && (p - a[13]) % 0x44 == 0 && (p - a[13]) / 0x44 < 8) {
                dkr_owned_camera* c = &s->cameras[(p - a[13]) / 0x44];
                c->owner = (uint32_t)ctx->r7;
                c->node = (uint32_t)ctx->r4;
            }
        }
        return 1;
    }
    if (strcmp(name, "dkr_skybox_cover_begin") == 0) {
        sky = 1;
        return 1;
    }
    if (strcmp(name, "dkr_skybox_cover_end") == 0) {
        sky = 0;
        return 1;
    }
    if (strcmp(name, "dkr_presentation_object_begin") == 0) {
        if (depth == DKR_OWNED_OBJECT_DEPTH) {
            ++overflow;
            return 1;
        }
        unsigned n = depth++;
        memset(&objects[n], 0, sizeof(objects[n]));
        uint32_t object = (uint32_t)ctx->r7;
        dkr_owned_lifetime* l = life(s, object, 1);
        if (!l)
            return 1;
        uint32_t ref = (uint32_t)MEM_W(0x24, ctx->r29);
        if (!valid(ref, 4, 4))
            return 1;
        uint32_t first = read32(rdram, ref);
        if (!valid(first, 64, 8))
            return 1;
        objects[n].object = object;
        objects[n].life = l;
        objects[n].first = first;
        objects[n].camera = camera_identity;
        world_projection(rdram, objects[n].projection);
        objects[n].identity = dkr_probe_object_identity(s->scene, object, l->generation, MEM_HU(0x4A, addr(object)),
                                                        MEM_HU(0x48, addr(object)));
        return 1;
    }
    if (strcmp(name, "dkr_presentation_object_end") == 0) {
        if (overflow) {
            --overflow;
            return 1;
        }
        if (!depth)
            return 1;
        unsigned n = --depth;
        uint32_t end = read32(rdram, a[12]), first = objects[n].first;
        if (!objects[n].identity || end < first || (end - first) % 64 || (end - first) / 64 > 256)
            return 1;
        for (unsigned i = 0; i < (end - first) / 64; ++i)
            matrix(first + i * 64, dkr_probe_matrix_identity(objects[n].identity, i, objects[n].camera), 0, 1, s->scene,
                   0, objects[n].projection, emit);
        return 1;
    }
    if (strcmp(name, "dkr_presentation_wave_begin") == 0) {
        wave = 1;
        viewport = (uint32_t)ctx->r6;
        block = selection_valid = 0;
        return 1;
    }
    if (strcmp(name, "dkr_presentation_wave_end") == 0) {
        wave = block = selection_valid = 0;
        return 1;
    }
    if (strcmp(name, "dkr_presentation_wave_block") == 0) {
        block = valid((uint32_t)ctx->r2, 0x1C, 4) ? (uint32_t)ctx->r2 : 0;
        return 1;
    }
    if (strcmp(name, "dkr_presentation_wave_selection") == 0) {
        selection = (uint32_t)MEM_W(0x104, ctx->r29) & 255;
        selection_valid = selection <= 25;
        return 1;
    }
    if (strcmp(name, "dkr_presentation_wave_matrix") == 0) {
        unsigned selected = selection_valid;
        selection_valid = 0;
        uint32_t ref = (uint32_t)ctx->r5, t = (uint32_t)ctx->r6;
        if (wave && block && selected && valid(ref, 4, 4) && valid(t, 16, 4)) {
            uint32_t projection[3];
            world_projection(rdram, projection);
            uint32_t f[7] = {
                read32(rdram, a[17]), read32(rdram, a[17] + 0x28), selection,           read32(rdram, t + 0xC),
                read32(rdram, t),     read32(rdram, t + 4),        read32(rdram, t + 8)};
            matrix(read32(rdram, ref), dkr_probe_wave_identity(s->scene, viewport, block, f, camera_identity), 15, 0,
                   s->scene, dkr_probe_water_tag(read32(rdram, a[18]), read32(rdram, a[19])), projection, emit);
        }
        return 1;
    }
    if (strcmp(name, "dkr_level_segment_interpolation_begin") == 0) {
        segment = (uint32_t)ctx->r4;
        segment_pass = ctx->r5 != 0;
        segment_active = 0;
        return 1;
    }
    if (strcmp(name, "dkr_surface_interpolation_begin") == 0) {
        uint32_t f[2];
        surface_active = 0;
        if (!segment_active && segment != UINT32_MAX) {
            dkr_probe_geometry_key(s->scene, 0, segment, segment_pass, f);
            if (f[0]) {
                marker(rdram, a[11], 9, f[0], f[1], emit);
                segment_active = 1;
            }
        }
        if (((uint32_t)ctx->r17 & 0x2000) && valid((uint32_t)ctx->r5, 12, 4)) {
            dkr_probe_geometry_key(s->scene, (uint32_t)ctx->r5, UINT32_MAX, 0, f);
            marker(rdram, a[11], 7, f[0], f[1], emit);
            surface_active = 1;
        }
        return 1;
    }
    if (strcmp(name, "dkr_surface_interpolation_end") == 0) {
        if (surface_active)
            marker(rdram, a[11], 0, 0, 0, emit);
        surface_active = 0;
        return 1;
    }
    if (strcmp(name, "dkr_level_segment_interpolation_end") == 0) {
        if (segment_active)
            marker(rdram, a[11], 0, 0, 0, emit);
        segment = UINT32_MAX;
        segment_active = 0;
        return 1;
    }
    if (strcmp(name, "dkr_billboard_interpolation_begin") == 0 ||
        strcmp(name, "dkr_vehicle_part_interpolation_begin") == 0) {
        billboard_active = 0;
        if (!depth || overflow || !objects[depth - 1].life)
            return 1;
        uint32_t sprite = (uint32_t)MEM_W(0x70, ctx->r29);
        if (!valid(sprite, 4, 4))
            return 1;
        unsigned token = objects[depth - 1].life->token, variant = dkr_probe_address_variant(sprite), mode = 6;
        if (strcmp(name, "dkr_vehicle_part_interpolation_begin") == 0) {
            uint32_t ref = (uint32_t)ctx->r6;
            if (!valid(ref, 4, 4))
                return 1;
            uint32_t p = read32(rdram, ref), first = objects[depth - 1].first;
            if (p < first || (p - first) % 64 || (p - first) / 64 >= 32)
                return 1;
            unsigned slot = (p - first) / 64;
            uint32_t* attachment = &objects[depth - 1].life->attachments[slot];
            if (!*attachment && s->next_token <= 65535)
                *attachment = s->next_token++;
            token = *attachment;
            variant = dkr_probe_part_variant((uint32_t)ctx->r18, MEM_HU(0, addr(sprite)));
            mode = 4;
        }
        if (token) {
            marker(rdram, (uint32_t)ctx->r17, mode, token, variant, emit);
            billboard_active = 1;
        }
        return 1;
    }
    if (strcmp(name, "dkr_vehicle_part_matrix_identity") == 0) {
        if (depth && !overflow && objects[depth - 1].life) {
            uint32_t ref = (uint32_t)MEM_W(0x64, ctx->r29);
            if (valid(ref, 4, 4))
                matrix(read32(rdram, ref),
                       dkr_probe_part_identity(objects[depth - 1].identity, 0, (uint32_t)ctx->r16,
                                               MEM_W(0x30, ctx->r29) == 0, objects[depth - 1].camera),
                       0, 0, s->scene, 0, objects[depth - 1].projection, emit);
        }
        return 1;
    }
    if (strcmp(name, "dkr_vehicle_part_interpolation_end") == 0) {
        if (billboard_active)
            marker(rdram, (uint32_t)ctx->r17, 0, 0, 0, emit);
        billboard_active = 0;
        return 1;
    }
    if (strcmp(name, "dkr_shadow_interpolation_begin") == 0) {
        uint32_t object = (uint32_t)ctx->r6, shadow = (uint32_t)ctx->r7;
        shadow_active = 0;
        dkr_owned_lifetime* l = life(s, object, 1);
        uint32_t p = command(rdram, a[11]);
        if (p) {
            dkr_owned_draw_event e = {DKR_OWNED_SHADOW, p, 0, {0}};
            if (l && valid(shadow, 12, 4)) {
                int start = MEM_H(8, addr(shadow)), end = MEM_H(0xA, addr(shadow));
                if (start >= 0 && end > start && end <= 400) {
                    e.token = l->token;
                    e.parameters[0] = (unsigned)(end - start) > 16 ? 16 : (unsigned)(end - start);
                    e.parameters[1] = MEM_HU(0x48, addr(object));
                    e.parameters[2] = MEM_HU(0x4A, addr(object));
                    e.parameters[3] = UINT32_MAX;
                    uint32_t racer = read32(rdram, object + 0x64);
                    if (e.parameters[1] == 1 && valid(racer, 0x1D8, 4))
                        e.parameters[3] = (uint32_t)(int32_t)MEM_B(0x1D6, addr(racer));
                    uint32_t texture = read32(rdram, shadow + 4);
                    if (valid(texture, 4, 4))
                        e.parameters[4] = MEM_BU(0, addr(texture));
                    e.parameters[5] = read32(rdram, object + 0xC);
                    e.parameters[6] = read32(rdram, object + 0x10);
                    e.parameters[7] = read32(rdram, object + 0x14);
                    e.parameters[8] = (uint32_t)(int32_t)MEM_H(2, addr(object));
                }
            }
            emit(&e);
            shadow_active = 1;
        }
        return 1;
    }
    if (strcmp(name, "dkr_shadow_interpolation_end") == 0) {
        if (shadow_active)
            marker(rdram, a[11], 0, 0, 0, emit);
        shadow_active = 0;
        return 1;
    }
    if (strcmp(name, "dkr_hud_player_pass_begin") == 0 || strcmp(name, "dkr_hud_general_pass_begin") == 0) {
        hud_frame(rdram);
        unsigned general = strcmp(name, "dkr_hud_general_pass_begin") == 0;
        pass_holder[general] = (uint32_t)MEM_W(general ? 0x160 : 0x30, ctx->r29);
        pass_active[general] = hud_group;
        if (!general) {
            online_player_hud = 1;
            memset(online_batch, 0, sizeof(online_batch));
            const uint32_t p = command(rdram, pass_holder[general]), owner = read32(rdram, presentation_addresses[7]);
            hud_owner = owner;
            if (p && owner < 4) {
                dkr_owned_draw_event e = {DKR_OWNED_ONLINE_HUD, p, owner, {0}};
                emit(&e);
            }
        }
        if (hud_group)
            hud_pass(rdram, pass_holder[general], 1, 3, emit);
        if (general) {
            hud_general = 1;
            general_range[0] = command(rdram, pass_holder[general]);
            general_range[1] = 0;
        }
        return 1;
    }
    if (strcmp(name, "dkr_hud_player_pass_end") == 0 || strcmp(name, "dkr_hud_general_pass_end") == 0) {
        unsigned general = strcmp(name, "dkr_hud_general_pass_end") == 0;
        if (!general)
            online_player_hud = 0;
        if (pass_active[general])
            hud_pass(rdram, pass_holder[general], 0, 0, emit);
        pass_active[general] = 0;
        if (general) {
            hud_general = 0;
            general_range[1] = command(rdram, pass_holder[general]);
        }
        return 1;
    }
    if (strcmp(name, "dkr_hud_element_begin") == 0) {
        hud_frame(rdram);
        uint32_t raw = (uint32_t)ctx->r7;
        widget_active = colour_changed = 0;
        if (!valid(raw, 32, 4))
            return 1;
        hud_element = element_index(rdram, raw, &hud_owner);
        // The retail minimap loop keeps its current object pointer in
        // *s0 on both US revisions. Resolve the driver's controller port,
        // never the marker order, colour, character, or watching camera.
        if (hud_general && hud_element == 15 && valid((uint32_t)ctx->r16, 4, 4)) {
            const uint32_t kart = read32(rdram, (uint32_t)ctx->r16);
            if (valid(kart, 0x68, 4) && (read32(rdram, kart + 0x48) >> 16) == 1) {
                const uint32_t racer = read32(rdram, kart + 0x64);
                if (valid(racer, 4, 4)) {
                    const int viewer = dkr_probe_local_pass_viewer();
                    const unsigned index = read32(rdram, racer) >> 16;
                    /* A replacement has no player index. Match the live object
                       and data against the accepted handoff, never against a
                       character or draw order. Its port is already physical. */
                    const int replacement = index == UINT16_MAX ? dkr_probe_replaced_port(rdram, kart) : -1;
                    if (index < 8 || replacement >= 0) {
                        /* Publish consumes Settings slots. Only the indexed
                           human path needs the temporary camera exchange. */
                        const unsigned slot = replacement >= 0 ? dkr_probe_jv_port_slot(rdram, (unsigned)replacement)
                                              : viewer < 0     ? index
                                                               : dkr_own_view_port(index, (unsigned)viewer);
                        /* Capture the authored marker. Only a renderer actually
                           presenting a focused viewport moves the shared map.
                           Split spectators keep the native central map. */
                        DKR_MAP_OBSERVE(slot, online_real(rdram, raw + 12), -online_real(rdram, raw + 16), viewer >= 0,
                                        hud_group);
                    }
                }
            }
        }
        uint32_t f[4];
        dkr_probe_hud_element(hud_element, f);
        hud_widget = f[0];
        if (hud_widget == UINT32_MAX && timer_widget != UINT32_MAX) {
            hud_widget = timer_widget;
            element_index(rdram, read32(rdram, a[1]), &hud_owner);
        }
        widget_holder = (uint32_t)ctx->r4;
        online_widget = online_hud_reference(rdram, hud_element, hud_owner, hud_layout);
        if (online_timer_active && hud_element == 59 && online_timer_glyph < 8) {
            // Retail hud_timer_render: big-font X steps 11/10/10 versus
            // compact 10/8/7. Both fonts have the SAME height. Restore each
            // glyph's resting position, not a uniformly stretched timer.
            static const unsigned offsets[8] = {0, 11, 21, 31, 42, 52, 62, 73};
            const unsigned glyph = online_timer_glyph++, sprite = MEM_HU(6, addr(raw));
            online_widget = online_timer;
            online_widget.scale = sprite == 10 ? 1.25F : sprite == 12 ? 10.F / 7.F : 1.F;
            online_widget.scale_y = 1.F;
            online_widget.x += offsets[glyph] - online_real(rdram, raw + 12) * online_widget.scale;
            online_widget.y += (glyph == 2 || glyph == 5 ? 2.F : 0.F) - online_real(rdram, raw + 16);
        }
        online_widget_active = online_player_hud && online_widget.valid;
        online_batch_before = read32(rdram, ONLINE_HUD_BATCH_COUNT);
        if (online_widget_active)
            online_hud_marker(command(rdram, widget_holder), 1, &online_widget, emit);
        if (hud_group && hud_widget != UINT32_MAX)
            widget_active = widget_begin(rdram, widget_holder, hud_widget, hud_owner, hud_element,
                                         read32(rdram, raw + 0xC), MEM_H(6, addr(raw)) != 40, 0, emit);
        else if ((hud_layout == 2 || hud_layout == 3) && hud_owner < 4 &&
                 (hud_element == 0 || hud_element == 1 || hud_element == 2 || hud_element == 49)) {
            unsigned side = hud_owner & 1 ? 2 : 1, item = hud_element == 2 || hud_element == 49;
            hud_pass(rdram, widget_holder, 1, item ? 0 : side, emit);
            widget_active = widget_begin(rdram, widget_holder, hud_widget, hud_owner, hud_element,
                                         read32(rdram, raw + 0xC), 0, item ? side : 0, emit);
        }
        /* Make qualified unit textures immediate INSIDE their semantic scope.
           Keep the native scaled-animation sentinel to retain alpha. */
        if (widget_active && read32(rdram, raw + 8) == 0x3F800000 && read32(rdram, a[3]) == 0xFFFFFFFE) {
            MEM_W(0, addr(a[3])) = 0xFFFFFFFF;
            colour_changed = 1;
        }
        return 1;
    }
    if (strcmp(name, "dkr_hud_element_end") == 0) {
        widget_end(rdram, widget_holder, &widget_active, emit);
        if ((hud_layout == 2 || hud_layout == 3) && hud_owner < 4 &&
            (hud_element == 0 || hud_element == 1 || hud_element == 2 || hud_element == 49))
            hud_pass(rdram, widget_holder, 0, 0, emit);
        if (online_widget_active) {
            online_hud_marker(command(rdram, widget_holder), 0, &online_widget, emit);
            const unsigned after = read32(rdram, ONLINE_HUD_BATCH_COUNT);
            if (after == online_batch_before + 1 && online_batch_before < 128)
                online_batch[online_batch_before] = online_widget;
        }
        online_widget_active = 0;
        if (colour_changed)
            MEM_W(0, addr(a[3])) = 0xFFFFFFFE;
        colour_changed = 0;
        return 1;
    }
    if (strcmp(name, "dkr_hud_minimap_begin") == 0) {
        hud_frame(rdram);
        map_holder = a[2];
        uint32_t f[4];
        if (hud_layout >= 1 && hud_layout <= 3) {
            const uint32_t xy = DKR_PROBE_REVISION == 77 ? 0x80126D58U : 0x80127318U;
            const float pal = read32(rdram, 0x80000300U) == 0 ? 1.2F : 1.F;
            online_map = (struct online_hud_delta){0,
                                                   59,
                                                   135.F - (float)(int32_t)read32(rdram, xy),
                                                   (float)(int32_t)read32(rdram, xy + 4) + 98.F * pal,
                                                   1.F,
                                                   1.F,
                                                   1};
            online_map_active = 1;
            online_hud_marker(command(rdram, map_holder), 1, &online_map, emit);
        }
        // Keep the same map transform through ALL racer dots/arrows. The
        // native background-only end hook is intentionally not its end.
        dkr_probe_hud_element(15, f);
        map_active = hud_group && widget_begin(rdram, map_holder, f[0], 0, 59, 0, 1, 0, emit);
        return 1;
    }
    if (strcmp(name, "dkr_hud_minimap_end") == 0) {
        widget_end(rdram, map_holder, &map_active, emit);
        return 1;
    }
    if (strcmp(name, "dkr_hud_rect_extent") == 0) {
        if (rect_active)
            ctx->r2 = 0x04000400;
        return 1;
    }
    if (strcmp(name, "dkr_hud_rect_end") == 0) {
        if (rect_active)
            rect_mark(rdram, rect_holder, 0, 3, emit);
        rect_active = 0;
        return 1;
    }
    if (strcmp(name, "dkr_hud_timer_end") == 0) {
        timer_widget = UINT32_MAX;
        return 1;
    }
    if (strcmp(name, "dkr_hud_text_begin") == 0) {
        text_active = text_bias = online_text_active = 0;
        if (!hud_group && !online_player_hud)
            return 1;
        uint32_t ra = (uint32_t)ctx->r31,
                 stopwatch[6] = {0x800A3550, 0x800A358C, 0x800A35C8, 0x800A3620, 0x800A3658, 0x800A3690},
                 finish[3] = {0x800A608C, 0x800A6168, 0x800A6244};
        unsigned slot = UINT32_MAX;
        for (unsigned i = 0; i < 6; ++i)
            if (ra == stopwatch[i] + (DKR_PROBE_REVISION == 80 ? 0x548 : 0))
                slot = 34;
        for (unsigned i = 0; i < 3; ++i)
            if (ra == finish[i] + (DKR_PROBE_REVISION == 80 ? 0x548 : 0))
                slot = 56;
        if (slot == UINT32_MAX)
            return 1;
        uint32_t f[4];
        dkr_probe_hud_element(slot, f);
        element_index(rdram, read32(rdram, a[1]), &hud_owner);
        text_holder = (uint32_t)ctx->r4;
        online_text = online_hud_reference(rdram, slot, hud_owner, hud_layout);
        online_text_active = online_player_hud && online_text.valid;
        if (online_text_active)
            online_hud_marker(command(rdram, text_holder), 1, &online_text, emit);
        if (!hud_group)
            return 1;
        text_active = widget_begin(rdram, text_holder, f[0], hud_owner, 59, 0, 1, 0, emit);
        text_box = read32(rdram, DKR_PROBE_REVISION == 77 ? 0x8012A7E8U : 0x8012ADA8U);
        int x = (int32_t)ctx->r5;
        if (text_active && x >= -200 && x <= 700 && valid(text_box, 4, 2) &&
            rect_mark(rdram, text_holder, 1, 1, emit)) {
            ctx->r5 = ADD32(ctx->r5, 256);
            text_bias = 1;
        }
        return 1;
    }
    if (strcmp(name, "dkr_hud_text_end") == 0) {
        if (text_bias) {
            MEM_H(0, addr(text_box)) = MEM_H(0, addr(text_box)) - 256;
            rect_mark(rdram, text_holder, 0, 1, emit);
        }
        text_bias = 0;
        widget_end(rdram, text_holder, &text_active, emit);
        if (online_text_active)
            online_hud_marker(command(rdram, text_holder), 0, &online_text, emit);
        online_text_active = 0;
        return 1;
    }
    return 0;
}
int dkr_probe_parity_args(const char* name, uint8_t* rdram, recomp_context* ctx, const uint32_t* arguments,
                          unsigned count, dkr_owned_emit emit) {
    if (count != 1)
        return 0;
    if (strcmp(name, "dkr_hud_timer_select") == 0) {
        unsigned f[4];
        dkr_probe_hud_element(arguments[0] == 0 ? 10 : arguments[0] == 1 ? 23 : 56, f);
        timer_widget = f[0];
        return 1;
    }
    if (strcmp(name, "dkr_hud_rect_begin") == 0) {
        rect_active = 0;
        if (!widget_active)
            return 1;
        float x, y;
        uint32_t xb = (uint32_t)ctx->r6, yb = (uint32_t)ctx->r7;
        if (arguments[0]) {
            memcpy(&x, &xb, 4);
            memcpy(&y, &yb, 4);
        } else {
            x = (float)(int32_t)xb;
            y = (float)(int32_t)yb;
        }
        if (!isfinite(x) || !isfinite(y) || x < -200 || x > 700 || y < -100 || y > 600)
            return 1;
        rect_holder = (uint32_t)ctx->r4;
        if (!rect_mark(rdram, rect_holder, 1, 3, emit))
            return 1;
        rect_active = 1;
        if (arguments[0]) {
            x += 256;
            y += 128;
            memcpy(&xb, &x, 4);
            memcpy(&yb, &y, 4);
            ctx->r6 = addr(xb);
            ctx->r7 = addr(yb);
        } else {
            ctx->r6 = ADD32(ctx->r6, 256);
            ctx->r7 = ADD32(ctx->r7, 128);
        }
        return 1;
    }
    return 0;
}
