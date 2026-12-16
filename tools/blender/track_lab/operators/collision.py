"""Say which faces a racer collides with.

Collision is a batch flag, ``RENDER_NO_COLLISION``, carried per face in the
``dkr_flags`` attribute; the export groups faces into batches by it. Until now
the only way to change it was to type a number into the attribute, so a track
converted from a mesh kept every face solid - curbs, steps and house trims
included - and the low and thin ones among them became invisible walls in game
(see :mod:`..collision_risk`).

The bit is the batch's rather than the triangle's on purpose. ``TRI_FLAG_80``
would skip one triangle without splitting a batch, but ``track_init_collision``
indexes the facet it patches by plane number, not by triangle, so a skipped
triangle shifts every facet after it in the segment onto the wrong neighbour.
The batch flag has none of that: the whole batch is left out of collision and
the planes of the rest stay where they were.

A face's material follows its kind - the importer gives decoration its own tint
- so changing the flag moves the face to the material for the new kind and the
same texture table entry, and solid shading shows what collides at a glance.
"""

from __future__ import annotations

import bmesh
import bpy
from bpy.props import BoolProperty, EnumProperty, FloatProperty

from .. import collision_risk, level_model
from . import geometry
from . import textures as texture_ops

SOLID = "SOLID"
NONE = "NONE"

#: What Collision View switches solid shading to, and the scene property that
#: remembers what it was before, so switching back restores the author's own.
_VIEW_COLOUR = "MATERIAL"
_PROP_PREVIOUS = "dkr_collision_view_previous"


def collision_counts(obj):
    """``(solid, no_collision, invisible_walls)`` faces of one geometry mesh."""
    attribute = obj.data.attributes.get(geometry.ATTR_FLAGS)
    if attribute is None or attribute.domain != "FACE":
        return None
    values = [0] * len(attribute.data)
    attribute.data.foreach_get("value", values)
    solid = none = walls = 0
    for value in values:
        kind = geometry.category_of(geometry.to_unsigned32(value))
        if kind == geometry.INVISIBLE_WALLS:
            walls += 1
        elif kind == geometry.DECORATION:
            none += 1
        else:
            solid += 1
    return solid, none, walls


def _material_slot(context, obj, cache, category, old_material, texture_value):
    """The slot drawing the same texture entry as ``old_material``, as ``category``."""
    if old_material is not None and geometry.PROP_TEXTURE_INDEX in old_material:
        index = int(old_material[geometry.PROP_TEXTURE_INDEX])
    else:
        index = texture_value & 0xFF
        if index == level_model.NO_TEXTURE:
            index = -1
    key = (category, index)
    if key in cache:
        return cache[key]

    surface = int(old_material.get(geometry.PROP_SURFACE, 0)) if old_material else 0
    look = old_material.get(geometry.PROP_LOOK) if old_material else None
    stem = str(obj.get(geometry.PROP_STEM) or obj.name)
    table = geometry.texture_table(obj)
    texture = None
    if 0 <= index < len(table):
        texture = texture_ops.texture_by_id(context, table[index].get("id", 0))

    if texture is not None:
        slot = texture_ops._slot_for(obj, stem, category, index, texture, surface,
                                     look)
    else:
        # The picture is not reachable - no ROM, or an untextured face. The
        # flag is what the export reads; the material only has to say the kind.
        slot = next((number for number, material in enumerate(obj.data.materials)
                     if material is not None
                     and material.get(geometry.PROP_CATEGORY) == category
                     and material.get(geometry.PROP_TEXTURE_INDEX) == index), None)
        if slot is None:
            material = geometry.material_for(stem, category, index, None, surface,
                                             look)
            slot = texture_ops._append_slot(obj, material)

    if old_material is not None:
        new_material = obj.data.materials[slot]
        texture_ops._set_opacity(new_material, category,
                                 geometry.opacity_of(old_material))
    cache[key] = slot
    return slot


def set_face_collision(context, obj, faces, solid):
    """Make ``faces`` collide or not. Returns ``(changed, walls_skipped)``.

    Invisible walls are left alone: they are hidden *and* solid, and taking
    their collision away would leave a face that does nothing at all.
    """
    mesh = obj.data
    flags_attr, flag_values = texture_ops._attribute(mesh, geometry.ATTR_FLAGS)
    texture_attr, texture_values = texture_ops._attribute(mesh,
                                                          geometry.ATTR_TEXTURE)
    if flags_attr is None or texture_attr is None:
        raise texture_ops.TextureError(
            "%s is missing the attributes the exporter reads; import the track "
            "geometry again" % mesh.name
        )

    cache = {}
    changed = skipped = 0
    for face in faces:
        value = geometry.to_unsigned32(flag_values[face])
        if value & level_model.RENDER_HIDDEN:
            skipped += 1
            continue
        if solid:
            new = value & ~level_model.RENDER_NO_COLLISION
        else:
            new = value | level_model.RENDER_NO_COLLISION
        if new == value:
            continue
        flag_values[face] = geometry.to_signed32(new)

        polygon = mesh.polygons[face]
        slot = polygon.material_index
        old = mesh.materials[slot] if 0 <= slot < len(mesh.materials) else None
        polygon.material_index = _material_slot(
            context, obj, cache, geometry.category_of(new), old,
            texture_values[face])
        changed += 1

    flags_attr.data.foreach_set("value", flag_values)
    mesh.update()
    return changed, skipped


def _corners(obj):
    """Blender-space corners of every face, by face index (triangles only)."""
    matrix = obj.matrix_world
    points = [matrix @ vertex.co for vertex in obj.data.vertices]
    out = []
    for polygon in obj.data.polygons:
        indices = list(polygon.vertices)
        if len(indices) != 3:
            out.append(None)
            continue
        out.append(tuple(points[i] for i in indices))
    return out


def risky_faces(obj, max_wall_height, min_angle, reasons):
    """``{face: reasons}`` for colliding faces that can turn into walls."""
    attribute = obj.data.attributes.get(geometry.ATTR_FLAGS)
    flags = [0] * len(attribute.data) if attribute is not None else []
    if attribute is not None:
        attribute.data.foreach_get("value", flags)
    corners = _corners(obj)
    found = {}
    wanted = set(reasons)
    for face, tri in enumerate(corners):
        if tri is None:
            continue
        if flags and (geometry.to_unsigned32(flags[face])
                      & level_model.RENDER_NO_COLLISION):
            continue
        hits = tuple(reason for reason in collision_risk.triangle_risks(
            tri[0], tri[1], tri[2], max_wall_height, min_angle)
            if reason in wanted)
        if hits:
            found[face] = hits
    return found


def _select_only(obj, faces):
    """Leave exactly ``faces`` selected. ``obj`` has to be in Edit Mode.

    Done on the edit mesh in face mode rather than on ``mesh.polygons``: from
    vertex flags, entering Edit Mode also selects every face whose corners all
    happen to be selected, which is most neighbours of a picked strip.
    """
    mesh = obj.data
    edit = bmesh.from_edit_mesh(mesh)
    edit.select_mode = {"FACE"}
    edit.faces.ensure_lookup_table()
    for face in edit.faces:
        face.select_set(False)
    for index in faces:
        edit.faces[index].select_set(True)
    edit.select_flush_mode()
    bmesh.update_edit_mesh(mesh, loop_triangles=False, destructive=False)


class DKR_OT_set_face_collision(texture_ops._FaceOperator, bpy.types.Operator):
    """Make the selected faces solid, or let racers pass through them"""

    bl_idname = "dkr.set_face_collision"
    bl_label = "Set Collision"
    bl_options = {"REGISTER", "UNDO"}

    mode: EnumProperty(
        name="Collision",
        items=(
            (SOLID, "Solid", "Racers hit these faces: road, ground and the "
                             "walls a racer can reach"),
            (NONE, "No Collision", "Racers pass through these faces: curbs, "
                                   "steps, trims and anything out of reach"),
        ),
        default=NONE,
    )

    @classmethod
    def description(cls, context, properties):
        if properties.mode == SOLID:
            return "Make the selected faces solid: racers hit them"
        return ("Let racers pass through the selected faces. Use it on curbs, "
                "steps, trims and anything a racer cannot reach")

    def execute(self, context):
        solid = self.mode == SOLID

        def work(obj, faces):
            changed, skipped = set_face_collision(context, obj, faces, solid)
            if skipped:
                self.report({"WARNING"},
                            "%d invisible wall face(s) left as they are; they "
                            "are there to be solid" % skipped)
            self.report({"INFO"}, "%d face(s) now %s" % (
                changed, "collide" if solid else "have no collision"))
            return {"FINISHED"}

        return self._run(context, work)


class DKR_OT_select_collision_risks(bpy.types.Operator):
    """Select the colliding faces the game can stretch into invisible walls:
low walls such as curbs, sliver triangles and faces with no area"""

    bl_idname = "dkr.select_collision_risks"
    bl_label = "Select Collision Risks"
    bl_options = {"REGISTER", "UNDO"}

    low_walls: BoolProperty(
        name="Low Walls",
        description="Steep faces no taller than the height below: curbs, "
                    "steps, the sides of pavements",
        default=True,
    )
    max_wall_height: FloatProperty(
        name="Wall Height",
        description="A steep face this tall or less counts as a low wall. The "
                    "exporter pairs corners closer than 3 units, which is what "
                    "breaks a wall that low",
        default=collision_risk.LOW_WALL_HEIGHT, min=0.0, soft_max=20.0,
    )
    slivers: BoolProperty(
        name="Slivers",
        description="Long thin triangles. The game's 4 units of slack push "
                    "their sharp corner tens or hundreds of units out",
        default=True,
    )
    min_angle: FloatProperty(
        name="Sharpest Corner",
        description="A triangle with a corner sharper than this is a sliver",
        default=collision_risk.SLIVER_ANGLE, min=0.0, max=60.0,
    )
    degenerate: BoolProperty(
        name="No Area",
        description="Triangles whose corners are in a line",
        default=True,
    )

    @classmethod
    def poll(cls, context):
        return texture_ops.target(context) is not None

    def execute(self, context):
        obj = texture_ops.target(context)
        if obj is None:
            self.report({"ERROR"}, "no track geometry in the scene; import it first")
            return {"CANCELLED"}
        reasons = [reason for reason, wanted in (
            (collision_risk.LOW_WALL, self.low_walls),
            (collision_risk.SLIVER, self.slivers),
            (collision_risk.DEGENERATE, self.degenerate)) if wanted]
        if not reasons:
            self.report({"ERROR"}, "choose at least one kind of risk to look for")
            return {"CANCELLED"}

        if obj.mode != "OBJECT":
            bpy.ops.object.mode_set(mode="OBJECT")
        found = risky_faces(obj, self.max_wall_height, self.min_angle, reasons)

        for other in context.selected_objects:
            if other is not obj:
                other.select_set(False)
        obj.select_set(True)
        context.view_layer.objects.active = obj
        bpy.ops.object.mode_set(mode="EDIT")
        bpy.ops.mesh.select_mode(type="FACE")
        _select_only(obj, found)

        if not found:
            self.report({"INFO"}, "no colliding face looks risky")
            return {"FINISHED"}
        counts = {reason: 0 for reason in reasons}
        for hits in found.values():
            for reason in hits:
                counts[reason] += 1
        words = {collision_risk.LOW_WALL: "low wall",
                 collision_risk.SLIVER: "sliver",
                 collision_risk.DEGENERATE: "no area"}
        self.report({"INFO"}, "%d face(s) selected: %s. Check them, then press "
                    "No Collision on the ones a racer does not need to hit" % (
                        len(found),
                        ", ".join("%d %s" % (counts[r], words[r]) for r in reasons)))
        return {"FINISHED"}


def collision_view_on(context) -> bool:
    space = getattr(context, "space_data", None)
    shading = getattr(space, "shading", None)
    return (shading is not None and shading.type == "SOLID"
            and shading.color_type == _VIEW_COLOUR
            and _PROP_PREVIOUS in context.scene)


class DKR_OT_collision_view(bpy.types.Operator):
    """Colour the track by collision in solid shading: grey collides, green
does not. Press again to go back to how the viewport was"""

    bl_idname = "dkr.collision_view"
    bl_label = "Collision View"

    @classmethod
    def poll(cls, context):
        return (getattr(context, "space_data", None) is not None
                and getattr(context.space_data, "type", "") == "VIEW_3D")

    def execute(self, context):
        shading = context.space_data.shading
        scene = context.scene
        if collision_view_on(context):
            previous = scene.get(_PROP_PREVIOUS, "")
            shading_type, _sep, colour = str(previous).partition("/")
            shading.type = shading_type or "SOLID"
            if colour:
                shading.color_type = colour
            del scene[_PROP_PREVIOUS]
            return {"FINISHED"}
        scene[_PROP_PREVIOUS] = "%s/%s" % (shading.type, shading.color_type)
        shading.type = "SOLID"
        shading.color_type = _VIEW_COLOUR
        return {"FINISHED"}


CLASSES = (
    DKR_OT_set_face_collision,
    DKR_OT_select_collision_risks,
    DKR_OT_collision_view,
)
