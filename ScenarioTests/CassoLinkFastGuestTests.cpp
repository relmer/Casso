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
//  run on separate clocks. The PC pauses between operations and, optionally,
//  before each reply, and can split each write in two, as a slow PC or a
//  socket may.
//
//  On demand only. The pauses, in milliseconds, come from the environment,
//  and the reply and split pauses start once the bootstrap is done:
//
//      CASSO_FAST_GUEST_GAP_MS     between operations (default 150)
//      CASSO_FAST_GUEST_REPLY_MS   before each write that follows a read
//      CASSO_FAST_GUEST_SPLIT_MS   between the halves of each write
//      CASSO_FAST_GUEST_LOG        a file each run's timings are appended to
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CassoLinkFastGuestTests)
{
public:

    //  Drive 2's catalog, a file read, a file written and read back, and the
    //  whole disk read, each operation waited on and logged.
    static void  RunOperations (const char * machineId)
    {
        FastGuestRig              rig    (FastGuestRig::Options { machineId });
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
        rig.Log (report);
        Assert::IsTrue (passed, TextEncoding::NarrowToWide (report).c_str());
    }

    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2eEnhanced) { RunOperations ("Apple2eEnhanced"); }
    TEST_METHOD (OnDemand_FastGuest_LinksOverTcp_OnAnApple2c)         { RunOperations ("Apple2c"); }
};
