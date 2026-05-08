Patch rationale

This patch aligns upstream `lvgl` component metadata with Sming's build expectations.

What is patched

- Extends `COMPONENT_SRCDIRS` for directories needed by this application.
- Adds `COMPONENT_INCDIRS` for Sming-compatible include propagation.

Why local patching

The patch is build-system integration specific and is maintained locally via Sming's submodule patch flow.