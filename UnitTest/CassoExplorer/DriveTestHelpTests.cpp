#include "Pch.h"

#include "CassoExplorer/Model/DriveTestHelp.h"
#include "CassoLink/Diagnostics/AlignmentTest.h"
#include "CassoLink/Diagnostics/CrossCheck.h"
#include "CassoLink/Diagnostics/DiagnosticCatalogModel.h"
#include "CassoLink/Diagnostics/DiskRecoveryScan.h"
#include "CassoLink/Diagnostics/DriveSpeedTest.h"
#include "CassoLink/Diagnostics/DriveSuite.h"
#include "CassoLink/Diagnostics/ReadTest.h"
#include "CassoLink/Diagnostics/StepperTest.h"
#include "CassoLink/Diagnostics/SurfaceTest.h"
#include "CassoLink/Diagnostics/TrackCaptureTest.h"
#include "CassoLink/Diagnostics/TrackVerifyTest.h"
#include "Core/TextEncoding.h"
#include "Ui/Dialogs/ReleaseNotesView.h"
#include "Update/ReleaseNotesFormatter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DriveTestHelpTests
//
//  The Casso Drive Test help page: a section for each test and suite, and the
//  limits in its text, which are the tests' constants.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DriveTestHelpTests)
{
public:

    //  The text of each section, by its heading's key.
    static std::map<std::string, std::string>  ListSections()
    {
        std::vector<FormattedLine>          lines;
        std::map<std::string, std::string>  sections;
        std::string                         key;



        ReleaseNotesFormatter::Format (DriveTestHelp::GetMarkdown(), lines);

        for (const FormattedLine & line : lines)
        {
            if (line.kind == FormattedLineKind::Heading)
            {
                key = ReleaseNotesView::GetHeadingKey (line);
                Assert::IsTrue (sections.emplace (key, std::string()).second, L"the key is unique");
                continue;
            }

            for (const FormattedRun & run : line.runs)
            {
                sections[key] += run.text;
            }

            sections[key] += "\n";
        }

        return sections;
    }


    static void  AssertHas (const std::string & section, const std::string & text)
    {
        std::map<std::string, std::string>  sections = ListSections();



        Assert::IsTrue (sections.contains (section), TextEncoding::NarrowToWide ("no section " + section).c_str());
        Assert::IsTrue (sections[section].find (text) != std::string::npos, TextEncoding::NarrowToWide (section + " has no \"" + text + "\"").c_str());
    }


    TEST_METHOD (EveryTestAndSuite_HasASection)
    {
        std::map<std::string, std::string>  sections = ListSections();
        std::set<std::string>               found;



        for (Byte testId : { DriveSpeedTest::kTestId, TrackVerifyTest::kTestId, StepperTest::kTestId, AlignmentTest::kTestId, CrossCheck::kTestId,
                             ReadTest::kTestId, SurfaceTest::kTestId, DiskRecoveryScan::kTestId, TrackCaptureTest::kTestId })
        {
            std::string  section = DriveTestHelp::GetTestSection (testId);

            Assert::IsTrue (sections.contains (section), std::format (L"test {}", testId).c_str());
            Assert::IsTrue (found.insert (section).second, L"no two tests have the same section");
        }

        Assert::IsTrue (sections.contains (DriveTestHelp::kFullSuiteSection));
        Assert::IsTrue (sections.contains (DriveTestHelp::kQuickSuiteSection));
    }


    TEST_METHOD (GetRunSection_IsTheSuitesOrTheTests)
    {
        DiagnosticRun  run;



        Assert::AreEqual (std::string(), DriveTestHelp::GetRunSection (run), L"a run with no report");

        run.reports.resize (1);
        run.reports[0].testId = StepperTest::kTestId;
        Assert::AreEqual (std::string ("stepper-test"), DriveTestHelp::GetRunSection (run));

        run.kind = DiagnosticRunKind::Suite;
        Assert::AreEqual (std::string (DriveTestHelp::kFullSuiteSection), DriveTestHelp::GetRunSection (run));

        run.kind = DiagnosticRunKind::Quick;
        Assert::AreEqual (std::string (DriveTestHelp::kQuickSuiteSection), DriveTestHelp::GetRunSection (run));
    }


    TEST_METHOD (SpeedLimits_AreTheTests)
    {
        AssertHas ("speed-test", std::format ("The correct speed is {:.0f} RPM.", DriveSuite::kNominalRpm));
        AssertHas ("speed-test", std::format ("{:.1f} to {:.1f} RPM is good.", DriveSuite::kGreenLowRpm, DriveSuite::kGreenHighRpm));
        AssertHas ("speed-test", std::format ("Down to {:.1f} or up to {:.1f} is a warning.", DriveSuite::kYellowLowRpm, DriveSuite::kYellowHighRpm));
        AssertHas ("speed-test", std::format ("aim for {:.1f} to {:.1f} RPM", DriveSuite::kTargetLowRpm, DriveSuite::kTargetHighRpm));
        AssertHas ("speed-test", std::format ("the last {} seconds", DriveSpeedRun::kResultMs / 1000));
    }


    TEST_METHOD (DiskErasingTestLimits_AreTheTests)
    {
        AssertHas ("read-write-test", std::format ("all {} tracks", TrackVerifyTest::kTrackCount));
        AssertHas ("read-write-test", std::format ("Up to {0} bad sectors is a warning, and more than {0} is bad.", TrackVerifyTest::kSectorsPerTrack));
        AssertHas ("stepper-test",    std::format ("each of {} quarter-track positions", StepperTest::kPositionCount));
        AssertHas ("surface-test",    std::format ("reads each one {} times", SurfaceTest::kReads));
        AssertHas ("surface-test",    std::format ("more than {:.0f}%", SurfaceTest::kMaxSpeedChange * 100.0));
        AssertHas ("full-suite",      std::format ("the speed for {} seconds", DriveSuite::kSpeedSeconds));
        AssertHas ("full-suite",      std::format ("{} passes each", DriveSuiteSettings::kDefaultPasses));
        AssertHas ("quick-suite",     std::format ("the speed for {} seconds", DriveSuite::kSpeedSeconds));
    }


    TEST_METHOD (ReadOnlyTestLimits_AreTheTests)
    {
        AssertHas ("alignment-test", std::format ("reads {} tracks", std::size (AlignmentTest::kTestTracks)));
        AssertHas ("alignment-test", std::format ("up to {:.1f} quarter tracks off center is good, and {:.1f} or more is bad", AlignmentTest::kCenteredLimit, AlignmentTest::kOffCenterRedLimit));
        AssertHas ("read-test",      std::format ("up to {} more times", ReadTest::kRetries));
        AssertHas ("recovery-scan",  std::format ("up to {} more times", RecoveryScanOptions::kDefaultRetries));
        AssertHas ("recovery-scan",  std::format ("up to {} turns", RecoveryScanOptions::kDefaultRevolutions));
        AssertHas ("track-capture",  std::format ("reads the track {} times", TrackCaptureTest::kReads));

        Assert::AreEqual (2, (int) ReadTest::kReads, L"the text has \"twice\"");
        AssertHas ("read-test", "reads every sector twice");
    }


    TEST_METHOD (GetHeadingKey_HasAHyphenForOtherCharacters)
    {
        FormattedLine  heading;



        heading.runs = { FormattedRun { "Read/write  test (all)" } };

        Assert::AreEqual (std::string ("read-write-test-all"), ReleaseNotesView::GetHeadingKey (heading));
    }
};





