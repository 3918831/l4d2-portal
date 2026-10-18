# Evidence provenance

Captured on 2026-10-11. Start with [phase conclusion](../phase-conclusion.zh-CN.md).

- `baseline.json`: branch/base, backup metadata, actual game files and built artifacts. Backup archives remain locally under `.superpowers/backups/portal-official-mechanism-2026-10-11/`.
- `reference-source-identity.json`: reference repository HEAD, dirty tracked status and SHA-256 of actual research inputs. HEAD is not a substitute for these working-file hashes.
- `binary-inventory.json`, `inspect_pe.py`: read-only PE32 inspection. RTTI/vtable candidates and contiguous code pointers are not verified ABI, current object identity or class size. Reproduction: `python inspect_pe.py <actual-game-root> <output-json>`; the script also prints a verbose inventory, so redirect stdout if desired.
- `movement-pattern-matches.json`: existing server signatures matched against the fixed server image; source comments omitted to avoid legacy encoding noise.
- `server-solver-disassembly.txt`, `vphysics-c02-disassembly.txt`: bounded disassembly from the fixed images using `I:/MinGW/bin/objdump.exe -D -Mintel`; disk VA base `0x10000000`. Module hashes are recorded in the inventory. A disassembly range may include padding after a return; it is not an inferred prototype.
- `tests-result.json`, `run_*.log`: 28 old baseline runners, all exit 0. These do not cover the new official collision path. Logs were also copied here so the result remains readable without ignored scratch files.
- `build-result.json`, `build-baseline-serial.log`: completed serial Debug x86 solution build. Earlier parallel attempt stalled and was interrupted.
- `test17-replay-result.json`: successful replay of a historical capture, not a fresh game run. Raw capture and parser remain in the backed-up TestLog directory.
- `c02-probe-result.json`, `collision-probe.log`: **failed** isolated-process experiment, exit 8. Nonempty creation results and balanced destroy calls do not prove correct collision semantics or absence of leaks.
- `collision-probe-invalid-abi.log`, `collision-probe-invalid-model.log`: two earlier isolated-process access violations. They invalidate those invocations; they do not establish a limitation in the engine.
- `collision_probe.cpp`, `build-c02-probe.cmd`: reproducible failed probe, excluded from the product project. The published source only clarifies an uncertain comment relative to the last compiled scratch version; executable statements are identical. Do not promote any Trace candidate into an adapter. Next work must establish the real engine caller and model representation before further invocations. Before any reproduction, verify the target vphysics SHA-256 against the matrix; slot RVAs alone are not a version check.

There is no test18 live capture, new collision gameplay acceptance or new deployment in this evidence set. C02 query, C04 player physics, C05 remote blockers and the remaining C06 diagnosis stay open.
