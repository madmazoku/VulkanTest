# Changelog

## [0.1.0] - 2026-11-29 (AI-1)

### Added

- C++20 Vulkan/SDL3/ImGui input diagnostic for Windows and Android.
- One active strategy for phone IMU, motion controller, ordinary gamepad, mouse or keyboard;
  automatic selection at startup and after device loss.
- GLM vector mathematics, relative tilt estimation, neutral calibration and virtual-controller tests.
- Windows/Linux/Android builds, tag/prerelease version handling, signed Android Release APK and desktop packaging.
- PR CI, current-master requirement, tag-triggered GitHub Releases and setup tools for branch protection.
- Documentation index, maintained module reference, development agreements and local add-to-master skill.

### Security

- Signing credentials stay in ignored signing/ and repository Actions secrets; never in source control.
- PR builds receive no release signing secrets; publication is limited to successful tag builds from master history.

- Settings: explicit input type selection; device loss returns to Auto.
- Lowercase third_party paths; Android outputs in out/android; APKs packaged in out/releases.
- Source/output structure, test coverage and Steam Deck hardware check documented.

- CI bootstrap: explicitly install platform-tools instead of the removed legacy Android tools package.
- Pin the actual Android SDK package identifier platforms;android-37.0.
