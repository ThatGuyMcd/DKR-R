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

## Restricted hardware comparison for the second candidate

The baseline was the first 1.0.25 draft at `aa013db`. The second build reuses unchanged live splits and equivalent shader variants, observes CPU affinity when allocating workers, and limits phase correction after a late presentation. Game clocks and replay checks are unchanged. The initial window now fits smaller desktop work areas.

The table uses the 99th percentile of consecutive CPU timestamps in milliseconds. A lower number means fewer long intervals. Each sample excludes the first 125 intervals. The two columns show the first draft and second candidate in that order. Display scanout, game updates and CPU returns from presentation are separate measurements.

| Workload | Simulation p99 (ms) | Presentation return p99 (ms) | Presentation gaps over 40 ms |
| --- | ---: | ---: | ---: |
| Restricted Linux, Ancient Lake | 33.77 → 33.51 | 41.02 → 36.21 | 10 → 0 |
| Restricted Linux, Ancient Lake DS | 33.54 → 33.48 | 36.97 → 35.74 | 2 → 0 |
| Windows, Direct3D 12, Ancient Lake | 34.53 → 33.74 | 36.03 → 36.62 | 0 → 0 |
| Windows, Direct3D 12, Ancient Lake DS | 34.56 → 33.75 | 35.73 → 35.73 | 0 → 1 |
| Windows, CPU software, casual startup | 62.33 → 64.98 | 54.85 → 55.96 | 8 → 8 |
| Windows, GPU-assisted software, casual startup | 34.74 → 33.79 | 35.98 → 36.61 | 0 → 0 |
| Windows, Vulkan Modern, casual startup | 34.72 → 33.82 | 17.54 → 17.56 | 0 → 0 |
| Windows, Vulkan Modern, ten HD texture packs | 34.94 → 33.80 | 17.70 → 17.69 | 0 → 0 |

Linux ran under WSL with a 1280×800 virtual display, four logical CPUs, a CPU quota of 325% per 10 ms and a 4 GiB memory pressure threshold. Mesa used two software raster threads. The table uses paired 32-second samples with a warmed driver cache and other build jobs stopped. Other runs varied under load. In particular, a separate warm stock test reached 43.57 ms p99. The first stock draw still took over three seconds with an empty cache. The 4× Modern casual startup stress case forced through the same CPU driver reached 15.25 and 15.58 presentations per second. Window sizes changed, so these figures cannot isolate the effect of the renderer changes.

Windows used four logical CPUs and the original graphics device where applicable, with 24 seconds per sample. Both time trials ran at 30 updates per second. Casual startup covers the opening sequence only. A muted three-lap recording verified on both systems through update 2,534. Eight isolated clients matched their starting state and remained connected during a 55-second check.

In an isolated split-list test, building the upcoming All Trophy Races route and copying ten rows 100,000 times took a median 38.32 ms across five runs. Reusing unchanged rows took 3.34 ms. This saves a small fraction of a millisecond per frame. Both Web engines reached offline gameplay in muted Chrome. Browser input and badge tests matched the previous output for 255 controller states and 308 badge messages.

The results do not establish a universal speedup. The Windows 99th percentile improved for game updates on several paths while presentation results were mixed. Further testing needs a physical Steam Deck, repeated runs under thermal load, actual display timing and longer multiplayer races.

## Follow-up on renderer frame pacing

Compared with the earlier v1.0.25 draft (`fbffeb3`), repeated shader requests and completed lookups now share a small cache for one rendering pass. Pending lookups can retry. The tests below measure time between presentation returns after excluding the first 125 intervals. The display itself may have different timing.

| Restricted Linux time trial | Previous p99 | Updated p99 | Intervals over 40 ms, previous → updated |
|---|---:|---:|---:|
| Ancient Lake | 35.85 ms | 35.39 ms | 0 → 0 |
| Ancient Lake DS | 36.56 ms | 37.04 ms | 3 → 0 |
| Clockwork Canopy | 38.03 ms | 37.76 ms | 3 → 2 |

The three updated samples averaged 30.00 game updates per second. A three-lap recording passed all gameplay checks on Windows and Linux through update 2,534. The Linux cold-cache run still had a 453 ms gap. A warm repeat averaged 30.00 Hz with a longest gap of 58 ms. High internal resolutions on software Vulkan remain expensive.

On Windows, casual play with the bundled CPU renderer now prepares common title shaders in advance when at least four logical processors are available. Set `DKR_CPU_TITLE_PREP=0` to opt out. In two 24-second startup samples of the same package, the longest measured gap was 265 ms with preparation disabled and 52 ms with it enabled. The p99 was about 41 ms in both cases. The GPU control averaged 59.93 presentations per second and did no CPU shader preparation. These are short samples on restricted hardware.

## Cold starts and live texture changes

The next revision primes single-sample Vulkan pipelines for offline sessions on Windows and Linux with at least four available logical processors. Casual GPU sessions request 18 shared race keys. Time trials request 43 keys observed across three tracks. The current device compiles each pipeline. Unrecognized keys take the normal rendering path. Hardware rendering never waits for these jobs. The software rasterizer can finish native shader preparation during loading, with a 2.5-second wait limit. To compare with on-demand compilation, launch with `DKR_RASTER_WARMUP=0`.

These 26-second cold-cache samples compare the previous draft at `b5b9447` with this revision. Both used the same four-CPU Linux restriction described above. The older build used two Lavapipe threads and the new default used three. The longest interval includes the opening frames, measured between presentation returns. Game update rates omit 125 startup intervals as above.

| Track | Previous worst | Updated worst | Updated game rate |
|---|---:|---:|---:|
| Ancient Lake | 418 ms | 42 ms | 30.00 Hz |
| Ancient Lake DS | 218 ms | 42 ms | 30.00 Hz |
| Clockwork Canopy | 612 ms | 55 ms | 29.76 Hz |

The software driver spent 1.75–2.01 seconds finishing preparation during startup in these samples. On Clockwork Canopy a later slow frame coincided with display-list decoding and workload waits. The renderer still has frame-time variation under load. This test uses CPU rasterization and does not measure a physical Steam Deck GPU.

Texture preparation now shares decoded PNGs across reloads. The custom and built-in image caches each retain up to 64 MiB of encoded and decoded payloads, in addition to active uploads and driver resources. Speculative reads stop at a time or memory budget. Other files continue to stream. Reordering or changing packs still resolves paths and checks the actual file contents.

In a muted Vulkan test with generated mipmaps, installing the initial built-in menu took 173 ms. Four subsequent switches adding and removing Sr.gu’s HD pack reused all six menu textures and took 0–1 ms per installation. This measures the renderer's install step after background preparation. The test also checked the progress display during a deliberately blocked three-second upload.
