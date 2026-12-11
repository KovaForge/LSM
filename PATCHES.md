# Our patches on LSM

Base: upstream `v0.1.0-alpha.12` (`fe570a8`). Our host install builds branch `fork/v0.1.0-alpha.12` as `0.1.0-alpha.12+kovaforge.1`.
Check this list against the branch: `git log --no-merges v0.1.0-alpha.12..fork/v0.1.0-alpha.12`.

| # | Where | What was wrong | Our issue | Commits | Upstream |
|---|---|---|---|---|---|
| 1 | `src/lsm` CLI + QMP | No host-side Computer Use CLI for screenshots or mouse/keyboard input on macOS GUI dialogs (e.g. Xcode CLT, TCC prompts, ShareX Rust UI testing) | #1 | `168ce09` | https://github.com/janoschbl/LSM/pull/15 |

## Details

### 1. Host-side Computer Use CLI over QMP (`screenshot`, `move`, `click`, `drag`, `scroll`, `key`, `type`)
- **Before:** `QmpClient` only exposed `screendump`, `click`, `key`, `combo`, and `type_text` internally for `lsm setup`; external agents/scripts over SSH could not see the macOS screen or click system dialogs.
- **Now:** Added `move`, `double_click`, `drag`, `scroll`, and `px_to_qmp` to `QmpClient` (`src/lsm/qmp.{hpp,cpp}`), a dedicated `src/lsm/computer_use.{hpp,cpp}` module with SDL3 PNG encoding and `--json` output, and wired `lsm screenshot|move|click|drag|scroll|key|type` into `src/lsm/main.cpp`.
- **Tests:** `tests/computer_use.cpp` (`ctest` 7/7 passing) + live `lsm screenshot /tmp/lsm-cu-test.png --json` verified against running macOS 26.7.3 VM (1920x1080 PNG).
- **Watch on next upgrade:** Small `// FORK PATCH: #1` hooks in `src/lsm/qmp.{hpp,cpp}`, `src/lsm/main.cpp`, `src/lsm/CMakeLists.txt`, and `tests/CMakeLists.txt`.

Drop a patch when an upstream release has it. Drop the fork when none is left.
