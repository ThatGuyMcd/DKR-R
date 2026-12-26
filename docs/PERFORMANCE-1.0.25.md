# DKR-R stability and frame pacing

## What changed in 1.0.25

The two Windows reports ended at the same copy into an unmapped upload buffer. One ran out of memory during an exceptionally large workload. The other lost the Direct3D device during a resize. The original reason for device removal is unknown. An interrupted list can miss the normal end-of-frame reset. The reports do not establish which asset or command first caused that interruption.

1. Check mappings before submitting a copy. Undo earlier successful mappings if a later mapping fails.
2. Validate ranges before multiplication, check capacity, and replace a buffer pair only after allocating both buffers and their views.
3. Discard rejected work on the producer cursor. Bound growing draw data separately from the instruction budget.
4. Record device loss and stop failed rendering. A real device removal can still require restarting the game. Never mark failed GPU work complete.
5. Bound per-buffer growth, reserve some video memory for uploads and render targets, and handle small batches without waking the upload thread. Reserve timed recording storage before a run.
6. Log the first backend failure and affected allocation size where available. Record scene and draw counts for rejected tasks. Keep private recordings and dumps off public issue threads.
7. Exercise oversized inputs, allocation and mapping failure, repeated shutdown, HD packs, timed play and custom tracks. Compare against a fixed run and the previously released game.
8. Check Windows and both Linux architectures, the two browser engines and mixed online startup. Preserve game clocks, replay bytes, saves, network identities and the older Compatibility Mode engine.

## Performance work after the hotfix

Treat game updates, submitted pictures and physical display timing as separate measurements. The simulation target is 30 Hz. Modern presentation at 60 Hz has 16.67 ms per picture. A repeated picture can hide a missed game update. A successful queue submission alone cannot measure scanout.

| Priority | Work | Evidence required before wider rollout |
| --- | --- | --- |
| 1. Establish the regression | Run 1.0.24 and 1.0.25 on the same Steam Deck at 1280×800, fixed power, refresh rate and thermal state. Compare the native AppImage with the same game and graphics settings. Include stock Ancient Lake, Ancient Lake DS and the most expensive installed custom track. | Collect one cold start and three warm runs per scenario. Record the median, 95th and 99th percentile, worst interval and number over 40 and 66.67 ms. Keep loading screens separate. |
| 2. Locate stalls | Capture a normal lap, a leaderboard attempt with and without a ghost, a replay, a hub transition and a crowded race. Repeat with and without HD textures. Correlate spikes with audio underflow, storage, shader compilation, draw submission, GPU completion, overlays and online stalls. | Use the existing DKR_RENDER_BENCHMARK_TRACE with an absolute output path for short development captures. Match simulation_tick, display_list_begin, display_list_done, draw_begin, draw_done, present_submit and present_return. Repeat without tracing using the Deck overlay to measure observer cost. |
| 3. Speedrunning | Profile checkpoint creation, ghost pose collection, the split overlay and end-of-race file writes. Move expensive persistence off the timed path only after measuring a spike. Keep a bounded queue and require finalization before accepting a submission. | Identical inputs, checkpoint hashes, splits, finish times and verification decisions for both US revisions. Include early quits, one-lap events and Full Game transitions. |
| 4. Graphics and mods | Measure shader misses, texture evictions, allocation peaks, geometry expansion and CPU/GPU wait time. Separate integrated graphics from dedicated VRAM. Test cold HD packs, ten enabled packs, repeated changes of course, window resize and device removal. | Memory reaches a plateau. No rejected valid lists, repeated upload failures or retained resources across 30 course changes. Check the original two affected machines and both graphics APIs where available. |
| 5. Frame scheduling | Compare small upload thresholds on the Deck. Check contention with input, audio, file and notification workers. Only change the busiest measured stage. Keep fences and controller sampling intact. | Target 30 simulation updates per second in active racing. Investigate any recurring interval above 40 ms and every gap above 66.67 ms. Roll back changes that worsen repeatable tail latency. |
| 6. Browser | Profile Accurate and Modern separately. Include memory growth, worker messages, texture upload, first-load compilation, high refresh, focus loss and resume. Exercise the same stock and custom routes where supported. | Report long tasks, missed animation frames, memory peaks, audio underflows and input latency for each engine. Verify worker isolation, offline storage and both ROM contracts. |
| 7. Sustained load | Repeat a 30-minute race and hub loop with eight drivers, spectators, voice enabled using silent test sources, and representative mods. Compare local runs against controlled delay and loss. | No replay divergence, silent client resets, runaway memory, steadily increasing queue depth or unexplained stalls. Record clock speeds and temperatures throughout. |
| 8. Release gate | Publish the measurements by hardware, renderer and scene. Keep optional quality settings user controlled. Use the previous build as a rollback point. | Reject a change if it breaks valid content, changes gameplay or verification, or has a repeatable regression. A desktop pass cannot certify handheld performance. |

## Initial desktop comparison

A short muted Windows sample used the Accurate profile, 1× scale and a 30 Hz target. The first 150 events were excluded, then 999 intervals were compared. These are CPU timestamps at return from presentation. The runs used the same automated driver. They are a baseline for investigation, insufficient to establish a speedup.

| Build and course | Mean interval | 99th percentile | Longest | Over 40 ms |
| --- | ---: | ---: | ---: | ---: |
| 1.0.24 Ancient Lake | 33.334 ms | 36.053 ms | 39.578 ms | 0 |
| 1.0.25 Ancient Lake | 33.332 ms | 36.709 ms | 39.109 ms | 0 |
| 1.0.25 Ancient Lake DS | 33.334 ms | 36.620 ms | 37.300 ms | 0 |
| 1.0.25 Ancient Lake, second run | 33.336 ms | 35.972 ms | 37.784 ms | 0 |

The stock runs matched at updates 600 and 1,200. The first 1.0.25 stock run had a 0.656 ms higher 99th percentile than 1.0.24. The second was 0.081 ms lower. Repeat under controlled thermal conditions on the Deck before attributing the difference to an implementation change.

The second stock trial completed three laps at update 2,534. A separate 48-second Windows Modern launch used 4× internal scale and a 120 Hz display with ten HD packs including Sr.gu's pack plus the bundled backgrounds. It handed off 1,412 tasks with no overflow or mismatch. That launch tested resource pressure. A full HD race and a real driver reset still need separate checks.
