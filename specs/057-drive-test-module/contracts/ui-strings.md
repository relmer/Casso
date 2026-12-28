# Drive test text

Text in the drive test window. A new row is marked "awaiting approval", and needs
approval before a merge to master. `{}` is a value filled in at run time.

## Disk page and tree

| String | File | Status |
|---|---|---|
| `No read tests` | DiskPageModel.cpp | approved 2026-12-26 |
| `A read-only test that checks the disk and file system for errors.` | DiskPageModel.cpp | approved 2026-12-26 |
| `Tests that wrote on this disk` | DiskPageModel.h | approved 2026-12-26 |
| `Reads from before the last format aren't used here.` | DiskPageModel.h | approved 2026-12-26 |
| `Connect a computer to test this disk.` | DiskPageModel.h | approved 2026-12-26 |
| `Never formatted by Casso Explorer` | DiskPageModel.cpp | approved 2026-12-26 |
| `Read in {} drives` | DiskPageModel.cpp | approved 2026-12-26 |
| `Every drive read this disk cleanly` | DiskPageModel.cpp | approved 2026-12-26 |
| `Two or more drives have errors in the same places, outlined in white. The surface may be damaged, or the recording may be weak.` | DiskPageModel.cpp | approved 2026-12-26 |
| `The other drives read this disk with no errors.` | DiskPageModel.cpp | approved 2026-12-26 |
| `{}: {}. Last test: {}.` | DiskPageModel.cpp | approved 2026-12-26 |

## Choosing a disk

| String | File | Status |
|---|---|---|
| `Which disk is this?` | DiskChoiceDialog.cpp | approved 2026-12-26 |
| `A new disk` | DiskChoiceDialog.cpp | approved 2026-12-26 |
| `A disk in the list` | DiskChoiceDialog.cpp | approved 2026-12-26 |
| `Every run of "{}" moves to the disk you choose.` | DiskChooser.cpp | approved 2026-12-26 |
| `No name` | DiskChoiceView.h | approved 2026-12-26 |
| `Choose disk...` | DiskChoiceView.h | approved 2026-12-26 |
| `Yes, add it` | DiskChoiceView.h | approved 2026-12-26 |
| `Choose another...` | DiskChoiceView.h | approved 2026-12-26 |
| `This looks like "{}"{}. {} of {} sectors match its last read.` | DiskChoiceView.cpp | approved 2026-12-26 |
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
| `Show as disk` | ReadTestView.cpp | approved 2026-12-26 |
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
| `In both drives, whole tracks have no standard data, which is common on copy-protected disks.` | ReadTestVerdict.cpp | approved 2026-12-27 |
| `In two or more drives, whole tracks have no standard data, which is common on copy-protected disks.` | DiskPageModel.cpp | approved 2026-12-27 |

## Recovery scan

| String | File | Status |
|---|---|---|
| `Recovery scan` | DrivePageModel.cpp | approved 2026-12-26 |
| `Test a disk` | DrivePageModel.cpp | approved 2026-12-26 |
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
| `{} recovered, {} unreadable so far` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `No unreadable sectors so far` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `All sectors` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Read once` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `Reconstructed, may have errors` | RecoveryScanVerdict.cpp | approved 2026-12-26 |
| `This drive isn't verified, so sectors that failed may be the drive's fault and not the disk's.` | DiskRecoveryScan.cpp | approved 2026-12-26 |

## Quick suite

| String | File | Status |
|---|---|---|
| `Run quick suite` | DrivePageModel.cpp, DriveSuitePage.cpp | approved 2026-12-27 |
| `Quick suite`, the page's title and the label of a saved run | DriveSuitePage.cpp, DriveTestTreeModel.cpp, RunPageModel.cpp, HealthReport.cpp | approved 2026-12-27 |
| `A shorter check for after you clean the head or adjust the speed. Measures the speed for 10 seconds, runs the stepper test on whole tracks only, then formats and verifies the disk once each with Dense and Sparse. It doesn't count toward verifying the drive. The suite erases the disk, so use a scratch disk.` | DriveSuitePage.cpp | approved 2026-12-27 |
| `Stepper test, whole tracks` | DriveSuiteRun.cpp | approved 2026-12-27 |
| `{} tracks tested.` | DriveTestPageModel.cpp | approved 2026-12-27 |
| `Quick suite result` | RunPageModel.cpp | approved 2026-12-27 |
| `Quick drive test: step {} of {}`, on the Apple | DriveSuiteSteps.cpp | approved 2026-12-27 |

## Surface test

| String | File | Status |
|---|---|---|
| `Surface test` | DrivePageModel.cpp | approved 2026-12-26 |
| `Finds bad spots on a disk. Formats the disk with every pattern, reads each write several times, and measures the speed before and after. The surface test erases the disk.` | DriveSuitePage.cpp | approved 2026-12-26 |
| `This drive isn't verified, so the result can't separate the disk's errors from the drive's.` | SurfaceTest.h | approved 2026-12-26 |
| `Run surface test` | DriveSuitePage.cpp | approved 2026-12-26 |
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
| `Next, run Format and verify on your reference disk, "{}".` | SurfaceTest.cpp | approved 2026-12-26 |
| `Next, run Format and verify on a disk you know is good.` | SurfaceTest.cpp | approved 2026-12-26 |
| `This drive isn't verified, so the errors may be the drive's fault and not the disk's.` | SurfaceTest.cpp | approved 2026-12-26 |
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
| `Lowest {:.1f} and highest {:.1f} RPM over the whole test. Mean {:.1f} RPM over the last minute.` | DriveTestPageModel.cpp | approved 2026-12-27 |
| `High {:.1f}` and `Low {:.1f}`, on the speed chart | DriveTipCharts.cpp | approved 2026-12-27 |
| `Replace with...`, a submenu of an attached drive's menu | DriveTestTreeActions.cpp | approved 2026-12-27 |
| `Choose a drive`, the drop-down of a position with no drive | ComputerPageModel.h | approved 2026-12-27 |
| `Move this and later runs to...`, a submenu of a run's menu | DriveTestTreeActions.cpp | approved 2026-12-27 |
