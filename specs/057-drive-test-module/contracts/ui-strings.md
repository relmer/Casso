# Drive test text awaiting approval

New text in the drive test window. Every row marked "awaiting approval"
needs it before a merge to master. `{}` is a value filled in at run time.

## Disk page and tree

| String | File | Status |
|---|---|---|
| `No read tests` | DiskPageModel.cpp | awaiting approval |
| `A read-only test that checks the disk and file system for errors.` | DiskPageModel.cpp | approved 2026-12-26 |
| `Tests that wrote on this disk` | DiskPageModel.h | awaiting approval |
| `Reads from before the last format aren't used here.` | DiskPageModel.h | awaiting approval |
| `Connect a computer to test this disk.` | DiskPageModel.h | awaiting approval |
| `Never formatted by Casso Explorer` | DiskPageModel.cpp | awaiting approval |
| `Read in {} drives` | DiskPageModel.cpp | awaiting approval |
| `Every drive read this disk cleanly` | DiskPageModel.cpp | awaiting approval |
| `Two or more drives have errors in the same places, outlined in white. The surface may be damaged, or the recording may be weak.` | DiskPageModel.cpp | awaiting approval |
| `The other drives read this disk with no errors.` | DiskPageModel.cpp | awaiting approval |
| `{}: {}. Last test: {}.` | DiskPageModel.cpp | awaiting approval |

## Choosing a disk

| String | File | Status |
|---|---|---|
| `Which disk is this?` | DiskChoiceDialog.cpp | awaiting approval |
| `A new disk` | DiskChoiceDialog.cpp | awaiting approval |
| `A disk in the list` | DiskChoiceDialog.cpp | awaiting approval |
| `Every run of "{}" moves to the disk you choose.` | DiskChooser.cpp | awaiting approval |
| `No name` | DiskChoiceView.h | awaiting approval |
| `Choose disk...` | DiskChoiceView.h | awaiting approval |
| `Yes, add it` | DiskChoiceView.h | awaiting approval |
| `Choose another...` | DiskChoiceView.h | awaiting approval |
| `This looks like "{}"{}. {} of {} sectors match its last read.` | DiskChoiceView.cpp | awaiting approval |
| ` Its saved run stays under its drive.` | DriveTestTreeActions.cpp | awaiting approval |
| ` This can't be undone.` | DriveTestTreeActions.cpp | awaiting approval |
| `The change couldn't be saved.` | DiskChooser.cpp | awaiting approval |
| `Put the disk "{}" in the drive, then choose Start. ` | DiskReadPage.cpp | awaiting approval |

## Read test

| String | File | Status |
|---|---|---|
| `All {} sectors were read with no retries, but not all of them twice.` | ReadTestVerdict.cpp | awaiting approval |
| `Not read` | ReadTestView.cpp | awaiting approval |
| `Retrying track {}` | ReadTestRun.cpp | awaiting approval |
| `Reading track {} of {} a second time` | ReadTestRun.cpp | awaiting approval |
| `{} of {} sectors read twice` | ReadTestRun.cpp | awaiting approval |
| `Finishing` | ReadTestRun.cpp | awaiting approval |
| `Show as disk` | ReadTestView.cpp | awaiting approval |
| `Read in 1 drive` | DiskPageModel.cpp | awaiting approval |
| `Read in another drive` | ReadTestPage.cpp | awaiting approval |
| `Read in {} drives` | DiskPageModel.cpp | awaiting approval |
| `The read test couldn't be started.` | ReadTestPage.cpp | awaiting approval |
| `The image couldn't be saved.` | DiskReadPage.cpp | awaiting approval |
| `The read test's results couldn't be saved.` | DriveTestWindow.cpp | awaiting approval |

## Recovery scan

| String | File | Status |
|---|---|---|
| `Recovery scan` | DrivePageModel.cpp | awaiting approval |
| `Test a disk` | DrivePageModel.cpp | awaiting approval |
| `Recover sectors...` | ReadTestPage.cpp | awaiting approval |
| `Saves what can be read from a failing disk. Every sector is read once first, and the tracks with errors are then read many times. Each track with errors takes about two minutes.` | RecoveryScanPage.cpp | awaiting approval |
| `The recovery scan couldn't be started.` | RecoveryScanPage.cpp | awaiting approval |
| `The recovery scan's results couldn't be saved.` | DriveTestWindow.cpp | awaiting approval |
| `Every sector was read` | RecoveryScanVerdict.cpp | awaiting approval |
| `Every sector was recovered` | RecoveryScanVerdict.cpp | awaiting approval |
| ` couldn't be recovered` | RecoveryScanVerdict.cpp | awaiting approval |
| `The scan didn't finish` | RecoveryScanVerdict.cpp | awaiting approval |
| `Nothing was read` | ReadTestVerdict.cpp | awaiting approval |
| `There's no disk to read` | ReadTestVerdict.cpp | awaiting approval |
| `{} of {} sectors are good.` | RecoveryScanVerdict.cpp | awaiting approval |
| ` recovered from several reads that match.` | RecoveryScanVerdict.cpp | awaiting approval |
| ` reconstructed, and may have errors.` | RecoveryScanVerdict.cpp | awaiting approval |
| ` read only once.` | RecoveryScanVerdict.cpp | awaiting approval |
| `Recovering track {}, turn {} of {}` | RecoveryScanVerdict.cpp | awaiting approval |
| `{} recovered, {} unreadable so far` | RecoveryScanVerdict.cpp | awaiting approval |
| `No unreadable sectors so far` | RecoveryScanVerdict.cpp | awaiting approval |
| `All sectors` | RecoveryScanVerdict.cpp | awaiting approval |
| `Read once` | RecoveryScanVerdict.cpp | awaiting approval |
| `Reconstructed, may have errors` | RecoveryScanVerdict.cpp | awaiting approval |
| `This drive isn't verified, so sectors that failed may be the drive's fault and not the disk's.` | DiskRecoveryScan.cpp | awaiting approval |

## Surface test

| String | File | Status |
|---|---|---|
| `Surface test` | DrivePageModel.cpp | awaiting approval |
| `Finds bad spots on a disk. Formats the disk with every pattern, reads each write several times, and measures the speed before and after. The surface test erases the disk.` | DriveSuitePage.cpp | awaiting approval |
| `This drive isn't verified, so the result can't separate the disk's errors from the drive's.` | SurfaceTest.h | awaiting approval |
| `Run surface test` | DriveSuitePage.cpp | awaiting approval |
| `The surface test couldn't be started.` | DriveSuitePage.cpp | awaiting approval |
| `The surface test's results couldn't be saved.` | DriveTestWindow.cpp | awaiting approval |
| `The surface test finished.` | DriveSuiteRun.cpp | awaiting approval |
| `The surface test didn't finish` | SurfaceTest.cpp | awaiting approval |
| `This disk is good` | SurfaceTest.cpp | awaiting approval |
| `This disk has a bad sector` | SurfaceTest.cpp | awaiting approval |
| `This disk is failing across its surface` | SurfaceTest.cpp | awaiting approval |
| `The drive has a problem` | SurfaceTest.cpp | awaiting approval |
| `The errors didn't repeat` | SurfaceTest.cpp | awaiting approval |
| `Every sector passed every pattern.` | SurfaceTest.cpp | awaiting approval |
| `The same places failed more than once. The rest of the disk passed.` | SurfaceTest.cpp | awaiting approval |
| `The same places failed more than once. {} other {} had errors only once.` | SurfaceTest.cpp | awaiting approval |
| `{} of {} tracks have errors that repeat.` | SurfaceTest.cpp | awaiting approval |
| `The head was over the wrong track on {} {}.` | SurfaceTest.cpp | awaiting approval |
| `The drive's speed is outside the range the tests allow.` | SurfaceTest.cpp | awaiting approval |
| `The drive's speed is {:.1f} RPM. In its last good result it was {:.1f} RPM.` | SurfaceTest.cpp | awaiting approval |
| `The drive's speed changed from {:.1f} to {:.1f} RPM during the test.` | SurfaceTest.cpp | awaiting approval |
| `{} {} had errors only once, so the disk or the drive may be at fault.` | SurfaceTest.cpp | awaiting approval |
| `Next, run the full suite on this drive. Test the disk again once the drive passes.` | SurfaceTest.cpp | awaiting approval |
| `Next, run Format and verify on your reference disk, "{}".` | SurfaceTest.cpp | awaiting approval |
| `Next, run Format and verify on a disk you know is good.` | SurfaceTest.cpp | awaiting approval |
| `This drive isn't verified, so the errors may be the drive's fault and not the disk's.` | SurfaceTest.cpp | awaiting approval |
| `Steps` | RunPageModel.cpp | awaiting approval |
| `Stopped after the speed measurement: the drive's speed is outside the range the tests allow. Adjust the drive's speed, then run the test again.` | DriveSuiteRun.cpp | awaiting approval |
