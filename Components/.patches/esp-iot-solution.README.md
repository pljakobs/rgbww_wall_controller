Patch rationale

This patch adapts upstream `esp-iot-solution` LCD components for Sming make-based builds.

What is patched

- Adds Sming `component.mk` wrappers for `esp_lcd_panel_io_additions` and `esp_lcd_st7701`.
- Adds fallback version macros for builds where package-manager version defines are absent.
- Adds a local `esp_io_expander.h` shim for the subset used by the panel I/O additions path.

Why local patching

These changes are integration glue for this firmware build environment and are kept as a local Sming patch.