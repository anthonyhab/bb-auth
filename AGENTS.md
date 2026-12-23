# AGENTS.md

Compact guide for coding agents in this repo.

## Mission

- Keep `bb-auth` core minimal, deterministic, and auth-safe.
- Keep optional UX/provider stacks out of core dependencies.
- Prefer small, test-backed diffs over broad rewrites.

## Read Order

1. `PLAN.md` (current phase + tasks)
2. `docs/PROVIDER_CONTRACT.md` (protocol boundary)
3. `README.md` (user-facing behavior)
4. `lat.md/` (knowledge graph — `lat search` for relevant sections)

## One Command Before Main

```bash
./scripts/gate-local.sh
```

This runs:
- build + tests (`build-check`, `build-core`)
- install smoke
- daemon smoke (strict mode available)

Useful variants:

```bash
./scripts/gate-local.sh --quick
./scripts/gate-local.sh --aur-smoke
STRICT_DAEMON_SMOKE=1 ./scripts/gate-local.sh
```

## Hard Boundaries

- Do not add optional provider/runtime deps to core package.
- Do not change provider protocol semantics without docs + tests.
- Do not merge auth-flow UX changes without keyboard-path validation.

## Release Discipline

- Treat `main` as release-facing.
- Work on feature/staging branches.
- Land with `land` (one merge commit), only when the local gate passes.

## Docs Ownership

One source of truth per fact.

- `lat.md/` — living knowledge graph: architecture, domain concepts, trust model, test specs. Update sections in the same change that alters behavior; `lat check` must pass. (C++ symbol links `[[x.cpp#sym]]` are unsupported — use `// @lat:` comments for code→spec edges and plain `code` spans for spec→code.)
- `openspec/` — change workflow: `openspec/changes/` are proposals in flight, `openspec/specs/` are current capability specs. Drive non-trivial changes via the opsx propose → apply → verify → archive flow.
- `docs/adr/` — frozen decision history (0001–0003). Read for context; do not add new ADRs — new decisions land in openspec changes and lat.md sections.
- `docs/PROVIDER_CONTRACT.md` — normative IPC contract; `lat.md/protocol.md` summarizes, never restates it.

## Docs checks

CI runs both; run them after changing `lat.md/`, `openspec/` or an `@lat:` comment. Neither tool is installed here, so use the versions CI pins:

```bash
npx --yes lat.md@0.12.2 check
npx --yes @fission-ai/openspec@1.13.2 validate --all
```

- Before changing behavior, read the matching `lat.md/` file; `lat.md/lat.md` is the index. `lat search` needs an API key: use `npx --yes lat.md@0.12.2 locate "Section Name"` or grep.
- Every `lat.md/` section opens with a paragraph of at most 250 characters. Links are `[[file#Heading]]`.
- Each spec section in `lat.md/tests.md` has exactly one `// @lat: [[tests#Section#Name]]` comment, beside the test that covers it.
