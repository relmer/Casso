#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/ExitRequest.h"
#include "Debugger/Reverse/ReverseHost.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/SavedDiskRig.h"
#include "Shell/Components/ShellDisks.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStorage.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace TemporaryMachineHistoryTests
{
    using namespace SavedDiskRig;





    ////////////////////////////////////////////////////////////////////////////////
    //
    //  TemporaryMachineHistoryTests
    //
    //  A temporary machine rewinds to when a state's disk was in the drive,
    //  before a swap or an eject, and goes on from there. The disk is only in
    //  memory: its file isn't opened or written, and the guest's later writes
    //  go to a new file.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (TemporaryMachineHistoryTests)
    {
    public:

        static constexpr int           kFrames     = 6;
        static constexpr const char  * kLaunchPath = "C:\\Disks\\Launch image";


        //  How the disk leaves the drive.
        enum class Leave
        {
            Swap,
            Eject,
        };


        //  Each way a disk's writes get saved, after the machine goes on.
        enum class Save
        {
            Command,
            Swap,
            Eject,
            Close,
            Switch,
            PowerCycle,
            ClientsExit,
        };


        //  The files in the folder before the load, a state, and the position
        //  when its disk was in the drive.
        struct Saved
        {
            FakeDiskFileIo     folder;
            std::vector<Byte>  state;
            uint64_t           early = 0;
        };


        static void TakeOut (Rig & rig, Leave leave)
        {
            rig.shell->GetMachine().GetRunner().StepOne();

            if (leave == Leave::Swap)
            {
                rig.Insert (GetOtherPath (rig.kind));
            }
            else
            {
                rig.Eject();
            }

            rig.Run (kFrames);
        }


        static void AddFiles (Rig & rig, Saved & saved)
        {
            rig.SetFile (kLaunchPath,             kOtherMark);
            rig.SetFile (GetOtherPath (rig.kind), kNewMark);

            saved.folder.files  = rig.io.files;
            saved.folder.stamps = rig.io.stamps;
        }


        //  The disk left the drive before the save, and is in the history. With
        //  hasLaterWrite, its file has kSecondWrite.
        static void SaveAfterTheDiskLeft (Drive kind, Leave leave, bool hasLaterWrite, Saved & saved)
        {
            Rig  source (kind, kOldMark);



            source.SetFile (GetOtherPath (kind), kNewMark);
            source.Run     (kFrames);
            source.Write   (kFirstWrite, true);
            source.Run     (kFrames);
            saved.early = source.GetPosition();

            source.Run (1);

            if (hasLaterWrite)
            {
                source.Write (kSecondWrite, true);
            }

            source.Run (kFrames);
            TakeOut    (source, leave);

            saved.state = source.Save();
            AddFiles (source, saved);
        }


        //  The disk is in the drive at the save, and the state has no history.
        static void SaveWithTheDisk (Drive kind, Saved & saved)
        {
            Rig                source (kind, kOldMark);
            MachineStateError  error;



            source.Run      (kFrames);
            source.Write    (kSecondWrite, true);
            source.Run      (1);
            AssertSucceeded (MachineStateFile::Build (source.shell->GetMachine(), saved.state, error), L"Build");
            AddFiles        (source, saved);
        }


        static void AssertNoFileIsWritten (Rig & rig, const Saved & saved, const wchar_t * when)
        {
            for (const auto & [path, bytes] : saved.folder.files)
            {
                std::wstring  message = std::format (L"{}: {}", when, TextEncoding::Utf8ToWide (path));



                Assert::IsTrue  (rig.io.files.at (path) == bytes, message.c_str());
                Assert::IsTrue  (rig.io.stamps.at (path).modifiedUnix == saved.folder.stamps.at (path).modifiedUnix, message.c_str());
                Assert::IsFalse (std::ranges::contains (rig.io.writtenPaths, path), message.c_str());
            }
        }


        static void AssertNoFileIsOpen (Rig & rig, const Saved & saved)
        {
            Assert::IsTrue (rig.GetDrive().IsInMemory(), L"the disk is only in memory");

            for (const auto & [path, bytes] : saved.folder.files)
            {
                Assert::IsFalse (BlockDeviceMedia::IsPathAttached (rig.io, path), TextEncoding::Utf8ToWide (path).c_str());
            }
        }


        static void SaveTheDisk (Rig & rig, Save save)
        {
            MachineStorage                           & storage = rig.shell->GetMachine().GetStorage();
            std::vector<MachineStorage::UnsavedImage>  unsaved;
            ExitOutcome                                outcome;



            switch (save)
            {
                case Save::Command:
                    AssertSucceeded (storage.FlushImages (ImageFlush::Whole, unsaved), L"FlushImages");
                    break;

                case Save::Swap:
                    rig.Insert (GetOtherPath (rig.kind));
                    break;

                case Save::Eject:
                    rig.Eject();
                    break;

                case Save::Close:
                    rig.shell->GetHistory().StopRecordingAtLive();
                    rig.shell->GetDisks().FlushImagesAtExit (ImageFlush::File,   unsaved);
                    rig.shell->GetDisks().FlushImagesAtExit (ImageFlush::Writes, unsaved);
                    break;

                case Save::Switch:
                    AssertSucceeded (rig.shell->SaveBeforeSwitch (true), L"SaveBeforeSwitch");
                    break;

                case Save::PowerCycle:
                    rig.Dispatch (IDM_MACHINE_POWERCYCLE, EmulatorShell::kDiscardHistoryPayload);
                    AssertSucceeded (storage.FlushImages (ImageFlush::Writes, unsaved), L"FlushImages");
                    break;

                case Save::ClientsExit:
                    outcome = rig.shell->RequestExitForTest ({ SavedStateChoice::Keep, UnsavedDisksChoice::Copy });
                    Assert::IsTrue (outcome.IsClosing());
                    break;
            }

            Assert::IsTrue (unsaved.empty());
        }


        //  The machine goes on from saved.early, the guest writes the disk or
        //  doesn't, and the disk is saved. Only a written disk has a new file.
        static void GoOnAndSave (Rig & rig, const Saved & saved, Byte mark, bool isWritten, Save save)
        {
            std::wstring  message = std::format (L"save {}, {}", (int) save, isWritten ? L"written" : L"not written");
            size_t        count   = 0;



            rig.shell->SetExitReport ([] (const std::wstring &) {});

            rig.Seek        (saved.early);
            AssertSucceeded (rig.GetController().GetSeeker().OnMachineChanged(), L"OnMachineChanged");

            AssertNoFileIsWritten (rig, saved, L"after the machine goes on");
            AssertNoFileIsOpen    (rig, saved);
            Assert::AreEqual      (rig.GetPath(), rig.GetDrive().GetImagePath());
            Assert::AreEqual      (mark, rig.ReadDisk());

            rig.Run (1);
            count = rig.io.files.size();

            if (isWritten)
            {
                rig.Write       (kLaterWrite, false);
                FlushAsTheGuest (rig);
                rig.Run         (1);
            }

            FlushAsTheGuest       (rig);
            AssertNoFileIsWritten (rig, saved, L"after the guest's flush");
            AssertNoFileIsOpen    (rig, saved);

            SaveTheDisk           (rig, save);
            AssertNoFileIsWritten (rig, saved, message.c_str());
            Assert::AreEqual      (count + (isWritten ? 1 : 0), rig.io.files.size(), message.c_str());

            rig.shell->GetHistory().StopRecording();
            AssertNoFileIsWritten (rig, saved, L"after recording stops");
        }


        //  A hard disk has no eject. A disk that isn't written needs only the
        //  saves that can make a new file for one.
        static bool HasCase (Drive kind, bool isWritten, Save save)
        {
            bool  isChange = save == Save::Swap || save == Save::Eject;



            return (kind != Drive::HardDisk || save != Save::Eject) && (isWritten || isChange || save == Save::Command);
        }


        static void AssertSavedHistoryIsOnlyInMemory (Drive kind, Leave leave)
        {
            AssertSavedHistoryIsOnlyInMemory (kind, leave, { Save::Command, Save::Swap, Save::Eject, Save::Close, Save::Switch, Save::PowerCycle, Save::ClientsExit });
        }


        static void AssertSavedHistoryIsOnlyInMemory (Drive kind, Leave leave, std::initializer_list<Save> saves)
        {
            Saved  saved;



            SaveAfterTheDiskLeft (kind, leave, true, saved);

            for (Save save : saves)
            {
                for (bool isWritten : { false, true })
                {
                    if (!HasCase (kind, isWritten, save))
                    {
                        continue;
                    }

                    Rig  rig (kind, kOldMark, kLaunchPath, &saved.folder);



                    rig.shell->GetMachine().GetConfig().isTemporary = true;
                    rig.Load              (saved.state);
                    AssertNoFileIsWritten (rig, saved, L"after the load");

                    GoOnAndSave (rig, saved, kFirstWrite, isWritten, save);
                }
            }
        }


        //  The state has no history. Its disk leaves the drive after the load.
        static void AssertARewindIsOnlyInMemory (Drive kind, Leave leave)
        {
            Saved  saved;



            SaveWithTheDisk (kind, saved);

            for (Save save : { Save::Command, Save::Swap, Save::Eject, Save::Close, Save::Switch, Save::PowerCycle, Save::ClientsExit })
            {
                for (bool isWritten : { false, true })
                {
                    if (!HasCase (kind, isWritten, save))
                    {
                        continue;
                    }

                    Rig  rig (kind, kOldMark, kLaunchPath, &saved.folder);



                    rig.shell->GetMachine().GetConfig().isTemporary = true;
                    rig.Load (saved.state);
                    rig.Run  (kFrames);
                    saved.early = rig.GetPosition();

                    TakeOut     (rig, leave);
                    GoOnAndSave (rig, saved, kSecondWrite, isWritten, save);
                }
            }
        }


        //  The launch's image is the disk that was swapped out in the state's
        //  history, so the disk is on its file, and the guest's writes are in it.
        static void AssertTheLaunchsDiskGoesBackOnItsFile (Drive kind)
        {
            Saved  saved;



            SaveAfterTheDiskLeft (kind, Leave::Swap, false, saved);

            Rig     rig   (kind, kOldMark, std::string(), &saved.folder);
            size_t  count = rig.io.files.size();



            rig.shell->GetMachine().GetConfig().isTemporary = true;
            rig.Load     (saved.state);
            rig.GoOnFrom (saved.early);

            Assert::IsFalse  (rig.GetDrive().IsInMemory());
            Assert::AreEqual (rig.GetPath(), rig.GetDrive().GetImagePath());
            Assert::AreEqual (kLaterWrite, rig.ReadFile (rig.GetPath()));
            Assert::AreEqual (count, rig.io.files.size());
        }


        TEST_METHOD (ASwappedOutHardDiskFromSavedHistoryIsOnlyInMemory)
        {
            AssertSavedHistoryIsOnlyInMemory (Drive::HardDisk, Leave::Swap);
        }


        TEST_METHOD (ASwappedOut35InchDiskFromSavedHistoryIsOnlyInMemory)
        {
            AssertSavedHistoryIsOnlyInMemory (Drive::Floppy35, Leave::Swap);
        }


        //  In two parts, since a WOZ disk is slow to build.
        TEST_METHOD (ASwappedOutWozDiskFromSavedHistoryIsOnlyInMemory)
        {
            AssertSavedHistoryIsOnlyInMemory (Drive::Woz35, Leave::Swap, { Save::Command, Save::Swap, Save::Eject });
        }


        TEST_METHOD (ASwappedOutWozDiskFromSavedHistoryIsOnlyInMemoryAtAClose)
        {
            AssertSavedHistoryIsOnlyInMemory (Drive::Woz35, Leave::Swap, { Save::Close, Save::Switch, Save::PowerCycle, Save::ClientsExit });
        }


        TEST_METHOD (AnEjected35InchDiskFromSavedHistoryIsOnlyInMemory)
        {
            AssertSavedHistoryIsOnlyInMemory (Drive::Floppy35, Leave::Eject);
        }


        TEST_METHOD (AnEjectedWozDiskFromSavedHistoryIsOnlyInMemory)
        {
            AssertSavedHistoryIsOnlyInMemory (Drive::Woz35, Leave::Eject);
        }


        TEST_METHOD (ASwappedOutHardDiskIsOnlyInMemoryAfterARewind)
        {
            AssertARewindIsOnlyInMemory (Drive::HardDisk, Leave::Swap);
        }


        TEST_METHOD (ASwappedOut35InchDiskIsOnlyInMemoryAfterARewind)
        {
            AssertARewindIsOnlyInMemory (Drive::Floppy35, Leave::Swap);
        }


        TEST_METHOD (ASwappedOutWozDiskIsOnlyInMemoryAfterARewind)
        {
            AssertARewindIsOnlyInMemory (Drive::Woz35, Leave::Swap);
        }


        TEST_METHOD (AnEjected35InchDiskIsOnlyInMemoryAfterARewind)
        {
            AssertARewindIsOnlyInMemory (Drive::Floppy35, Leave::Eject);
        }


        TEST_METHOD (AnEjectedWozDiskIsOnlyInMemoryAfterARewind)
        {
            AssertARewindIsOnlyInMemory (Drive::Woz35, Leave::Eject);
        }


        TEST_METHOD (TheLaunchsHardDiskGoesBackOnItsFile)
        {
            AssertTheLaunchsDiskGoesBackOnItsFile (Drive::HardDisk);
        }


        TEST_METHOD (TheLaunchs35InchDiskGoesBackOnItsFile)
        {
            AssertTheLaunchsDiskGoesBackOnItsFile (Drive::Floppy35);
        }


        TEST_METHOD (TheLaunchsWozDiskGoesBackOnItsFile)
        {
            AssertTheLaunchsDiskGoesBackOnItsFile (Drive::Woz35);
        }


        //  A state's history doesn't have a 5.25-inch disk that left its drive,
        //  so there is no point before the load to rewind to.
        TEST_METHOD (AStateHasNoHistoryAfterA525InchDiskLeaves)
        {
            for (Leave leave : { Leave::Swap, Leave::Eject })
            {
                Rig                source   (Drive::Floppy525, kOldMark);
                std::vector<Byte>  history;
                uint64_t           resumeAt = 0;



                source.SetFile (GetOtherPath (Drive::Floppy525), kNewMark);
                source.Run     (kFrames);
                TakeOut        (source, leave);

                AssertSucceeded (source.shell->GetHistory().BuildSavedHistory (history, resumeAt), L"BuildSavedHistory");
                Assert::IsTrue  (history.empty());
            }
        }
    };
}
