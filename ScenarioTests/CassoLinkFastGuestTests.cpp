#include "Pch.h"

#include "EhmTestHelper.h"
#include "EmulatorLink.h"
#include "FastGuestRig.h"
#include "Machines/Apple2/Common/Dos33Volume.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkFastGuestTests
//
//  The link as it runs between Casso Explorer and a Casso at Maximum speed:
//  the Apple runs on a separate thread as fast as the PC allows, its serial
//  port listening on loopback TCP, and the session connects to it, so the two
//  run on separate clocks.
//
//  Every combination of delays and speeds is a unit test on a virtual clock,
//  in UnitTest/CassoLink/CassoLinkFastGuestMatrixTests.cpp. These two run on
//  demand, one with no delay and one with a late reply and split writes, to
//  check that a real line has the results of the virtual one.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkFastGuestTests)
{
public:

    static constexpr DWORD  kReplyMs = 100;
    static constexpr DWORD  kSplitMs = 20;

    //  Drive 2's catalog, a file read, a file written and read back, and the
    //  whole disk read, each operation waited on and logged.
    static void  RunOperations (const char * machineId, DWORD replyMs, DWORD splitMs)
    {
        FastGuestRig              rig    (machineId, replyMs, splitMs);
        FilePayload               copied = EmulatorLink::MakeBinary (3000, 5);
        std::vector<std::string>  names;
        bool                      passed = true;
        std::string               report;



        copied.type = Dos33Volume::kTypeBinary;

        auto  catalog = rig.session->Enumerate (2, FilePath());

        passed = rig.Await ("catalog", catalog) && passed;
        names  = EmulatorLink::GetNames (catalog->listing);

        if (!names.empty())
        {
            passed = rig.Await ("get", rig.session->ReadFile (2, FilePath::Parse (names[0]))) && passed;
        }

        passed = rig.Await ("put", rig.session->WriteFile (2, FilePath::Parse ("COPIED"), copied)) && passed;

        auto  back = rig.session->ReadFile (2, FilePath::Parse ("COPIED"));

        passed = rig.Await ("get back", back) && passed;
        passed = passed && back->file.bytes == copied.bytes;
        passed = rig.Await ("delete", rig.session->Delete (2, FilePath::Parse ("COPIED"))) && passed;
        passed = rig.Await ("read disk", rig.session->ReadDisk (2, FastGuestRig::kD2Image, false)) && passed;
        passed = passed && rig.fileIo.files.contains (FastGuestRig::kD2Image);

        report = rig.Report();
        Logger::WriteMessage (report.c_str());
        Assert::IsTrue (passed, TextEncoding::NarrowToWide (report).c_str());
    }



    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2eEnhanced)                 { RunOperations ("Apple2eEnhanced", 0, 0); }
    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_WithLateAndSplitWrites_OnAnApple2c)  { RunOperations ("Apple2c", kReplyMs, kSplitMs); }
};
