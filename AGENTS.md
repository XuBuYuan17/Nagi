# Nagi development rules

- Nagi is a native, quiet Windows dynamic flyout, not an Apple Dynamic Island clone.
- Use C++20, Win32, Direct2D/DirectWrite and CMake/MSVC. Add Windows Composition only when needed. No browser runtime. Avoid unnecessary dependencies.
- Cloud-only compilation: use GitHub Actions Windows CI. Never require a local Visual Studio installation.
- Branch from dev: feature/*, fix/*, chore/*, docs/*. Open PRs into dev. Merge only after CI passes; squash short-lived branches and delete them after merging. Never delete dev or main. Promote dev to main by a separate release PR after desktop acceptance; use a regular merge for promotion to preserve ancestry.
- Each functional change updates README.md in the same PR, including actual status, usage, limitations and compatibility. Do not advertise planned features as completed.
- Position relative to monitor work area; support taskbars on all edges, auto-hide, mixed DPI, monitor changes and Explorer restart. No Explorer injection or system modifications.
- Prioritize low idle resource usage, event-driven updates, restrained Fluent motion and real Windows desktop verification. Respect OS animation, transparency and accessibility settings.
- Keep tests practical. CI verifies compilation and smoke tests, not actual desktop experience. Record manual acceptance results honestly.

## CI/CD: exactly two workflows

- Only `.github/workflows/build.yml` (Test packages) and `.github/workflows/release.yml` (Release) are permitted. Never create, rename, or duplicate workflow files unless the owner explicitly changes this policy.
- Test packages: PR into dev/main, push to dev, or manual dispatch. Compile and smoke test in Release mode; upload standalone EXE, portable ZIP, per-user setup EXE and SHA256SUMS to Actions Artifacts. Never publish a GitHub Release from this workflow.
- Release: a version tag vX.Y.Z on main matching CMake project version. Build and test using the same packaging script; publish only after success. No release from a feature branch or dev-only commit.
- Add new checks, packaging formats or automation as steps in these workflows or helper scripts outside .github/workflows, not new workflows. Do not disable or circumvent the allowlist check.

## Development phase: feature-first

- Prioritize working end-to-end feature breadth over premature abstraction, exhaustive compatibility matrices, or speculative refactors. Small practical tests and passing cloud CI remain mandatory.
- Keep additions reversible; document limitations and technical debt in the same PR. Do not introduce unsafe persistent system changes, fake media data, or hidden network access.
- Once feature coverage is established, consolidate overlapping logic, remove redundant code, and perform compatibility, performance and desktop acceptance before promotion to main.

## Integration priority

- ZTMusic is the first and primary music integration. Reuse its own lyrics, offset, and known queue. Do not implement independent online lyric matching in Nagi core. Keep external integrations optional; do not build a plugin marketplace or generic plugin runtime before the ZTMusic experience is validated.

- Scope boundary: do not modify ZTMusic or other external repositories without explicit owner authorization. Keep existing ZTMusic PR untouched unless authorized. Nagi development may continue independently using the documented bridge.

## Tray UX

- Keep a persistent native notification-area icon while the app runs. Left click opens a separate lightweight management panel; right click retains the native context menu. Closing the panel must not terminate the process. Explicit Exit must clean up the icon and providers.
- Anchor the management panel to the actual tray icon and monitor work area, including top taskbars. Follow light/dark and high contrast, provide keyboard navigation, and keep tray UI separate from the non-activating island. No browser runtime or mandatory new dependencies. Final styling can be refined after feature coverage.

## Desktop UX language

- Simplified Chinese is the current primary UI language. All Nagi-owned user-facing menu items, messages, status labels and diagnostics must be Chinese-consistent; preserve original song lyrics, metadata, device names, protocol identifiers and Windows-owned UI. Avoid new English-only UI strings. Group settings by user task, not implementation detail. Keep the tray quick panel compact; advanced controls belong in a separate settings surface when implemented.

## Product acceptance
- Prefer finishing and verifying existing features over adding new ones. Keep user-facing settings consistent with actual supported behavior. Do not mark hardware, notification identity, ZTMusic sender, native OSD replacement or performance as verified based only on CI. Keep default opaque rendering and no extra runtime frameworks until measured evidence supports changes.

## Fluent interaction quality

- Treat WinUI 3 Gallery / Fluent 2 as the visual and motion reference, not a requirement to import the Windows App SDK. Prefer meaningful spacing, typography, clear control states and native accessibility over decoration.
- Include pointer hover, press, focus, disabled, checked and drag states wherever applicable. Keep hit targets consistent with visuals and never fire a click from release alone when the pointer was not pressed on that control.
- Use bounded, interruptible transitions with system animation / high contrast settings respected; no idle render loop. Test actual desktop DPI, theme and input before claiming visual polish is finished.
