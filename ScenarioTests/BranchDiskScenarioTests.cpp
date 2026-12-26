#include "Pch.h"

#include "GuestSession.h"
#include "HResultAssert.h"
#include "TestMachine.h"
#include "Core/TextEncoding.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Apple2e/Apple2eKeyboard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BranchDiskScenarioTests
//
//  A //e booted from a copy of the DOS 3.3 master, in a folder made for the
//  test. DOS saves a program on each of two branches of history, and each
//  branch's file has only the programs saved on that branch.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (BranchDiskScenarioTests)
{
public:

    static constexpr int       kSlot       = 6;
    static constexpr int       kDrive      = 0;
    static constexpr uint64_t  kKeyFrames  = 3;
    static constexpr uint64_t  kSaveFrames = 600;



    struct ScratchFolder
    {
        fs::path  path = fs::temp_directory_path() / std::format ("casso_branch_disk_{}", GetCurrentProcessId());



        ScratchFolder()
        {
            fs::remove_all         (path);
            fs::create_directories (path);
        }


        ~ScratchFolder()
        {
            std::error_code  ec;



            fs::remove_all (path, ec);
        }
    };



    static std::vector<Byte> ReadFile (const fs::path & path)
    {
        std::ifstream      file  (path, std::ios::binary);
        std::vector<Byte>  bytes ((std::istreambuf_iterator<char> (file)), std::istreambuf_iterator<char>());



        Assert::IsFalse (bytes.empty(), path.c_str());
        return bytes;
    }


    static void Execute (ReverseHost & host, ReverseCommand command, uint64_t argument)
    {
        ReverseResult  result;
        HRESULT        hr     = host.Execute (command, argument, nullptr, result);



        AssertSucceeded (hr, L"Execute");
    }


    static void SwitchBranch (ReverseHost & host)
    {
        std::vector<KeyframeBranch>  branches;



        host.GetController().GetKeyframes().GetArena().GetBranches (branches);
        Assert::AreEqual<size_t> (1, branches.size(), L"one other branch");

        Execute (host, ReverseCommand::SwitchBranch, branches[0].id);
    }


    static void RunFrames (TestMachine & machine, uint64_t frames)
    {
        uint64_t  frame = 0;



        for (frame = 0; frame < frames; frame++)
        {
            machine.GetHostInput().Sample();
            machine.GetRunner().RunCycles (KeyframeSettings::kFrameCycles);
        }
    }


    //  Types a line with every instruction run through the runner, whose
    //  positions the recording uses. KeystrokeInjector steps the CPU itself.
    static void TypeLine (TestMachine & machine, const std::string & line)
    {
        for (char ch : line + "\r")
        {
            machine.GetRefs().keyboard->PressKey (static_cast<Byte> (ch));
            RunFrames (machine, kKeyFrames);
            Assert::IsTrue (machine.GetRefs().keyboard->IsStrobeClear(), L"the guest read the key");
        }
    }


    //  The guest's SAVE, until the drive is off and the disk is in its file.
    static void SaveProgram (TestMachine & machine, const std::string & name)
    {
        TypeLine  (machine, "SAVE " + name);
        RunFrames (machine, kSaveFrames);
        machine.GetDiskStore().GetFlusher().SaveAllUnlessHeld();
    }


    static std::string GetDrivePath (TestMachine & machine)
    {
        return machine.GetDiskStore().GetSourcePath (kSlot, kDrive);
    }


    //  DOS's catalog of a file, on a //e booted from it.
    static void CheckCatalog (const fs::path & path, const std::vector<std::string> & programs, const std::vector<std::string> & others)
    {
        TestMachine               machine ("Apple2eEnhanced");
        std::vector<std::string>  rows;



        machine.GetDiskStore().SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        GuestSession::BootToPrompt (machine, ReadFile (path));
        rows = GuestSession::TypeAndCollect (machine, "CATALOG");

        for (const std::string & name : programs)
        {
            Assert::IsTrue (GuestSession::AnyRowContains (rows, " " + name), (path.wstring() + L" has " + TextEncoding::NarrowToWide (name)).c_str());
        }

        for (const std::string & name : others)
        {
            Assert::IsFalse (GuestSession::AnyRowContains (rows, " " + name), (path.wstring() + L" doesn't have " + TextEncoding::NarrowToWide (name)).c_str());
        }
    }


    TEST_METHOD (EachBranchsFileHasItsPrograms)
    {
        ScratchFolder             scratch;
        TestMachine               machine ("Apple2eEnhanced");
        ReverseHost               host    (machine);
        fs::path                  first   = scratch.path / "Scratch.dsk";
        std::string               second;
        std::vector<std::string>  rows;
        uint64_t                  forkAt  = 0;
        std::vector<Byte>         master  = GuestSession::RequireDos33Master();



        std::ofstream (first, std::ios::binary).write (reinterpret_cast<const char *> (master.data()), static_cast<std::streamsize> (master.size()));

        machine.PowerCycle();
        AssertSucceeded (machine.GetDiskStore().Mount (kSlot, kDrive, first.string()), L"Mount");
        GuestSession::StartFromPowerOn (machine);
        machine.GetRunner().RunCycles (GuestSession::kBootCycles);
        Assert::IsTrue (GuestSession::TryPageToPrompt (machine, rows), L"DOS is at its prompt");

        AssertSucceeded (host.StartRecording (ReverseSettings()), L"StartRecording");

        TypeLine (machine, "10 PRINT 1");
        forkAt = machine.GetRunner().GetPosition();
        SaveProgram (machine, "T1");

        Execute (host, ReverseCommand::Seek, forkAt);
        AssertSucceeded (host.Fork(), L"Fork");
        SaveProgram (machine, "T2");
        second = GetDrivePath (machine);
        Assert::AreNotEqual (first.string(), second, L"the second branch has a new file");

        SwitchBranch (host);
        Assert::AreEqual (first.string(), GetDrivePath (machine), L"the first branch's file is in the drive");
        SaveProgram (machine, "T3");
        Assert::AreEqual (first.string(), GetDrivePath (machine), L"and the save went to it");

        SwitchBranch (host);
        Assert::AreEqual (second, GetDrivePath (machine), L"the second branch's file is in the drive");
        SaveProgram (machine, "T4");
        Assert::AreEqual (second, GetDrivePath (machine), L"and the save went to it");

        CheckCatalog (first,  { "T1", "T3" }, { "T2", "T4" });
        CheckCatalog (second, { "T2", "T4" }, { "T1", "T3" });
    }
};
