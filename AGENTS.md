# VulkanTest: working agreements

Read [the documentation index](docs/README.md) and [development rules](docs/development.md)
before changing architecture or repository workflows.

- Keep one active input strategy. Selection occurs at startup, explicit Settings selection and after device loss, not every frame.
- Use GLM for vector/matrix mathematics. Motion estimation and calibration are input-domain logic.
- Prefer the simplest design needed now; do not add registries, shared device layers or general engines speculatively.
- Update [the code reference](docs/code-reference.md) in the same change when modules, classes,
  responsibilities or public contracts change. Update the relevant guide when commands or behavior change.
  Add new documents to [the index](docs/README.md). Keep README quick-start links accurate.
- Update the [frame budget](docs/frame-budget.md) only when tagging a release or on explicit
  request. Use the fixed scenario on available hardware and record the measured revision.
  For unavailable devices, keep the previous measurements with their revision.
- Format owned C++/Java with tools/format-code.ps1; do not format or edit third_party without a specific task.
- VERSION is the numeric version authority. Use tools/version.py for full release/tag metadata.
- Never stage signing/, credentials, local configuration, generated builds or logs. Check the actual staged diff.
- Main branch is master. Use the repository add-to-master skill for an explicitly requested publish/merge operation.
  There is no release integration branch. PR heads must contain current origin/master and pass required CI.
- Do not create commits, push, tag, or publish a release unless the current user request authorizes that operation.
- Keep generated outputs under out/ where tools support it. android/ contains source/configuration, not build products.
