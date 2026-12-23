# Agent intent surfacing

Agent-initiated privileged commands get who+why attribution on the auth prompt: OS-resolved requestor identity plus a self-asserted declared reason — display/audit only, never part of the allow/deny path. (ADR 0003.)

## Why

An AI agent's `sudo`/`pkexec` escalation used to look identical to the user's own: the prompt answered *what* but not *who asked* or *why* — and `sudo` bypassed polkit/PAM entirely, never reaching bb-auth at all.

## Intent declaration and correlation

`intent.declare {reason, agent, command, channel}` binds to the declarer's OS-resolved ancestry, then attaches to the next polkit request as `Context.intent`.

- The binding key is the resolved agent identity ({pid, start-time} — a recycled pid fails closed), **not** the self-asserted `agent` field; when they disagree the daemon sets `mismatch = true` and the provider surfaces it.
- Correlation is per-agent-root, not per-command: a stale declaration can attach to a sibling's unrelated escalation — bounded by the 20 s TTL, consume-once, and the band never rendering the declared command.
- Implemented by `IntentStore` (`src/core/agent/IntentStore.hpp`); the requestor tag (`{name, isAgent, agentKind}`) is resolved by walking process ancestry — no agent cooperation needed.
- Agent recognition is **token-aware**: an argv token's path segment or basename must equal a known alias (script-entry forms like `codex.js`/`claude.exe` included) — raw substring matching was rejected because `vim devin-notes.md` or `agyx` must not impersonate an agent. pi is recognized only by its `pi-coding-agent` npm dir segment — bare `pi` collides with an unrelated Debian utility. Residual: `exec -a` self-labelling is display-only (a process can only mislabel *its own* prompts).

## Harness hook channel

`bb-auth-intent-hook` is a compiled `Qt6::Core` console binary spawned by a harness hook — a zero-cooperation declaration channel covering Claude Code, Devin, Gemini CLI, and Codex CLI.

- Coverage: Claude/Devin/Codex via `PreToolUse` (`Bash`/`exec`/`exec_command`), Gemini via `BeforeTool` (`run_shell_command`). opencode and pi get a native plugin/extension instead (same declare + rewrite contract); hookless harnesses keep the PATH shim.
- Harness is auto-detected from the payload: codex reuses Claude's `tool_name` shape but adds a `turn_id` discriminator (unified exec may surface as `exec_command`/`matcher_aliases: ["Bash"]`); others key on `tool_name` (`Bash`/`exec`/`run_shell_command`). The rewrite envelope differs per harness (`updatedInput` merge — codex requires `permissionDecision: "allow"` beside it — vs Gemini's `hookSpecificOutput.tool_input`). Unknown tools still declare but never rewrite.
- The rewrite is **gated on a daemon `ok` reply** — an unreachable daemon leaves the command on its original auth path, since `pkexec` with no supervising agent can hard-fail where `sudo` would have worked — and on a polkit challenge ([Challenge-gated approval](#challenge-gated-approval)).
- Declaration triggers only on a privileged *leading* token — `cat sudo.conf` must not clobber a real pending reason under latest-wins correlation.
- Claude Code's matcher is **`if`-gated** (`if: "Bash(sudo *)"`/`pkexec`/`doas` permission-rule syntax) so the process spawns only on actual escalations; Devin/Gemini matchers are tool-name regexes, so the hook self-filters privileged prefixes in ~1 ms. This is the load-bearing performance decision.
- A real rationale reaches the prompt only when the harness exposes `transcript_path` (Claude; Devin is Claude-format compatible; codex sends it too) or live session state (pi's `ctx.sessionManager`); other harnesses declare `(no rationale captured)`.
- An MCP variant was built and **deleted**: same declaration for a Claude-Code-only setup with more moving parts. The shim now covers hookless agents environmentally.
- Source: `integrations/agent/Hook.cpp` (one mode of [Agent binary](#agent-binary)), `integrations/opencode/bb-auth-plugin.js`, `integrations/pi/bb-auth-extension.ts`.
- Wired by [Harness installer](#harness-installer); hand-pasted README JSON left the channel dormant in practice.

## Challenge-gated approval

The Claude-format rewrite answers the harness `permissionDecision: "allow"`, which skips its prompt and Claude's auto mode classifier — safe only if polkit will then ask the human, so the hook checks first.

- `pkcheck --action-id org.freedesktop.policykit.exec --process <hook pid>` without interaction: only exit 2 (challenge) unlocks the rewrite. Exit 0 (a YES rule such as systemd's `empower.rules`), 1, errors, a 1 s timeout, or no `pkcheck` keep the original command on the harness's own path. Checked before declaring so the audit `command` matches what runs.
- "Don't rewrite" beat `"ask"` for the silent case: Codex rejects `ask`, and one rule for every harness keeps the harness gate intact.
- Residual: unprivileged callers cannot pass pkexec's `program` detail, so per-program YES rules are not modeled.
- The shim, CLI, and opencode/pi plugins emit no harness approval, so they need no gate: under a YES rule the agent could already run `pkexec` itself.

## Handoff context

A rewrite tells the model, via `additionalContext`, that a human now owns the decision: approval happens at a desktop prompt, and exit 126/127 means declined — don't retry through `sudo -S`, askpass, `su`, `run0`, or sudoers/polkit edits.

## Post-run annotation

For Claude Code only (no `turn_id`), the hook also handles `PostToolUse`/`PostToolUseFailure` on a leading `pkexec`, dispatching on `hook_event_name`; other events it does not handle exit silently.

- `PostToolUse` → `classifierContext` for the auto mode classifier. A fresh `pkcheck` that still challenges proves the run authenticated (`auth_admin` keeps no authorization); otherwise it reports "authorized without a prompt". Truthful by construction; never relays tool output.
- `PostToolUseFailure` whose `error` starts `Exit code 126`/`127` → `additionalContext` naming the decline. Other exit codes print nothing.
- Post events never declare — a declare there would clobber a pending reason under latest-wins correlation.

## Harness installer

`bb-auth-agents` (`integrations/agent/Installer.cpp`) wires Claude Code, Codex, Gemini CLI, Devin, opencode, and pi with `status`/`install`/`uninstall` — the channel only helps if it is actually on.

- Ownership: hook entries whose command basename is `bb-auth-intent-hook`, Claude `autoMode` strings prefixed `bb-auth:`, and the `bb-auth-plugin.js`/`bb-auth-extension.ts` drop-ins. Install = strip ours + add current, so re-runs are no-ops and stale hook paths get replaced; comparison is order-free so user entries appended later never trigger rewrites.
- First edit of a file saves `<file>.bb-auth-backup`; drop-ins are symlinks into the datadir so package upgrades propagate.
- Claude also gets an `autoMode.environment` entry (how escalation is supervised) and a `soft_deny` entry (workarounds after a declined prompt). A created list starts with `"$defaults"` — a bare list would replace the built-in rules.
- `status` reports per-harness wiring plus hook `--version`, daemon ping, and the `pkcheck` result, i.e. whether rewrites are live.
- Config files are edited through an order-preserving JSON layer (`integrations/agent/OrderedJson.cpp`): `QJsonObject` sorts keys, which would reshuffle a user's `settings.json` on every edit. Output matches the conventional 2-space form, so files round-trip byte-for-byte.
- A Claude Code plugin was considered: it needs a marketplace manifest and still leaves five harnesses manual.

## Agent binary

`bb-auth-agent` is one Qt6::Core binary behind every agent-facing name, dispatched by `argv[0]`: `bb-auth-intent-hook`, `aisudo`, `bb-auth-agents`, and the `sudo`/`doas`/`pkexec` shims are symlinks to it.

- Replaced the Python `aisudo`/`bb-auth-agents` scripts: no interpreter on the sudo path (~2 ms vs ~27 ms startup), no `/usr/bin/env python3` resolving to whatever venv is first on PATH, one version string for every tool, and no runtime Python dependency.
- No `QCoreApplication`: nothing needs an event loop, and a sudo shim must never let Qt interpret its argv.
- Build-tree symlinks mirror the installed names so tests exercise the same dispatch. Python remains a *test-only* dependency (the suites drive the binary as a subprocess).

## Agent CLI channel

`aisudo` (`integrations/agent/Aisudo.cpp`) is the voluntary channel for harnesses without a hook: the agent runs `aisudo CMD`, which declares intent, applies the shared [Escalation translation](#escalation-translation) rules, and execs the command.

- The name is the verb: a bare `aisudo CMD` normalizes to `sudo CMD`; an explicit `sudo`/`doas`/`pkexec` launcher inside the command is accepted and absorbed. `-r`/`--reason` is optional and defaults to the command string; `--json` takes a structured object (inline or `-` on stdin); `--dry-run` prints the resolved plan without daemon contact or exec.
- Agent identity is auto-detected by walking same-uid PPID ancestry with the daemon's own detector (`src/common/ProcAgent.cpp`) — one alias table, not a mirrored copy.
- Fails open like the hook: declaration failure or an unreachable daemon leaves the command unchanged — translation applies whenever the daemon *answers* (`bound` true or false), matching the shim's rule.
- The `bb-auth-declare` alias was removed: it had no users beyond this machine and doubled the name surface agents see.

## PATH shim channel

`aisudo` doubles as `sudo`/`doas`/`pkexec` via argv0 dispatch, installed as symlinks under `<libexec>/bb-auth-shims/` — the environmental channel that needs no agent cooperation at all, just a PATH prepend.

- Activation gates on the same ancestry detection: under a recognized agent it declares a fixed generic reason (`channel="shim"`, argv only in the audit-only `command` field) and applies the [Escalation translation](#escalation-translation) rules to `sudo CMD`/`doas CMD`; under humans it execs the real binary verbatim (PATH scan skipping self).
- Passthrough never declares — latest-wins correlation means a passthrough declare would clobber a real reason set moments earlier by the CLI/hook.
- Daemon unreachable → passthrough rather than rewrite: a dead daemon would leave pkexec with no agent to authorize against, so keeping `sudo` on its own path beats forced supervision.
- Residual limits: absolute-path calls and non-PATH exec bypass it; it is supervision UX, not a security boundary.

## Escalation translation

`translateArgv` (`integrations/agent/Translate.cpp`) is the `sudo`/`doas` → `pkexec` translator shared by the CLI and the PATH shim; it returns the rewritten argv or a decline reason.

- Every rewrite carries `--keep-cwd`: pkexec otherwise runs the program in the target user's home, so `sudo rm -rf build` would act on `/root/build` and `sudo pacman -U ./x.pkg.tar.zst` would miss its file. sudo keeps the caller's directory; the rewrite must too.
- Supported option subset: `-n`/`--non-interactive` drops (the supervised GUI prompt *is* the non-interactive path — `sudo -n CMD` previously failed guaranteed under agents), `-u`/`--user` maps to `pkexec --user`, `--` is consumed.
- Everything else declines — other options, `VAR=val` env assignments, shell metacharacters in any argument, and probe-only invocations (options but no command, e.g. `sudo -nv`) — running via the original launcher unchanged.
- The CLI surfaces the translation or decline reason on stderr; the shim stays silent (passthrough must not leak noise into agent transcripts).
- Four implementations exist — argv-level and string-level (the hook must keep the agent's quoting byte-for-byte) in `Translate.cpp`, plus the pi TS and opencode JS plugins, which run inside their harness's runtime. `tests/fixtures/escalation-translation.json` is the one set of vectors all four are tested against.

## sudo to pkexec rewrite

The hook rewrites a *clean leading* `sudo CMD`/`doas CMD` into `pkexec CMD` via the harness's input-merge channel, routing the escalation through bb-auth's supervised, attributed polkit prompt.

- Shares the [Escalation translation](#escalation-translation) subset: `-n`/`--non-interactive` drops, `-u`/`--user` maps to `pkexec --user`, `--` ends options; other options, env assignments, and shell metacharacters (`|`, `&&`, `;`, redirects, subshells, substitution) decline — pkexec's flags and minimal env differ from sudo's and mis-rewriting could change behaviour.
- Declined commands run unchanged, still with intent declared; the rewrite is surfaced via `permissionDecisionReason`, never silent.
- The envelope carries the full original `tool_input` with only `command` swapped: Claude replaces the whole input, so sending `{command}` alone silently dropped `timeout`/`run_in_background`.

## Attribution band

The production prompt renders, for agent requests only: agent glyph + resolved requestor name + "AI agent" badge, the declared reason, and a mismatch warning — a human request renders unchanged.

- An agent request with **no declared reason** renders an explicit `No reason declared by the agent.` line — a missing reason reads as a signal, not an absence (`PromptDisplayModel::agentRequestor` drives the state).
- The band **never** shows the declared `command`: correlation is by ancestry, not command match, so the string can diverge from what polkit actually authorizes — rendering it would manufacture false confidence.
- What is authorized stays with polkit's own message; the band lives in the prompt layer ([Fallback UI](architecture.md#fallback-ui) `prompt/` extractors).
- The command a prompt *may* show is `context.request.argv` ([Verified request facts](#verified-request-facts)): what pkexec itself reported, verified against its argv. The Omarchy prompt (`habibe.bb-auth` in omarchy-plugins) builds its per-command preview from that and runs its probes as the user; the declared `command` stays unshown.

## Display-only trust boundary

Intent never gates the decision: a same-UID agent can declare a benign reason for a hostile command, so `reason`/`declaredAgent` carry zero authorization weight — allow/deny stays with polkit and OS-resolved identity.

The hook **fails open**: malformed input, unreachable daemon, or any error leaves the command unchanged.

## Verified request facts

`buildRequestFacts` (`src/core/RequestFacts.cpp`) gives the prompt what a polkit request will actually do, so it can show a preview built from facts rather than from the agent's claim.

- Trusted only from a privileged caller: polkit details are whatever the calling process sent. Privileged means euid 0 or `CAP_SETUID` in `CapEff`; the unit's sandbox (`ProtectSystem` and friends) puts the daemon in a user namespace where root reads as uid 65534, while capability sets stay unmapped.
- For `org.freedesktop.policykit.exec`, the caller's `/proc` argv is parsed with pkexec's own option loop and must reproduce pkexec's `command_line`: PROGRAM as written when absolute, PATH-resolved otherwise, arguments joined by single spaces. `program` is pkexec's `realpath()`; `argv[0]` keeps the called name for multi-call binaries.
- polkit 127 forwards only `polkit.*` details to agents, so `program` and `command_line` usually never arrive. The command line is then checked against the message, `Authentication is needed to run `$(cmdline_short)' as ...`: the rebuilt command line must shorten exactly as pkexec does (over 80 bytes: first 38, ` ... `, last 37), a PATH-resolved PROGRAM is read off its first word, the target user off `as the super user` or `as user Gecos (login)`, and `program` falls back to the resolved path. A translated message yields nothing.
- The working directory comes from the requester (`--keep-cwd`) or the target's home, matching where pkexec runs the program. A setuid pkexec's own `/proc/<pid>/cwd` is unreadable, so the requester's is the best available and is labelled `cwdFrom: "requester"`.
- Other root mechanisms (systemd's `manage-units` and the like) contribute their non-`polkit.*` details.
- Display only, like intent: polkit makes the decision.

