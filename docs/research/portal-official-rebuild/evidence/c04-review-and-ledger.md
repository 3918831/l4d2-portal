# C04 execution and review record

Base: `70f5f92`, branch `codex/portal-official-mechanism`. Plan: `docs/superpowers/plans/2026-10-18-c04-readonly-probe.zh-CN.md`; scope inherits the 2026-10-10 spec. No game deployment or capture.

- ABI evidence: target DLL SHA and table assertions verified; CTerrorPlayer outer slot169 is `2fb910`, CCSPlayer middle layer is `23f960`, base is `177640`. The table assertion caught and corrected the initial conflation before delivery.
- Capture policy: RED missing implementation → GREEN limits/epoch/quota tests. Fingerprint matcher: RED absent → GREEN per-byte mutation tests. Shared x86 solver forwarding: 10,000 calls preserve six arguments, exact int return and one call each.
- Parser: RED absent → GREEN seven synthetic cases; final review expands to nine.
- Builds: Debug x86 v142 with x64 host and isolated DebugC02Fresh output. Full compilation retained the five existing convar C4355 warnings; latest incremental build has no warnings/errors. No toolset/source debug-info workaround.
- C02: independent native rerun exit 0, strict-allsolid exit 8, 122 queries/101 create-destroy pairs. This remains call balance, not leak or game-lifetime proof.
- Preservation: BSP branch f32267b and deployed DLL SHA `30e4237e7e8a610a50a87beac7b8d27c6f6d0884b56fd327ca746cc590715a51` unchanged. Six unrelated September documents excluded.

## One independent final review

Reviewer: separate fresh gpt-6-astra agent, read-only. Three Important/P2 findings, no Critical or Minor findings:

1. Invalidated captures could be classified complete. **Fixed:** retain reason/normalCompletion; only console/timeout may qualify as normal. RED fixture returned complete for binding-changed; GREEN covers player/binding/BSP/level/unknown reasons.
2. Old callback could publish its controller into a new capture. **Fixed:** remove callback identity publication; capture epoch and participant matching are checked together under recorder mutex. Frame binding requires matching epoch and player. RED missing guarded identity contract; GREEN controlled old/new-token interleaving, stale/wrong-owner updates and actor matching. Old raw callback write removed.
3. Non-null axis matrix with failed read could be classified complete. **Fixed:** bit4 conditional requirement; summary includes pointer, validity and copied matrix. RED fixture accepted valid=15 with non-null axis; GREEN rejects completeness until bit4 is present.

Final focused tests: C++ capture/ABI/fingerprint/identity runner passes; Python 9/9 pass; file-log policy/runtime pass; Debug x86 solution passes. No second review dispatch.

## Rulings on review exclusions

- Game stability, timing overhead and callback coverage require live capture; remain open, and this candidate is offered only for the documented controlled test. Cost if assumed wrong: diagnostic overhead or missed callbacks; no runtime-pass claim is made.
- Collision takeover and full official behavior remain outside this authorized diagnostic increment. Cost if conflated: premature M3/M5 work; gate remains closed.
- Complete model lifetime/address reuse/leak/UAF correctness remain unresolved because creation and full teardown are not sampled. Cost if conflated: invalid lifetime conclusions; parser explicitly refuses that conclusion.
- General hot unloading is excluded. Candidate pins its DLL and requires process restart. Cost: hot swapping is unavailable during this test.
- Six unrelated September research documents are outside the task and remain unchanged. No dependency on them was introduced.

Operational decisions: Windows-native scripts substitute for Bash helpers; reuse the authorized existing branch; retain the ignored workspace while game validation remains open. Activation failure keeps trampoline storage alive rather than freeing possibly active callbacks. There are no deferred minor findings.
