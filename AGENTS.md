# bb-auth

- Keep the core small and auth-safe. Optional UX and provider stacks stay out of its dependencies.
- `docs/PROVIDER_CONTRACT.md` is the protocol. Changing its meaning needs docs and tests too.
- Check auth-flow changes with the keyboard alone.
- `./scripts/gate-local.sh --quick` builds, tests and smoke-tests; `--aur-smoke` and `STRICT_DAEMON_SMOKE=1` go further.
- CI also checks `lat.md/` and `openspec/`. After changing either, or an `@lat:` comment:

```bash
npx --yes lat.md@0.12.2 check
npx --yes @fission-ai/openspec@1.13.2 validate --all
```

- Every `lat.md/` section opens with a paragraph of at most 250 characters, and each section in `lat.md/tests.md` has exactly
  one `// @lat: [[tests#Section#Name]]` comment beside its test. C++ symbol links are unsupported.
