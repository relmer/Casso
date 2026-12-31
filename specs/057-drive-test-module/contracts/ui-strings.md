# Drive test text

Text in the drive test window. A new row is marked "awaiting approval", and needs
approval before a merge to master. `{}` is a value filled in at run time.

## Disk page and tree

| String | File | Status |
|---|---|---|
| `No read tests` | DiskPageModel.cpp | approved 2026-12-26 |
| `A read-only test that checks the disk and file system for errors.` | DiskPageModel.cpp | approved 2026-12-26 |
| `Tests that wrote to this disk` | DiskPageModel.h | approved 2026-12-30 |
| `Reads from before the last format aren't used here.` | DiskPageModel.h | approved 2026-12-26 |
| `Connect a computer to test this disk.` | DiskPageModel.h | approved 2026-12-26 |
| `Never formatted by Casso Drive Test` | DiskPageModel.cpp | approved 2026-12-30 |
| `Read in {} drives` | DiskPageModel.cpp | approved 2026-12-26 |
| `Every drive read this disk cleanly` | DiskPageModel.cpp | approved 2026-12-26 |
| `Two or more drives have errors in the same places, outlined in white. The surface may be damaged, or the recording may be weak.` | DiskPageModel.cpp | approved 2026-12-26 |
| `The other drives read this disk with no errors.` | DiskPageModel.cpp | approved 2026-12-26 |
| `{}: {}. Last test: {}.` | DiskPageModel.cpp | approved 2026-12-26 |

## Choosing a disk

| String | File | Status |
|---|---|---|
| `Which disk is this?` | DiskChoiceDialog.cpp | approved 2026-12-26 |
| `No name` | DiskChoiceView.h | approved 2026-12-26 |
| `Choose disk...` | DiskChoiceView.h | approved 2026-12-26 |
| ` Its saved run stays under its drive.` | DriveTestTreeActions.cpp | approved 2026-12-26 |
| ` This can't be undone.` | DriveTestTreeActions.cpp | approved 2026-12-26 |
| `The change couldn't be saved.` | DiskChooser.cpp | approved 2026-12-26 |
| `Put the disk "{}" in the drive, then choose Start. ` | DiskReadPage.cpp | approved 2026-12-26 |

## Read test

| String | File | Status |
|---|---|---|
| `All {} sectors were read with no retries, but not all of them twice.` | ReadTestVerdict.cpp | approved 2026-12-26 |
| `Not read` | ReadTestView.cpp | approved 2026-12-26 |
| `Retrying track {}` | ReadTestRun.cpp | approved 2026-12-26 |
| `Reading track {} of {} a second time` | ReadTestRun.cpp | approved 2026-12-26 |
| `{} of {} sectors read twice` | ReadTestRun.cpp | approved 2026-12-26 |
| `Finishing` | ReadTestRun.cpp | approved 2026-12-26 |
| `Read in 1 drive` | DiskPageModel.cpp | approved 2026-12-26 |
| `Read in another drive` | ReadTestPage.cpp | approved 2026-12-26 |
| `{} on {}`, a drive and its computer, when two drives have the same label: `Read in Built-in on Den` | ReadTestDrives.cpp | approved 2026-12-26 |
| `Read in {} drives` | DiskPageModel.cpp | approved 2026-12-26 |
| `The read test couldn't be started.` | ReadTestPage.cpp | approved 2026-12-26 |
| `The image couldn't be saved.` | DiskReadPage.cpp | approved 2026-12-26 |
| `The read test's results couldn't be saved.` | DriveTestWindow.cpp | approved 2026-12-26 |
| `This disk may be copy-protected` | ReadTestVerdict.h | approved 2026-12-27 |
| `Tracks {} have no standard data, which is common on copy-protected disks.`, or `Track {} has` for one track | ReadTestVerdict.cpp | approved 2026-12-27 |
| ` The other tracks have no errors.` | ReadTestVerdict.cpp | approved 2026-12-27 |
| ` On the other tracks, {}`: `On the other tracks, 3 sectors are unreadable and 1 is weak.` | ReadTestVerdict.cpp | approved 2026-12-27 |
| `These tracks aren't a sign of a bad disk or drive. To test the drive, read a disk that isn't copy-protected.` | ReadTestVerdict.h | approved 2026-12-27 |
| `Some tracks have no standard data in two or more drives, which is common on copy-protected disks.` | DiskPageModel.cpp | awaiting approval |

## Recovery scan

| String | File | Status |
|---|---|---|
| `Recovery scan` | DrivePageModel.cpp | approved 2026-12-26 |
| `Recover sectors...` | ReadTestPage.cpp | approved 2026-12-26 |
| `Saves what can be read from a failing disk. Every sector is read once first, and the tracks with errors are then read many times. Each track with errors takes about two minutes.` | RecoveryScanPage.cpp | approved 2026-12-26 |
| `The recovery scan couldn't be started.` | RecoveryScanPage.cpp | approved 2026-12-26 |
| `The recovery scan's results couldn't be saved.` | DriveTestWindow.cpp | approved 2026-12-26 |
| `Every sector was read` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Every sector was recovered` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| ` couldn't be recovered` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `The scan didn't finish` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Nothing was read` | ReadTestVerdict.cpp | approved 2026-12-26 |
| `There's no disk to read` | ReadTestVerdict.cpp | approved 2026-12-26 |
| `Check the disk and the drive door, then run the test again.` | ReadTestVerdict.cpp | approved 2026-12-26 |
| `{} of {} sectors are good.` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| ` recovered from several reads that match.` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| ` reconstructed, and may have errors.` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| ` read only once.` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Recovering track {}, turn {} of {}` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `No unreadable sectors so far` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `All sectors` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Read once` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Reconstructed, may have errors` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `This drive isn't verified, so errors may be the drive's fault and not the disk's.` | DiskRecoveryScan.cpp | approved 2026-12-30 |

## Quick suite

| String | File | Status |
|---|---|---|
| `Run quick suite` | DrivePageModel.cpp, DriveSuitePage.cpp | approved 2026-12-27 |
| `Quick suite`, the page's title and the label of a saved run | DriveSuitePage.cpp, DriveTestTreeModel.cpp, RunPageModel.cpp, HealthReport.cpp | approved 2026-12-27 |
| `A shorter check for after you clean the head or adjust the speed. Measures the speed for 10 seconds, runs the stepper test on whole tracks only, then runs the read/write test once with Dense and once with Sparse. It doesn't count toward verifying the drive. The suite erases the disk, so use a scratch disk.` | DriveSuitePage.cpp | approved 2026-12-30 |
| `Stepper test, whole tracks` | DriveSuiteRun.cpp | approved 2026-12-27 |
| `Quick suite result` | RunPageModel.cpp | approved 2026-12-27 |

## Surface test

| String | File | Status |
|---|---|---|
| `Surface test` | DrivePageModel.cpp | approved 2026-12-26 |
| `Finds bad spots on a disk. Formats the disk with every pattern, reads each write several times, and measures the speed before and after. The surface test erases the disk.` | DriveSuitePage.cpp | approved 2026-12-26 |
| `This drive isn't verified, so errors may be the drive's fault and not the disk's.` | SurfaceTest.h | approved 2026-12-30 |
| `The surface test couldn't be started.` | DriveSuitePage.cpp | approved 2026-12-26 |
| `The surface test's results couldn't be saved.` | DriveTestWindow.cpp | approved 2026-12-26 |
| `The surface test finished.` | DriveSuiteRun.cpp | approved 2026-12-26 |
| `The surface test didn't finish` | SurfaceTest.cpp | approved 2026-12-26 |
| `This disk is good` | SurfaceTest.cpp | approved 2026-12-26 |
| `This disk has a bad sector` | SurfaceTest.cpp | approved 2026-12-26 |
| `This disk is failing across its surface` | SurfaceTest.cpp | approved 2026-12-26 |
| `The drive has a problem` | SurfaceTest.cpp | approved 2026-12-26 |
| `The errors didn't repeat` | SurfaceTest.cpp | approved 2026-12-26 |
| `Every sector passed every pattern.` | SurfaceTest.cpp | approved 2026-12-26 |
| `The same places failed more than once. The rest of the disk passed.` | SurfaceTest.cpp | approved 2026-12-26 |
| `The same places failed more than once. {} other {} had errors only once.` | SurfaceTest.cpp | approved 2026-12-26 |
| `{} of {} tracks have errors that repeat.` | SurfaceTest.cpp | approved 2026-12-26 |
| `The head was over the wrong track on {} {}.` | SurfaceTest.cpp | approved 2026-12-26 |
| `The drive's speed is outside the range the tests allow.` | SurfaceTest.cpp | approved 2026-12-26 |
| `The drive's speed is {:.1f} RPM. In its last good result it was {:.1f} RPM.` | SurfaceTest.cpp | approved 2026-12-26 |
| `The drive's speed changed from {:.1f} to {:.1f} RPM during the test.` | SurfaceTest.cpp | approved 2026-12-26 |
| `{} {} had errors only once, so the disk or the drive may be at fault.` | SurfaceTest.cpp | approved 2026-12-26 |
| `Next, run the full suite on this drive. Test the disk again once the drive passes.` | SurfaceTest.cpp | approved 2026-12-26 |
| `Next, run the read/write test on your reference disk, "{}".` | SurfaceTest.cpp | approved 2026-12-26 |
| `Next, run the read/write test on a disk you know is good.` | SurfaceTest.cpp | approved 2026-12-26 |
| `This drive isn't verified, so errors may be the drive's fault and not the disk's.` | SurfaceTest.cpp | approved 2026-12-30 |
| `Steps` | RunPageModel.cpp | approved 2026-12-26 |
| `Stopped after the speed measurement: the drive's speed is outside the range the tests allow. Adjust the drive's speed, then run the test again.` | DriveSuiteRun.cpp | approved 2026-12-26 |
| `{label} (side {A or B})`, a side of a disk whose sides have two labels | DiskTreeNodes.cpp | approved 2026-12-26 |
| `{label} / {label}`, a disk whose sides have two labels | DiskTreeNodes.cpp | approved 2026-12-26 |
| `Waiting for the first reading...` | DriveTestPageModel.cpp | approved 2026-12-27 |
| `Measuring the speed: {} {second or seconds} left` | DriveTestPageModel.cpp | approved 2026-12-27 |
| `Test complete. You can stop at any time, or keep adjusting the speed. The result is the average of the last 10 seconds.` | DriveTestPageModel.cpp | approved 2026-12-27 |
| `Cancel`, the speed test's Stop button in the first 10 seconds | DriveTestPageModel.cpp | approved 2026-12-27 |
| `Test complete: {:.1f} RPM (average over the last 10 seconds).` | DriveTestPageModel.cpp | approved 2026-12-27 |
| `Average {:.1f} RPM over the last 10 seconds` | RunPageModel.cpp | approved 2026-12-27 |
| `Average over the last 10 seconds` | HealthReport.cpp | approved 2026-12-27 |
| `Lowest {:.1f} and highest {:.1f} RPM over the whole test. Average {:.1f} RPM over the last minute.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `High {:.1f}` and `Low {:.1f}`, on the speed chart | DriveTipCharts.cpp | approved 2026-12-27 |
| `Replace with...`, a submenu of an attached drive's menu | DriveTestTreeActions.cpp | approved 2026-12-27 |
| `Choose a drive`, the drop-down of a position with no drive | ComputerPageModel.h | approved 2026-12-27 |
| `Move this and later runs to...`, a submenu of a run's menu | DriveTestTreeActions.cpp | approved 2026-12-27 |

## Drive page, after the walk

| String | File | Status |
|---|---|---|
| `Casso Drive Test`, window title and message box captions | DriveTestWindow.cpp | approved 2026-12-29 |
| `Test this drive`, `Test the disk in this drive`, `Other tools`, headings | DrivePageModel.cpp | awaiting approval |
| `These tests are destructive, use a scratch disk:`, `Non-destructive, read-only tests:`, labels above the buttons | DrivePage.h | approved 2026-12-29 |
| `{:.1f} RPM, which is too {fast or slow}. The {upper or lower} limit is {:.1f} RPM.` | DriveCheckReason.cpp | awaiting approval |
| `{:.1f} RPM, {:.2f}% {slow or fast}`, `{:.1f} RPM`, over the marker of the speed bar | DriveCheckGraph.cpp | awaiting approval |
| `{:.1f} quarter tracks {inward or outward}`, `Centered`, over the marker of the alignment bar | DriveCheckGraph.cpp | awaiting approval |
| `Outward`, `Inward`, the ends of the alignment bar | DriveCheckGraph.cpp | awaiting approval |
| `Track 0`, the start of the track strip | DriveCheckGraphView.cpp | awaiting approval |
| `Read/write`, tile, and `Read/write test`, button and titles, in place of `Format and verify` | DrivePageModel.cpp and others | approved 2026-12-29 |
| `Speed test`, button | DrivePageModel.cpp | approved 2026-12-30 |
| `This is {disk}. Erase it and run the test?`, where the disk is `a DOS 3.3 disk, volume {}`, `a 13-sector DOS 3.2 disk`, `a ProDOS disk, /{}`, `an Apple Pascal disk, {}:`, or `a CP/M disk` | DiskCheck.cpp | approved 2026-12-30 |
| `This disk has data on it, but Casso Drive Test doesn't recognize the format. Erase it and run the test?` | DiskCheck.cpp | approved 2026-12-30 |
| `Casso Drive Test can't read this disk. It may be unformatted or copy-protected. Erase it and run the test?` | DiskCheck.cpp | approved 2026-12-30 |
| `This is {the CassoLink disk, the DOS 3.3 System Master, or the ProDOS User's Disk (/USERS.DISK)}, so Casso Drive Test won't erase it. Use a scratch disk.` | DiskCheck.cpp | approved 2026-12-30 |
| `This disk is write-protected. Remove the write-protect tab or use a different disk.` | DiskCheck.cpp | approved 2026-12-30 |
| `Run the speed test and adjust the drive's speed to between {:.1f} and {:.1f} RPM.` | DriveCheckReason.cpp | awaiting approval |
| `{} of {} sectors failed, on {tracks}.` | DriveCheckReason.cpp | awaiting approval |
| `{} {sector or sectors} failed on one pass and passed on a later one, on {tracks}.` | DriveCheckReason.cpp | awaiting approval |
| `All {} sectors passed.` | DriveCheckReason.cpp | awaiting approval |
| `The head is about {:.1f} quarter tracks too far {inward or outward}. The limit is {:.1f}.` | DriveCheckReason.cpp | awaiting approval |
| `The head stops {:.2f} quarter tracks apart when it moves inward and when it moves outward. The limit is {:.1f}.` | DriveCheckReason.cpp | approved 2026-12-30 |
| ` 1 more problem was found.`, ` {} more problems were found.` | DriveCheckReason.cpp | approved 2026-12-30 |
| `Run this test on another disk, to see whether the disk is the cause.` | DriveCheckReason.h | awaiting approval |
| `Run this test on the same disk in another drive, to see whether the disk is the cause.` | DriveCheckReason.h | awaiting approval |
| `Clean the rails that the head moves on, then run this test again.` | DriveCheckReason.h | awaiting approval |
| `{} of the last {} runs had a warning or failed.` | DriveCheckHistory.cpp | awaiting approval |
| `Retest`, `Erases the disk in the drive` | DrivePage.h, DrivePageModel.h | awaiting approval |
| `Retest speed`, `Retest stepper`, `Retest read/write`, `Retest alignment`, titles | DrivePageModel.cpp | awaiting approval |
| `Put {disk} in the "{drive}" drive, then choose Start.`, where the disk is `any formatted disk`, `a scratch disk`, or `an original commercial disk` | DrivePageModel.cpp | approved 2026-12-30 |
| `The test erases the disk.`, `The test only reads the disk.` | DrivePageModel.cpp | awaiting approval |
| `Full suite: `, `Alignment: `, `Cross-check: `, `Alignment or cross-check: `, each followed by `not run yet`, `no result yet`, `passed on {date}`, `warning on {date}`, `failed on {date}`, `stopped on {date}`, or `needed because a test had a warning or failed on {date}` | DriveVerification.cpp | approved 2026-12-30 |
| `A verified drive has passed the full suite, and either the alignment test or a cross-check. To verify this drive, run {the full suite}{, then }{the alignment test or a cross-check}.`, then ` The quick suite doesn't count.` when the full suite is needed; the tooltip of `Not verified` | DriveVerification.cpp | awaiting approval |

## Test history page

| String | File | Status |
|---|---|---|
| `{test} runs: {drive}`, the title | DriveHistoryPage.cpp | awaiting approval |
| `Runs`, `Select a run to see its results.` | DriveHistoryList.cpp, DriveHistoryPage.h | approved 2026-12-30 |
| `Current result.`, `No result`, `Unknown disk` | DriveHistoryRows.h | awaiting approval |
| `Not counted, because the disk was the cause.` | DriveHistoryRows.h | awaiting approval |

## Test pages, after the walk

| String | File | Status |
|---|---|---|
| `Loading the test...`, `Reading`, `Writing`, `Passed`, `Passed with a warning`, `Failed`, `Stopped`, `Test complete` | DriveTestPageModel.cpp | awaiting approval |
| `Elapsed {}`, `Elapsed {}, about {} left`, `Took {}`, `Waiting for your answer` | TestClock.cpp, DriveSuiteRun.cpp | awaiting approval |
| `{} passed, {} with a warning, {} failed`, then `, {} skipped` | DriveSuiteRun.cpp | awaiting approval |
| `Test complete: {:.1f} RPM (average over the last 10 seconds)` | DriveTestPageModel.cpp | awaiting approval |
| `You can stop at any time, or keep adjusting the speed. The result is the average of the last 10 seconds.` | DriveTestPageModel.cpp | awaiting approval |
| `Put a formatted disk in the drive, then choose Start. Adjust the speed until the reading stays between {:.1f} and {:.1f} RPM.` | DriveTestPageModel.cpp | awaiting approval |
| `Checks that the head stops on each track. Use a scratch disk.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `Formats every track of the disk and reads every sector back. Use a scratch disk.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `Use a commercial disk without copy protection. The alignment test only reads it.` | DriveTestPageModel.cpp | awaiting approval |
| `Saves the raw data from one track or quarter track as a WOZ image.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `Tracks read: {} of {}`, `Whole tracks read: {} of {}`, `Quarter tracks read: {} of {}` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `{Writing or Reading} track {}, pass {} of {}` | DriveTestPageModel.cpp | awaiting approval |
| `Formatting the disk as {}, track {} of {}` | DriveTestPageModel.cpp | awaiting approval |
| `This {model or computer} has no 5.25-inch drive to test.` | DriveTestPageModel.cpp | awaiting approval |
| `The test stopped because the connection was lost.`, `Stopped because the connection was lost.` | DriveTestPageModel.cpp, DriveSuiteRun.cpp | awaiting approval |
| `Inward`, `Outward`, `After moving inward`, `After moving outward`, on the alignment chart | DriveAlignmentChart.cpp | awaiting approval |
| `Track {} captured`, `{} nibbles, {} bits.` | DriveTestPageModel.cpp | awaiting approval |
| `All 3 reads of the track match.`, `2 of the 3 reads of the track match.`, `The 3 reads of the track are all different, so the capture may have errors.` | DriveTestPageModel.cpp | awaiting approval |
| `All 16 sectors were read with no errors.`, `{} of 16 {sector has or sectors have} errors.`, `The track has no standard sectors to check for errors.` | DriveTestPageModel.cpp | awaiting approval |
| `The capture took {} {second or seconds}.` | DriveTestPageModel.cpp | awaiting approval |
| `Save track image...` | CaptureTestView.cpp | awaiting approval |

## Tree, after the walk

| String | File | Status |
|---|---|---|
| `Disk tests`, a group under a drive | DriveTestTreeModel.cpp | awaiting approval |
| `Running: {test}`, where the test can be `full suite` or `quick suite` | DriveTestTreeModel.cpp | awaiting approval |
| `Sort by latest test`, `Sort by name` | DriveTestTreeActions.cpp | awaiting approval |
| `Swap sides`, `Change to side A`, `Change to side B` | DriveTestTreeActions.cpp | awaiting approval |
| `Delete these {} runs? This can't be undone.` | DriveTestTreeActions.cpp | awaiting approval |
| `Casso Drive Test recognizes "{}", so its {other run also moves or other {} runs also move} to "{}".`, with `Move` and `Cancel` | RunDrop.cpp | approved 2026-12-30 |

## Disk and read pages, after the walk

| String | File | Status |
|---|---|---|
| `Is this disk "{}"?`, `Is this disk "{}", side {A or B}?`, with `Yes` and `No` | DiskChoiceView.cpp | awaiting approval |
| `{} of {} sectors match the last read of that disk.`, `The volume name is the same, and {} of {} sectors match the last read of that disk.` | DiskChoiceView.cpp | awaiting approval |
| `This disk doesn't match any disk you've tested.`, `Too little of this disk could be read to compare it with your other disks.` | DiskChoiceView.h | approved 2026-12-30 |
| `New disk`, `Name`, `Side A`, `Side B`, `Save` | DiskChoiceForm.cpp, DiskChoiceView.h | awaiting approval |
| `Every run of {"disk" and "disk"} will move.`, or for the other side of the same disk `Only this run will move.` or `Only the selected runs will move.` | DiskChooser.cpp | approved 2026-12-30 |
| `The data on this disk doesn't match the last read of "{}". Is it the same disk?`, with `Same disk` and `Different disk` | DiskChooser.cpp | approved 2026-12-30 |
| `This disk doesn't have an ID that Casso Drive Test can read. The test writes one, so Casso Drive Test will recognize the disk next time.` | DiskChooser.h | awaiting approval |
| `The disk in the drive is "{}", not "{}". The results are saved under "{}".` | DiskReadPage.cpp | awaiting approval |
| `Read this disk again in:`, `Read this disk again in {drive}:` | TestDiskPage.cpp | awaiting approval |
| `Disk`, `Grid`, the two views of a result | ReadTestView.cpp | awaiting approval |
| `Read again`, `Scan again` | ReadTestPage.cpp, RecoveryScanPage.cpp | awaiting approval |
| `These results may not be valid, because copy protection is often designed to cause read errors.`, then ` Some tracks have no standard data in either drive.` | ReadTestVerdict.cpp | approved 2026-12-30 |
| `The errors line up across the tracks, so the disk may be scratched or creased.` | ReadTestVerdict.cpp | approved 2026-12-30 |
| `Errors on {tracks}`, where the tracks can be `every other track from {} to {}` | ReadTestVerdict.cpp | awaiting approval |
| `{} unreadable {sector or sectors}`, `{} weak {sector or sectors}`, labels in the picture | ReadTestVerdict.cpp | awaiting approval |
| `Save a disk image first. Then run the read/write test to see if the disk can be reused. The test erases the disk.` | ReadTestVerdict.cpp | approved 2026-12-30 |
| `{} of {} {sector or sectors} recovered so far` | RecoveryScanVerdict.cpp | approved 2026-12-30 |
| `Failed sectors were retried up to {} {time or times}.` | RecoveryScanVerdict.cpp | approved 2026-12-30 |
| `1 track was then read for {} turns.`, `{} tracks were then read for up to {} turns each.` | RecoveryScanVerdict.cpp | approved 2026-12-30 |
| `Nothing was written to the disk. The recovered data is saved with the results, so you can save a disk image now or later.` | RecoveryScanVerdict.h | approved 2026-12-30 |
| `Save disk image...`, `Show "{file}" in its folder` | DiskImageSaver.cpp | awaiting approval |
| `{counts} so far`, `No retries so far` | ReadTestRun.cpp | awaiting approval |
| `Retried {} {time or times}`, `Track read for {} turns`, lines of a sector's tooltip | ReadTestView.cpp | approved 2026-12-30 |
| `Each drive formats a scratch disk, and the other drive reads it. Use this to check alignment when you don't have a commercial disk.` | CrossCheckPage.cpp | approved 2026-12-30 |
| `Erases the disk in the "{}" drive`, on the cross-check page | CrossCheckPage.cpp | awaiting approval |
| `Move the disk to the "{}" drive, with the same side up, then choose Continue.` | CrossCheck.cpp | awaiting approval |

## Drive Test page, tour, and help

| String | File | Status |
|---|---|---|
| `Drive Test`, the node under CassoLink | TreeModel.cpp | awaiting approval |
| `Open Casso Drive Test`, `Take the tour`, `How the tests work`, `Tested drives`, `Drives are listed here after their first test.` | DriveTestHomePage.h | awaiting approval |
| `Last test {date}` | DriveTestHomeList.cpp | awaiting approval |
| The two paragraphs on the page that start `Casso Drive Test checks the 5.25-inch drives` and `You need a CassoLink connection` | DriveTestHomePage.cpp | awaiting approval |
| `Tour`, the button at the top of the window | DriveTestWindow.cpp | awaiting approval |
| `The tour can't start while a test is running. Try again when the test ends.` | DriveTestWindow.cpp | awaiting approval |
| `How this test works` | DriveTestFormPane.h | awaiting approval |
| `Example Apple //c`, `Example disk`, `Spare drive` | DriveTestExample.cpp | awaiting approval |
| The steps of the tour | DriveTestWalkthrough.cpp | awaiting approval |
| The Drive Test step of the CassoLink walkthrough, and `Drive Test` under Walkthroughs | ExplorerWalkthroughTopics.cpp | awaiting approval |
| The Casso Drive Test help page | DriveTestHelp.cpp | awaiting approval |

## Alignment step of the full suite, and the drive page verdict

| String | File | Status |
|---|---|---|
| `Alignment test, commercial disk`, the step in the suite list | DriveSuiteRun.cpp | awaiting approval |
| `The tests on the scratch disk are done.` then `To test the drive's alignment, take out the scratch disk and insert a commercial disk without copy protection, then choose Continue. The alignment test only reads it.` then `Choose Skip to finish without the alignment test.` | DriveSuiteSteps.h | awaiting approval |
| `The scratch disk is in the drive. The alignment test needs a disk that a different drive wrote.` then `Insert a commercial disk without copy protection, then choose Continue. Choose Skip to finish without the alignment test.` | DriveSuiteSteps.h | awaiting approval |
| `Continue`, `Skip`, the buttons of those two messages | DriveTestPromptPresenter.cpp | awaiting approval |
| `{Check} test failed`, `{Check} test has a warning`, `{} tests need a look`, `Verified: this drive passed every test`, `No problems found`, `Not tested yet`, the verdict's heading | DrivePageModel.cpp | awaiting approval |
| `To verify this drive, pass the full suite and either the alignment test or a cross-check.`, followed by ` The full suite ends with the alignment test.` until the suite has passed | DrivePageModel.cpp | awaiting approval |
| `Run full suite`, `Run alignment test`, the buttons of the steps that verify a drive | DrivePageModel.cpp | awaiting approval |
| `Run`, the button of a tile with no result | DrivePage.h | awaiting approval |
| `Not run.`, `Not run. Needs a commercial disk.`, `Not run. Needs any formatted disk.` | DrivePageModel.cpp | awaiting approval |
| `Speed test`, `Stepper test`, `Read/write test`, `Alignment test`, titles of the message before a first run | DrivePageModel.cpp | awaiting approval |
| Full suite help: `Last, you can insert a commercial disk for the alignment test, or skip that step.` and `The alignment test at the end needs a commercial disk without copy protection, and only reads it.` | DriveTestHelp.cpp | awaiting approval |
| Tour: `At the end, insert a commercial disk for the alignment test, which verifies the drive.` | DriveTestWalkthrough.cpp | awaiting approval |
| Full suite page: `At the end, you can insert a commercial disk for the alignment test.`, after the intro | DriveSuitePage.cpp | awaiting approval |

## Failures after the next track is written, and the head's play

| String | File | Status |
|---|---|---|
| `damaged when the next track was written ({failed read})`, `misread once after the next track was written ({failed read})`, and `failed after the next track was written` for an older run | DriveTestPageModel.cpp | approved 2026-12-30 |
| `, on an earlier pass`, after a failure in the list of failed sectors | DriveTestPageModel.cpp | approved 2026-12-30 |
| `Failed after the next track was written`, `Misread once after the next track was written`, rows of the exported report | HealthReport.cpp | approved 2026-12-30 |
| `Head stops {:.2f} quarter tracks apart moving inward and outward (limit {:.1f})`, also after `Alignment is good. ` | AlignmentTest.cpp | approved 2026-12-30 |
| `head stops {:.2f} quarter tracks apart`, the alignment step's result in a full suite | DriveSuiteRun.cpp | approved 2026-12-30 |
| Read/write help: `The neighbor-track check also writes the next track and reads the first one again, to find a head that damages the track next to it. A sector that fails this check is read up to 2 more times. If one of those reads is correct, the result is a misread and not damage, but the sector is counted as bad.` | DriveTestHelp.cpp | approved 2026-12-30 |
| Alignment help: `The two results are different when the head stops in a slightly different place from each direction.` and `The same limits apply to the distance between where the head stops moving inward and moving outward.` | DriveTestHelp.cpp | approved 2026-12-30 |

## Wording review

| Text | Where | Status |
|---|---|---|
| `The head stops in a different place moving inward than moving outward` | StepperTest.cpp | approved 2026-12-30 |
| `The head undershoots: it stops short after changing direction`, or `The head undershoots track {}: ...` for one track | StepperTest.cpp | awaiting approval |
| `The head overshoots: it goes too far after changing direction`, or `The head overshoots track {}: ...` for one track | StepperTest.cpp | awaiting approval |
| `Track {} reads differently after moving inward than after moving outward` | StepperTest.cpp | approved 2026-12-30 |
| `After moving inward`, `After moving outward`, `1 quarter track inward`, `1 quarter track outward` | DriveStepperMap.cpp | approved 2026-12-30 |
| `then runs the read/write test with every pattern.` | DriveSuitePage.cpp | approved 2026-12-30 |
| `Writes every pattern to the disk, reads each one several times, and measures the speed before and after.` | DriveSuitePage.cpp | approved 2026-12-30 |
| `Track capture` | DrivePageModel.cpp, RunPageModel.cpp, DriveTestPage.cpp, HealthReport.cpp | approved 2026-12-30 |
| `Speed test`, `Alignment test`, `Full suite`, `Quick suite` | on the Apple's screen, DriveTestRuns.cpp and DriveSuiteSteps.cpp | approved 2026-12-30 |
| `Waiting for Casso Drive Test` | on the Apple's screen, DiagCommon.s | approved 2026-12-30 |
| `Drive test`, with no ellipsis | CassoLinkManager.cpp | approved 2026-12-30 |
| `Neighboring track` | legend, DriveVerifyGrid.cpp | approved 2026-12-30 |
| `The disk is write-protected, so nothing was written. Remove the write-protect tab or use a different disk.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `No 5.25-inch drive controller was found.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `More sectors failed on each of the last passes, on tracks that passed at first. The disk's coating may be wearing off.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `In their original places, {} of {} sectors passed. With each sector half a sector later, {} of {} passed.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `Nothing was found to capture. The track may be unformatted, or the drive may be empty.` | DriveTestPageModel.cpp | approved 2026-12-30 |
| `Stopped because no disk or drive was found.` | DriveSuiteRun.cpp, CrossCheck.cpp | approved 2026-12-30 |
| `The cause isn't clear yet` | DiskPageModel.cpp, ReadTestVerdict.cpp | approved 2026-12-30 |
| `Save` | button of a disk's label, RunDiskModel.h | approved 2026-12-30 |
| `The head is off center when {} reads the disk {} wrote.`, `The head is off center when each drive reads the disk the other wrote.` | CrossCheck.cpp | approved 2026-12-30 |
| `This disk can't be used to measure whether the head is centered`, `This disk can't be used to measure whether the head stops in the same place each time` | AlignmentTest.cpp | approved 2026-12-30 |
| `All {} sectors were read with no retries, but some were read only once.` | ReadTestVerdict.cpp | approved 2026-12-30 |
| `This disk has bad spots on many tracks`, `The drive isn't working right` | SurfaceTest.cpp | approved 2026-12-30 |
| `Failed sectors by type`, `Failed sectors`, `Runs used for this verdict`, `Coating wearing off`, `Sectors passed, each half a sector later` | HealthReport.cpp | approved 2026-12-30 |
| `Drive summary report`, the title of a drive's report | HealthReport.cpp | wording by the owner 2026-12-30 |
| `Drive test report`, the title of one run's report | HealthReport.cpp | awaiting approval |
| `{machine} - {drive} - Summary Report {date}.html`, `{machine} - {drive} - Test Report {date} {time}.html`, suggested file names | HealthReport.cpp | approved 2026-12-31 |
| `The report couldn't be saved.` | DriveTestWindow.cpp | awaiting approval |
| `Clean the drive's head, then run the full suite on two different disks. If both pass, the drive is good again.` | DiskDiagnosisText.h | approved 2026-12-31 |
| `{n} disk[s] failed in this drive and passed in another drive.` | DiskDiagnosisText.cpp | awaiting approval |
| `{disk} passed since the last failure. Run the full suite on a different disk. If it passes too, the drive is good again.` | DiskDiagnosisText.cpp | awaiting approval |
| `Find the cause`, `Repair steps` for a bad drive, `Steps`, `Start`, `Check {drive or disk}` | CauseChecklist | awaiting approval |
| `Is this drive bad?`, `This drive is likely bad`, `This drive is bad`, `This drive is probably fine`, `This drive is fine` | CauseChecklist | awaiting approval |
| `Is this disk bad?`, `This disk is likely bad`, `This disk is bad`, `This disk is fine` | CauseChecklist | awaiting approval |
| `{disk} failed in {drive}`, `{disk} passed in {drive}` | CauseChecklist | awaiting approval |
| `Test a different scratch disk in {drive}`, `Test {disk} in {drive}`, `Test {disk} in {drive} again`, or `Read` for a read test | CauseChecklist | awaiting approval |
| `Clean the drive's head, then test a scratch disk in {drive}`, `Connect another drive, then test {disk} in it` | CauseChecklist | awaiting approval |
| `Clean the drive's head, then test it with two disks. If both pass, the drive is good again.`, `{disk} passed since the last failure. If another disk passes too, the drive is good again.` | CauseChecklist | awaiting approval |
| `{n} disks failed in it.`, `Another disk passed in it after {disk} failed.`, `The last test of each disk passed in this drive.` | CauseChecklist | awaiting approval |
| `It failed in {drives}. Don't use it.`, `Save a copy of its data, then don't use it.`, `It failed in {drive} but passed in {drive}, so check {drive} next.`, `It failed in {drive}, but that drive is bad. It passed in {drive}.`, `It passed the last test in each drive.` | CauseChecklist | awaiting approval |
| `Put {disk} in {drive}, then choose Start.`, `The read/write test erases the disk and takes about 20 minutes.`, `The read test doesn't write to the disk.`, `Clean the drive's head first.` | CauseChecklist | awaiting approval |
| `Connect the drive's computer to start a test.`, `A test is running.` | CauseChecklist | awaiting approval |
| `Read/write test`, `Runs the read/write test with two passes of every pattern. The test erases the disk, so use a scratch disk.`, `The read/write test couldn't be started.`, `The read/write test finished.`, `The read/write test's results couldn't be saved.`, `Read/write test result` | DriveSuitePage.cpp, DriveSuiteRun.cpp, DriveTestWindow.cpp, RunPageModel.cpp | awaiting approval |
