# Create scenery in Track Lab

### Roads, shortcuts and imported scenes

In **Installed Mods → The Lab → Track Lab**, select a road section to add
bends. Select a shortcut to edit its intermediate points, widths and walls.
Keep its entrance and exit connected to the main road. On eligible generated
roads, choose per-lap AI routing to let racers take different paths offline.
Custom meshes, loops and manual racing lines restrict automatic routing.

For a complete scene choose **How to import a scene**. Keep one Wavefront
OBJ with its MTL files and relative diffuse texture folders, either on disk
or in one ZIP. Check the preview for missing materials, scale and collision.
Keep the artwork with the project. Complex shader graphs do not transfer.

Use **Included Magic Codes** to review packages and settings before export.
Share the complete ZIP. The recipient can review the code and approve one
offline race. Approval does not enable codes in unrelated races. Never
approve code you do not trust. See also [local Agent Mode](LAB_AGENT.md).

Open **Installed Mods → The Lab → Open Track Lab** in the Windows or Linux launcher. Open a course and choose **Objects → Scenery**.

## Place your first prop

1. Pick a preset from the asset list. Drag it onto the course and position it beside the road.
2. Select **Edit in Model Studio** to change its shape or colour. Choose **Make unique** first if you only want to change this copy.
3. Save the project and use **Check** before driving the course. Check the approach from both directions and leave room for racers.

## Create a reusable asset

- **Create 3D model** starts with a shape. Add parts or draw a freeform profile. Select an object, vertex, edge or face to edit. Choose an image or course tile under **Texture**, apply it and adjust the UVs to position it on the surface. Use **Paint** to brush colour onto vertices.
- **Create billboard** makes a decorative panel without collision. Choose **Object** to cover the whole sign, select your artwork and choose **Texture → Apply texture**. Each view turns the panel towards its own camera, including in local split screen.
- **ROM objects** shows previews from a supported local ROM. Open a local copy to edit its shape, colours or materials. Textured models retain their original texture slots and UVs.

Choose **Create and place** when the asset is ready, then pick a spot on the course.

## Controller shortcuts

| Action | Xbox layout |
| --- | --- |
| Aim and select | Press **X** to aim, move the left stick and press **A** to select. |
| Inspect the asset | Orbit with the right stick. Press **Y** to frame the asset. |
| Edit or paint | Change selection mode with the D-pad. Hold **A** with the paint brush active. |
| Move between panels | **L3** focuses tools, **R3** focuses properties and **B** returns to the panels. |

## Test and share

Save the editable project before building a race ZIP. **Check** identifies missing assets and course limits. Start a local drive on **Test**. For two local racers, enable the course and choose **Tracks → Custom Tracks** from the regular game menus. The editor's automatic drive starts one racer.

A ROM billboard stores a sprite reference and fallback texture. The desktop renderer can read the first frame from each player's supported ROM during offline races, online races and replay playback. A missing or unsupported sprite uses the fallback. Use your own artwork for a consistent sign across clients.

Keep stock 3D model edits in the local project. Replace those models with your own assets before export. If a source is missing, reopen the matching ROM or use **Replace with chosen model**. Check the result and save again.

The race ZIP contains compiled scenery. Keep the project for future edits. Submit a community course as a request for staff testing and review before it can be listed in the Mod Library.
