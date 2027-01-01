#include "Pch.h"

#include "OpenQuestionAnswer.h"
#include "EmuTests/TestMachine.h"
#include "HResultAssert.h"
#include "Config/DiskSettings.h"
#include "Config/UserConfigStore.h"
#include "Core/PathResolver.h"
#include "Debugger/Reverse/DivergenceGate.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/IImageWatcher.h"
#include "Devices/Disk/Store/DiskFlusher.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Shell/CpuCommandDispatcher.h"
#include "Shell/CpuManager.h"
#include "Shell/DiskManager.h"
#include "Shell/Components/ShellDisks.h"
#include "Ui/Chrome/DriveWidget.h"
#include "Ui/DriveWidgetController.h"
#include "Ui/DriveWidgetState.h"
#include "EmuTests/OwnerThreadStandIn.h"
#include "EmuTests/DeferredDiskIoQueue.h"
#include "EmuTests/DiskManagerRig.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/FakeImageWatcher.h"
#include "UiTests/InMemoryFileSystem.h"
#include "WasapiAudio.h"

#include "resource.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr int     s_kRemountSlot     = 6;
static constexpr int     s_kRemountDrive    = 0;
static constexpr size_t  s_kRemountPattern  = 37;
static constexpr Byte    s_kRemountHighBit  = 0x80;
static constexpr size_t  s_kRemountBitIndex = 200;





////////////////////////////////////////////////////////////////////////////////
//
//  DiskResetRemountHoldTests
//
//  The Reset and Power Cycle commands remount the slot 6 disks, which flushes
//  each one and reads its file back. While reverse execution holds the disks
//  that remount must not happen: it would write the file and throw away the
//  disk the machine has.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (DiskResetRemountHoldTests)
{
public:

    using Shell = DiskManagerRig;



    //  A disk given on the command line by a relative path is mounted by its
    //  full path, so the folder it is in is watched.
    TEST_METHOD (ARelativeCommandLineDiskIsMountedByItsFullPathAndWatched)
    {
        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        FakeImageWatcher    watcher;
        DiskImageStore    & store   = machine.GetDiskStore();



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetImageWatcher   (&watcher);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.MountCommandLineDisks ({ "game.nib" });
        }

        Assert::AreEqual (std::string ("C:\\work\\game.nib"), store.GetSourcePath (6, 0), L"the full path");
        Assert::IsTrue (std::find (watcher.watched.begin(), watcher.watched.end(), std::string ("C:\\work")) != watcher.watched.end(),
                        L"and its folder is watched");
        Assert::IsTrue (store.GetSharedState (6, 0)->IsWatching());
    }


    //  The disk a machine had at the last exit is mounted again when its file
    //  is there, and its saved path is not cleared. The check goes through the
    //  shell's file system, which accepts a path past MAX_PATH.
    TEST_METHOD (ASavedDiskWhoseFileIsThereIsMountedAndItsPathIsNotCleared)
    {
        static constexpr const wchar_t *  kSaved = L"C:\\work\\saved.nib";

        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        DiskImageStore    & store   = machine.GetDiskStore();



        shell->machineName = L"Apple2e";
        AddMachineDefault (*shell);

        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

        AssertSucceeded (shell->fs.WriteAllText (kSaved, std::string()), L"the file is there");
        AssertSucceeded (DiskSettings::WriteSavedDiskPath (shell->config, shell->fs, s_kRemountSlot, s_kRemountDrive, shell->machineName, kSaved), L"WriteSavedDiskPath");

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.MountCommandLineDisks ({});
        }

        Assert::AreEqual (std::string ("C:\\work\\saved.nib"), store.GetSourcePath (6, s_kRemountDrive), L"the saved disk is mounted");
        Assert::AreEqual (std::wstring (kSaved), ReadRememberedPath (*shell), L"and its saved path is not cleared");
    }


    //  A resumed state puts its disks in the drives after the switch mounted
    //  the other machine's, which saved the other machine's paths.
    TEST_METHOD (TheDisksInTheDrivesAreSavedForTheNextLaunch)
    {
        static constexpr const wchar_t *  kOther  = L"C:\\work\\other.nib";
        static constexpr int              kDrive1 = 0;
        static constexpr int              kDrive2 = 1;

        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        DiskImageStore    & store   = machine.GetDiskStore();
        std::wstring        first;
        std::wstring        second;



        shell->machineName = L"Apple2e";
        AddMachineDefault (*shell);

        for (int drive : { kDrive1, kDrive2 })
        {
            AssertSucceeded (DiskSettings::WriteSavedDiskPath (shell->config, shell->fs, s_kRemountSlot, drive, shell->machineName, kOther), L"WriteSavedDiskPath");
        }

        AssertSucceeded (store.MountFromBytes (s_kRemountSlot, kDrive1, "C:\\work\\state.nib", DiskFormat::Nib, MakeImage()), L"MountFromBytes");

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.SaveDrivePaths();
        }

        AssertSucceeded (DiskSettings::ReadSavedDiskPath (shell->config, shell->fs, s_kRemountSlot, kDrive1, shell->machineName, first),  L"drive 1's saved path");
        AssertSucceeded (DiskSettings::ReadSavedDiskPath (shell->config, shell->fs, s_kRemountSlot, kDrive2, shell->machineName, second), L"drive 2's saved path");

        Assert::AreEqual (std::wstring (L"C:\\work\\state.nib"), first, L"drive 1's disk is the one in the drive");
        Assert::AreEqual (std::wstring(), second, L"and drive 2 is empty");
    }


    //  A disk inserted by a relative path is saved for the next launch by its
    //  full path. A saved relative path is resolved against the program's
    //  folder. The report has both paths: the requested one for the reply to
    //  the sender, and the full one for the recent-disks list.
    TEST_METHOD (ARelativeInsertIsSavedByItsFullPath)
    {
        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        FakeDiskFileIo      io;
        DiskImageStore    & store   = machine.GetDiskStore();
        FloppyMountReport   seen;



        shell->machineName = L"Apple2e";
        AddMachineDefault (*shell);

        store.SetFileIo         (&io);
        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.SetMountCompletedCallback ([&seen] (const FloppyMountReport & report) { seen = report; });
            AssertSucceeded (manager.MountDiskForCommand (s_kRemountSlot, s_kRemountDrive, "game.nib"), L"MountDiskForCommand");
        }

        Assert::AreEqual (std::string ("game.nib"), seen.path, L"the requested path");
        Assert::AreEqual (std::string ("C:\\work\\game.nib"), seen.fullPath, L"the full path");
        Assert::AreEqual (std::wstring (L"C:\\work\\game.nib"), ReadRememberedPath (*shell));
    }


    //  The same file written two ways goes in drive 1 only.
    TEST_METHOD (TwoWrittenFormsOfOneFileGoInDriveOneOnly)
    {
        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        DiskImageStore    & store   = machine.GetDiskStore();



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.MountCommandLineDisks ({ "game.nib", "C:\\work\\game.nib" });
        }

        Assert::AreEqual (std::string ("C:\\work\\game.nib"), store.GetSourcePath (6, 0), L"drive 1 has the file");
        Assert::IsFalse (store.IsMounted (6, 1), L"and drive 2 is empty");
    }


    TEST_METHOD (RemountUnderHoldWritesNothingAndKeepsTheDisk)
    {
        TestMachine             machine ("Apple2e");
        auto                    shell   = std::make_unique<Shell>();
        size_t                  writes  = 0;
        DiskImageStore        & store   = machine.GetDiskStore();
        DiskImage             * image   = nullptr;



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([&writes] (const std::string &, const std::vector<Byte> &) { writes++; return S_OK; });

        AssertSucceeded (store.Mount (6, s_kRemountDrive, "remount.nib"), L"Mount");

        image = store.GetImage (6, s_kRemountDrive);
        Assert::IsNotNull (image, L"a disk is mounted");

        image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);
        store.SetFlushHold (true);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.RemountDisks();
        }

        Assert::AreEqual<size_t> (0, writes, L"the remount wrote nothing to the file");
        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the same disk is still in the drive");
        Assert::IsTrue (image->IsDirty(), L"with the guest's write");
    }


    //  The Reset command resets the machine after the remount, and under the
    //  hold that writes nothing either, through the store or around it. The
    //  disk has no file behind it, so a write around the store has nowhere to
    //  go, yet it still clears the dirty bit without reaching the counting
    //  sink: the disk staying dirty is what shows nothing wrote it.
    //  After a remount whose save fails, the drive, the image and the guest's
    //  write are as they were.
    TEST_METHOD (RemountAfterAFailedFlushKeepsTheDisk)
    {
        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        DiskImageStore    & store   = machine.GetDiskStore();
        DiskImage         * image   = nullptr;



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

        AssertSucceeded (store.Mount (6, s_kRemountDrive, "C:\\work\\remount.nib"), L"Mount");
        image = store.GetImage (6, s_kRemountDrive);
        machine.GetRefs().diskController->SetExternalDisk (s_kRemountDrive, image);
        image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.RemountDisks();
        }

        machine.SoftReset();

        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the same disk is in the drive");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (s_kRemountDrive).GetDisk() == image, L"and the drive is on it");
        Assert::IsTrue (image->IsDirty(), L"with the guest's write");
    }


    //  After a remount of a file that no longer loads, the disk that loaded is in the drive.
    TEST_METHOD (RemountOfAFileThatNoLongerLoadsKeepsTheDisk)
    {
        TestMachine         machine  ("Apple2e");
        auto                shell    = std::make_unique<Shell>();
        DiskImageStore    & store    = machine.GetDiskStore();
        DiskImage         * image    = nullptr;
        bool                isBroken = false;



        store.SetImageReader    ([&isBroken] (const std::string &, std::vector<Byte> & bytes)
        {
            bytes = isBroken ? std::vector<Byte> (16, 0) : MakeImage();
            return S_OK;
        });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        AssertSucceeded (store.Mount (6, s_kRemountDrive, "C:\\work\\remount.nib"), L"Mount");
        image = store.GetImage (6, s_kRemountDrive);
        machine.GetRefs().diskController->SetExternalDisk (s_kRemountDrive, image);

        isBroken = true;

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.RemountDisks();
        }

        machine.SoftReset();

        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the disk that loaded is in the drive");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (s_kRemountDrive).GetDisk() == image, L"and the drive is on it");
    }


    //  A machine switch saves every disk, power-cycles and mounts its disks
    //  again; a disk whose save failed is in the drive afterward, with its writes.
    TEST_METHOD (MachineSwitchKeepsADiskWhoseFlushFailed)
    {
        ScopedNotifyCount   notices;
        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        DiskImageStore    & store   = machine.GetDiskStore();
        DiskImage         * image   = nullptr;



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

        AssertSucceeded (store.Mount (6, s_kRemountDrive, "C:\\work\\remount.nib"), L"Mount");
        image = store.GetImage (6, s_kRemountDrive);
        image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);

        AssertFailed (store.GetFlusher().FlushAll(), L"the switch's save fails");
        machine.PowerCycle();

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.MountCommandLineDisks ({ "C:\\work\\remount.nib" });
        }

        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the same disk is in the drive");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (s_kRemountDrive).GetDisk() == image, L"and the drive is on it");
        Assert::IsTrue (image->IsDirty(), L"with the guest's write");
        Assert::AreEqual (1, notices.count, L"one notice");
    }


    TEST_METHOD (ResetUnderHoldWritesNothingAndKeepsTheWrites)
    {
        TestMachine             machine ("Apple2e");
        auto                    shell   = std::make_unique<Shell>();
        size_t                  writes  = 0;
        DiskImageStore        & store   = machine.GetDiskStore();
        DiskImage             * image   = nullptr;



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([&writes] (const std::string &, const std::vector<Byte> &) { writes++; return S_OK; });

        AssertSucceeded (store.MountFromBytes (6, s_kRemountDrive, {}, DiskFormat::Nib, MakeImage()), L"MountFromBytes");

        image = store.GetImage (6, s_kRemountDrive);
        Assert::IsNotNull (image, L"a disk is mounted");

        machine.GetRefs().diskController->SetExternalDisk (s_kRemountDrive, image);

        image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);
        store.SetFlushHold (true);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.RemountDisks();
        }

        machine.SoftReset();

        Assert::AreEqual<size_t> (0, writes, L"the reset wrote nothing through the store");
        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the same disk is still in the drive");
        Assert::IsTrue (image->IsDirty(), L"nor around it: the guest's write is still unsaved");
    }


    //  Inserting a salvaged copy from the window only queues the insert for
    //  the CPU thread, which holds the disks: the drive keeps the disk it is
    //  running and its unsaved writes, and the queued insert is journaled and
    //  gated like any other.
    TEST_METHOD (SalvagedCopyIsQueuedForTheCpuThreadAndLeavesTheBayAlone)
    {
        using Posted = std::pair<WORD, std::string>;

        TestMachine             machine  ("Apple2e");
        auto                    shell    = std::make_unique<Shell>();
        size_t                  writes   = 0;
        size_t                  changes  = 0;
        DiskImageStore        & store    = machine.GetDiskStore();
        DiskImage             * image    = nullptr;
        std::vector<Posted>     posted;
        OwnerThreadStandIn      standIn;
        InputRecord             input;
        bool                    isInput  = false;
        HRESULT                 hr       = S_OK;
        HRESULT                 hrInsert = E_FAIL;



        store.SetImageReader         ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader      ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink           ([&writes] (const std::string &, const std::vector<Byte> &) { writes++; return S_OK; });

        hr = store.Mount (6, s_kRemountDrive, "damaged.nib");
        AssertSucceeded (hr, L"Mount");

        image = store.GetImage (6, s_kRemountDrive);
        Assert::IsNotNull (image, L"a disk is mounted");

        image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);
        store.SetMediaChangeListener ([&changes] { changes++; });

        shell->cpuManager.SetCommandGate ([&posted] (WORD id, const std::string & payload) { posted.emplace_back (id, payload); return true; });

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            hr = standIn.Take (store.GetThreadOwnership());
            AssertSucceeded (hr, L"Take");

            hrInsert = ShellDisks::InsertSalvagedCopy (manager, s_kRemountSlot, s_kRemountDrive, "damaged (salvaged).nib");

            hr = standIn.GiveBack();
            AssertSucceeded (hr, L"GiveBack");
        }

        AssertSucceeded (hrInsert, L"InsertSalvagedCopy");
        Assert::AreEqual<size_t> (1, posted.size(), L"one command was posted");
        Assert::AreEqual<int> (IDM_DISK_INSERT1, posted[0].first, L"an insert into drive 1");
        Assert::AreEqual (std::string ("damaged (salvaged).nib"), posted[0].second, L"of the salvaged copy");
        Assert::IsTrue (shell->cpuManager.HasPendingCommands(), L"waiting for the CPU thread");
        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the drive still holds the disk it was running");
        Assert::AreEqual<size_t> (0, writes, L"nothing was written from the window");
        Assert::IsTrue (image->IsDirty(), L"the guest's write is still the drive's");
        Assert::AreEqual<size_t> (0, changes, L"reverse execution was told nothing from the window");

        isInput = CpuCommandDispatcher::TryGetJournalInput (EmulatorCommand { posted[0].first, posted[0].second }, input);

        Assert::IsTrue (isInput, L"the insert is journaled");
        Assert::IsTrue (input.kind == InputKind::DiskMount, L"as a mount");
        Assert::IsTrue (DivergenceGate::IsStateChangingCommand (posted[0].first), L"and gated");
    }


    //  The window thread's frame sync reads only the published status, so it
    //  calls no disk store entry point while another thread has the store.
    TEST_METHOD (UpdateDriveWidgetsTouchesNoDiskEntryPoint)
    {
        TestMachine          machine ("Apple2e");
        auto                 shell   = std::make_unique<Shell>();
        DiskImageStore     & store   = machine.GetDiskStore();
        OwnerThreadStandIn   standIn;
        HRESULT              hr      = S_OK;



        hr = store.MountFromBytes (6, s_kRemountDrive, "frame.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes");

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            (void) manager.PublishDriveStatus (true);

            hr = standIn.Take (store.GetThreadOwnership());
            AssertSucceeded (hr, L"Take");

            manager.UpdateDriveWidgets();

            hr = standIn.GiveBack();
            AssertSucceeded (hr, L"GiveBack");
        }

        Assert::AreEqual (std::wstring (L"frame.nib"), shell->widgetState[s_kRemountDrive].mountedImagePath, L"the widget has the published disk");
    }

    //  A drive with an eject the window posted gets no replace prompt, though
    //  the CPU thread has not run the eject yet; a drive with a disk and no
    //  eject gets one.
    TEST_METHOD (APostedEjectNeedsNoReplacePrompt)
    {
        TestMachine       machine  ("Apple2e");
        auto              shell    = std::make_unique<Shell>();
        DiskImageStore  & store    = machine.GetDiskStore();
        bool              isFirst  = true;
        bool              isSecond = false;
        HRESULT           hr       = S_OK;



        hr = store.MountFromBytes (6, 0, "first.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes drive 1");
        hr = store.MountFromBytes (6, 1, "second.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes drive 2");

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            manager.Eject (6, 0);

            isFirst  = manager.IsReplacePromptNeeded (0);
            isSecond = manager.IsReplacePromptNeeded (1);
        }

        Assert::IsTrue  (store.IsMounted (6, 0), L"the eject is still waiting for the CPU thread");
        Assert::IsFalse (isFirst,                L"so drive 1 needs no prompt");
        Assert::IsTrue  (isSecond,               L"drive 2 has a disk and needs one");
    }


    //  The replace prompt's query reads only the window frame's status, so it
    //  calls no disk store entry point while another thread has the store.
    TEST_METHOD (TheReplacePromptQueryTouchesNoDiskEntryPoint)
    {
        TestMachine          machine  ("Apple2e");
        auto                 shell    = std::make_unique<Shell>();
        DiskImageStore     & store    = machine.GetDiskStore();
        OwnerThreadStandIn   standIn;
        bool                 isNeeded = false;
        HRESULT              hr       = S_OK;



        hr = store.MountFromBytes (6, 0, "prompt.nib", DiskFormat::Nib, MakeImage());
        AssertSucceeded (hr, L"MountFromBytes");

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            hr = standIn.Take (store.GetThreadOwnership());
            AssertSucceeded (hr, L"Take");

            isNeeded = manager.IsReplacePromptNeeded (0);

            hr = standIn.GiveBack();
            AssertSucceeded (hr, L"GiveBack");
        }

        Assert::IsTrue (isNeeded, L"the drive has a disk, so replacing it needs a yes");
    }


    //  A declined insert and a declined eject each close the door the window
    //  opened, because the disk is in the drive.
    TEST_METHOD (DeclinedInsertAndEjectPutTheDoorBack)
    {
        ScopedNotifyCount        notices;
        TestMachine              machine     ("Apple2e");
        auto                     shell       = std::make_unique<Shell>();
        DiskImageStore         & store       = machine.GetDiskStore();
        DiskImage              * image       = nullptr;
        DriveWidgetState::Door   afterInsert = DriveWidgetState::Door::Opening;
        DriveWidgetState::Door   afterEject  = DriveWidgetState::Door::Opening;
        HRESULT                  hr          = S_OK;



        MountDirtyDiskWhoseSaveFails (store, image);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            //  The window opens the door for the insert; the emulation thread
            //  declines it.
            shell->widgetState[s_kRemountDrive].StartDoorTransition (DriveWidgetState::Door::Opening, 0);
            hr = manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, s_kRemountDrive, "C:\\work\\other.nib");
            manager.UpdateDriveWidgets();
            afterInsert = shell->widgetState[s_kRemountDrive].doorState;

            manager.Eject (6, s_kRemountDrive);
            manager.EjectDisk (s_kRemountSlot, s_kRemountDrive);
            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();
            afterEject = shell->widgetState[s_kRemountDrive].doorState;
        }

        AssertFailed (hr, L"the insert is declined");
        Assert::IsTrue (store.GetImage (6, s_kRemountDrive) == image, L"the disk is in the drive");
        Assert::IsTrue (IsDoorClosing (afterInsert), L"the declined insert closes the door");
        Assert::IsTrue (IsDoorClosing (afterEject),  L"and so does the declined eject");
    }


    //  The window posted the eject, and the emulation thread declined it, so
    //  an insert into the drive replaces a disk again.
    TEST_METHOD (ADeclinedEjectStillNeedsTheReplacePrompt)
    {
        ScopedNotifyCount   notices;
        TestMachine         machine  ("Apple2e");
        auto                shell    = std::make_unique<Shell>();
        DiskImageStore    & store    = machine.GetDiskStore();
        DiskImage         * image    = nullptr;
        bool                isNeeded = false;



        MountDirtyDiskWhoseSaveFails (store, image);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            manager.Eject (6, s_kRemountDrive);
            manager.EjectDisk (s_kRemountSlot, s_kRemountDrive);
            (void) manager.PublishDriveStatus (true);
            manager.UpdateDriveWidgets();

            isNeeded = manager.IsReplacePromptNeeded (s_kRemountDrive);
        }

        Assert::IsTrue (store.IsMounted (6, s_kRemountDrive), L"the eject is declined");
        Assert::IsTrue (isNeeded, L"so an insert into the drive raises the replace prompt");
    }


    //  While an eject waits for an answer, the drive's saved disk path is the
    //  mounted disk's, and the answer that finishes the eject clears it.
    TEST_METHOD (EjectFinishedByAnAnswerClearsTheRememberedPath)
    {
        TestMachine         machine  ("Apple2e");
        auto                shell    = std::make_unique<Shell>();
        DiskImageStore    & store    = machine.GetDiskStore();
        DiskImage         * image    = nullptr;
        int                 asked    = 0;
        std::wstring        afterMount;
        std::wstring        whileAsked;
        std::wstring        afterAnswer;



        shell->machineName = L"Apple2e";
        AddMachineDefault (*shell);

        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });
        store.SetAskSink        ([&asked] (int, int, const ChangePrompt &) { asked++; return true; });

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            //  The store's bay changes go to the manager, as
            //  InstallSharedImageSupport routes them in the emulator.
            store.SetBayChangeSink ([&manager] (int slot, int drive, BayChange change) { manager.OnBayChange (slot, drive, change); });

            AssertSucceeded (manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, s_kRemountDrive, "C:\\work\\remount.nib"), L"MountFloppy");
            afterMount = ReadRememberedPath (*shell);

            image = store.GetImage (6, s_kRemountDrive);
            image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);

            manager.EjectDisk (s_kRemountSlot, s_kRemountDrive);
            whileAsked = ReadRememberedPath (*shell);

            OpenQuestionAnswer::Give (store, 6, s_kRemountDrive, ChangeAction::Discard, "");
            afterAnswer = ReadRememberedPath (*shell);

            store.SetBayChangeSink (nullptr);
        }

        Assert::IsTrue  (afterMount.find (L"remount.nib") != std::wstring::npos, L"the mount saves the disk's path");
        Assert::AreEqual (1, asked, L"the eject raises a question");
        Assert::IsTrue  (whileAsked == afterMount, L"and the saved path is the disk's while the question is open");
        Assert::IsFalse (store.IsMounted (6, s_kRemountDrive), L"the answer finishes the eject");
        Assert::IsTrue  (afterAnswer.empty(), L"and the drive's saved path is cleared");
    }


    //  Behind live, under the flush hold and during a replay, an insert, an
    //  eject and the Disk menu's write-protect toggle each write nothing,
    //  change no media and raise the approved notice, and the bay is as it
    //  was.
    TEST_METHOD (BehindLive_TheDiskCommandsChangeNothing)
    {
        for (bool isReplaying : { false, true })
        {
            ScopedNotifyCount   notices;
            TestMachine         machine  ("Apple2e");
            auto                shell    = std::make_unique<Shell>();
            DiskImageStore    & store    = machine.GetDiskStore();
            DiskImage         * image    = nullptr;
            int                 writes   = 0;
            int                 changes  = 0;
            MountDiagnosis      diagnosis;



            store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
            store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
            store.SetFlushSink      ([&writes] (const std::string &, const std::vector<Byte> &) { writes++; return S_OK; });

            AssertSucceeded (store.Mount (6, s_kRemountDrive, "C:\\work\\remount.nib"), L"Mount");
            image = store.GetImage (6, s_kRemountDrive);
            image->WriteBit (0, s_kRemountBitIndex, image->ReadBit (0, s_kRemountBitIndex) ^ 1);

            store.SetMediaChangeListener ([&changes] { changes++; });

            {
                DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                      shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                      shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

                manager.SetMountCompletedCallback ([&diagnosis] (const FloppyMountReport & report) { diagnosis = report.diagnosis; });

                if (isReplaying)
                {
                    store.SetReplaying (true);
                }
                else
                {
                    store.SetFlushHold (true);
                }

                (void) manager.MountDiskForCommand (s_kRemountSlot, s_kRemountDrive, "C:\\work\\other.nib");
                manager.EjectDisk (s_kRemountSlot, s_kRemountDrive);
                (void) manager.ToggleImageWriteProtect (s_kRemountSlot, s_kRemountDrive);

                store.SetReplaying (false);
                store.SetFlushHold (false);
            }

            Assert::AreEqual (0, writes,  L"nothing is written");
            Assert::AreEqual (0, changes, L"and no media change is reported");
            Assert::IsTrue   (store.GetImage (6, s_kRemountDrive) == image, L"the disk is in the drive");
            Assert::IsTrue   (image->IsDirty(), L"with the guest's write");
            Assert::IsTrue   (diagnosis.failure == MountFailure::BehindLive, L"the insert is declined as behind live");
            Assert::IsTrue   (ScopedNotifyCount::HasText (L"Casso did not eject the disk in drive 1, because the Wayback Machine was rewound "
                                                          L"to the past when the eject ran. Go live and try again."),
                              L"the eject's notice");
            Assert::IsTrue   (ScopedNotifyCount::HasText (L"Casso did not change write protection for drive 1, because the Wayback Machine was "
                                                          L"rewound to the past when the change ran. Go live and try again."),
                              L"and the toggle's");
        }
    }


    //  The decline is only for the commands: a mount from the command line
    //  into an empty drive during a replay goes ahead, with no behind-live
    //  notice.
    TEST_METHOD (BehindLive_ACommandLineMountStillMounts)
    {
        ScopedNotifyCount   notices;
        TestMachine         machine ("Apple2e");
        auto                shell   = std::make_unique<Shell>();
        DiskImageStore    & store   = machine.GetDiskStore();



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            store.SetReplaying (true);
            manager.MountCommandLineDisks ({ "C:\\work\\remount.nib" });
            store.SetReplaying (false);
        }

        Assert::IsTrue   (store.IsMounted (6, 0), L"the disk is mounted");
        Assert::AreEqual (0, notices.count, L"with no notice");
    }


    //  A reset before the motor stops remounts the disk from its file: the
    //  save comes first, so the guest's write is in the file and the disk.
    TEST_METHOD (ResetRemountOfADirtyDiskKeepsTheGuestsWrites)
    {
        RunSameFileRemount ([] (DiskManager & manager, TestMachine & machine)
        {
            manager.RemountDisks();
            machine.SoftReset();
        });
    }


    TEST_METHOD (SameFileReinsertKeepsTheGuestsWrites)
    {
        RunSameFileRemount ([] (DiskManager & manager, TestMachine &)
        {
            AssertSucceeded (manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, s_kRemountDrive, s_kRemountPath), L"the re-insert");
        });
    }


    TEST_METHOD (PowerCycleRemountKeepsTheGuestsWrites)
    {
        RunSameFileRemount ([] (DiskManager & manager, TestMachine & machine)
        {
            machine.PowerCycle();
            manager.RemountDisks();
        });
    }


    TEST_METHOD (MachineSwitchRemountKeepsTheGuestsWrites)
    {
        RunSameFileRemount ([] (DiskManager & manager, TestMachine & machine)
        {
            AssertSucceeded (machine.GetDiskStore().GetFlusher().FlushAll(), L"the switch's save");
            machine.PowerCycle();
            manager.MountCommandLineDisks ({ s_kRemountPath });
        });
    }


    //  A switch's save writes a copy of each card's disk. The second card's disk
    //  is ejected afterward, and the main card's is in the drive on its copy.
    TEST_METHOD (AMachineSwitchReportsEachCopyByWhereItsDiskIs)
    {
        static constexpr const char *  kSecondPath = "C:\\work\\second.nib";
        static constexpr int           kSecondSlot = 5;

        ConflictRun  run;
        std::string  mainCopy;



        run.Mount (s_kRemountSlot, s_kRemountPath);
        run.Mount (kSecondSlot,    kSecondPath);

        run.Run ([] (DiskManager & manager, TestMachine & machine)
        {
            DiskImageStore      & store   = machine.GetDiskStore();
            CopyReportDeferral    reports (store.GetFlusher());



            AssertSucceeded (store.GetFlusher().FlushAll(), L"the switch's save");
            machine.PowerCycle();
            manager.MountCommandLineDisks ({ store.GetSourcePath (s_kRemountSlot, s_kRemountDrive) });
        });

        mainCopy = run.machine.GetDiskStore().GetSourcePath (s_kRemountSlot, s_kRemountDrive);

        Assert::AreNotEqual (std::string (s_kRemountPath), mainCopy, L"the main card's disk is on its copy");
        Assert::IsFalse  (run.machine.GetDiskStore().IsMounted (kSecondSlot, s_kRemountDrive), L"the second card's drive is empty");
        Assert::AreEqual ((size_t) 2, run.reports.size(), L"one report for each disk");
        Assert::AreEqual ((size_t) 1, run.CountReports (L"Another program modified second.nib", L"Your disk has been saved as "));
        Assert::AreEqual ((size_t) 1, run.CountReports (L"Another program modified remount.nib", L" and remounted in Drive 1."));
    }


    //  The Power Cycle command posts the save and then mounts the file again.
    TEST_METHOD (APowerCycleReportsTheReloadOfAChangedFile)
    {
        DeferredDiskIoQueue  queue;
        ConflictRun          run;



        run.Mount (s_kRemountSlot, s_kRemountPath);
        run.machine.GetDiskStore().SetIoQueue (&queue);

        run.Run ([] (DiskManager & manager, TestMachine & machine)
        {
            machine.PowerCycle();
            manager.RemountDisks();
        });

        run.machine.GetDiskStore().SetIoQueue (nullptr);

        Assert::AreEqual (std::string (s_kRemountPath), run.machine.GetDiskStore().GetSourcePath (s_kRemountSlot, s_kRemountDrive), L"the drive is on the changed file");
        Assert::AreEqual ((size_t) 1, run.reports.size(), L"one report");
        Assert::AreEqual ((size_t) 1, run.CountReports (L"Drive 1 now has the modified version.", L"Your disk has been renamed to "));
    }


    //  A disk mounted by a path relative to the working directory, then
    //  inserted again by its absolute path, is the same file.
    TEST_METHOD (ARelativeMountThenAnAbsoluteReinsertIsTheSameFile)
    {
        RunSameFileRemount ([] (DiskManager & manager, TestMachine &)
        {
            AssertSucceeded (manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, s_kRemountDrive, s_kRemountPath), L"the re-insert by absolute path");
        },
        "remount.nib");
    }


    //  The answer to the question selects the disk's version, so a reset
    //  doesn't read the file first.
    TEST_METHOD (RemountSkipsADiskWithAQuestionOnScreen)
    {
        TestMachine       machine ("Apple2e");
        auto              shell   = std::make_unique<Shell>();
        size_t            reads   = 0;
        DiskImageStore  & store   = machine.GetDiskStore();



        store.SetImageReader    ([&reads] (const std::string &, std::vector<Byte> & bytes) { reads++; bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return S_OK; });

        AssertSucceeded (store.Mount (6, 0, "asked.nib"),  L"Mount");
        AssertSucceeded (store.Mount (6, 1, "second.nib"), L"Mount");

        store.GetSharedState (6, 0)->GetQuestion().id = 1;
        reads = 0;

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.RemountDisks();
        }

        Assert::AreEqual ((size_t) 1, reads);
        Assert::IsTrue   (store.GetSharedState (6, 0)->GetQuestion().IsOpen());
    }


    //  A temporary machine's disks are changed with insert and eject as any
    //  other's are, and nothing is saved.
    TEST_METHOD (InsertAndEjectWorkOnATemporaryMachineAndSaveNothing)
    {
        TestMachine       machine ("Apple2e");
        auto              shell   = std::make_unique<Shell>();
        size_t            writes  = 0;
        DiskImageStore  & store   = machine.GetDiskStore();



        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([&writes] (const std::string &, const std::vector<Byte> &) { writes++; return S_OK; });

        machine.GetConfig().isTemporary = true;
        shell->machineName              = L"Apple2e";
        shell->config.SetRunningMachine (machine.GetConfig());

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            manager.MountCommandLineDisks ({ "C:\\work\\launch.nib" });
            Assert::AreEqual (std::string ("C:\\work\\launch.nib"), store.GetSourcePath (6, 0));
            Assert::IsFalse  (store.IsMounted (6, 1), L"no disk was given for drive 2");

            AssertSucceeded  (manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, 0, "C:\\work\\other.nib"), L"insert in drive 1");
            Assert::AreEqual (std::string ("C:\\work\\other.nib"), store.GetSourcePath (6, 0));

            AssertSucceeded  (manager.MountFloppy (FloppyMedium::FiveQuarterInch, 6, 1, "C:\\work\\second.nib"), L"insert in drive 2");
            Assert::IsTrue   (store.IsMounted (6, 1));

            manager.EjectDisk (6, 0);
            Assert::IsFalse  (store.IsMounted (6, 0));
        }

        Assert::AreEqual<size_t> (0, writes);
        Assert::AreEqual<size_t> (0, shell->fs.FileCount(), L"no preferences file");
    }

private:

    static constexpr const char *  s_kRemountPath   = "C:\\work\\remount.nib";

    //  The second bit of a nibble, so the byte with the write is a nibble,
    //  which a .nib file can store.
    static constexpr size_t        s_kGuestBitIndex = 201;


    //  One in-memory file map behind a store's reads, saves and identities.
    //  Each save sets a new identity on its file, as a real write does.
    struct FileMap
    {
        std::map<std::string, std::vector<Byte>>  files;
        std::map<std::string, int64_t>            stamps;
        int                                       writes = 0;



        void  Install (DiskImageStore & store)
        {
            store.SetImageReader ([this] (const std::string & path, std::vector<Byte> & bytes) -> HRESULT
            {
                auto  found = files.find (path);

                if (found == files.end())
                {
                    return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
                }

                bytes = found->second;

                return S_OK;
            });

            store.SetIdentityReader ([this] (const std::string & path) -> ImageIdentity
            {
                ImageIdentity  identity;
                auto           found    = files.find (path);

                if (found != files.end())
                {
                    identity.recorded           = true;
                    identity.stamp.sizeBytes    = found->second.size();
                    identity.stamp.modifiedUnix = stamps[path];
                }

                return identity;
            });

            store.SetFlushSink ([this] (const std::string & path, const std::vector<Byte> & bytes) -> HRESULT
            {
                files[path] = bytes;
                stamps[path]++;
                writes++;

                return S_OK;
            });
        }
    };


    //  A machine whose disks each have a guest write and a file another program
    //  changed, and the reports a run of its disk manager produces.
    struct ConflictRun
    {
        TestMachine                machine { "Apple2e" };
        FileMap                    map;
        FakeDiskFileIo             fileIo;
        std::vector<std::wstring>  reports;



        void  Mount (int slot, const std::string & path)
        {
            DiskImageStore  & store = machine.GetDiskStore();
            DiskImage       * image = nullptr;



            map.files[path] = MakeImage();
            map.Install (store);
            store.SetFileIo (&fileIo);
            store.SetChangeReportSink ([this] (int, int, const ChangePrompt & prompt) { reports.push_back (prompt.message); });

            AssertSucceeded (store.Mount (slot, s_kRemountDrive, path), L"Mount");
            image = store.GetImage (slot, s_kRemountDrive);
            image->WriteBit (0, s_kGuestBitIndex, image->ReadBit (0, s_kGuestBitIndex) ^ 1);
            map.stamps[path]++;
        }


        void  Run (const std::function<void (DiskManager &, TestMachine &)> & command)
        {
            auto         shell   = std::make_unique<Shell>();
            DiskManager  manager (machine, machine.GetDiskStore(), shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);



            command (manager, machine);
        }


        //  The reports with both texts in them.
        size_t  CountReports (const std::wstring & first, const std::wstring & second) const
        {
            return (size_t) std::count_if (reports.begin(), reports.end(), [&] (const std::wstring & text)
            {
                return text.find (first) != std::wstring::npos && text.find (second) != std::wstring::npos;
            });
        }
    };


    //  Mounts s_kRemountPath, by `mountPath` through the command line when one
    //  is given, writes one bit, runs `remount`, and asserts that the guest's
    //  write is in the file and in the disk in the drive.
    static void RunSameFileRemount (const std::function<void (DiskManager &, TestMachine &)> & remount,
                                    const std::string & mountPath = std::string())
    {
        TestMachine         machine  ("Apple2e");
        auto                shell    = std::make_unique<Shell>();
        auto                loaded   = std::make_unique<DiskImageStore>();
        DiskImageStore    & store    = machine.GetDiskStore();
        DiskImageStore    & reloaded = *loaded;
        FileMap             map;
        uint8_t             written  = 0;



        map.files[s_kRemountPath] = MakeImage();
        map.Install (store);

        {
            DiskManager  manager (machine, store, shell->audioSources, shell->audio, shell->widgets,
                                  shell->widgetState, shell->chrome, shell->cpuManager, shell->machineName,
                                  shell->config, shell->fs, shell->writeProtect, shell->workingDirectory);

            if (mountPath.empty())
            {
                AssertSucceeded (store.Mount (6, s_kRemountDrive, s_kRemountPath), L"Mount");
            }
            else
            {
                manager.MountCommandLineDisks ({ mountPath });
            }

            Assert::AreEqual (std::string (s_kRemountPath), store.GetSourcePath (6, s_kRemountDrive), L"the disk is mounted from its file");

            written = (uint8_t) (store.GetImage (6, s_kRemountDrive)->ReadBit (0, s_kGuestBitIndex) ^ 1);
            store.GetImage (6, s_kRemountDrive)->WriteBit (0, s_kGuestBitIndex, written);

            remount (manager, machine);
        }

        AssertSucceeded (reloaded.MountFromBytes (6, s_kRemountDrive, s_kRemountPath, DiskFormat::Nib, map.files[s_kRemountPath]), L"the file loads");

        Assert::IsTrue   (map.writes >= 1, L"the disk was saved");
        Assert::AreEqual ((int) written, (int) reloaded.GetImage (6, s_kRemountDrive)->ReadBit (0, s_kGuestBitIndex), L"the file has the guest's write");
        Assert::AreEqual ((int) written, (int) store.GetImage (6, s_kRemountDrive)->ReadBit (0, s_kGuestBitIndex), L"and so does the disk in the drive");
    }

    //  A disk in drive s_kRemountDrive, with a guest write, whose every save
    //  fails.
    static void MountDirtyDiskWhoseSaveFails (DiskImageStore & store, DiskImage *& outImage)
    {
        store.SetImageReader    ([] (const std::string &, std::vector<Byte> & bytes) { bytes = MakeImage(); return S_OK; });
        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });
        store.SetFlushSink      ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

        AssertSucceeded (store.Mount (6, s_kRemountDrive, "C:\\work\\remount.nib"), L"Mount");
        outImage = store.GetImage (6, s_kRemountDrive);
        outImage->WriteBit (0, s_kRemountBitIndex, outImage->ReadBit (0, s_kRemountBitIndex) ^ 1);
    }


    static bool IsDoorClosing (DriveWidgetState::Door door)
    {
        return door == DriveWidgetState::Door::Closing || door == DriveWidgetState::Door::Closed;
    }


    //  Puts the machine's default config in the shell's file system. The
    //  saved disk paths are read and written only for a machine that has one.
    static void AddMachineDefault (Shell & shell)
    {
        std::filesystem::path  folder = PathResolver::GetDataFolder() / L"Machines" / shell.machineName;



        AssertSucceeded (shell.fs.WriteAllText ((folder / (shell.machineName + L".json")).wstring(), "{}"), L"the machine's default config");
    }


    static std::wstring ReadRememberedPath (Shell & shell)
    {
        std::wstring  path;
        HRESULT       hr = DiskSettings::ReadSavedDiskPath (shell.config, shell.fs, s_kRemountSlot, s_kRemountDrive, shell.machineName, path);



        AssertSucceeded (hr, L"ReadSavedDiskPath");

        return path;
    }


    //  Counts the store's notices for the span of a test, and stores their
    //  texts.
    struct ScopedNotifyCount
    {
        static inline int                        s_count = 0;
        static inline std::vector<std::wstring>  s_texts;

        int &  count = s_count;

        static void  Count (const wchar_t * text) { s_count++; s_texts.push_back ((text != nullptr) ? text : L""); }

        ScopedNotifyCount()  { s_count = 0; s_texts.clear(); SetNotifyFunction (Count); }
        ~ScopedNotifyCount() { SetNotifyFunction (nullptr); }

        static bool  HasText (const std::wstring & text)
        {
            return std::find (s_texts.begin(), s_texts.end(), text) != s_texts.end();
        }
    };


    static std::vector<Byte> MakeImage()
    {
        std::vector<Byte>  bytes (NibbleImageCodec::kNibImageSize, 0);
        size_t             i     = 0;



        for (i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> ((i * s_kRemountPattern) | s_kRemountHighBit);
        }

        return bytes;
    }
};
