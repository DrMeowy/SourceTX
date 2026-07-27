# SourceTX current status

Current firmware: v0.87.

## Working baseline

- Model select, rename, copy/paste, reset, templates, and per-model timer.
- Unified Channel Map with explicit GPIO/function/AUX/output routing.
- Calibration, dead zone, reverse, endpoints, trim, rate, expo, throttle curve,
  steering speed, throttle hold, failsafe profile, and bounded mixes.
- Dashboard channel-position bars use empty/half/full semantics for low,
  neutral, and high, matching two- and three-position controls.
- Expo has a live response graph; the five-point throttle curve supports direct
  touch dragging, 5% adjustment buttons, and one-touch linear reset.
- Per-model brake ABS provides an adjustable brake trigger, release depth, and
  2-20 Hz pulse rate while preserving throttle safety override priority.
- Simple discrete settings change directly in their list instead of opening a
  separate one-value screen, including reverse, timer mode/start, boot, units,
  switches, alarms, and feedback toggles.
- Dashboard, touch channels, channel/input monitors, servo view, alerts,
  diagnostics, themes, battery settings, system settings, and About/reset.
- ExpressLRS device discovery and acknowledged parameter/command controls.
- Runtime channel-pipeline supervision and output safety locks.
- CRSF UART health, parser error, reconnect, and receive-buffer diagnostics.
- Standard CRSF link-statistics and receiver-battery telemetry, including
  sustained link-loss/low-link-quality alarms and session minimums.
- Verified NVS writes with last-known-good recovery for models, transmitter
  settings, global input mapping, and per-model touch controls.
- Storage generation 9 migrates generation-8 models in place and initializes
  Brake ABS disabled without changing existing model behavior.
- Dual 1.81 MiB application slots prepared for a future authenticated updater.

## Hardware boundaries

- Sound and vibration settings remain driver placeholders until hardware pins
  and parts are fitted.
- Firmware updates are USB/PlatformIO only. Dual slots are present, but no
  network listener, unauthenticated upload endpoint, or automatic update action
  is installed.
- Failsafe values are local profiles until receiver synchronization and
  acknowledgement are implemented.
- Boot validation and automatic rollback are not enabled until the signed or
  authenticated update transport is implemented and hardware-tested.
- SourceTX-to-ELRS model-ID transmission is deferred; current model selection
  does not alter the module's receiver/model-match identity.

## Next engineering priorities

1. Add deterministic native tests for routing, calibration, curves, mixes,
   storage migration/recovery, and CRSF packing/parser edge cases.
2. Add settings/model export-import once a deliberate external transport is
   selected; keep schema validation and atomic restore mandatory.
3. Add receiver-acknowledged failsafe synchronization.
4. Add an authenticated update transport, boot validation, and tested rollback
   on top of the prepared dual-slot layout.
5. Continue splitting `MenuManager`, `UiManager`, `ModelManager`, and
   `BasicSettingsEditor` as those responsibilities are next modified.

Do not expand ELRS behavior unless hardware testing identifies a concrete
missing or incorrect parameter flow.
