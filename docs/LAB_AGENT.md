# Agent Mode in The Lab

For an agent, use **Copy Agent Instructions** and add your request at the end.
The prompt contains a private one-time invitation. For the local command-line
client use **Copy Invitation Only** instead. Never post either in a public chat.

Run a local client on the same Windows or Linux desktop. No account, network port or model subscription is needed. The included client demonstrates edits and accepts JSON lines from a local agent. It doesn't choose a design for you.

1. Open **Installed Mods â†’ The Lab**. In Track Lab, open a course with portable scenery. In CMC Lab, open a graph project and choose **Blocks** or **Settings**.
2. For a walkthrough, choose a new **First lap** course or a new **Start from scratch** graph. Run `python scripts/lab_agent.py --build-demo` (use python3 on Linux). Choose **Agent Mode â†’ Copy Invitation Only** inside the project. Paste into the hidden prompt. Keep the invitation private.
3. Match the six digits on both screens. Choose **Allow edits** only if they match. Watch the demo assemble a six-block graph with a banana setting or place two palms and a boulder. It undoes and redoes the last change. Use `--demo` for a single numeric setting or road edit instead.
4. **Pause** holds incoming work. **Activity** shows recent steps. **Take Over**, Escape or controller Back ends access, including any waiting instructions. Review the draft and use Undo or Save. Track Lab pauses automatic saves for these edits until a manual save. Leaving Track Lab also saves, so undo unwanted changes first.

## Connect a local agent

Omit `--demo` to receive a discovery reply and send one JSON object per line. Read each reply before sending the next command. A trusted parent may pass the invitation on the first line of a private input pipe with `--stdin`. Never put it in arguments or logs.

```json
{"action":"snapshot"}
{"action":"track.nudge","args":{"point":0,"axis":"y","delta":80}}
{"action":"undo"}
{"action":"redo"}
```

In CMC Lab, use e.g. `{"action":"cmc.setting","args":{"index":0,"value":7}}`. Use the zero-based indices returned by discovery. The summary and cmc.setting expose the first twelve supported integer settings. Query individual entries by index for the full list. Use their displayed limits. Road offsets are nonzero integers from -100 to 100 on x, y or z. Undo and redo only operate on edits in this session. Revisions count all successful changes including undo and redo.

The client wraps these commands in protocol v1. Local message boundaries use a Windows named pipe or Linux abstract Unix sequenced packet socket. The invitation is endpoint.key with two random 32-hex values. Send a JSON object with v, key and a six-digit integer code. After approval the ready reply supplies editor, project, step and revision. Echo editor and opaque project, increment step for every request, and use the last acknowledged revision. Include v, action and args (empty object when unused). Replies identify the same project and step with status ok, applied or rejected. Malformed envelopes revoke access. Maximum 4096 bytes per message, 64 changes, one request per 750 ms, 90 seconds idle and ten minutes total.

Selection commands move the live view without changing revision or history. Send `{"action":"request.review"}` to pause new commands and offer a handoff. A `requested` reply means the player has been asked, never that anything was approved. **Review and take over** disconnects the agent and opens the normal checks page. **Keep editing** resumes the session. No save, export, build or test runs automatically.

One invitation grants access only to the displayed draft. There are no arbitrary file, build, execution, account or publication commands. Source and mesh edits require the separate grants below. Switch projects manually and pair again.

## Authoring commands

Use `snapshot` with empty arguments for the current state. Query individual entries with e.g. `{"action":"snapshot","args":{"collection":"catalog","index":0}}`. Indices start at zero. Recheck indices after deletion or Undo. Keep one request in flight. Use the returned block ID when making connections.

### CMC Lab

Collections are catalog, graphs, nodes, edges, variables and settings. Catalog entries give typed sockets, parameters, choices and development requirements. The active graph is the one shown. Start from scratch has one boot event. Add only events needed for your design. Use the normal Checks page after Take Over for compiler validation.

| Action | Arguments |
| --- | --- |
| graph.remove | index of an empty graph. Keep at least one graph. |
| node.select | id of an existing block to highlight |
| graph.create / graph.select | id for a new graph, or index to switch |
| node.add / node.move | type for add or id for move, plus x and y from 0 to 10000 |
| node.remove | id, removes attached wires |
| node.param / node.literal | id, key, value. Null clears a literal. Disconnect a wired input before setting its literal. |
| wire.connect / wire.remove | from, out, to, in. Use exact node IDs and port names. Connecting replaces the input literal. |
| variable.rename | id and name. Updates readers and writers across graphs. |
| variable.remove | id of an unused variable |
| variable.set | id and numeric value |
| setting.range | id, min, max and value for an existing numeric option |
| variable.add | id and numeric value |
| setting.add | id, min, max and value, all numbers integral |

Example: `{"action":"node.add","args":{"type":"racers","x":520,"y":80}}`. The client source includes the complete graph recipe. No source scripts or project trust options are editable through this interface.

### Track Lab

Collections are points, models and copies. Discovery lists starter names in index order. Use portable models already in the project or the built-in starter shelf.

| Action | Arguments |
| --- | --- |
| track.select / scene.select | point for a bend or index for a scenery copy |
| track.insert | point after which to insert a bend. Defaults to the midpoint. Accepts the same overrides as track.edit. |
| track.remove / track.smooth | point. Keep at least four bends. |
| track.edit | point and one or more of position, width, bank, lane or surface |
| scene.place | starter index or model ID, plus position |
| scene.edit | index and one or more changed fields |
| scene.duplicate | index and optional changes. Default offset is 100 on X. |
| scene.remove | index |

Road positions are absolute XYZ triples within Â±30000. Gated courses also support width 250â€“2250, bank Â±180 degrees, racing line offset (lane) up to a quarter of the width and the same surface IDs as the editor. The road regenerates after each edit. For example, `{"action":"track.insert","args":{"point":2,"width":800,"bank":12,"lane":40}}`. Add bends within the 127-sample budget. Use undo before taking over if needed.

Scenery fields include position (XYZ Â±30000), rotation (XYZ degrees Â±360), scale (XYZ magnitudes 0.01 to 100), tile (-1 for original), surface (-1 inherited, 0â€“18, 255 decorative), and starter or model for replacements. Each XYZ value is a three-number array. Example: `{"action":"scene.place","args":{"starter":0,"position":[2800,0,0]}}`. Authored mesh courses keep their road lock. Review clearances and run the regular export checks manually.


### Track Lab mesh grant

Choose **Mesh â†’ Agent Mode** for a separate session. Road and scenery commands are unavailable here. A manual edit locks automatic road generation just as a hand edit does. Regenerating from the route later can replace your manual work.

Use snapshot collections `faces` and `vertices` with a zero-based index. Each face returns three vertex indices, tile and surface. Each vertex returns position and UV. Edits use the current revision. Read the new selection after topology changes.

| Action | Arguments |
| --- | --- |
| mesh.select | face index, no history change |
| mesh.split | face index, adds a centre vertex and two triangles |
| mesh.extrude | face index and signed distance between âˆ’1000 and 1000, magnitude at least 0.001 |
| mesh.vertex | vertex index and one or more of position (XYZ Â±30000), u and v (Â±128) |
| mesh.face | face index and a course tile index or editor surface ID, or both |

Use the key `index` for every index above. For example, `{"action":"mesh.split","args":{"index":0}}`. Shared vertices affect all touching faces. Check collision and driving before distributing a course.

### CMC Lab source grant

Open a source example in SDK 2.2. In **Files**, select **main.c** and choose **Agent Mode**. This lets the paired client read and edit only this draft's main.c. The installed example stays unchanged. Pair only if you are comfortable sharing that entire file with the local client.

Use `{"action":"snapshot","args":{"collection":"source","index":0}}` and continue at the returned next byte offset until done. Each chunk is at most 512 bytes. Use `source.replace` with a UTF-8 byte offset, exact before text and replacement after text. Each side is limited to 1536 bytes within the normal message limit. An empty before inserts text. The draft must stay within 256 KiB.

```json
{"action":"source.replace","args":{"offset":0,"before":"","after":"/* Review this draft */\n"}}
{"action":"request.review"}
```

Review returns to Files. Review all code, including changes outside the highlighted line. The agent cannot save, compile, approve or execute it. Each edit clears the prior compilation acknowledgement.

### Portable scenery and handoff

In the regular Track Lab grant, use snapshot with collection vertices or faces, index and copy (placed instance index). model.vertex, model.face, model.split and model.extrude accept the matching mesh arguments plus copy. Positions are model-local. Shared models are duplicated for the selected instance on the first successful edit. The road mesh stays unchanged. Local ROM models are excluded.

Both labs accept request.save, request.export, request.test and request.review with empty arguments. Track Lab also accepts request.preview and CMC Lab accepts request.build. A requested response acknowledges a prompt only. Review and take over disconnects the agent before showing the player the relevant review page. Source stays on main.c for review. The player performs any save, export, compilation or test under the normal rules. Keep editing dismisses the request.

For ordinary read and edit commands the last byte-identical request may be retransmitted on the same connection to retrieve its original receipt without repeating the edit. Do not resend with changed arguments or after another step.

### Source selection and review

Within the main.c grant, source.select takes a UTF-8 byte offset in offset. It moves the highlight without changing undo history. Discovery and empty snapshots include sha256 of the current UTF-8 source. Pass this digest as sha256 with source.replace to require a whole-draft match in addition to the mandatory before text and session revision. The paired editor shows the last changed span before and after each replacement, undo or redo. This is a single-step comparison. Always review the entire source after taking over before compiling.

### Gameplay objects and option bindings

The regular Track Lab grant lists objects (count), selectedObject and available objectTypes. Use snapshot with collection objects and index. object.select and object.remove take index. object.place requires type and absolute XYZ position including lift (Â±30000). object.edit takes index and changed fields. Optional yaw is in degrees (Â±180) on starts, nests, deposits, loop triggers and zippers. Use value for balloon colour (0â€“4) or zipper type (0â€“2). Player slots use the first free slot. Re-read indices after removal. Run course checks before exporting.

CMC graph setting.rename takes id and name (new ID), updates matching setting parameters across graphs and preserves custom display labels. Changing an ID can break existing player configuration. setting.remove takes id and refuses bound options. Remove reader and writer blocks first. Undo restores the whole edit.
