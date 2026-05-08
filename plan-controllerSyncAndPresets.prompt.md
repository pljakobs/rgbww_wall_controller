## Plan: Controller Sync And Presets

Add a controller-focused data flow on top of the existing mDNS discovery, app-data schema, and UI navigation stack. Reuse Controllers plus mdnsHandler for discovery, persist the selected controller across reboot, fetch groups/scenes/presets through a single `/data` pipeline, and add two new UI flows: controller selection and controller-specific preset swatches. Keep the existing architecture direction intact by putting network/data logic into services, canonical state into UiStateStore, and rendering into presenter-backed screens.

**Primary instability drivers to design around**
1. LVGL raw pointer lifetime bugs are a major source of instability. Raw widget pointers and callback targets must not outlive the owning screen/object graph; avoid storing bare LVGL object pointers across async boundaries, deferred work, or service/presenter layers where ownership is unclear.
2. Interrupt-context violations are a major source of instability. UI work, logging-heavy paths, network side effects, and any code that may touch LVGL or non-ISR-safe platform APIs must stay out of ISR context and be deferred onto the normal task/event path.
3. This feature should reduce, not increase, exposure to those failure modes: services publish plain data into UiStateStore, presenters update widgets only while their screen is alive, and networking/discovery callbacks must never directly mutate LVGL state.

**Implementation-ready assumptions**
1. This pass is HTTP-first. The panel should implement controller sync over HTTP endpoints and not depend on WebSocket support. The webapp uses WebSocket opportunistically for interactive actions, but controller sync and preset browsing can be implemented cleanly with HTTP alone.
2. `/data` is the canonical read source for controller-local `groups`, `scenes`, and `presets`. The panel should treat `GET /data` as the primary sync entry point.
3. `/info?v=2` is the preferred metadata endpoint for controller identity or capabilities that are not guaranteed to be present in `/data`, with `GET /info` as a compatibility fallback when `v=2` is unsupported.
4. Only one in-flight HTTP request per controller should be allowed at a time. The reference client explicitly serializes requests per controller IP to avoid overwhelming smaller devices; the panel sync layer should mirror that behavior.
5. Transport handling should be normalized behind a small client abstraction that returns a consistent result shape, for example success payload plus error classification plus HTTP status. UI/presenter code must not inspect raw transport errors directly.
6. For this feature slice, reads are the priority. Chunked `POST /data` behavior should be captured in the client design now because the reference client already relies on it, but implementing write-back flows can remain out of scope unless needed to persist selection remotely.
7. The frontend store model keeps sync progress and failure state in runtime store state, not in persisted cfgdb. For the panel, persist selected controller and synchronized data, but keep `syncInProgress`, `lastSyncSucceeded`, and `lastSyncError` in `UiStateStore` or service state rather than `app-data.cfgdb`.

**API usage rules derived from the reference client**
1. Queue requests per controller IP. If discovery churn, startup sync, and manual controller selection overlap, they must serialize rather than run concurrently against the same target.
2. Treat `404` as an unsupported-endpoint or older-firmware signal and stop retrying that endpoint.
3. Treat `429` as rate limiting and retry with exponential backoff.
4. Treat timeout and transport failures as retryable up to a bounded limit.
5. Treat other `>=400` responses as hard API errors, and preserve any JSON/text error body for logs and diagnostics.
6. If the panel later needs to send large `POST /data` or `POST /config` payloads, chunk them to about 1200 bytes with a short delay between chunks. For `/data`, preserve sparse selector semantics such as per-item patches keyed by `id` and append-style `[]` batches.
7. Keep endpoint selection conservative for the first implementation: `GET /data` for sync payloads, `GET /info?v=2` then `GET /info` for metadata fallback, and no speculative calls to less stable endpoints.

**Proposed implementation shape**
1. Add a small `ControllerApiClient` under `app/` as the only place allowed to know about endpoint paths, retries, timeouts, fallback rules, and future chunking behavior.
2. Add a `ControllerSyncService` above that client to own controller selection, startup sync, manual resync, persistence into app-data, and publication into UiStateStore.
3. Keep discovery in `AppWIFI` plus `mdnsHandler`; they provide controller candidates, while `ControllerSyncService` decides when to fetch and when to switch active controller state.
4. Keep UI screens passive. They should render controller list and preset state supplied by presenters and emit user intents only.

**Recommended result contract**
1. Standardize client responses around `{ ok, status, data, errorType, errorMessage }` or the C++ equivalent so services can branch cleanly on `not-found`, `rate-limited`, `timeout`, `transport`, and `http-error`.
2. Include raw response text or parsed error JSON in logs when available, but keep UiStateStore limited to user-relevant state such as `syncInProgress`, `lastSyncSucceeded`, `lastSyncError`, and `activeControllerOnline`.
3. Log endpoint, controller IP, retry count, and final status for failed sync attempts so field debugging is possible without stepping through UI code.
4. Any cross-layer callback contract should avoid passing long-lived LVGL object pointers. Pass value types, IDs, or store-owned snapshots instead, so async completion cannot target a destroyed widget.

**Steps**
1. Phase 1 - Stabilize the product data model.
Add explicit persisted state for the controller-driven workflow in `/home/pjakobs/devel/rgbww_wall_panel/app-data.cfgdb`: keep the existing `controllers`, `groups`, `scenes`, and `presets` arrays, keep the existing `sync-lock` entry only if shared `/data` compatibility requires it, and add a persisted `selected-controller-id` field. Do not persist runtime sync-status/error fields in cfgdb; those belong in service or UI state. This is foundational because every service and presenter needs a stable storage contract.
Status: done.
2. Define the canonical runtime model that sits above app-data. Add controller, preset, group, and scene view-model types plus selected-controller state to `/home/pjakobs/devel/rgbww_wall_panel/src/ui/UiStateStore.h`. Include setters that diff values before notifying presenters so the new screens fit the existing event-driven render policy. Add sync-facing state now as well: `syncInProgress`, `lastSyncSucceeded`, `lastSyncError`, and `activeControllerOnline`.
Status: done.
3. Phase 2 - Add controller transport and sync services.
Create `ControllerApiClient` under `/home/pjakobs/devel/rgbww_wall_panel/app/` as the transport boundary. It should implement `getData(controller)`, `getInfo(controller)`, request serialization per controller, timeout/retry policy, `info?v=2` fallback, and a normalized result type. Then create `ControllerSyncService` above it to own selected-controller resolution, startup sync, controller-switch sync, persistence into app-data, and publication into UiStateStore.
Status: done for startup/read-side sync. Controller-switch UI intent is still pending.
4. Reuse `Controllers` and `mdnsHandler` from `/home/pjakobs/devel/rgbww_wall_panel/app/controllers.h` and `/home/pjakobs/devel/rgbww_wall_panel/app/mdnsHandler.h` for online host tracking only. Do not let discovery code fetch `/data` or mutate UI state directly.
Status: done. Discovery remains in `AppWIFI`/`mdnsHandler`; binder now notifies the sync service without moving fetch logic into discovery code.
5. Startup selection rule: on boot, prefer the persisted selected controller if it is present and online; otherwise fall back to the first reachable discovered host. If a saved controller exists but is offline, keep that persisted value until a replacement controller completes a successful sync.
Status: done.
6. Add explicit startup sync orchestration in `/home/pjakobs/devel/rgbww_wall_panel/app/application.cpp` or a new bootstrap-side coordinator: once WiFi is connected and mDNS discovery has produced at least one controller candidate, trigger initial `/data` sync from the chosen controller, persist the resulting groups/scenes/presets snapshot, and publish the selected controller into UiStateStore. Keep this orchestration in bootstrap/composition, not in screen code.
Status: done.
7. Phase 3 - Extend networking integration without breaking current flows.
Update `/home/pjakobs/devel/rgbww_wall_panel/app/networking.h` and `/home/pjakobs/devel/rgbww_wall_panel/app/networking.cpp` only where necessary to expose the existing controller registry and discovery lifecycle cleanly to the new sync service. Do not bury `/data` fetch and app-data persistence inside AppWIFI itself; AppWIFI should remain the connectivity/discovery boundary.
Status: done via binder/composition wiring, without moving fetch logic into `AppWIFI`.
8. Phase 4 - Add controller-selection UI flow.
Create a new `ControllerSelectionScreen` under `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/` that lists discovered controllers with enough metadata to choose between them (name, IP, online/offline). Add a presenter to map UiStateStore controller state onto this screen and emit an intent when the user selects a controller. Selecting a controller should update the persisted selected-controller-id, trigger a `/data` sync for that controller, and only then refresh dependent screens.
Status: done.
9. Wire controller selection into the existing navigation seams by extending `/home/pjakobs/devel/rgbww_wall_panel/src/ui/ScreenFactory.h`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/AppNavigator.h`, and the AppUi-facing callback surface. Prefer adding a dedicated menu entry from the existing main/burger flow rather than embedding controller selection into an unrelated screen.
Status: done.
10. Phase 5 - Add presets swatch screen.
Create a `PresetsScreen` (or `PresetSwatchScreen`) under `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/` and a corresponding presenter. The screen should render controller-local presets as color swatches and refresh when the selected controller changes. Mirror the intent of the reference in `/home/pjakobs/devel/esp_rgb_webapp2/src/components/cards/colorPickerSections/favoriteSection.vue` without copying its structure directly: prioritize a compact swatch grid, obvious controller context, and room for future grouping/filtering.
Status: done.
11. Define preset rendering and selection behavior explicitly before implementation: each swatch shows preset color and name; the screen title or header shows the selected controller; changing controller invalidates the currently shown swatches and repopulates from the synced `/data` payload; preserve a clean separation between read-only browsing and any future “apply preset” action.
Status: done for read-only browsing.
12. Phase 6 - Connect state propagation end-to-end.
Extend AppUi/AppNavigator/ScreenFactory so that controller list changes, selected-controller changes, and presets changes all flow through UiStateStore and presenters. Reuse the existing presenter pattern established by `/home/pjakobs/devel/rgbww_wall_panel/src/ui/NetworkInfoPresenter.h` rather than pushing state straight into LVGL widgets from services.
Status: done.
13. Phase 7 - Add sync and visibility guardrails.
Keep `/data` sync event-driven. On startup, sync once after a controller choice is resolved; on user controller switch, sync once for that controller; on controller discovery churn, only update the selection screen/controller list state unless the active selected controller disappears or changes. For presets rendering, apply the same visible-screen gating and diff-based updates already used for the network screen path. Ensure discovery events cannot start a second sync while one is already in flight for the same controller.
14. Add lifetime and ISR guardrails alongside the sync guardrails. Any deferred callback, timer, async network completion, or discovery notification that can reach UI code must first validate that the owning presenter/screen is still active, and ISR-originated events must be translated into task-context work items before touching logs, networking, app-data, or LVGL.
15. Phase 8 - Persist and restore selection coherently.
When a controller is selected, save its ID in app-data immediately after a successful sync so reboot restores a meaningful state. On boot, if the persisted controller is offline, fall back to the first reachable host but do not destroy the stored value until a new successful sync/selection is committed.
16. Phase 9 - Keep scope boundaries tight.
Included scope: controller discovery reuse, selected-controller persistence, startup `/data` sync, controller selection screen, presets swatch screen, presenter/state/store integration, and bootstrap orchestration. Excluded scope for this pass: editing groups/scenes/presets, distributed sync-lock logic, full scene/group browsing UI, preset apply/writeback semantics, and any deep framework extraction work.

**Implementation order**
1. Add app-data schema fields for `selected-controller-id` only, while keeping runtime sync status out of persisted cfgdb.
2. Add `ControllerApiClient` with result type, `GET /data`, `GET /info?v=2`, `/info` fallback, timeout handling, and bounded retries.
3. Add `ControllerSyncService` with startup selection, manual selection, persistence, and UiStateStore publication.
4. Extend UiStateStore and presenter-facing data types.
5. Wire bootstrap orchestration in `application.cpp`.
6. Add `ControllerSelectionScreen` and presenter.
7. Add `PresetsScreen` and presenter.
8. Add guardrails for in-flight sync suppression, stale controller handling, and user-visible sync errors.
9. Audit new code paths for two failure classes before merging: lifetime safety around LVGL object access and ISR-safety around any callback entry point.

**Non-goals for the first implementation**
1. Do not implement controller writes, preset apply, or remote mutation flows unless they are needed to unblock read-side sync.
2. Do not mirror the webapp's WebSocket action dispatch path.
3. Do not add generalized API support for unrelated endpoints beyond what controller selection and presets browsing need.

**Relevant files**
- `/home/pjakobs/devel/rgbww_wall_panel/app-data.cfgdb` — existing persistent schema already contains `controllers`, `groups`, `scenes`, and `presets`; add selected-controller persistence here.
- `/home/pjakobs/devel/esp_rgb_webapp2/src/stores/appDataStore.js` — reference for what is persisted in shared `/data` versus what remains runtime-only store state.
- `/home/pjakobs/devel/rgbww_wall_panel/app/application.cpp` — bootstrap/composition root; orchestrate startup controller choice and initial `/data` sync here or via a new bootstrap-side service.
- `/home/pjakobs/devel/rgbww_wall_panel/app/networking.h` — current AppWIFI boundary; exposes connectivity and discovery-adjacent hooks.
- `/home/pjakobs/devel/rgbww_wall_panel/app/networking.cpp` — existing WiFi and mDNS lifecycle; keep discovery integration here, avoid overloading it with UI logic.
- `/home/pjakobs/devel/rgbww_wall_panel/app/controllers.h` — current controller registry structure to reuse.
- `/home/pjakobs/devel/rgbww_wall_panel/app/mdnsHandler.h` — discovery service to reuse for controller list population.
- `/home/pjakobs/devel/esp_rgb_webapp2/src/services/api.js` — reference client for endpoint usage, sparse `/data` update shapes, payload chunking strategy, retry/backoff policy, timeout handling, and normalized API error semantics.
- `/home/pjakobs/devel/rgbww_wall_panel/src/ui/UiStateStore.h` — extend with controllers, selected controller, groups/scenes snapshot, and presets for the selected controller.
- `/home/pjakobs/devel/rgbww_wall_panel/src/ui/AppNavigator.h` — add navigation to controller selection and presets screens.
- `/home/pjakobs/devel/rgbww_wall_panel/src/ui/ScreenFactory.h` — add creation/wiring for the new screens.
- `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/MainScreen.h` — likely add menu intent/callback entry points that open controller selection and/or presets browsing.
- `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/NetworkInfoScreen.h` — useful reference for list/detail presentation patterns.
- `/home/pjakobs/devel/rgbww_wall_panel/src/ui/NetworkInfoPresenter.h` — reference presenter pattern to copy for new presenter classes.
- `/home/pjakobs/devel/esp_rgb_webapp2/src/components/cards/colorPickerSections/favoriteSection.vue` — external visual/reference pattern for preset swatch presentation.
- New likely files: `/home/pjakobs/devel/rgbww_wall_panel/app/ControllerApiClient.h`, `/home/pjakobs/devel/rgbww_wall_panel/app/ControllerApiClient.cpp`, `/home/pjakobs/devel/rgbww_wall_panel/app/ControllerSyncService.h`, `/home/pjakobs/devel/rgbww_wall_panel/app/ControllerSyncService.cpp`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/ControllerSelectionScreen.h`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/ControllerSelectionScreen.cpp`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/PresetsScreen.h`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/screens/PresetsScreen.cpp`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/ControllerSelectionPresenter.h`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/ControllerSelectionPresenter.cpp`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/PresetsPresenter.h`, `/home/pjakobs/devel/rgbww_wall_panel/src/ui/PresetsPresenter.cpp`.

**Verification**
1. Verify startup with no saved controller: after WiFi + mDNS discovery, the first reachable host is chosen, `/data` is fetched once, and local app-data receives groups/scenes/presets without duplicate writes.
2. Verify startup with a saved selected controller: when that controller is online, it is chosen ahead of other discovered hosts and its presets appear without manual reselection.
3. Verify fallback behavior: when the saved controller is offline, the app falls back to another reachable controller while preserving sane persisted state.
4. Verify controller selection UI: discovered controllers render correctly, online/offline state updates without full-screen churn, and selecting a new controller triggers exactly one `/data` sync.
5. Verify presets UI: the selected controller’s presets render as swatches, changing controller updates the swatches, and no stale swatches remain from the prior controller.
6. Verify request serialization: repeated controller changes or discovery churn never create concurrent `/data` fetches to the same controller.
7. Verify API fallback behavior: when `/info?v=2` returns `404`, the client retries with `/info` and still populates controller metadata.
8. Verify error handling: timeout and transport failures surface as retryable sync failures; `429` backs off and retries; other `>=400` responses are surfaced as hard failures with useful diagnostics.
9. Verify state ownership: services update UiStateStore only, presenters update widgets only, and no networking callback mutates LVGL objects directly.
10. Verify idle performance: hidden controller/presets screens do not consume render budget, and mDNS churn does not trigger repeated full presets redraws when presets screen is not active.
11. Verify lifetime safety: navigating away from a screen during discovery, sync, or retry cannot leave deferred work holding stale LVGL pointers or invoking widget updates after destruction.
12. Verify ISR safety: no ISR-originated path performs LVGL calls, non-ISR-safe platform calls, or heavy logging directly; all such work is deferred into normal task context.

**Decisions**
- Use a single `/data` endpoint as the source of truth for startup sync and presets sync.
- Prefer the persisted selected controller on startup; otherwise fall back to the first reachable discovered host.
- Persist controller selection across reboot.
- Keep discovery and connectivity in AppWIFI/mdnsHandler, but put `/data` fetch and persistence in a dedicated sync service.
- Reuse the current Navigator/Factory/Presenter seams instead of adding controller-specific logic straight into AppUi.
- Use HTTP transport only for this implementation slice; do not require WebSocket support.
- Mirror the reference client's per-controller serialization, bounded retries, and endpoint fallback behavior.

**Further Considerations**
1. API contract detail remains a risk: the plan assumes `/data` contains the groups/scenes/presets shape needed by the panel. Recommendation: confirm payload structure before implementation starts so the sync service can be typed correctly.
2. The sync client should not reinvent transport behavior blindly. Recommendation: use `/home/pjakobs/devel/esp_rgb_webapp2/src/services/api.js` to mirror proven behavior where it makes sense: request serialization per controller, chunked POSTs for large `/data` payloads, `info?v=2` to `info` fallback, and differentiated handling for timeout vs `404` vs `429` vs other HTTP errors.
3. Presets ownership needs a product rule if multiple controllers expose conflicting preset IDs/names. Recommendation: treat presets as controller-local in runtime state and avoid merging them globally in this pass.
4. Controller disappearance while selected needs a UX rule. Recommendation: keep the current selected controller visually marked but stale/offline until a successful fallback sync occurs, rather than silently clearing selection.
5. If the firmware-side HTTP helper already exposes retry or JSON parsing behavior, prefer wrapping it rather than duplicating transport code in multiple services. The important constraint is one controller-focused client abstraction, not a specific library choice.
6. The biggest non-functional risk is not the HTTP feature work itself but accidental reintroduction of two known crash classes: LVGL use-after-free via stale raw pointers, and ISR-context misuse. Recommendation: bias new interfaces toward value/state transfer, explicit screen ownership boundaries, and task-context deferral instead of direct callback-to-widget wiring.
7. The web frontend currently retains distributed-lock helpers, but its active one-shot synchronization path uses runtime sync state and a simplified sync service instead of persisting sync status into `/data`. Recommendation: mirror that separation unless multi-writer coordination becomes a real requirement for the panel.