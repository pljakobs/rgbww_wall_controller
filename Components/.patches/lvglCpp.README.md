Patch rationale

This patch makes `lvglCpp` compile cleanly and integrate as a Sming component.

What is patched

- Adds `component.mk` for Sming component participation.
- Fixes wrapper return values and API call-site compatibility issues.
- Adds focused GCC diagnostic guards for noisy warning classes in this build.

Why local patching

These are local integration and compatibility adjustments, not yet upstream-targeted changes.