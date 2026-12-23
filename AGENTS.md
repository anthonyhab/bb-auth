# bb-auth

- Keep the core small and auth-safe. Optional UX and provider stacks stay out of its dependencies.
- `docs/PROVIDER_CONTRACT.md` is the protocol. Changing its meaning needs docs and tests too.
- Check auth-flow changes with the keyboard alone.
- `./scripts/gate-local.sh --quick` builds, tests and smoke-tests; `--aur-smoke` and `STRICT_DAEMON_SMOKE=1` go further.
- `docs/design/` explains the trust model, agent attribution and the Omarchy prompt. Update it when that behavior changes.
