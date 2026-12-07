# Validation: Sider hard drive

## SC-005: whole-drive pull time

Measured 2026-12-06 by `CassoLinkSiderTests::OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession`
in `ScenarioTests/CassoLinkBlockEmulatorTests.cpp`. The drive is
`ScenarioTests/Fixtures/Sider/default.raw`, a freshly installed 20 MB drive
(39,168 blocks), on Casso's emulated Sider card in an enhanced //e. The link
is a Super Serial Card in slot 2 at 115,200 baud. Time is the emulated CPU's
cycles divided by its clock.

| Measure                     | Result          | SC-005 target |
|-----------------------------|-----------------|---------------|
| Pull of the whole drive     | 1,630 s (27 min) | under 15 min |
| Image equals the drive      | yes             | yes           |

SC-005's time is **not met**. The byte-identical part is met. The pull takes
about 42 ms of emulated time a block, close to the line's rate for 512 bytes
uncompressed, so runs of identical bytes on the blank parts of the drive
don't shorten the pull.
