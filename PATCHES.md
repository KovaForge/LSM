# Our patches on LSM

Base: upstream `v0.1.0-alpha.12` (`fe570a8`). Our host install builds branch `fork/v0.1.0-alpha.12` as `0.1.0-alpha.12+kovaforge.2`.
Check this list against the branch: `git log --no-merges v0.1.0-alpha.12..fork/v0.1.0-alpha.12`.

| # | Where | What was wrong | Our issue | Commits | Upstream |
|---|---|---|---|---|---|
| 1 | `src/lsm` CLI + QMP | No host-side Computer Use CLI for screenshots or mouse/keyboard input on macOS GUI dialogs (e.g. Xcode CLT, TCC prompts, ShareX Rust UI testing) | #1 | `168ce09` | https://github.com/janoschbl/LSM/pull/15 |
| 2 | `src/lsm` CLI (`lsm ax`) | Agents could only click macOS by pixel; no way to read or press controls by name | none yet | not committed yet | not offered: runs our cua fork's local build |

## Details

### 1. Host-side Computer Use CLI over QMP (`screenshot`, `move`, `click`, `drag`, `scroll`, `key`, `type`)
- **Before:** `QmpClient` only exposed `screendump`, `click`, `key`, `combo`, and `type_text` internally for `lsm setup`; external agents/scripts over SSH could not see the macOS screen or click system dialogs.
- **Now:** Added `move`, `double_click`, `drag`, `scroll`, and `px_to_qmp` to `QmpClient` (`src/lsm/qmp.{hpp,cpp}`), a dedicated `src/lsm/computer_use.{hpp,cpp}` module with SDL3 PNG encoding and `--json` output, and wired `lsm screenshot|move|click|drag|scroll|key|type` into `src/lsm/main.cpp`.
- **Tests:** `tests/computer_use.cpp` (`ctest` 7/7 passing) + live `lsm screenshot /tmp/lsm-cu-test.png --json` verified against running macOS 26.7.3 VM (1920x1080 PNG).
- **Watch on next upgrade:** Small `// FORK PATCH: #1` hooks in `src/lsm/qmp.{hpp,cpp}`, `src/lsm/main.cpp`, `src/lsm/CMakeLists.txt`, and `tests/CMakeLists.txt`.

### 2. `lsm ax`: Mac controls by name, through our cua fork
- **Before:** `lsm click` and friends work on pixels only, so an agent had to guess positions from a screenshot and could not read a control's name, value or state.
- **Now:** `lsm ax <command> [args]` runs `/Applications/CuaDriverLocal.app` (built from `KovaForge/computer-use`) in the guest over SSH, for example `lsm ax permissions status --json`, `lsm ax call list_windows` or `lsm ax mcp`. Every argument is quoted, so JSON arrives unchanged. LSM does not install the driver.
- **Guest setup, once:** install the driver with `libs/cua-driver/scripts/install-local.sh --release --autostart --require-stable-signing`, then switch on CuaDriverLocal under Privacy & Security > Accessibility, and under Screen & System Audio Recording. macOS asks for the guest account's password; its owner types it.
- **Press by name:** `lsm ax call run_steps '{"pid":PID,"window_id":ID,"steps":[{"click":{"role":"AXButton","name":"Settings"}}]}'`; `list_windows` gives both numbers. Add `--screenshot-out-file /tmp/x.png` (a guest path) to `get_window_state`, or the whole picture is printed as text.
- **When to use which:** `lsm ax` for app controls; `lsm screenshot|click|type` for system prompts, the login screen and anything `lsm ax` cannot see.
- **Tests:** `tests/remote_command.cpp` (`ctest` 8/8 passing) + live against macOS 26.7.3: read controls, set text, run menu items, press buttons by name and capture a covered window in TextEdit and ShareX-Lite, all in the background; a hidden password field read as empty; permissions and autostart survived a VM restart; `lsm ax mcp` answered initialize/tools list.
- **Watch on next upgrade:** Small `// FORK PATCH: #2` hooks in `src/lsm/main.cpp`, `src/lsm/util.{hpp,cpp}` and `tests/CMakeLists.txt`.

Drop a patch when an upstream release has it. Drop the fork when none is left.
