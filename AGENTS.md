# Veilstone Development Instructions

Veilstone is an Unreal Engine 5.8 C++ game project.

## Project approach

- Use C++ for core gameplay systems.
- Use Blueprints for asset configuration, level composition, presentation, and designer-facing tuning.
- Keep implementations small and testable.
- Prefer completing one playable vertical slice before expanding systems.
- Do not add unnecessary third-party dependencies.
- Do not create large documentation files unless explicitly requested.

## Build expectations

- Target: Windows
- Editor configuration: Development Editor
- Platform: Win64
- All C++ changes must compile before being considered complete.
- Never modify generated folders such as Binaries, Intermediate, Saved, DerivedDataCache, or .vs.
- Do not manually edit generated Unreal files.

## Unreal conventions

- Keep .generated.h as the final include in Unreal headers.
- Use Unreal naming conventions.
- Expose only appropriate configuration properties to Blueprints.
- Avoid Tick unless continuous updates are genuinely required.
- Use Enhanced Input for player actions.
- Design gameplay systems with eventual multiplayer replication in mind, but do not implement multiplayer prematurely.

## Change safety

- Inspect existing classes and project configuration before editing.
- Explain meaningful architectural decisions.
- Keep changes focused on the requested task.
- Run or request a clean build after C++ changes.
- Do not delete assets or classes without explicit approval.
- Do not change engine-wide settings unless required.
