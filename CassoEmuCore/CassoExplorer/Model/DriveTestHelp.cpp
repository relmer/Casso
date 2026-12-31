#include "Pch.h"

#include "CassoExplorer/Model/DriveTestHelp.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/ReadTestData.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"





static constexpr const char  s_kMarkdown[] =
    "# Casso Drive Test\n"
    "\n"
    "Casso Drive Test checks the 5.25-inch drives of a connected Apple II and the disks in them. When a disk doesn't "
    "read, the tests help you find out whether the disk or the drive is the problem.\n"
    "\n"
    "You need a [CassoLink](help:cassolink) connection to an Apple II with a 5.25-inch drive. 3.5-inch drives can't be "
    "tested yet.\n"
    "\n"
    "## Where to start\n"
    "\n"
    "- To check a drive, run the [full suite](help:drivetest#full-suite) with a scratch disk.\n"
    "- To check a disk without erasing it, run the [read test](help:drivetest#read-test).\n"
    "- To save the files on a failing disk, run the [recovery scan](help:drivetest#recovery-scan).\n"
    "- After you clean the head or adjust the speed, run the [quick suite](help:drivetest#quick-suite).\n"
    "\n"
    "A drive is **verified** when it has passed the full suite, and either the "
    "[alignment test](help:drivetest#alignment-test) or a [cross-check](help:drivetest#cross-check).\n"
    "\n"
    "## Speed test\n"
    "\n"
    "Measures how fast the drive spins the disk. The correct speed is 300 RPM.\n"
    "\n"
    "- **Disk:** any formatted disk. The test only reads it.\n"
    "- **Result:** the average of the last 10 seconds. 298.5 to 301.5 RPM is good. 297.3 to 302.8 RPM is a warning. "
    "Any other speed is bad. When you adjust a drive, aim for 299.5 to 300.5 RPM, which is as close as the test can "
    "measure.\n"
    "- **If it fails:** adjust the drive's speed while the test runs. The gauge shows the new speed as you turn the screw.\n"
    "\n"
    "## Read/write test\n"
    "\n"
    "Formats all 35 tracks, writes a pattern to every sector, and reads it back. Bad sectors show where the disk is "
    "damaged or the drive can't write.\n"
    "\n"
    "Each pattern finds a different problem:\n"
    "\n"
    "- **Track identity** writes the track, sector, and pass numbers into each sector. It finds a head that wrote to "
    "the wrong track.\n"
    "- **Dense** has the most magnetic changes in each inch of the disk. It finds a worn surface and a dirty head.\n"
    "- **Sparse** has the fewest. It finds a drive that misreads long stretches with no magnetic changes, often because its "
    "speed is off.\n"
    "- **Alternating** and **Random** are closer to the data on a real disk.\n"
    "\n"
    "The neighboring track check also writes the next track and reads the first one again, to find a head that damages "
    "the track next to it. A sector that fails this check is read up to 2 more times. If one of those reads is "
    "correct, the result is a misread and not damage, but the sector is counted as bad.\n"
    "\n"
    "- **Disk:** a scratch disk. The test erases it.\n"
    "- **Result:** no bad sectors is good. Up to 16 bad sectors is a warning, and more than 16 is bad.\n"
    "- **If it fails:** clean the head and run the test again with another scratch disk. When the errors stay with the "
    "disk, throw the disk away. When they happen on both disks, the problem is the drive.\n"
    "\n"
    "## Stepper test\n"
    "\n"
    "Checks that the motor that moves the head stops in the right place. First the test writes and reads every whole "
    "track. Then it does the same at each of 140 quarter-track positions, moving to each one from both directions.\n"
    "\n"
    "- **Disk:** a scratch disk. The test erases it.\n"
    "- **Result:** good means that the head stopped in the right place every time. A short step, or a position that "
    "reads differently from each direction, is a warning. A step to the wrong track, a position that can't be read, "
    "or track 0 not being found again is bad.\n"
    "- **If it fails:** clean and lightly lubricate the rails that the head moves on, then run the test again.\n"
    "\n"
    "## Alignment test\n"
    "\n"
    "Checks that the head is centered on the tracks, so the drive can read disks from other drives and they can read "
    "its disks.\n"
    "\n"
    "A commercial disk was written by a machine with a precisely centered head, so its tracks are in the right places. "
    "The test reads 8 tracks across that disk: at the track, a quarter track to each side, and half a track to each "
    "side. It does this after moving inward and again after moving outward. The two results are different when the head "
    "stops in a slightly different place from each direction.\n"
    "\n"
    "Halfway between two tracks, the head reads the track it's closer to. From that, the test works out how far the "
    "head is off center, in quarter tracks.\n"
    "\n"
    "- **Disk:** a commercial disk without copy protection. The test only reads it.\n"
    "- **Result:** up to 0.5 quarter tracks off center is good, and 1.0 or more is bad. The same limits apply to the "
    "distance between where the head stops moving inward and moving outward. A drive that is off center "
    "can still read the disks that it wrote.\n"
    "- **If it fails:** run it again with another commercial disk, to be sure that the disk isn't the problem. Then "
    "have the drive aligned.\n"
    "\n"
    "## Cross-check\n"
    "\n"
    "Checks the alignment of two drives on the same computer when you don't have a commercial disk. One drive formats a "
    "scratch disk and the other drive reads it. Then the test is repeated with the drives swapped.\n"
    "\n"
    "- **Disk:** a scratch disk. The test erases it.\n"
    "- **Result:** good means that each drive can read what the other one wrote. After a failure, either "
    "drive could be the one that is off.\n"
    "- **If it fails:** run the alignment test on each drive, or cross-check each one with a drive that you trust.\n"
    "\n"
    "## Read test\n"
    "\n"
    "Checks a disk that you want to keep. The test reads every sector twice, and tries a sector that fails up to "
    "3 more times. The results list the tracks and the files that have errors.\n"
    "\n"
    "- **Disk:** any 16-sector disk. The test only reads it.\n"
    "- **Result:** a good sector was read every time. A weak sector failed at least once and was then read. An "
    "unreadable sector failed every time.\n"
    "- **If it fails:** clean the head and run it again, or read the disk in another drive. If the same sectors fail, "
    "the disk is damaged. Run the recovery scan to save what's on it.\n"
    "\n"
    "A copy-protected disk can have unreadable sectors on purpose, so errors on one may not be damage.\n"
    "\n"
    "## Surface test\n"
    "\n"
    "Finds out whether a disk is good enough to use. The test writes every pattern, reads each one 3 times, and "
    "measures the drive's speed at the start and the end.\n"
    "\n"
    "- **Disk:** the disk that you want to check. The test erases it.\n"
    "- **Result:** errors that repeat in the same place are bad spots on the disk. Errors that never repeat can be "
    "the disk or the drive. If the speed changes by more than 1%, the drive is the problem.\n"
    "- **If it fails:** throw the disk away if the bad spots are the disk's. Use a verified drive for this test, so "
    "that you can trust the answer.\n"
    "\n"
    "## Recovery scan\n"
    "\n"
    "Saves what can be read from a failing disk. The test reads every sector once, then reads the sectors that failed "
    "up to 3 more times. For a track that still has errors, it captures up to 50 turns of the disk, on the track and a "
    "quarter track to each side, and puts together a good copy of each sector from them.\n"
    "\n"
    "- **Disk:** a 16-sector disk with errors. The test only reads it.\n"
    "- **Result:** a disk image that you can save. Sectors that couldn't be read are zeros in the image, and the "
    "results list them.\n"
    "- **If sectors are missing:** clean the head and run it again, or run it in another drive.\n"
    "\n"
    "## Track capture\n"
    "\n"
    "Saves the raw data of one track, or of a position between two tracks, as a WOZ image. Open it in the Disk "
    "Inspector to study a damaged track or a copy-protected one.\n"
    "\n"
    "- **Disk:** any disk. The test only reads it.\n"
    "- **Result:** the test reads the track 3 times. When the reads match, you can trust the capture. When they "
    "don't, the track is weak or damaged there.\n"
    "\n"
    "## Full suite\n"
    "\n"
    "The complete check of a drive. It checks the disk, measures the speed for 10 seconds, runs the stepper test, and "
    "then runs the read/write test with every pattern and the neighboring track check, 2 passes each unless you change "
    "it. Last, you can insert a commercial disk for the alignment test, or skip that step.\n"
    "\n"
    "- **Disk:** a scratch disk in good condition. The suite erases it. The alignment test at the end needs a "
    "commercial disk without copy protection, and only reads it.\n"
    "- **Result:** the drive passes when every test is good. The suite stops early if the speed is bad, because "
    "a wrong speed affects every other test.\n"
    "- **If it fails:** fix the first problem in the list, then run the suite again.\n"
    "\n"
    "## Quick suite\n"
    "\n"
    "A shorter check for after you clean the head or adjust the speed. It measures the speed for 10 seconds, runs the "
    "stepper test on whole tracks only, and runs the read/write test once with Dense and once with Sparse.\n"
    "\n"
    "- **Disk:** a scratch disk. The suite erases it.\n"
    "- **Result:** it finds the common problems, but it doesn't count toward verifying the drive.\n";





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHelp::GetMarkdown
//
////////////////////////////////////////////////////////////////////////////////

const char * DriveTestHelp::GetMarkdown()
{
    return s_kMarkdown;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHelp::GetTestSection
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestHelp::GetTestSection (Byte testId)
{
    std::string  section;



    switch (testId)
    {
        case DriveSpeedTest::kTestId:    section = "speed-test";       break;
        case TrackVerifyTest::kTestId:   section = "read-write-test";  break;
        case StepperTest::kTestId:       section = "stepper-test";     break;
        case AlignmentTest::kTestId:     section = "alignment-test";   break;
        case CrossCheck::kTestId:        section = "cross-check";      break;
        case ReadTestData::kTestId:      section = "read-test";        break;
        case SurfaceTest::kTestId:       section = "surface-test";     break;
        case DiskRecoveryScan::kTestId:  section = "recovery-scan";    break;
        case TrackCaptureTest::kTestId:  section = "track-capture";    break;
    }

    return section;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHelp::GetRunSection
//
//  A test's run is saved with its result first.
//
////////////////////////////////////////////////////////////////////////////////

std::string DriveTestHelp::GetRunSection (const DiagnosticRun & run)
{
    std::string  section;



    switch (run.kind)
    {
        case DiagnosticRunKind::Suite: section = kFullSuiteSection;                                                        break;
        case DiagnosticRunKind::Quick: section = kQuickSuiteSection;                                                       break;
        case DiagnosticRunKind::Test:  section = run.reports.empty() ? std::string() : GetTestSection (run.reports[0].testId); break;
    }

    return section;
}





