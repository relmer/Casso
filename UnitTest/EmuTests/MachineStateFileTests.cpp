#include "Pch.h"

#include "EmuTests/ReverseSessionRig.h"
#include "Devices/RomDevice.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Machines/Apple2/Common/NibbleImageCodec.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "EmuTests/FakeDiskFileIo.h"
#include "EmuTests/FixtureRomSource.h"
#include "Shell/EmulatorShell.h"
#include "Shell/HeadlessMachineFactory.h"
#include "Shell/MachineBuilder.h"
#include "Core/MachineCards.h"
#include "Shell/MachineStateFile.h"
#include "Core/StateHash.h"
#include "Core/StateWriter.h"
#include "Debugger/Reverse/SnapshotCompressor.h"
#include "Devices/Disk/PackedImage.h"
#include "HResultAssert.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kStateWarmupCycles = 200000;
static constexpr uint64_t  s_kStateRunCycles    = 150000;
static constexpr size_t    s_kStatePattern      = 29;
static constexpr size_t    s_kChangedPattern    = 31;
static constexpr Byte      s_kStateHighBit      = 0x80;
static constexpr Word      s_kRamEnd            = 0xC000;
static constexpr const char *  s_kImagePath     = "C:\\Disks\\state.nib";





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateFileTests
//
//  The whole machine saved to a state file's bytes and loaded back: a
//  running //e with a disk resumes exactly where it was saved, in the same
//  session or a new one, with writes not yet saved to the image file; a
//  state another ROM set saved, and a damaged or cut-short file, are refused
//  without the machine changing; and neither the save nor the load reads or
//  writes the image file.
//
//  The guest is the reverse execution rig's loop, which writes to the disk
//  every sixteenth pass. The disk is a nibble image, which serializes every
//  bit the guest wrote; image file reads and writes go to counting stand-ins.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineStateFileTests)
{
public:

    struct FileLog
    {
        size_t   reads   = 0;
        size_t   flushes = 0;
        size_t   pattern = s_kStatePattern;
        HRESULT  written = S_OK;
    };


    //  What a test compares between two machines: registers, cycles,
    //  the 48K of main RAM and the disk in slot 6 drive 1.
    struct Snapshot
    {
        Cpu6502Registers   registers = {};
        uint64_t           cycles    = 0;
        std::vector<Byte>  ram;
        std::vector<Byte>  disk;
    };


    TEST_METHOD (ARunningMachineWithADiskResumesWhereItWasSaved)
    {
        TestMachine           machine ("Apple2e");
        FileLog               log;
        std::vector<Byte>     bytes;
        Snapshot              expected;
        Snapshot              actual;



        Prepare (machine, log, true);

        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        expected = Take (machine);

        Load (machine, bytes);

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        actual = Take (machine);

        AssertSame (expected, actual);
    }


    //  The guest's writes are in no file, so the state doesn't replace the
    //  disk.
    TEST_METHOD (AStateIsNotLoadedOverADiskThatCannotBeSaved)
    {
        TestMachine        machine ("Apple2e");
        FileLog            log;
        std::vector<Byte>  bytes;
        Snapshot           before;
        Snapshot           after;
        MachineStateError  error;
        HRESULT            hr      = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);
        bytes = Build (machine);

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        before = Take (machine);

        log.written = E_FAIL;
        hr          = LoadIfValid (machine, bytes, error);
        after       = Take (machine);

        AssertFailed     (hr);
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        AssertSame       (before, after);
        Assert::IsTrue   (machine.GetDiskStore().GetImage (6, 0)->IsDirty());
    }


    //  A new session: another machine, never run, with the image file
    //  mounted as it is on the host. The state's disk replaces it with the
    //  guest's writes, and the machine then runs as the saved one did.
    TEST_METHOD (UnsavedDiskWritesSurviveIntoANewSession)
    {
        TestMachine           source ("Apple2e");
        TestMachine           target ("Apple2e");
        FileLog               sourceLog;
        FileLog               targetLog;
        std::vector<Byte>     bytes;
        std::vector<Byte>     fileImage;
        Snapshot              expected;
        Snapshot              actual;



        Prepare (source, sourceLog, true);

        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        Assert::IsTrue (source.GetDiskStore().GetImage (6, 0)->IsDirty(), L"the guest wrote to the disk");
        Assert::AreEqual<size_t> (0, sourceLog.flushes, L"and none of it reached the image file");

        bytes = Build (source);

        source.GetRunner().RunCycles (s_kStateRunCycles);
        expected = Take (source);

        Prepare (target, targetLog, false);

        Load (target, bytes);

        target.GetRunner().RunCycles (s_kStateRunCycles);
        actual = Take (target);

        AssertSucceeded (ReadPatternImage (s_kStatePattern, fileImage), L"ReadPatternImage");
        Assert::IsFalse (actual.disk == fileImage, L"the disk holds the guest's writes, not the file's contents");

        AssertSame (expected, actual);
    }


    //  Saving reads and writes no image file, however dirty the disk is, and
    //  loading over a clean disk does neither, even when the file on the host
    //  has changed since the save.
    TEST_METHOD (SaveAndLoadLeaveTheImageFileAlone)
    {
        TestMachine           source ("Apple2e");
        TestMachine           target ("Apple2e");
        FileLog               sourceLog;
        FileLog               targetLog;
        std::vector<Byte>     bytes;
        std::vector<Byte>     savedDisk;
        size_t                readsBefore = 0;



        Prepare (source, sourceLog, true);

        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        readsBefore = sourceLog.reads;
        bytes       = Build (source);

        Assert::AreEqual<size_t> (readsBefore, sourceLog.reads,   L"the save read no image file");
        Assert::AreEqual<size_t> (0,           sourceLog.flushes, L"the save wrote no image file");
        Assert::IsTrue (source.GetDiskStore().GetImage (6, 0)->IsDirty(), L"and the disk's writes are still unsaved");

        AssertSucceeded (source.GetDiskStore().GetImage (6, 0)->Serialize (savedDisk), L"Serialize the saved disk");

        Prepare (target, targetLog, false);

        targetLog.pattern = s_kChangedPattern;
        readsBefore       = targetLog.reads;

        Load (target, bytes);

        Assert::AreEqual<size_t> (readsBefore, targetLog.reads,   L"the load read no image file");
        Assert::AreEqual<size_t> (0,           targetLog.flushes, L"the load wrote no image file");
        Assert::IsTrue (Take (target).disk == savedDisk, L"the disk is the one the state holds");

        Assert::IsFalse          (target.GetDiskStore().IsRetainingMedia(),         L"the store keeps no disks once the load is over");
        Assert::AreEqual<size_t> (0, target.GetDiskStore().GetRetainedMediaCount(), L"so the disk the state replaced is let go");
    }


    TEST_METHOD (AStateFromADifferentRomSetIsRefused)
    {
        TestMachine           source ("Apple2e");
        TestMachine           target ("Apple2e");
        FileLog               sourceLog;
        FileLog               targetLog;
        std::vector<Byte>     bytes;
        std::vector<Byte>     before;
        MachineStateContents  contents;
        MachineStateError     error;
        HRESULT               hr      = S_OK;



        Prepare (source, sourceLog, true);
        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (source);

        Prepare (target, targetLog, true);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineStateFile::Check (target, contents, error);
        AssertSucceeded (hr, L"before the patch, the same ROM images take the state");

        PatchRom (target);

        before = ReverseSessionRig::Save (target);

        hr = MachineStateFile::Apply (target, contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a state from other ROM images must not load");
        Assert::AreEqual (std::string ("different ROM images"), error.label);
        Assert::IsTrue (before == ReverseSessionRig::Save (target), L"and the machine is unchanged");
        Assert::AreEqual<size_t> (0, targetLog.flushes, L"with no disk written");
    }


    TEST_METHOD (ADamagedOrCutShortFileIsRefusedWithoutChangingTheMachine)
    {
        constexpr size_t      kVersionOffset = 8;
        constexpr size_t      kTooShort      = 10;
        TestMachine           machine ("Apple2e");
        FileLog               log;
        std::vector<Byte>     bytes;
        std::vector<Byte>     damaged;
        std::vector<Byte>     before;
        MachineStateContents  contents;
        MachineStateError     error;
        HRESULT               hr      = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        before = ReverseSessionRig::Save (machine);

        damaged = bytes;
        damaged.resize (bytes.size() / 2);
        hr = LoadIfValid (machine, damaged, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a cut-short file must not load");
        Assert::AreEqual (std::string ("damaged state file"), error.label);

        damaged.resize (kTooShort);
        hr = LoadIfValid (machine, damaged, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a file shorter than the header must not load");

        damaged = bytes;
        damaged[bytes.size() - bytes.size() / 3] ^= 1;
        hr = LoadIfValid (machine, damaged, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a file with one bit changed must not load");
        Assert::AreEqual (std::string ("damaged state file"), error.label);

        damaged = bytes;
        damaged[0] = 'X';
        hr = LoadIfValid (machine, damaged, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a file that is not a state must not load");
        Assert::AreEqual (std::string ("not a machine state"), error.label);

        damaged = bytes;
        damaged[kVersionOffset]++;
        hr = LoadIfValid (machine, damaged, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH), hr, L"a newer format must not load");

        Assert::IsTrue (before == ReverseSessionRig::Save (machine), L"no refused file changed the machine");
        Assert::AreEqual<size_t> (0, log.flushes, L"or wrote a disk");

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"the undamaged file still parses");
    }


    //  A state that fails to load after its disks went into the bays: the
    //  machine state is cut short inside its own section, so its header reads
    //  and the load fails in the parts after it. The bays are left as they
    //  were -- drive 1 keeps its disk rather than the state's, drive 2 keeps
    //  the disk the state had no place for -- the drives read them, and the
    //  machine is unchanged.
    TEST_METHOD (AStateThatFailsToLoadLeavesTheBaysAsTheyWere)
    {
        constexpr int           kOtherDrive = 1;
        TestMachine             source ("Apple2e");
        TestMachine             target ("Apple2e");
        FileLog                 sourceLog;
        FileLog                 targetLog;
        std::vector<Byte>       bytes;
        std::vector<Byte>       otherDisk;
        std::vector<Byte>       before;
        MachineStateContents    contents;
        MachineStateError       error;
        DiskImageStore        & store       = target.GetDiskStore();
        Disk2Controller       * controller  = target.GetRefs().diskController;
        uint64_t                diskId      = 0;
        uint64_t                otherId     = 0;
        HRESULT                 hr          = S_OK;



        Prepare (source, sourceLog, true);
        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (source);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        CutShort (contents.machineState);

        Prepare (target, targetLog, true);

        AssertSucceeded (ReadPatternImage (s_kChangedPattern, otherDisk), L"ReadPatternImage");

        hr = store.MountFromBytes (ReverseSessionRig::kDiskSlot, kOtherDrive, "C:\\Disks\\other.nib", DiskFormat::Nib, otherDisk);
        AssertSucceeded (hr, L"MountFromBytes");

        diskId  = store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);
        otherId = store.GetMediaId (ReverseSessionRig::kDiskSlot, kOtherDrive);
        before  = ReverseSessionRig::Save (target);

        Assert::IsTrue (diskId != 0 && otherId != 0, L"both drives hold a disk before the load");

        hr = MachineStateFile::Apply (target, contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a state cut short inside its section must not load");
        Assert::AreEqual (std::string ("state not loaded"), error.label);

        Assert::AreEqual<uint64_t> (diskId,  store.GetMediaId (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"drive 1 holds the disk it held, not the state's");
        Assert::AreEqual<uint64_t> (otherId, store.GetMediaId (ReverseSessionRig::kDiskSlot, kOtherDrive),                   L"drive 2 still holds the disk the state had no place for");
        Assert::AreEqual<uint64_t> (diskId,  controller->GetDrive (ReverseSessionRig::kDiskDrive).GetDisk()->GetImageId(),              L"drive 1 reads its own disk");
        Assert::AreEqual<uint64_t> (otherId, controller->GetDrive (kOtherDrive).GetDisk()->GetImageId(),                                L"drive 2 reads its own disk");
        Assert::IsTrue (before == ReverseSessionRig::Save (target), L"and the machine is unchanged");

        Assert::IsFalse          (store.IsRetainingMedia(),         L"the store keeps no disks once the load is over");
        Assert::AreEqual<size_t> (0, store.GetRetainedMediaCount(), L"so the state's disks are let go");
    }


    //  A state is not loaded over a disk whose writes could not be saved: the
    //  load is declined before the bays change, and the bay has the same
    //  dirty image.
    TEST_METHOD (AStateIsNotLoadedOverADiskWhoseWritesCouldNotBeSaved)
    {
        TestMachine             source ("Apple2e");
        TestMachine             target ("Apple2e");
        FileLog                 sourceLog;
        FileLog                 targetLog;
        std::vector<Byte>       bytes;
        MachineStateContents    contents;
        MachineStateError       error;
        DiskImageStore        & store  = target.GetDiskStore();
        DiskImage             * image  = nullptr;
        HRESULT                 hr     = S_OK;



        Prepare (source, sourceLog, true);
        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (source);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        Prepare (target, targetLog, true);

        store.SetFlushSink ([] (const std::string &, const std::vector<Byte> &) { return HRESULT_FROM_WIN32 (ERROR_DISK_FULL); });

        image = store.GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);
        image->WriteBit (0, 0, (uint8_t) (image->ReadBit (0, 0) ^ 1));

        hr = MachineStateFile::Apply (target, contents, error);

        AssertFailed (hr, L"the state is not loaded");
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        Assert::AreEqual (std::string ("\"state.nib\" has changes that couldn't be saved, so nothing was loaded."), error.detail);
        Assert::IsTrue   (store.GetImage (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive) == image, L"the bay has the same disk");
        Assert::IsTrue   (image->IsDirty(), L"with its changes");
    }


    //  The drive sounds follow the bays through a failed load, fed from the
    //  bay-change sink as the shell feeds them. Drive 1 starts empty and drive
    //  2 holds a disk. The load puts the state's disk in drive 1 and empties
    //  drive 2, then fails, and the bays go back as they were. Unless the sink
    //  receives that change too, drive 2's motor is silent with a disk in it
    //  and drive 1's hums with none, until the next real insert or eject.
    TEST_METHOD (AStateThatFailsToLoadLeavesEachDriveSoundWithItsBay)
    {
        constexpr int                                               kOtherDrive = 1;
        TestMachine                                                 source ("Apple2e");
        TestMachine                                                 target ("Apple2e");
        FileLog                                                    sourceLog;
        FileLog                                                    targetLog;
        std::vector<Byte>                                          bytes;
        std::vector<Byte>                                          otherDisk;
        MachineStateContents                                       contents;
        MachineStateError                                          error;
        std::array<Disk2AudioSource, DiskBayTable::kDriveCount>    sounds;
        DiskImageStore                                           & store     = target.GetDiskStore();
        bool                                                       isMounted = false;
        int                                                        drive     = 0;
        HRESULT                                                    hr        = S_OK;



        Prepare (source, sourceLog, true);
        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (source);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        CutShort (contents.machineState);

        Prepare (target, targetLog, true);

        AssertSucceeded (ReadPatternImage (s_kChangedPattern, otherDisk), L"ReadPatternImage");

        hr = store.MountFromBytes (ReverseSessionRig::kDiskSlot, kOtherDrive, "C:\\Disks\\other.nib", DiskFormat::Nib, otherDisk);
        AssertSucceeded (hr, L"MountFromBytes");

        store.Eject (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive);

        FollowBaysWithSounds (target, sounds);

        Assert::IsFalse (sounds[ReverseSessionRig::kDiskDrive].IsDiskPresent(), L"drive 1's sound source has no disk present before the load");
        Assert::IsTrue  (sounds[kOtherDrive].IsDiskPresent(),                   L"and drive 2's has one");

        hr = MachineStateFile::Apply (target, contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a state cut short inside its section must not load");

        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            isMounted = store.IsMounted (ReverseSessionRig::kDiskSlot, drive);

            Assert::AreEqual (isMounted, sounds[drive].IsDiskPresent(),
                              std::format (L"drive {}'s sound source has a disk present exactly when its bay holds one after the failed load", drive + 1).c_str());
        }

        Assert::IsFalse (store.IsMounted (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive), L"drive 1 is empty again");
        Assert::IsTrue  (store.IsMounted (ReverseSessionRig::kDiskSlot, kOtherDrive),                   L"and drive 2 holds its disk again");
    }


    //  A state has the time it was saved and the thumbnail it was given, and
    //  loads with both.
    TEST_METHOD (AStateHasItsSaveTimeAndThumbnail)
    {
        constexpr uint64_t     kTicksPerSecond = 10000000;
        constexpr uint64_t     kSlackSeconds   = 60;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      thumbnail       = { 0x89, 'P', 'N', 'G', 1, 2, 3 };
        std::vector<Byte>      bytes;
        MachineStateContents   contents;
        MachineStateError      error;
        FILETIME               now             = {};
        ULARGE_INTEGER         nowTicks        = {};
        HRESULT                hr              = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        hr = MachineStateFile::Build (machine, thumbnail, bytes, error);
        AssertSucceeded (hr, L"Build");

        GetSystemTimeAsFileTime (&now);
        nowTicks.LowPart  = now.dwLowDateTime;
        nowTicks.HighPart = now.dwHighDateTime;

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        Assert::IsTrue (contents.thumbnailPng == thumbnail, L"the thumbnail is the one saved");
        Assert::IsTrue (contents.savedAtUtc <= nowTicks.QuadPart && contents.savedAtUtc + kSlackSeconds * kTicksPerSecond >= nowTicks.QuadPart,
                        L"the save time is the time of the save");

        Load (machine, bytes);
    }


    //  A payload section as Casso wrote it before states had a time and a
    //  thumbnail: section version 1, nothing after the machine state.
    TEST_METHOD (AVersionOnePayloadLoadsWithNoTimeOrThumbnail)
    {
        constexpr uint16_t     kVersionOne = 1;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      bytes;
        std::vector<Byte>      versionOne;
        MachineStateContents   contents;
        MachineStateError      error;
        Snapshot               expected;
        Snapshot               actual;
        HRESULT                hr          = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        versionOne = Assemble (MachineStateFile::kFormatVersion, kVersionOne, contents);

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        expected = Take (machine);

        hr = MachineStateFile::Parse (versionOne, contents, error);
        AssertSucceeded (hr, L"a version 1 payload parses");
        Assert::AreEqual<uint64_t> (0, contents.savedAtUtc, L"with no save time");
        Assert::IsTrue (contents.thumbnailPng.empty(), L"and no thumbnail");

        Load (machine, versionOne);
        machine.GetRunner().RunCycles (s_kStateRunCycles);
        actual = Take (machine);

        AssertSame (expected, actual);
    }


    //  Every bay's file identity and unflushed flag, with Disk II cards in two
    //  slots, are read back as they were at the save.
    TEST_METHOD (EachDiskIsSavedWithItsFileIdentity)
    {
        constexpr int          kOtherSlot = 5;
        constexpr int64_t      kModified  = 1234567890123;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        ImageIdentity          first;
        ImageIdentity          second;
        std::vector<Byte>      bytes;
        std::vector<Byte>      raw (NibbleFormat::kImageByteSize, 0);
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr         = S_OK;



        Prepare (machine, log, true);

        first.recorded           = true;
        first.stamp.sizeBytes    = raw.size();
        first.stamp.modifiedUnix = kModified;

        second                    = first;
        second.stamp.modifiedUnix = kModified + 1;

        hr = machine.GetDiskStore().MountFromBytes (kOtherSlot, 1, "C:\\Disks\\other.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        machine.GetDiskStore().GetSharedState (kOtherSlot, 1)->Mount (first);
        machine.GetDiskStore().GetSharedState (6, 0)->Mount (second);
        machine.GetDiskStore().GetImage (6, 0)->ClearDirty();
        machine.GetDiskStore().GetImage (kOtherSlot, 1)->MarkDirty();

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        Assert::AreEqual<size_t> (2, contents.disks.size(), L"a disk in each of two slots");
        Assert::AreEqual (kOtherSlot, contents.disks[0].slot);
        Assert::IsTrue   (contents.disks[0].identity.Matches (first), L"slot 5's file identity");
        Assert::IsTrue   (contents.disks[0].hasUnflushedWrites, L"slot 5 had writes not in its file");
        Assert::AreEqual (6, contents.disks[1].slot);
        Assert::IsTrue   (contents.disks[1].identity.Matches (second), L"slot 6's file identity");
        Assert::IsFalse  (contents.disks[1].hasUnflushedWrites, L"slot 6 had none");
    }


    //  Every disk format is read back, and a format past the last is a damaged
    //  file.
    TEST_METHOD (EveryDiskFormatIsReadBack)
    {
        constexpr int          kFormatCount = static_cast<int> (DiskFormat::Count);
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      bytes;
        MachineStateContents   contents;
        MachineStateContents   parsed;
        MachineStateError      error;
        HRESULT                hr           = S_OK;
        int                    format       = 0;



        Prepare (machine, log, true);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        for (format = 0; format <= kFormatCount; format++)
        {
            contents.disks[0].format = static_cast<DiskFormat> (format);

            hr = MachineStateFile::Parse (Assemble (MachineStateFile::kFormatVersion, MachineStateFile::kPayloadVersion, contents), parsed, error);

            Assert::AreEqual (format < kFormatCount, SUCCEEDED (hr), std::format (L"disk format {}", format).c_str());
        }
    }


    TEST_METHOD (AThirteenSectorDiskIsRestored)
    {
        constexpr Byte      kFill   = 0x5A;
        TestMachine         machine ("Apple2e");
        FileLog             log;
        std::vector<Byte>   sectors (ThirteenSectorCodec::kImageByteSize, kFill);
        std::vector<Byte>   bytes;
        std::vector<Byte>   restored;
        DiskImageStore    & store   = machine.GetDiskStore();
        HRESULT             hr      = S_OK;



        Prepare (machine, log, true);

        hr = store.MountFromBytes (6, 1, "C:\\Disks\\dos32.d13", DiskFormat::D13, sectors);
        AssertSucceeded (hr, L"MountFromBytes");

        bytes = Build (machine);
        store.Eject (6, 1);
        Load (machine, bytes);

        Assert::IsTrue (store.IsMounted (6, 1));

        hr = store.GetImage (6, 1)->Serialize (restored);
        AssertSucceeded (hr, L"Serialize");
        Assert::IsTrue (sectors == restored, L"the disk's sectors");
    }


    //  A payload section from before the identity fields loads, with no
    //  identity for its disk.
    TEST_METHOD (AVersionTwoPayloadLoadsWithNoFileIdentity)
    {
        constexpr uint16_t     kVersionTwo = 2;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        ImageIdentity          identity;
        std::vector<Byte>      bytes;
        std::vector<Byte>      versionTwo;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr          = S_OK;



        Prepare (machine, log, true);

        identity.recorded = true;
        machine.GetDiskStore().GetSharedState (6, 0)->Mount (identity);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");
        Assert::IsTrue (contents.disks[0].identity.recorded);

        versionTwo = Assemble (MachineStateFile::kFormatVersion, kVersionTwo, contents);

        hr = MachineStateFile::Parse (versionTwo, contents, error);
        AssertSucceeded (hr, L"a version 2 payload parses");
        Assert::AreEqual<size_t> (1, contents.disks.size());
        Assert::IsFalse (contents.disks[0].identity.recorded,  L"with no file identity");
        Assert::IsFalse (contents.disks[0].hasUnflushedWrites, L"and no unflushed flag");

        Load (machine, versionTwo);
    }


    //  The guest's writes were flushed before the save, so the loaded disk has
    //  nothing to flush, although its bits differ from the ones a mount of the
    //  same bytes makes.
    TEST_METHOD (AFlushedDiskHasNothingToFlushAfterALoad)
    {
        TestMachine           machine ("Apple2e");
        FileLog               log;
        ImageIdentity         identity;
        std::vector<Byte>     bytes;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        identity.recorded = true;

        machine.GetDiskStore().SetIdentityReader ([identity] (const std::string &) { return identity; });
        machine.GetDiskStore().GetSharedState (6, 0)->Mount (identity);
        machine.GetDiskStore().GetImage (6, 0)->ClearDirty();

        bytes = Build (machine);
        Load (machine, bytes);
        Assert::IsFalse (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"every write was in the file at the save");

        machine.GetDiskStore().GetImage (6, 0)->MarkDirty();

        bytes = Build (machine);
        machine.GetDiskStore().GetImage (6, 0)->ClearDirty();
        Load (machine, bytes);
        Assert::IsTrue (machine.GetDiskStore().GetImage (6, 0)->IsDirty(), L"a write was missing from the file at the save");
    }


    //  The image file changed after the save, and the question's first line has
    //  that.
    TEST_METHOD (ALoadAsksAboutAChangedFile)
    {
        TestMachine            machine   ("Apple2e");
        DiskImageStore       & store     = machine.GetDiskStore();
        FileLog                log;
        ImageIdentity          saved;
        ImageIdentity          changed;
        std::vector<Byte>      bytes;
        MachineStateContents   contents;
        MachineStateError      error;
        int64_t                nowMs     = 0;
        int                    questions = 0;
        std::wstring           message;
        HRESULT                hr        = S_OK;



        Prepare (machine, log, false);

        saved.recorded             = true;
        changed                    = saved;
        changed.stamp.modifiedUnix = saved.stamp.modifiedUnix + 1;

        store.SetClock   ([&nowMs] () { return nowMs; });
        store.SetAskSink ([&questions, &message] (int, int, const ChangePrompt & prompt) { questions++; message = prompt.message; return true; });
        store.GetSharedState (6, 0)->Mount (saved);

        bytes = Build (machine);
        hr    = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        log.pattern = s_kChangedPattern;
        store.SetIdentityReader ([changed] (const std::string &) { return changed; });

        hr = MachineStateFile::Apply (machine, contents, error);
        AssertSucceeded (hr, L"Apply");

        nowMs += MountedImageState::kQuietPeriodMs;
        store.GetChangeMonitor().ApplyPendingReload();

        Assert::AreEqual (1, questions);
        Assert::IsTrue   (message.starts_with (L"This disk's file changed after the state was saved."));
    }


    //  A load saves the disk in the drive first, and another program changed its
    //  file. The report of the copy depends on what the load put in the drive.
    TEST_METHOD (ALoadReportsAPreservedCopyByWhatIsInTheDriveAfterIt)
    {
        static constexpr const char *  kOtherPath = "C:\\Disks\\other.nib";
        enum class LoadCase { StateWithNoDisk, StateWithAnotherDisk, FailedLoad };



        for (LoadCase loadCase : { LoadCase::StateWithNoDisk, LoadCase::StateWithAnotherDisk, LoadCase::FailedLoad })
        {
            TestMachine                     machine  ("Apple2e");
            DiskImageStore                & store    = machine.GetDiskStore();
            FileLog                         log;
            FakeDiskFileIo                  fileIo;
            std::map<std::string, int64_t>  stamps;
            std::string                     copy;
            std::vector<ChangePrompt>       reports;
            std::vector<Byte>               bytes;
            MachineStateContents            contents;
            MachineStateError               error;
            ChangePrompt                    expected;
            HRESULT                         hr       = S_OK;



            Prepare (machine, log, false);

            store.SetFileIo           (&fileIo);
            store.SetFlushSink        ([&copy] (const std::string & path, const std::vector<Byte> &) { copy = path; return S_OK; });
            store.SetChangeReportSink ([&reports] (int, int, const ChangePrompt & prompt) { reports.push_back (prompt); });
            store.SetIdentityReader   ([&stamps] (const std::string & path)
            {
                ImageIdentity  identity;

                identity.recorded           = true;
                identity.stamp.modifiedUnix = stamps[path];

                return identity;
            });

            store.Eject (6, 0);

            if (loadCase != LoadCase::StateWithNoDisk)
            {
                AssertSucceeded (store.Mount (6, 0, kOtherPath), L"the state's disk");
            }

            bytes = Build (machine);
            hr    = MachineStateFile::Parse (bytes, contents, error);
            AssertSucceeded (hr, L"Parse");

            if (loadCase == LoadCase::FailedLoad)
            {
                CutShort (contents.machineState);
            }

            AssertSucceeded (store.Mount (6, 0, s_kImagePath), L"the disk in the drive");
            store.GetImage (6, 0)->WriteBit (0, 1, store.GetImage (6, 0)->ReadBit (0, 1) ^ 1);
            stamps[s_kImagePath]++;

            hr = MachineStateFile::Apply (machine, contents, error);

            Assert::AreEqual (loadCase == LoadCase::FailedLoad, FAILED (hr), L"the load");
            Assert::IsFalse  (copy.empty(), L"the guest's version is in a copy");
            Assert::AreEqual ((size_t) 1, reports.size(), L"one report");

            switch (loadCase)
            {
                case LoadCase::StateWithNoDisk:
                    Assert::IsFalse (store.IsMounted (6, 0), L"the drive is empty");
                    expected = ChangePrompt::ComposeConflictReport (s_kImagePath, 0, copy, false);
                    break;

                case LoadCase::StateWithAnotherDisk:
                    Assert::AreEqual (std::string (kOtherPath), store.GetSourcePath (6, 0), L"the drive has the state's disk");
                    expected = ChangePrompt::ComposeReplacedReport (s_kImagePath, 0, copy, kOtherPath);
                    break;

                case LoadCase::FailedLoad:
                    Assert::AreEqual (copy, store.GetSourcePath (6, 0), L"the drive has the disk from before the load");
                    expected = ChangePrompt::ComposeConflictReport (s_kImagePath, 0, copy, true);
                    break;
            }

            Assert::AreEqual (expected.message, reports[0].message);
        }
    }


    //  A payload section newer than this build reads is a newer format, not a
    //  damaged file.
    TEST_METHOD (ANewerPayloadSectionIsANewerFormat)
    {
        constexpr uint16_t     kNewer   = MachineStateFile::kPayloadVersion + 1;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      bytes;
        std::vector<Byte>      newer;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr       = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        newer = Assemble (MachineStateFile::kFormatVersion, kNewer, contents);

        hr = MachineStateFile::Parse (newer, contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH), hr, L"a newer section must not load");
        Assert::AreEqual (std::string ("newer state format"), error.label);
    }


    //  A device's section newer than this build reads is a newer format too,
    //  and the machine is left as it was. A build that raised a device's state
    //  version saves a state that an older build reads only to that section.
    TEST_METHOD (ANewerDeviceSectionIsANewerFormat)
    {
        constexpr size_t             kVersionOffset = sizeof (uint32_t);
        constexpr Byte               kTag[]         = { 'D', 'S', 'K', '2' };
        TestMachine                  source ("Apple2e");
        TestMachine                  target ("Apple2e");
        FileLog                      sourceLog;
        FileLog                      targetLog;
        std::vector<Byte>            bytes;
        std::vector<Byte>            before;
        MachineStateContents         contents;
        MachineStateError            error;
        std::vector<Byte>::iterator  section;
        HRESULT                      hr             = S_OK;



        Prepare (source, sourceLog, true);
        source.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (source);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        section = std::search (contents.machineState.begin(), contents.machineState.end(), std::begin (kTag), std::end (kTag));

        Assert::IsTrue (section != contents.machineState.end(), L"the state has the Disk II controller's section");

        section[kVersionOffset]     = 0xFF;
        section[kVersionOffset + 1] = 0xFF;

        Prepare (target, targetLog, true);
        before = ReverseSessionRig::Save (target);

        hr = MachineStateFile::Apply (target, contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_REVISION_MISMATCH), hr, L"a newer device section must not load");
        Assert::AreEqual (std::string ("newer state format"), error.label);
        Assert::IsTrue   (before == ReverseSessionRig::Save (target), L"the failed load put the machine back as it was");
    }


    //  A file from a test build before states listed their cards fails as an
    //  old format, whatever else it has.
    TEST_METHOD (AStateFromBeforeTheCardListIsAnOldFormat)
    {
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      bytes;
        MachineStateContents   contents;
        MachineStateContents   parsed;
        MachineStateError      error;
        uint16_t               version  = 0;
        HRESULT                hr       = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        for (version = 1; version < MachineStateFile::kOldestFormatVersion; version++)
        {
            hr = MachineStateFile::Parse (Assemble (version, MachineStateFile::kPayloadVersion, contents), parsed, error);
            Assert::AreEqual (MachineStateFile::kOldFormat, hr, std::format (L"format version {} must not load", version).c_str());
            Assert::AreEqual (std::string ("old state format"), error.label);
        }
    }


    //  From format version 6 the bytes after the payload and the disk images
    //  are the history section. A file in version 4 has no section, and bytes
    //  there make it damaged.
    TEST_METHOD (AVersionSixStateHasItsHistorySectionAfterThePayload)
    {
        constexpr uint16_t     kVersionFour = 4;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      history      = { 'H', 'I', 'S', 'T', 1, 2, 3 };
        std::vector<Byte>      bytes;
        std::vector<Byte>      versionFour;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr           = S_OK;



        Prepare (machine, log, true);

        hr = MachineStateFile::Build (machine, std::vector<Byte>(), history, bytes, error);
        AssertSucceeded (hr, L"Build");

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");
        Assert::IsTrue (contents.historySection == history, L"the section after the payload");

        versionFour = Assemble (kVersionFour, MachineStateFile::kPayloadVersion, contents);

        hr = MachineStateFile::Parse (versionFour, contents, error);
        AssertSucceeded (hr, L"format version 4 parses");
        Assert::IsTrue (contents.historySection.empty(), L"with no history");

        versionFour.insert (versionFour.end(), history.begin(), history.end());

        hr = MachineStateFile::Parse (versionFour, contents, error);
        Assert::IsTrue   (FAILED (hr), L"a version 4 file with bytes after its payload");
        Assert::AreEqual (std::string ("damaged state file"), error.label);
    }


    TEST_METHOD (AStateFileIsStoredCompressed)
    {
        constexpr uint16_t     kVersionTwo = 2;
        TestMachine            machine ("Apple2e");
        FileLog                log;
        std::vector<Byte>      bytes;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr          = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        Assert::IsTrue (bytes.size() < Assemble (kVersionTwo, kVersionTwo, contents).size(),
                        L"the file is smaller than the same state stored uncompressed");
    }


    //  The size and hash match, so the header checks pass, but the stored
    //  bytes are not a compressed stream.
    TEST_METHOD (ACompressedPayloadThatDoesNotUnpackIsDamaged)
    {
        constexpr uint64_t     kClaimedSize = 4096;
        constexpr size_t       kJunkBytes   = 64;
        constexpr Byte         kJunk        = 0xA5;
        std::vector<Byte>      stored;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr           = S_OK;



        AppendLittleEndian (kClaimedSize, sizeof (uint64_t), stored);
        stored.insert (stored.end(), kJunkBytes, kJunk);

        hr = MachineStateFile::Parse (WrapInHeader (MachineStateFile::kFormatVersion, stored), contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a stream that does not unpack must not load");
        Assert::AreEqual (std::string ("damaged state file"), error.label);
    }


    //  A size field past the limit fails before anything is allocated for it.
    TEST_METHOD (AnUnpackedSizePastTheLimitIsDamaged)
    {
        constexpr uint64_t     kClaimedSize = 1ull << 40;
        constexpr size_t       kJunkBytes   = 64;
        std::vector<Byte>      stored;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr           = S_OK;



        AppendLittleEndian (kClaimedSize, sizeof (uint64_t), stored);
        stored.insert (stored.end(), kJunkBytes, Byte (0));

        hr = MachineStateFile::Parse (WrapInHeader (MachineStateFile::kFormatVersion, stored), contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a terabyte payload must not load");
        Assert::AreEqual (std::string ("damaged state file"), error.label);
    }


    //  The disks are checked with no machine at all, so a state's disks fail
    //  before another machine is opened for it: an image that does not read,
    //  two disks for one drive and a drive Casso does not have.
    TEST_METHOD (TheDisksAreCheckedWithNoMachine)
    {
        constexpr size_t       kDskBytes   = 143360;
        constexpr size_t       kShortBytes = 16;
        SavedDisk              good;
        SavedDisk              unreadable;
        MachineStateContents   contents;
        MachineStateError      error;
        HRESULT                hr          = S_OK;



        good.slot  = 6;
        good.image = std::vector<Byte> (kDskBytes, Byte (0));

        contents.disks = { good };
        hr = MachineStateFile::CheckDisks (contents, error);
        AssertSucceeded (hr, L"a readable disk passes");

        unreadable       = good;
        unreadable.drive = 1;
        unreadable.image = std::vector<Byte> (kShortBytes, Byte (0));

        contents.disks = { good, unreadable };
        hr = MachineStateFile::CheckDisks (contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"an image that does not read fails");
        Assert::AreEqual (std::string ("damaged disk in state"), error.label);

        contents.disks = { good, good };
        hr = MachineStateFile::CheckDisks (contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"two disks for one drive fail");
        Assert::AreEqual (std::string ("damaged state file"), error.label);

        good.slot      = DiskBayTable::kSlotCount;
        contents.disks = { good };
        hr = MachineStateFile::CheckDisks (contents, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a slot Casso does not have fails");
        Assert::AreEqual (std::string ("damaged state file"), error.label);
    }


    //  A state another machine saved, with a disk that does not read, fails
    //  on the disk before that machine is opened: the shell's machine is
    //  the same, and the error is the disk's, not the switch's.
    TEST_METHOD (ADamagedDiskFailsBeforeAnotherMachineIsOpened)
    {
        constexpr size_t                 kShortBytes = 16;
        std::unique_ptr<EmulatorShell>   shell       = std::make_unique<EmulatorShell>();
        MachineBuildServices             services;
        MachineBuilder                   builder     (shell->GetMachine(), services);
        FixtureRomSource                 source;
        std::string                      buildError;
        std::vector<Byte>                bytes;
        MachineStateContents             contents;
        MachineStateError                error;
        std::vector<MachineCardChange>   changes;
        SavedDisk                        damaged;
        HRESULT                          hr          = S_OK;



        hr = HeadlessMachineFactory::Build (shell->GetMachine(), builder, source, "Apple2e", TestMachine::Slots::Empty, TestMachine::kSeed, buildError);
        AssertSucceeded (hr, L"the shell's machine builds");

        hr = MachineStateFile::Build (shell->GetMachine(), bytes, error);
        AssertSucceeded (hr, L"Build");

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");

        damaged.slot  = 6;
        damaged.image = std::vector<Byte> (kShortBytes, Byte (0));

        contents.machineName = L"Apple2c";
        contents.disks       = { damaged };

        hr = shell->LoadMachineStateBytes (Assemble (MachineStateFile::kFormatVersion, MachineStateFile::kPayloadVersion, contents), error, changes);

        Assert::IsTrue   (FAILED (hr), L"the state loads");
        Assert::AreEqual (std::string ("damaged disk in state"), error.label, L"the disk's error");
        Assert::AreEqual (std::wstring (L"Apple2e"), shell->GetMachine().GetCurrentMachineName(), L"no other machine was opened");
    }


    //  Each image, of the same kind and in the same drive, with its file's
    //  identity and flags. After a parse it is packed.
    TEST_METHOD (DiskImagesAreReadBack)
    {
        MachineStateContents  saved   = MakeContentsWithImages();
        MachineStateContents  parsed;
        std::vector<Byte>     bytes;
        std::vector<Byte>     image;
        MachineStateError     error;
        HRESULT               hr      = MachineStateFile::Write (saved, bytes, error);



        AssertSucceeded (hr, L"Write");

        hr = MachineStateFile::Parse (bytes, parsed, error);
        AssertSucceeded (hr, L"Parse");

        Assert::IsTrue (parsed.hasImages);
        Assert::AreEqual (saved.images.size(), parsed.images.size());

        for (size_t i = 0; i < saved.images.size(); i++)
        {
            const SavedImage  & expected = saved.images[i];
            const SavedImage  & actual   = parsed.images[i];



            Assert::IsTrue   (expected.kind == actual.kind, L"kind");
            Assert::AreEqual (expected.slot,  actual.slot);
            Assert::AreEqual (expected.drive, actual.drive);
            Assert::AreEqual (expected.path,  actual.path);
            Assert::IsTrue   (expected.identity.Matches (actual.identity), L"identity");
            Assert::AreEqual (expected.isLocked,           actual.isLocked);
            Assert::AreEqual (expected.hasUnflushedWrites, actual.hasUnflushedWrites);
            Assert::IsTrue   (expected.image->packed == actual.image->packed, L"the packed bytes");

            hr = actual.image->Unpack (image);
            AssertSucceeded (hr, L"Unpack");
            Assert::IsTrue (image == MakeImage (i), L"the image");
        }
    }


    //  A state of format version 4, which has no disk images, loads.
    TEST_METHOD (AVersionFourStateLoadsWithNoDiskImages)
    {
        constexpr uint16_t    kFormatFour   = 4;
        constexpr uint16_t    kSectionThree = 3;
        TestMachine           machine ("Apple2e");
        FileLog               log;
        std::vector<Byte>     bytes;
        MachineStateContents  contents;
        MachineStateContents  parsed;
        MachineStateError     error;
        Snapshot              expected;
        Snapshot              actual;
        HRESULT               hr            = S_OK;



        Prepare (machine, log, true);
        machine.GetRunner().RunCycles (s_kStateWarmupCycles);

        bytes = Build (machine);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, L"Parse");
        Assert::IsTrue (contents.hasImages, L"a state saved now has a list of disk images");

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        expected = Take (machine);

        bytes = Assemble (kFormatFour, kSectionThree, contents);

        hr = MachineStateFile::Parse (bytes, parsed, error);
        AssertSucceeded (hr, L"Parse version 4");
        Assert::IsFalse (parsed.hasImages, L"a version 4 state doesn't");

        Load (machine, bytes);

        machine.GetRunner().RunCycles (s_kStateRunCycles);
        actual = Take (machine);

        AssertSame (expected, actual);
    }


    //  The header's hash is of the payload, so a changed or missing byte in an
    //  image is found by the image's hash and size.
    TEST_METHOD (ADamagedDiskImageIsADamagedFile)
    {
        constexpr size_t      kVersionAt         = 8;
        constexpr Byte        kVersionWithImages = 5;
        MachineStateContents  parsed;
        std::vector<Byte>     bytes;
        std::vector<Byte>     damaged;
        MachineStateError     error;
        HRESULT               hr                 = MachineStateFile::Write (MakeContentsWithImages(), bytes, error);



        AssertSucceeded (hr, L"Write");

        damaged = bytes;
        damaged.back() ^= 1;
        hr = MachineStateFile::Parse (damaged, parsed, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a changed image must not load");
        Assert::AreEqual (std::string ("damaged state file"), error.label);

        damaged = bytes;
        damaged.pop_back();
        hr = MachineStateFile::Parse (damaged, parsed, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a cut-short image must not load");

        //  From version 6 the bytes after the last image are the history
        //  section. The header's hash is of the payload alone.
        damaged             = bytes;
        damaged[kVersionAt] = kVersionWithImages;
        damaged.push_back (0);
        hr = MachineStateFile::Parse (damaged, parsed, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"bytes after a version 5 file's last image must not load");

        damaged             = bytes;
        damaged[kVersionAt] = kVersionWithImages;
        hr = MachineStateFile::Parse (damaged, parsed, error);
        AssertSucceeded (hr, L"a version 5 file loads");
        Assert::IsTrue (parsed.historySection.empty(), L"with no history");
    }


    //  An image past the limit fails at the save, not at the load.
    TEST_METHOD (ADiskImagePastTheLimitIsNotSaved)
    {
        MachineStateContents          contents = MakeContentsWithImages();
        std::shared_ptr<PackedImage>  large    = std::make_shared<PackedImage> (*contents.images[0].image);
        std::vector<Byte>             bytes;
        MachineStateError             error;
        HRESULT                       hr       = S_OK;



        large->imageBytes        = PackedImage::kMaxImageBytes + 1;
        contents.images[0].image = large;

        hr = MachineStateFile::Write (contents, bytes, error);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr);
        Assert::AreEqual (std::string ("disk not saved"), error.label);
        Assert::IsTrue   (bytes.empty(), L"and no file is made");

        hr = large->Unpack (bytes);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"nor is such an image unpacked");
    }


private:

    static std::vector<Byte> MakeImage (size_t index)
    {
        constexpr size_t   kImageBytes = 64 * 1024;
        std::vector<Byte>  image (kImageBytes, 0);



        for (size_t i = 0; i < image.size(); i++)
        {
            image[i] = static_cast<Byte> ((i * s_kStatePattern) >> (index + 1));
        }

        return image;
    }


    static MachineStateContents MakeContentsWithImages()
    {
        constexpr SavedImageKind  kKinds[] = { SavedImageKind::HardDisk, SavedImageKind::Floppy35Blocks, SavedImageKind::Floppy35Woz };
        MachineStateContents      contents;
        size_t                    i        = 0;
        HRESULT                   hr       = S_OK;



        contents.machineName  = L"Apple2e";
        contents.machineState = { 1, 2, 3 };
        contents.hasImages    = true;

        for (SavedImageKind kind : kKinds)
        {
            SavedImage  saved;



            saved.kind                        = kind;
            saved.slot                        = static_cast<int> (i) + 1;
            saved.drive                       = static_cast<int> (i);
            saved.path                        = std::format ("C:\\Disks\\disk {}.po", i);
            saved.identity.recorded           = true;
            saved.identity.stamp.sizeBytes    = 1000 + i;
            saved.identity.stamp.modifiedUnix = -1 - static_cast<int64_t> (i);
            saved.isLocked                    = i == 1;
            saved.hasUnflushedWrites          = i == 2;

            hr = PackedImage::Pack (MakeImage (i), saved.image);
            AssertSucceeded (hr, L"Pack");

            contents.images.push_back (std::move (saved));
            i++;
        }

        return contents;
    }


    //  The rig's //e and loop, with a nibble image read from s_kImagePath in
    //  slot 6 drive 1 and every read and write of an image file counted.
    //  Without the loop, the machine is left as built, with the disk mounted.
    static void Prepare (TestMachine & machine, FileLog & log, bool withLoop)
    {
        DiskImageStore  & store = machine.GetDiskStore();
        HRESULT           hr    = S_OK;



        if (withLoop)
        {
            ReverseSessionRig::Prepare (machine);
        }

        store.SetImageReader ([&log] (const std::string &, std::vector<Byte> & bytes)
        {
            log.reads++;
            return ReadPatternImage (log.pattern, bytes);
        });

        store.SetIdentityReader ([] (const std::string &) { return ImageIdentity(); });

        store.SetBayChangeSink ([&machine] (int slot, int drive, BayChange change)
        {
            if (slot == ReverseSessionRig::kDiskSlot && change != BayChange::Restored)
            {
                machine.GetRefs().diskController->SetExternalDisk (drive, machine.GetDiskStore().GetImage (slot, drive));
            }
        });

        store.SetFlushSink ([&log] (const std::string &, const std::vector<Byte> &)
        {
            log.flushes++;
            return log.written;
        });

        hr = store.Mount (ReverseSessionRig::kDiskSlot, ReverseSessionRig::kDiskDrive, s_kImagePath);
        AssertSucceeded (hr, L"Mount");
    }


    static HRESULT ReadPatternImage (size_t pattern, std::vector<Byte> & bytes)
    {
        size_t  i = 0;



        bytes.assign (NibbleImageCodec::kNibImageSize, 0);

        for (i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> ((i * pattern) | s_kStateHighBit);
        }

        return S_OK;
    }


    //  Replaces Prepare's bay-change sink with one that also feeds each slot 6
    //  bay change to that drive's sound, as DiskManager::OnBayChange does.
    //  Each sound starts with a disk exactly when its bay holds one.
    static void FollowBaysWithSounds (TestMachine & machine, std::array<Disk2AudioSource, DiskBayTable::kDriveCount> & sounds)
    {
        DiskImageStore  & store = machine.GetDiskStore();
        int               drive = 0;



        store.SetBayChangeSink ([&machine, &sounds] (int slot, int changedDrive, BayChange change)
        {
            if (slot != ReverseSessionRig::kDiskSlot || change == BayChange::Restored)
            {
                return;
            }

            machine.GetRefs().diskController->SetExternalDisk (changedDrive, machine.GetDiskStore().GetImage (slot, changedDrive));

            switch (change)
            {
                case BayChange::Inserted:
                    sounds[changedDrive].OnDiskInserted();
                    break;

                case BayChange::Ejected:
                    sounds[changedDrive].OnDiskEjected();
                    break;

                case BayChange::Swapped:
                    sounds[changedDrive].OnDiskSwapped();
                    break;
            }
        });

        for (drive = 0; drive < DiskBayTable::kDriveCount; drive++)
        {
            if (store.IsMounted (ReverseSessionRig::kDiskSlot, drive))
            {
                sounds[drive].OnDiskInserted();
            }
        }
    }


    //  Cuts the last bytes off a machine state inside its own section: the
    //  section's size is lowered to match, so the section and its header still
    //  read and the load fails in the last of the parts.
    static void CutShort (std::vector<Byte> & state)
    {
        constexpr size_t  kSizeOffset = sizeof (uint32_t) + sizeof (Word);
        constexpr size_t  kCut        = 16;
        uint32_t          size        = 0;
        bool              isLong      = state.size() > kSizeOffset + sizeof (size) + kCut;



        Assert::IsTrue (isLong, L"a machine state long enough to cut");

        memcpy (&size, state.data() + kSizeOffset, sizeof (size));
        size -= kCut;
        memcpy (state.data() + kSizeOffset, &size, sizeof (size));

        state.resize (state.size() - kCut);
    }


    //  A state file built field by field from contents, at the given format
    //  and section versions: from section version 2 on, with the save time
    //  and thumbnail, from section version 3 on, with each disk's file identity
    //  and unflushed flag, from section version 4 on, with a list of no disk
    //  images, and from format version 3 on, compressed, as
    //  contracts/machine-state-file.md lays them out.
    static std::vector<Byte> Assemble (uint16_t formatVersion, uint16_t payloadVersion, const MachineStateContents & contents)
    {
        constexpr uint16_t  kFirstWithThumbnail = 2;
        constexpr uint16_t  kFirstWithIdentity  = 3;
        constexpr uint16_t  kFirstWithImages    = 4;
        constexpr uint16_t  kFirstCompressed    = 3;
        StateWriter         payload;
        SnapshotCompressor  compressor (COMPRESS_ALGORITHM_MSZIP);
        std::vector<Byte>   packed;
        std::vector<Byte>   stored;
        HRESULT             hr                  = S_OK;



        payload.BeginSection (MachineStateFile::kPayloadTag, payloadVersion);
        payload.WriteUInt32 (static_cast<uint32_t> (contents.machineName.size()));

        for (wchar_t ch : contents.machineName)
        {
            payload.WriteWord (static_cast<Word> (ch));
        }

        payload.WriteUInt64 (contents.romIdentity);
        payload.WriteUInt32 (static_cast<uint32_t> (contents.disks.size()));

        for (const SavedDisk & disk : contents.disks)
        {
            payload.WriteByte   (static_cast<Byte> (disk.slot));
            payload.WriteByte   (static_cast<Byte> (disk.drive));
            payload.WriteByte   (static_cast<Byte> (disk.format));
            payload.WriteUInt32 (static_cast<uint32_t> (disk.path.size()));
            payload.WriteBytes  (reinterpret_cast<const Byte *> (disk.path.data()), disk.path.size());
            payload.WriteUInt32 (static_cast<uint32_t> (disk.image.size()));
            payload.WriteBytes  (disk.image.data(), disk.image.size());

            if (payloadVersion >= kFirstWithIdentity)
            {
                payload.WriteBool   (disk.identity.recorded);
                payload.WriteUInt64 (disk.identity.stamp.sizeBytes);
                payload.WriteUInt64 (static_cast<uint64_t> (disk.identity.stamp.modifiedUnix));
                payload.WriteBool   (disk.hasUnflushedWrites);
            }
        }

        payload.WriteUInt32 (static_cast<uint32_t> (contents.machineState.size()));
        payload.WriteBytes  (contents.machineState.data(), contents.machineState.size());

        if (payloadVersion >= kFirstWithThumbnail)
        {
            payload.WriteUInt64 (contents.savedAtUtc);
            payload.WriteUInt32 (static_cast<uint32_t> (contents.thumbnailPng.size()));
            payload.WriteBytes  (contents.thumbnailPng.data(), contents.thumbnailPng.size());
        }

        if (payloadVersion >= kFirstWithImages)
        {
            payload.WriteUInt32 (0);
        }

        hr = payload.EndSection();
        AssertSucceeded (hr, L"EndSection");

        if (formatVersion < kFirstCompressed)
        {
            return WrapInHeader (formatVersion, payload.GetBytes());
        }

        hr = compressor.Compress (payload.GetBytes().data(), payload.GetBytes().size(), packed);
        AssertSucceeded (hr, L"Compress");

        AppendLittleEndian (payload.GetBytes().size(), sizeof (uint64_t), stored);
        stored.insert (stored.end(), packed.begin(), packed.end());

        return WrapInHeader (formatVersion, stored);
    }


    //  The header around a payload exactly as given, with its size and hash.
    static std::vector<Byte> WrapInHeader (uint16_t formatVersion, const std::vector<Byte> & payload)
    {
        constexpr Byte      kMagic[] = { 'C', 'A', 'S', 'S', 'O', 'S', 'T', 'A' };
        std::vector<Byte>   file;



        file.insert (file.end(), std::begin (kMagic), std::end (kMagic));
        AppendLittleEndian (formatVersion,                                    sizeof (uint16_t), file);
        AppendLittleEndian (0,                                                sizeof (uint16_t), file);
        AppendLittleEndian (payload.size(),                                   sizeof (uint64_t), file);
        AppendLittleEndian (StateHash::Hash (payload.data(), payload.size()), sizeof (uint64_t), file);
        file.insert (file.end(), payload.begin(), payload.end());

        return file;
    }


    static void AppendLittleEndian (uint64_t value, size_t byteCount, std::vector<Byte> & outBytes)
    {
        size_t  i = 0;



        for (i = 0; i < byteCount; i++)
        {
            outBytes.push_back (static_cast<Byte> (value >> (i * CHAR_BIT)));
        }
    }


    static std::vector<Byte> Build (TestMachine & machine)
    {
        std::vector<Byte>  bytes;
        MachineStateError  error;
        HRESULT            hr = S_OK;



        hr = MachineStateFile::Build (machine, bytes, error);
        AssertSucceeded (hr, L"Build");

        return bytes;
    }


    static void Load (TestMachine & machine, const std::vector<Byte> & bytes)
    {
        MachineStateError  error;
        HRESULT            hr = S_OK;



        hr = LoadIfValid (machine, bytes, error);
        AssertSucceeded (hr, L"Parse and Apply");
    }


    //  As the shell loads a file: parse it, and apply it only if it parsed.
    static HRESULT LoadIfValid (TestMachine & machine, const std::vector<Byte> & bytes, MachineStateError & error)
    {
        MachineStateContents  contents;
        HRESULT               hr = S_OK;



        hr = MachineStateFile::Parse (bytes, contents, error);

        if (SUCCEEDED (hr))
        {
            hr = MachineStateFile::Apply (machine, contents, error);
        }

        return hr;
    }


    static Snapshot Take (TestMachine & machine)
    {
        Snapshot  snapshot;
        HRESULT   hr      = S_OK;
        Word      address = 0;



        snapshot.registers = machine.GetCpu()->GetCpu6502()->GetRegisters();
        snapshot.cycles    = machine.GetCpu()->GetTotalCycles();

        for (address = 0; address < s_kRamEnd; address++)
        {
            snapshot.ram.push_back (machine.GetMemoryBus().ReadByte (address));
        }

        hr = machine.GetDiskStore().GetImage (6, 0)->Serialize (snapshot.disk);
        AssertSucceeded (hr, L"Serialize");

        return snapshot;
    }


    static void AssertSame (const Snapshot & expected, const Snapshot & actual)
    {
        Assert::AreEqual<uint64_t> (expected.cycles,   actual.cycles,   L"cycle count");
        Assert::AreEqual<int> (expected.registers.pc, actual.registers.pc, L"PC");
        Assert::AreEqual<int> (expected.registers.a,  actual.registers.a,  L"A");
        Assert::AreEqual<int> (expected.registers.x,  actual.registers.x,  L"X");
        Assert::AreEqual<int> (expected.registers.y,  actual.registers.y,  L"Y");
        Assert::AreEqual<int> (expected.registers.sp, actual.registers.sp, L"SP");
        Assert::IsTrue (expected.ram  == actual.ram,  L"main RAM");
        Assert::IsTrue (expected.disk == actual.disk, L"the disk");
    }


    static void PatchRom (TestMachine & machine)
    {
        RomDevice  * rom     = nullptr;
        Word         last    = 0;
        bool         patched = false;



        for (std::unique_ptr<MemoryDevice> & owned : machine.GetOwnedDevices())
        {
            rom = dynamic_cast<RomDevice *> (owned.get());

            if (rom != nullptr && !patched)
            {
                last    = rom->GetEnd();
                patched = rom->TryPatch (last, static_cast<Byte> (~rom->GetData()[last - rom->GetStart()]));
            }
        }

        Assert::IsTrue (patched, L"the //e must have a ROM device to patch");
    }
};
