#include "Pch.h"

#include "EmuTests/RewoundShellRig.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace RewoundShellRig;





////////////////////////////////////////////////////////////////////////////////
//
//  RewoundCommandTests
//
//  A command that changes the machine, run while the machine is in the past.
//  The history after that point is cut first.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (RewoundCommandTests)
{
public:

    TEST_METHOD (AResetIsMadeOnceTheHistoryIsCut)
    {
        Rig  rig (Drive::Floppy525);



        GoBack (rig);
        rig.Dispatch    (IDM_MACHINE_RESET);
        Assert::IsFalse (rig.GetHistory().IsBehindLive());
        Assert::IsFalse (IsAtLoop (rig), L"the machine was reset");
    }


    //  The keyframe a cut goes back to can't be read.
    TEST_METHOD (NoResetIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped   (rig, IDM_MACHINE_RESET);
        Assert::IsTrue (IsAtLoop (rig), L"no reset");
    }


    TEST_METHOD (NoEjectIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped (rig, IDM_DISK_EJECT1);
    }


    TEST_METHOD (NoInsertIsMadeWhenTheHistoryCannotBeCut)
    {
        Rig  rig (Drive::Floppy525);



        CheckDropped (rig, IDM_DISK_INSERT1, rig.GetPath (1));
    }


    //  The keyframes after the point are gone by then, so there is nothing to
    //  cut the next time. The history recorded from there on can be replayed.
    TEST_METHOD (TheNextResetAfterAFailedCutIsMade)
    {
        Rig       rig   (Drive::Floppy525);
        uint64_t  after = 0;



        CheckDropped     (rig, IDM_MACHINE_RESET);
        rig.Dispatch     (IDM_MACHINE_RESET);
        Assert::IsFalse  (rig.GetHistory().IsBehindLive());
        Assert::IsFalse  (IsAtLoop (rig), L"the machine was reset");

        rig.Run();
        after = rig.GetPosition();
        rig.Run();
        rig.Seek         (after);
        Assert::AreEqual (after, rig.GetPosition());
    }


private:

    static bool IsAtLoop (Rig & rig)
    {
        return rig.shell->GetMachine().GetCpu()->GetPC() == Rig::kStart;
    }


    //  The command changes nothing, and the machine is behind live after it.
    static void CheckDropped (Rig & rig, WORD id, const std::string & payload = "")
    {
        size_t  count = 0;



        GoBack (rig);
        rig.DamageEveryKeyframe();
        count = rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex();

        rig.Dispatch     (id, payload);
        Assert::IsTrue   (rig.GetHistory().IsBehindLive());
        Assert::AreEqual (count, rig.shell->GetMachine().GetHostInput().GetJournal().GetEndIndex(), L"the journal is the same");
        Assert::AreEqual (rig.GetPath (0), rig.GetDrivePath());
        Assert::AreEqual (kLaterMark, rig.ReadFile (rig.GetPath (0)), L"the file has the later write");
    }


    static void GoBack (Rig & rig)
    {
        uint64_t  before = 0;



        rig.Run();
        before = rig.GetPosition();
        rig.Run();
        rig.Write (kLaterMark);
        rig.Run();
        rig.Seek  (before);
        Assert::IsTrue (IsAtLoop (rig));
    }
};
