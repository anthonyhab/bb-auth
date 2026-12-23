# bb-auth Plan

Last updated: 2026-09-25

## Vision

Build the best Linux authentication UX for polkit + keyring with:

- a small, deterministic core daemon
- one excellent built-in Qt fallback provider
- runtime drop-in provider extensibility

## Scope Strategy

Core package responsibilities:

- daemon lifecycle, session routing, policy boundaries
- provider discovery and launch from manifests
- well-tested Qt fallback provider

Out-of-core responsibilities:

- desktop-specific or experimental providers (GTK, shell-native, etc.)
- provider-specific dependency trees
- fast iteration without touching daemon internals

## Product Principles

- Minimize hard dependencies in the core package.
- Keep distro builds deterministic by default.
- Prefer runtime composition over compile-time feature branching.
- Treat provider protocol compatibility as a product contract.
- Ship fewer features, but with high reliability and UX quality.

## Target Architecture

1. `bb-auth` core
   - daemon, session model, provider registry/discovery/launcher
   - provider IPC contract + manifest validation
2. Built-in provider
   - Qt6 fallback provider (first-class quality target)
3. External providers
   - separate binaries and packages
   - registered through `providers.d/*.json`
4. Packaging
   - core package does not pull optional provider stacks
   - optional providers install independently

## Phase Roadmap

## Phase 1: Modular Foundation (completed)

Goal: make "minimal core + drop-in providers" the enforced default.

Tasks:

- [x] Remove in-tree GTK provider build/install from `CMakeLists.txt`.
- [x] Keep provider manifest/launcher runtime behavior unchanged.
- [x] Update `README.md` to document external-provider model first.
- [x] Keep `PKGBUILD` deterministic-minimal by default.
- [x] Ensure CI passes with no GTK provider in core build.

Exit criteria:

- Core builds and tests pass without GTK provider sources.
- No runtime regressions in daemon + Qt fallback flow.

## Phase 2: Provider Platform Hardening

Goal: make third-party provider integration safe and easy.

Tasks:

- [x] Version and freeze provider protocol contract (`docs/PROVIDER_CONTRACT.md`) (locked at IPC v2.0 with explicit framing/error conformance checks).
- [x] Add provider conformance test harness (initial coverage for discovery, registration, priority, and authorization boundaries).
- [x] Add a minimal external-provider template (single binary + manifest).
- [x] Add provider packaging guide for Arch/Nix/manual installs.
- [x] Validate precedence and conflict behavior across provider dirs.

Exit criteria:

- A non-C++ provider can pass conformance tests and run in production flow.
- Provider API changes require explicit versioning and migration notes.

## Phase 3: Best-in-Class Qt UX (completed)

Goal: polished, trustable prompts with clear context and low friction.

Tasks:

- [x] Standardize visual language and copy across polkit/keyring/pinentry.
- [x] Improve requestor identity and action clarity.
- [x] Tighten error, cancel, retry, and timeout UX states.
- [x] Add accessibility checks (keyboard-only flow, scaling, contrast).
- [x] Add UX snapshot tests and flow regression tests.

Exit criteria:

- Prompt behavior is consistent across all auth sources.
- No ambiguous prompts or dead-end states in tested scenarios.

## Phase 4: Reliability and Security (completed)

Goal: production-grade behavior under failure and hostile inputs.

Tasks:

- [x] Add integration tests for provider crash/restart/failover.
- [x] Add stress tests for session queueing and rapid prompt churn.
- [x] Fuzz manifest parsing and malformed IPC frames.
- [x] Audit authorization boundaries for inactive providers.
- [x] Add startup/shutdown race and conflict-agent test coverage.

Exit criteria:

- No known crashers in daemon startup/failure paths.
- Clear, enforced auth boundaries with test evidence.

## Phase 5: Release and Operations Discipline

Goal: repeatable releases with low regression risk.

Tasks:

- [x] Define release gates (`build`, `ctest`, packaging smoke, service smoke).
- [x] Add migration notes and upgrade checks for each release.
- [x] Publish compatibility matrix (core version vs provider protocol).
- [x] Automate package validation in CI for core-only and optional-provider scenarios.

Exit criteria:

- Every release is reproducible and has a documented verification trail.

## Phase 6: Agent Supervision Handoff

Goal: agent escalations become a visible human handoff — attributed, routed
through the supervised prompt, and wired by default rather than by hand.

Tasks:

- [x] Intent declaration + attribution band (ADR 0003, `docs/design/agent-intent.md`).
- [x] Harness hooks for Claude Code, Codex, Devin, Gemini; opencode/pi plugins; PATH shims; `aisudo`.
- [x] Challenge-gated harness "allow": rewrite only when polkit will prompt (`pkcheck`).
- [x] Handoff context for the model + Claude Code post-run annotation (`classifierContext`, 126/127 decline guidance).
- [x] `bb-auth-agents` installer (status/install/uninstall) incl. Claude `autoMode` entries.
- [x] Shared translation vectors across all four translators.
- [x] Keyboard-path validation of the attribution band (fallback: `agentAttribution_keepsKeyboardPath`; the omarchy QML prompt is validated in its own plugin repo).
- [x] Forgejo CI + tag-driven release pipeline; stable AUR package pinned to the verified commit.

Exit criteria:

- `bb-auth-agents status` shows every installed harness wired on a fresh install.
- No harness receives an "allow" for a command polkit would not challenge.

## Quality Bar

Functional:

- No blocking regressions in polkit, keyring, or pinentry paths.
- Provider failover returns to usable UI without manual restart.

UX:

- Clear source/action context before secret entry.
- Fast prompt appearance and predictable focus behavior.
- Consistent keyboard actions and cancellation behavior.

Security:

- Only active provider can submit interactive decisions.
- Manifest and IPC validation fails closed with explicit logs.

Packaging:

- Core package remains minimal and deterministic.
- Optional providers add functionality without changing core behavior.

## Next: toward 1.0

- **Omarchy distribution.** Publish the omarchy prompt provider (today a
  local plugin) with one setup command that disables Omarchy's built-in shell
  polkit agent and runs `bb-auth-agents install`.
- **Fingerprint/FIDO2 verification.** Exercise the PAM fingerprint path end to
  end with libfprint's virtual device in a disposable VM; replace PAM-text
  keyword matching with an fprintd D-Bus check (language-independent).
- **Askpass.** One `SSH_ASKPASS`/`SUDO_ASKPASS`/`GIT_ASKPASS` helper; askpass
  returns the plaintext to the caller, so the prompt must lead with caller
  identity.
- **Name.** Decide whether to rename before 1.0 (touches socket path, D-Bus
  name, unit, AUR package, provider contract); 0.3.0 keeps `bb-auth`.

Released changes live in `CHANGELOG.md`; contributor workflow lives in
`AGENTS.md` and `docs/RELEASING.md`.
