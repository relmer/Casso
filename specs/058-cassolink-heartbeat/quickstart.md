# Quickstart: Checking CassoLink Timing

1. Run `scripts/FetchRoms.ps1` in the worktree.
2. Build with `scripts/Build.ps1`.
3. Fast-guest matrix: run `ScenarioTests` filtered to `CassoLinkFastGuestTests`
   with `CASSO_FAST_GUEST_REPLY_MS` at 0, 100, 200 and 1000,
   `CASSO_FAST_GUEST_SPLIT_MS` at 0 and 20, and `CASSO_FAST_GUEST_GAP_MS` at
   150 and 1000, three runs each, each run time limited.
4. Throughput: `scripts/LinkThroughput.ps1`, then read
   `specs/058-cassolink-heartbeat/throughput.md`.
5. PC gone: start a whole-disk read from Casso Explorer, close Explorer, and
   confirm "PC not answering" and Escape on the Apple. Repeat during a Full
   Send.
6. Old disk: boot a CassoLink disk saved before this branch and connect.
