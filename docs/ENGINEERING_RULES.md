# Transmitter Engineering Rules

## 1. Keep modules focused

- Do not grow large all-purpose source files.
- Split state/control logic, persistence, and LVGL rendering into focused modules.
- When an existing large file needs substantial work, extract the responsibility
  being changed instead of adding another subsystem to it.

## 2. Protect the working CRSF core

- Treat `CrsfProtocol.*` and `CrsfTask.*` as a protected working subsystem.
- Do not refactor or alter CRSF timing, frame packing, UART configuration, task
  priority, task core, inversion, baud rate, or GPIO routing for unrelated work.
- A CRSF change requires a demonstrated CRSF-specific problem, comparison with
  the known-working behavior, a clean build, and a hardware link test.

## 3. Build UI touch-first

- New menus use reusable LVGL cards with real clickable hit targets.
- Layouts must respond to `DisplayConfig.h` for the current 480x320 ST7796U
  screen and remain ready for the later touch-controller integration.
- Hardware buttons remain fully supported while touch is unavailable.

## 4. SourceTX firmware versioning

- Keep product name and version centralized in `include/FirmwareInfo.h`.
- Normal feature and maintenance releases increment by `0.01`.
- Large coordinated feature releases normally increment by `0.05` or more.
- Update the About page automatically through `FirmwareInfo.h`; do not copy a
  version string into individual UI files.

  ## Do not compile when unecessary
