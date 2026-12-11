# AGENTS.md — Forked Repo Context

Forked from: `janoschbl/LSM` (upstream parent: `mxhm11cr/WSM`, Apache-2.0; `janoschbl/LSM` has no `LICENSE` file yet — do not add a license or redistribute public binaries until upstream clarifies)
Fork date: 2026-12-11
Forked by: Vladislava Kova

## Grow-Together Workflow

Follow `/home/mike/Work/BriarForge/skills/grow-together/SKILL.md`:
- Work on release-based fork branches (starting with `fork/v0.1.0-alpha.12`). Never push upstream `main` or upstream release tags to `KovaForge/LSM` (GitHub Actions are disabled on this fork to prevent accidental `release.yml` runs).
- One fix, one commit, with tests and a matching row in `PATCHES.md`. Mark edits in upstream files with `// FORK PATCH: #<issue>`.
- After every approved patch, bump the build version suffix (`0.1.0-alpha.12+kovaforge.N`), rebuild and install into `~/.local` via CMake, and verify `lsm --version`:
  ```sh
  cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo -DLSM_LAUNCHER=ON -DLSM_BUILD_VERSION="0.1.0-alpha.12+kovaforge.N"
  cmake --build build && cmake --install build --prefix "$HOME/.local"
  ```
- Offer generalizable fixes back to `janoschbl/LSM` as clean PRs branched from `upstream/main` (only after Mike's go-ahead).

## Git Identity & Policy (Mandatory)

- Source/upstream checkout: `/home/mike/Work/janoschbl/LSM`
- KovaForge fork checkout: `/home/mike/Work/KovaForge/LSM`
- `origin` is `KovaForge/LSM`; `upstream` is `janoschbl/LSM`. Push only to `KovaForge/LSM` via the active agent's `git-<agent>` wrapper.
- Use `git-<agent> commit-kf "message"` (enforces identity, secret scan, and permanent co-authors). Full policy: `/home/mike/Work/KovaForge/protocols/protocols/KVF-DEV-POL-001_Git_Policy.md`.
- Never commit `.env`, `*.env`, `secrets.json`, `credentials.*`, tokens, keys, or passwords.
