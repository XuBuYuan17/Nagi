# Nagi development rules

- Nagi is a native, quiet Windows dynamic flyout, not an Apple Dynamic Island clone.
- Use C++20, Win32, Direct2D/DirectWrite and CMake/MSVC. Add Windows Composition only when needed. No browser runtime. Avoid unnecessary dependencies.
- Cloud-only compilation: use GitHub Actions Windows CI. Never require a local Visual Studio installation.
- Branch from dev: feature/*, fix/*, chore/*, docs/*. Open PRs into dev. Merge only after CI passes; squash short-lived branches and delete them after merging. Never delete dev or main. Promote dev to main by a separate release PR after desktop acceptance; use a regular merge for promotion to preserve ancestry.
- Each functional change updates README.md in the same PR, including actual status, usage, limitations and compatibility. Do not advertise planned features as completed.
- Position relative to monitor work area; support taskbars on all edges, auto-hide, mixed DPI, monitor changes and Explorer restart. No Explorer injection or system modifications.
- Prioritize low idle resource usage, event-driven updates, restrained Fluent motion and real Windows desktop verification. Respect OS animation, transparency and accessibility settings.
- Keep tests practical. CI verifies compilation and smoke tests, not actual desktop experience. Record manual acceptance results honestly.
