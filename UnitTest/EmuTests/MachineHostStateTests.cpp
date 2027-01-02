#include "Pch.h"

#include "TestMachine.h"
#include "HResultAssert.h"
#include "Audio/DriveAudioMixer.h"
#include "Core/StateReader.h"
#include "Core/StateWriter.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/Disk/MountDiagnosis.h"
#include "Devices/Floppy35/Gcr35Track.h"
#include "Devices/RomDevice.h"
#include "FakeDiskFileIo.h"
#include "Machines/Apple2/Common/Disk2AudioSource.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/ThirteenSectorCodec.h"
#include "Core/StateHash.h"
#include "Core/TextEncoding.h"
#include "Shell/MachineRomIdentity.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;


static constexpr uint64_t  s_kFrameCycles       = 17030;
static constexpr uint64_t  s_kWarmupFrames      = 30;
static constexpr uint64_t  s_kRunFrames         = 20;
static constexpr int       s_kDiskSlot          = 6;
static constexpr int       s_kSecondDiskSlot    = 5;
static constexpr int       s_kDiskDrive         = 0;
static constexpr int       s_kMockingboardSlot  = 4;
static constexpr size_t    s_kPatternStep       = 7;
static constexpr Word      s_kSlotRomByte       = 0xC600;
static constexpr Word      s_kBootRomDifference = 4;    // the first byte the two Disk II boot ROMs differ in

static constexpr const char * s_kMachineIds[] =
{
    "Apple2",
    "Apple2Plus",
    "Apple2e",
    "Apple2eEnhanced",
    "Apple2c",
    "Apple2cPlus",
    "Apple2eGs",
};





////////////////////////////////////////////////////////////////////////////////
//
//  MachineHostStateTests
//
//  The whole-machine state: a state taken from a running machine, loaded back
//  and run forward, must reproduce the run it was taken from to the byte, and
//  a state from another machine or ROM set must not load.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineHostStateTests)
{
public:

    TEST_METHOD (RunningFromALoadedStateRepeatsTheRunOnEveryMachine)
    {
        for (const char * id : s_kMachineIds)
        {
            TestMachine  machine (id);

            // Powered on as Casso powers on a machine it has just built.
            machine.PowerCycle();
            machine.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);

            CheckRunRepeats (machine, ToWide (id));
        }
    }


    TEST_METHOD (RunningFromALoadedStateRepeatsTheRunWithADiskSpinning)
    {
        TestMachine  machine ("Apple2e");
        DiskImage  * image = nullptr;



        MountPatternDisk (machine);

        image = machine.GetDiskStore().GetImage (s_kDiskSlot, s_kDiskDrive);
        Assert::IsNotNull (image);

        // Partway into the boot ROM's read of track 0, with the motor on.
        machine.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);

        CheckRunRepeats (machine, L"Apple2e with a disk");
    }


    //  With Disk II cards in slots 5 and 6, a disk spinning in slot 5 repeats
    //  its run from a loaded state, and each controller reads its bay's disk.
    TEST_METHOD (RunningFromALoadedStateRepeatsTheRunOfASecondDiskCard)
    {
        TestMachine  machine ("Apple2e", TestMachine::Slots::DiskOnly, [] (MachineConfig & config, MachineBuildServices &)
        {
            SlotConfig  second = config.slots.front();

            second.slot = s_kSecondDiskSlot;
            config.slots.push_back (second);
        });
        Disk2Controller  * second = machine.GetStorage().FindDiskController (s_kSecondDiskSlot);
        HRESULT            hr     = S_OK;



        Assert::IsNotNull (second);

        MountPatternDisk (machine);

        hr = machine.GetDiskStore().MountFromBytes (s_kSecondDiskSlot, s_kDiskDrive, "second.dsk", DiskFormat::Dsk, std::vector<Byte> (NibbleFormat::kImageByteSize, 0xA5));
        AssertSucceeded (hr, L"MountFromBytes");

        // Slot 6 boots first, then slot 5's boot ROM reads its disk.
        machine.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);
        machine.GetCpu()->SetPC ((Word) (0xC000 + s_kSecondDiskSlot * 0x100));
        machine.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);
        Assert::IsTrue (second->GetLines().IsMotorOn(), L"the second card's drive turns");

        CheckRunRepeats (machine, L"Apple2e with two disk cards");

        Assert::IsTrue (second->GetDrive (s_kDiskDrive).GetDisk() == machine.GetDiskStore().GetImage (s_kSecondDiskSlot, s_kDiskDrive), L"slot 5 reads its disk");
        Assert::IsTrue (machine.GetRefs().diskController->GetDrive (s_kDiskDrive).GetDisk() == machine.GetDiskStore().GetImage (s_kDiskSlot, s_kDiskDrive), L"slot 6 reads its disk");
    }


    //  Muting detaches the sound sink of each Disk II card, and unmuting puts
    //  each one back.
    TEST_METHOD (MutingSilencesEveryDiskCard)
    {
        DriveAudioMixer                                 mixer;
        std::vector<std::unique_ptr<Disk2AudioSource>>  sources;
        TestMachine                                     machine ("Apple2e", TestMachine::Slots::DiskOnly, [&] (MachineConfig & config, MachineBuildServices & services)
        {
            SlotConfig  second;

            second.slot   = s_kSecondDiskSlot;
            second.device = kpszDiskIiDevice;
            config.slots.push_back (second);

            services.driveAudioMixer  = &mixer;
            services.diskAudioSources = &sources;
        });
        std::vector<IDriveAudioSink *>  live;
        size_t                          i = 0;



        for (Disk2Controller * controller : machine.GetRefs().diskControllers)
        {
            live.push_back (controller->GetSignals().GetAudioSink());
            Assert::IsNotNull (live.back());
        }

        Assert::AreEqual<size_t> (2, live.size());

        machine.GetOutputMute().SetMuted (true);

        for (Disk2Controller * controller : machine.GetRefs().diskControllers)
        {
            Assert::IsNull (controller->GetSignals().GetAudioSink());
        }

        machine.GetOutputMute().SetMuted (false);

        for (Disk2Controller * controller : machine.GetRefs().diskControllers)
        {
            Assert::IsTrue (controller->GetSignals().GetAudioSink() == live[i++]);
        }
    }


    //  The storage cards' saved stamps are measured from the Apple's cycle
    //  count, so a run from a loaded state repeats only if the load puts
    //  each card's clock back where it was.
    TEST_METHOD (RunningFromALoadedStateRepeatsTheRunWithEveryStorageCard)
    {
        FakeDiskFileIo                       io;
        std::vector<TestMachine::BlockCard>  cards;
        std::vector<Byte>                    floppy (Gcr35Track::kBlocksTwoSides * Gcr35Track::kDataBytes, 0);
        std::wstring                         error;
        MountDiagnosis                       diagnosis;
        size_t                               i = 0;



        for (i = 0; i < floppy.size(); i++)
        {
            floppy[i] = static_cast<Byte> (i * s_kPatternStep);
        }

        io.files["unidisk.po"]  = floppy;
        io.stamps["unidisk.po"] = FileStamp { floppy.size(), 1 };
        io.files["apple35.po"]  = floppy;
        io.stamps["apple35.po"] = FileStamp { floppy.size(), 1 };

        cards.push_back ({ 7, kpszAppleScsiCardDevice, std::vector<PortConfig> (AppleScsiCard::kTargets) });
        cards.push_back ({ 5, kpszLironCardDevice,     std::vector<PortConfig> (1) });
        cards.push_back ({ 4, kpszApple35CardDevice,   std::vector<PortConfig> (1) });
        cards.push_back ({ 2, kpszProFileCardDevice,   std::vector<PortConfig> (1) });

        cards[1].ports[0].device = kpszUniDisk35Device;
        cards[2].ports[0].device = kpszApple35DriveDevice;
        cards[3].ports[0].device = kpszProFile5Device;

        TestMachine  machine ("Apple2eEnhanced", TestMachine::Slots::Empty, cards, io);

        machine.PowerCycle();

        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 5, 0, "unidisk.po", diagnosis, error), L"the UniDisk 3.5's disk");
        AssertSucceeded (machine.GetStorage().InsertFloppy (FloppyMedium::ThreePointFiveInch, 4, 0, "apple35.po", diagnosis, error), L"the 3.5 drive's disk");

        machine.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);

        CheckRunRepeats (machine, L"every storage card");
    }


    TEST_METHOD (LoadingAStateRestoresItExactly)
    {
        TestMachine        machine ("Apple2e");
        std::vector<Byte>  saved;
        std::vector<Byte>  resaved;
        HRESULT            hr = S_OK;



        MountPatternDisk (machine);
        machine.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);

        saved = Save (machine);

        machine.GetRunner().RunCycles (s_kRunFrames * s_kFrameCycles);

        hr = Load (machine, saved);
        AssertSucceeded (hr, L"loading a state into the machine that saved it");

        resaved = Save (machine);

        Assert::IsTrue (saved == resaved, L"a state saved right after a load must equal the state loaded");
    }


    //  A state load rewrites the disk's write-protect flags, so the drive
    //  status generation moves and the published status has the loaded flags.
    TEST_METHOD (LoadingAStateMovesTheDriveStatusGeneration)
    {
        TestMachine        machine ("Apple2e");
        DiskImageStore   & store   = machine.GetDiskStore();
        std::vector<Byte>  saved;
        uint64_t           before  = 0;
        HRESULT            hr      = S_OK;



        MountPatternDisk (machine);
        saved = Save (machine);

        store.SetUserWriteProtectFlag (s_kDiskSlot, s_kDiskDrive, true);
        before = store.GetStatusGeneration();

        hr = Load (machine, saved);
        AssertSucceeded (hr, L"Load");

        Assert::IsTrue  (store.GetStatusGeneration() != before, L"the load moved the generation");
        Assert::IsFalse (store.GetBayStatus (s_kDiskSlot, s_kDiskDrive).writeProtect.userSetting, L"the saved flag is the one shown");
    }

    TEST_METHOD (LoadingAStateRestoresTheDiskBits)
    {
        constexpr int      kTrack = 3;
        constexpr size_t   kBit   = 1000;
        TestMachine        machine ("Apple2e");
        DiskImage        * image  = nullptr;
        std::vector<Byte>  saved;
        uint8_t            before = 0;
        HRESULT            hr     = S_OK;



        MountPatternDisk (machine);

        image = machine.GetDiskStore().GetImage (s_kDiskSlot, s_kDiskDrive);
        Assert::IsNotNull (image);

        saved  = Save (machine);
        before = image->ReadBit (kTrack, kBit);

        // What a guest write does to the media after the state was taken.
        image->WriteBit (kTrack, kBit, static_cast<uint8_t> (before ^ 1));

        hr = Load (machine, saved);
        AssertSucceeded (hr, L"load");

        Assert::AreEqual<uint8_t> (before, image->ReadBit (kTrack, kBit), L"the load must put back the bit the write changed");
        Assert::IsTrue  (image->IsTrackDirty (kTrack), L"the file may hold the written bit, so the next flush writes the track");
    }


    TEST_METHOD (AStateFromAnotherMachineKindDoesNotLoad)
    {
        TestMachine                   source ("Apple2e");
        TestMachine                   other  ("Apple2c");
        std::unique_ptr<TestMachine>  same   = std::make_unique<TestMachine> ("Apple2eEnhanced");
        std::vector<Byte>             saved;
        Word                          pc     = 0;
        uint64_t                      cycles = 0;
        HRESULT                       hr     = S_OK;



        source.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);
        other.GetRunner().RunCycles (s_kWarmupFrames * s_kFrameCycles);

        saved  = Save (source);
        pc     = other.GetCpu()->GetPC();
        cycles = other.GetCpu()->GetTotalCycles();

        hr = Load (other, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a //e state must not load into a //c");

        Assert::AreEqual<Word>     (pc,     other.GetCpu()->GetPC(),          L"the rejected load must leave the CPU alone");
        Assert::AreEqual<uint64_t> (cycles, other.GetCpu()->GetTotalCycles(), L"and its cycle count");

        hr = Load (*same, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a //e state must not load into an enhanced //e");
    }


    //  A state taken on other hardware doesn't load, though the machine and
    //  its ROMs are the same: here the Mockingboard, which has no ROM, is
    //  turned off, and then the Disk II's second drive is unplugged.
    //  A loaded state may change a mounted disk's tracks under it, so the
    //  disk gets a new viewer media id and a viewer analyzes it again. A
    //  rewind loads a keyframe through the same path.
    TEST_METHOD (ALoadedStateHasTheViewerAnalyzeEachDiskAgain)
    {
        TestMachine        machine ("Apple2e");
        std::vector<Byte>  saved;
        uint64_t           before  = 0;
        HRESULT            hr      = S_OK;



        MountPatternDisk (machine);

        saved  = Save (machine);
        before = machine.GetDiskStore().GetViewerMediaId (s_kDiskSlot, s_kDiskDrive);

        hr = Load (machine, saved);
        AssertSucceeded (hr, L"the state loads");

        Assert::AreNotEqual (before, machine.GetDiskStore().GetViewerMediaId (s_kDiskSlot, s_kDiskDrive), L"the disk gets a new viewer media id");
    }

    TEST_METHOD (AStateFromOtherHardwareDoesNotLoad)
    {
        auto                          noBoard  = [] (MachineConfig & config, MachineBuildServices &)
        {
            for (SlotConfig & slot : config.slots)
            {
                slot.enabled = slot.enabled && slot.slot != s_kMockingboardSlot;
            }
        };
        auto                          oneDrive = [] (MachineConfig & config, MachineBuildServices &)
        {
            for (SlotConfig & slot : config.slots)
            {
                if (slot.slot == s_kDiskSlot && slot.ports.size() > 1)
                {
                    slot.ports[1].device.clear();
                }
            }
        };
        std::unique_ptr<TestMachine>  source   = std::make_unique<TestMachine> ("Apple2e");
        std::unique_ptr<TestMachine>  same     = std::make_unique<TestMachine> ("Apple2e");
        std::unique_ptr<TestMachine>  noCard   = std::make_unique<TestMachine> ("Apple2e", TestMachine::Slots::AsShipped, noBoard);
        std::unique_ptr<TestMachine>  noDrive  = std::make_unique<TestMachine> ("Apple2e", TestMachine::Slots::AsShipped, oneDrive);
        std::vector<Byte>             saved;
        HRESULT                       hr       = S_OK;



        saved = Save (*source);

        hr = Load (*same, saved);
        AssertSucceeded (hr, L"a state loads into a machine with the same hardware");

        hr = Load (*noCard, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"not with a card turned off");

        hr = Load (*noDrive, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"nor with a drive unplugged");
    }


    TEST_METHOD (AStateFromAnotherRomSetDoesNotLoad)
    {
        TestMachine                   source  ("Apple2e");
        TestMachine                   target  ("Apple2e");
        std::unique_ptr<TestMachine>  slotRom = std::make_unique<TestMachine> ("Apple2e");
        std::vector<Byte>             saved;
        RomDevice                   * rom     = nullptr;
        CxxxRomRouter               * router  = nullptr;
        Word                          last    = 0;
        bool                          patched = false;
        HRESULT                       hr      = S_OK;



        saved = Save (source);

        hr = Load (target, saved);
        AssertSucceeded (hr, L"a state loads into another machine of the same kind and ROM set");

        for (std::unique_ptr<MemoryDevice> & owned : target.GetOwnedDevices())
        {
            rom = dynamic_cast<RomDevice *> (owned.get());

            if (rom != nullptr && !patched)
            {
                last    = rom->GetEnd();
                patched = rom->TryPatch (last, static_cast<Byte> (~rom->GetData()[last - rom->GetStart()]));
            }
        }

        Assert::IsTrue (patched, L"the //e must have a ROM device to patch");

        hr = Load (target, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a state must not load against a different ROM image");

        // The Disk II boot ROM, which only the $Cxxx router holds.
        router = slotRom->GetMmu()->GetCxxxRouter();
        Assert::IsNotNull (router);

        patched = router->TryPatch (s_kSlotRomByte, static_cast<Byte> (~router->GetSlotRom (s_kDiskSlot)[0]));
        Assert::IsTrue (patched, L"the slot 6 ROM must take a patch");

        hr = Load (*slotRom, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"a state must not load against a different slot ROM");
    }


    TEST_METHOD (TheRomIdentityIsHashedOnceUntilARomIsPatched)
    {
        TestMachine      machine ("Apple2e");
        RomDevice      * rom     = nullptr;
        CxxxRomRouter  * router  = nullptr;
        Word             last    = 0;
        bool             patched = false;
        uint64_t         first   = 0;
        uint64_t         second  = 0;
        uint64_t         hashes  = 0;



        first  = machine.GetRomIdentity();
        hashes = machine.GetRomIdentityCache().GetHashCount();

        Assert::AreEqual<uint64_t> (first,  machine.GetRomIdentity(),          L"an unchanged ROM set keeps its identity");
        Assert::AreEqual<uint64_t> (hashes, machine.GetRomIdentityCache().GetHashCount(), L"and a second call does not hash the ROMs again");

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

        second = machine.GetRomIdentity();
        Assert::AreNotEqual<uint64_t> (first, second, L"a patched ROM device changes the identity");

        router = machine.GetMmu()->GetCxxxRouter();
        Assert::IsNotNull (router);

        patched = router->TryPatch (s_kSlotRomByte, static_cast<Byte> (~router->GetSlotRom (s_kDiskSlot)[0]));
        Assert::IsTrue (patched, L"the slot 6 ROM must take a patch");

        Assert::AreNotEqual<uint64_t> (second, machine.GetRomIdentity(), L"and so does a patched slot ROM");
    }


    //  A machine switch builds the new machine in the same host. The Apple ///
    //  has no ROM device, so nothing but the build makes the host hash again.
    TEST_METHOD (TheRomIdentityAfterASwitchIsTheNewMachines)
    {
        TestMachine  machine ("Apple2e");
        TestMachine  fresh   ("Apple3");
        uint64_t     old     = machine.GetRomIdentity();
        HRESULT      hr      = S_OK;



        hr = SwitchTo (machine, fresh);
        AssertSucceeded (hr, L"the Apple /// builds in the //e's host");

        Assert::AreNotEqual<uint64_t> (old, fresh.GetRomIdentity(), L"the two machines have different ROMs");
        Assert::AreEqual<uint64_t>    (fresh.GetRomIdentity(), machine.GetRomIdentity(), L"after the switch the identity is the Apple ///'s");
        Assert::IsTrue                (fresh.HasRomIdentity (machine.GetRomIdentity()), L"a state saved after the switch loads in a new Casso");
    }


    //  After a switch the machine has the same parts as one a new Casso
    //  builds, so each loads the other's state.
    TEST_METHOD (AStateSavedAfterASwitchLoadsInAFreshMachine)        { CheckSwitches ("Apple3"); }
    TEST_METHOD (AStateSavedAfterASwitchToA2eLoadsInAFreshMachine)   { CheckSwitches ("Apple2e"); }
    TEST_METHOD (AStateSavedAfterASwitchToA2cLoadsInAFreshMachine)   { CheckSwitches ("Apple2c"); }
    TEST_METHOD (AStateSavedAfterASwitchToAPlusLoadsInAFreshMachine) { CheckSwitches ("Apple2Plus"); }


    //  A 13-sector disk in drive 1 swaps the boot ROM. The identity doesn't
    //  change, so a state saved with either ROM loads with the other.
    TEST_METHOD (TheRomIdentityIsTheSameWithThe13SectorBootRom)
    {
        for (const char * id : { "Apple2Plus", "Apple2eEnhanced", "Apple2c" })
        {
            TestMachine        machine (id);
            TestMachine        fresh   (id);
            std::wstring       label   = TextEncoding::NarrowToWide (id);
            std::vector<Byte>  flat    (ThirteenSectorCodec::kImageByteSize, 0x5A);
            Byte               before  = machine.GetMemoryBus().ReadByte (s_kSlotRomByte + s_kBootRomDifference);
            uint64_t           sixteen = machine.GetRomIdentity();
            HRESULT            hr      = S_OK;



            hr = machine.GetDiskStore().MountFromBytes (s_kDiskSlot, s_kDiskDrive, "", DiskFormat::D13, flat);
            AssertSucceeded (hr, L"mounting the 13-sector disk");

            Assert::AreNotEqual (before, machine.GetMemoryBus().ReadByte (s_kSlotRomByte + s_kBootRomDifference), (label + L": the 13-sector boot ROM is in").c_str());
            Assert::AreEqual    (sixteen, machine.GetRomIdentity(), label.c_str());
            Assert::IsTrue      (fresh.HasRomIdentity   (machine.GetRomIdentity()), label.c_str());
            Assert::IsTrue      (machine.HasRomIdentity (fresh.GetRomIdentity()),   label.c_str());
        }
    }


    //  An earlier build hashed the 13-sector boot ROM as it is.
    TEST_METHOD (AnIdentityWithThe13SectorBootRomHashedAsItIsMatches)
    {
        for (const char * id : { "Apple2eEnhanced", "Apple2c" })
        {
            TestMachine                   machine (id);
            TestMachine                   fresh   (id);
            std::unique_ptr<TestMachine>  other   = std::make_unique<TestMachine> ("Apple2e");
            std::vector<Byte>             flat    (ThirteenSectorCodec::kImageByteSize, 0x5A);
            MachineRomIdentity            plain;
            uint64_t                      old     = 0;
            HRESULT                       hr      = S_OK;



            hr = machine.GetDiskStore().MountFromBytes (s_kDiskSlot, s_kDiskDrive, "", DiskFormat::D13, flat);
            AssertSucceeded (hr, L"mounting the 13-sector disk");

            old = plain.Get (machine.GetOwnedDevices(), machine.GetMmu()->GetCxxxRouter(), machine.GetApple2cRomBank(), {});

            Assert::AreNotEqual (machine.GetRomIdentity(), old, TextEncoding::NarrowToWide (id).c_str());
            Assert::IsTrue      (fresh.HasRomIdentity (old), TextEncoding::NarrowToWide (id).c_str());
            Assert::IsFalse     (other->HasRomIdentity (old), L"another machine's ROMs");
        }
    }


    //  The swap replaces a boot ROM the debugger patched, so the patched
    //  ROM's identity no longer applies.
    TEST_METHOD (SwappingTheBootRomComputesTheRomIdentityAgain)
    {
        TestMachine        machine ("Apple2eEnhanced");
        CxxxRomRouter    * router  = machine.GetMmu()->GetCxxxRouter();
        std::vector<Byte>  flat    (ThirteenSectorCodec::kImageByteSize, 0x5A);
        uint64_t           clean   = machine.GetRomIdentity();
        bool               patched = false;
        HRESULT            hr      = S_OK;



        patched = router->TryPatch (s_kSlotRomByte, static_cast<Byte> (~router->GetSlotRom (s_kDiskSlot)[0]));
        Assert::IsTrue      (patched, L"the slot 6 ROM must take a patch");
        Assert::AreNotEqual (clean, machine.GetRomIdentity(), L"the patched ROM");

        hr = machine.GetDiskStore().MountFromBytes (s_kDiskSlot, s_kDiskDrive, "", DiskFormat::D13, flat);
        AssertSucceeded (hr, L"mounting the 13-sector disk");

        Assert::AreEqual (clean, machine.GetRomIdentity(), L"the 13-sector ROM in its place");
    }


    //  A slot page as MachineBuilder installs firmware in it.
    static std::vector<Byte> MakeFirmwarePage (const std::vector<Byte> & firmware)
    {
        constexpr size_t   kPageSize = 0x100;
        constexpr Byte     kFill     = 0xFF;
        std::vector<Byte>  page      = firmware;



        page.resize (kPageSize, kFill);

        return page;
    }


    //  A state saved before an update to Casso's firmware for a card loads
    //  after it: two revisions with one ID have the same identity. A page
    //  that is neither, as after a debugger patch, has another.
    TEST_METHOD (ARevisionOfCassosFirmware_HasTheSameRomIdentity)
    {
        constexpr uint32_t                         kId      = 0x12345678;
        std::vector<Byte>                          oldPage  = MakeFirmwarePage ({ 0x4C, 0x0D, 0xC1 });
        std::vector<Byte>                          newPage  = MakeFirmwarePage ({ 0x18, 0x90, 0x0A, 0x60 });
        std::vector<MachineRomIdentity::Firmware>  oldBuild = { { kId, { 0x4C, 0x0D, 0xC1 } } };
        std::vector<MachineRomIdentity::Firmware>  newBuild = { { kId, { 0x18, 0x90, 0x0A, 0x60 } } };
        uint64_t                                   before   = 0;
        uint64_t                                   after    = 0;



        before = MachineRomIdentity::HashImage (StateHash::kSeed, oldPage.data(), oldPage.size(), oldBuild);
        after  = MachineRomIdentity::HashImage (StateHash::kSeed, newPage.data(), newPage.size(), newBuild);
        Assert::AreEqual<uint64_t> (before, after, L"the page before the update and after it");

        newPage.back() = 0;
        after          = MachineRomIdentity::HashImage (StateHash::kSeed, newPage.data(), newPage.size(), newBuild);
        Assert::AreNotEqual<uint64_t> (before, after, L"a patched page");
    }


    //  A machine's page for each card is found in the list, by its ID and not
    //  its bytes, and no two IDs are the same.
    TEST_METHOD (EachOfCassosFirmwares_IsHashedAsItsId)
    {
        std::vector<MachineRomIdentity::Firmware>  firmwares = MachineRomIdentity::GetFirmwares();
        std::set<uint64_t>                         hashes;



        Assert::IsFalse (firmwares.empty());

        for (const MachineRomIdentity::Firmware & firmware : firmwares)
        {
            std::vector<Byte>  page = MakeFirmwarePage (firmware.bytes);
            uint64_t           hash = MachineRomIdentity::HashImage (StateHash::kSeed, page.data(), page.size(), firmwares);



            Assert::AreEqual<uint64_t> (StateHash::Hash (reinterpret_cast<const Byte *> (&firmware.id), sizeof (firmware.id)), hash);
            hashes.insert (hash);
        }

        Assert::AreEqual (firmwares.size(), hashes.size(), L"each has a separate ID");
    }


    //  The //c's identity is its firmware banks, not whichever one is
    //  switched in, so a state saved in either bank loads in the other. A
    //  patch to a bank changes it.
    TEST_METHOD (TheIIcRomIdentityDoesNotDependOnTheActiveBank)
    {
        TestMachine  machine ("Apple2c", TestMachine::Slots::Empty);
        uint64_t     first   = 0;
        bool         patched = false;



        first = machine.GetRomIdentity();

        machine.GetApple2cRomBank()->ToggleRomBank();
        Assert::AreEqual<uint64_t> (first, machine.GetRomIdentity(), L"the other bank switched in");

        patched = machine.GetApple2cRomBank()->TryPatch (s_kSlotRomByte, static_cast<Byte> (~machine.GetCpu()->PeekByte (s_kSlotRomByte)));
        Assert::IsTrue (patched, L"the internal $Cxxx ROM must take a patch");
        Assert::AreNotEqual<uint64_t> (first, machine.GetRomIdentity(), L"a patched bank changes it");
    }


    TEST_METHOD (AStateWithADiskDoesNotLoadWithoutIt)
    {
        TestMachine        source ("Apple2e");
        TestMachine        target ("Apple2e");
        std::vector<Byte>  saved;
        HRESULT            hr = S_OK;



        MountPatternDisk (source);

        saved = Save (source);

        hr = Load (target, saved);
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), hr, L"the mounted drive bays must match");
    }


private:

    ////////////////////////////////////////////////////////////////////////////
    //
    //  CheckRunRepeats
    //
    //  Save, run, save; load the first state, run the same distance, save.
    //  The two later states must match byte for byte: CPU, every RAM bank,
    //  every device and every disk track.
    //
    ////////////////////////////////////////////////////////////////////////////

    static void CheckRunRepeats (TestMachine & machine, const std::wstring & label)
    {
        std::vector<Byte>  start;
        std::vector<Byte>  firstRun;
        std::vector<Byte>  secondRun;
        Word               firstPc     = 0;
        uint64_t           firstCycles = 0;
        HRESULT            hr          = S_OK;



        start = Save (machine);

        machine.GetRunner().RunCycles (s_kRunFrames * s_kFrameCycles);

        firstRun    = Save (machine);
        firstPc     = machine.GetCpu()->GetPC();
        firstCycles = machine.GetCpu()->GetTotalCycles();

        Assert::IsFalse (start == firstRun, (label + L": the run must change the machine").c_str());

        hr = Load (machine, start);
        AssertSucceeded (hr, (label + L": load").c_str());

        machine.GetRunner().RunCycles (s_kRunFrames * s_kFrameCycles);

        secondRun = Save (machine);

        Assert::AreEqual<Word>     (firstPc,     machine.GetCpu()->GetPC(),          (label + L": PC").c_str());
        Assert::AreEqual<uint64_t> (firstCycles, machine.GetCpu()->GetTotalCycles(), (label + L": cycle count").c_str());
        Assert::IsTrue (firstRun == secondRun, (label + L": the replayed run must leave the same state").c_str());
    }


    //  The machine switch's teardown and build, for the machine `to` is.
    static HRESULT SwitchTo (TestMachine & machine, const TestMachine & to)
    {
        machine.RemoveDevices();
        machine.SetCurrentMachineName (to.GetCurrentMachineName());
        machine.GetConfig() = to.GetConfig();

        return machine.GetBuilder().Build (to.GetConfig());
    }


    //  Switches to `id` from each other machine, and loads the state of the
    //  result and of a fresh `id` into each other.
    static void CheckSwitches (const std::string & id)
    {
        std::vector<std::string>  sources  (std::begin (s_kMachineIds), std::end (s_kMachineIds));
        HRESULT                   hr      = S_OK;



        sources.push_back ("Apple3");

        for (const std::string & source : sources)
        {
            std::wstring  label = TextEncoding::NarrowToWide (source + " to " + id);



            if (source == id)
            {
                continue;
            }

            {
                TestMachine  machine (source);
                TestMachine  fresh   (id);



                machine.PowerCycle();

                hr = SwitchTo (machine, fresh);
                AssertSucceeded (hr, label.c_str());

                machine.PowerCycle();
                fresh.PowerCycle();

                Assert::AreEqual<uint64_t> (fresh.GetRomIdentity(), machine.GetRomIdentity(), label.c_str());

                hr = Load (fresh, Save (machine));
                AssertSucceeded (hr, (label + L": its state in a fresh machine").c_str());

                hr = Load (machine, Save (fresh));
                AssertSucceeded (hr, (label + L": a fresh machine's state").c_str());
            }
        }
    }


    static std::vector<Byte> Save (const MachineHost & machine)
    {
        StateWriter  writer;
        HRESULT      hr = S_OK;



        hr = machine.GetStateStream().SaveState (writer);
        AssertSucceeded (hr, L"SaveState");

        return writer.GetBytes();
    }


    static HRESULT Load (MachineHost & machine, const std::vector<Byte> & bytes)
    {
        StateReader  reader (bytes);



        return machine.GetStateStream().LoadState (reader);
    }


    //  A DOS-order image of a byte pattern in slot 6, drive 1, wired to the
    //  controller the way the drive widget wires it.
    static void MountPatternDisk (TestMachine & machine)
    {
        std::vector<Byte>  raw (NibbleFormat::kImageByteSize, 0);
        HRESULT            hr = S_OK;
        size_t             i  = 0;



        // Power on first, as Casso does, then mount.
        machine.PowerCycle();

        for (i = 0; i < raw.size(); i++)
        {
            raw[i] = static_cast<Byte> (i * s_kPatternStep);
        }

        hr = machine.GetDiskStore().MountFromBytes (s_kDiskSlot, s_kDiskDrive, "pattern.dsk", DiskFormat::Dsk, raw);
        AssertSucceeded (hr, L"MountFromBytes");

        machine.GetRefs().diskController->SetExternalDisk (s_kDiskDrive, machine.GetDiskStore().GetImage (s_kDiskSlot, s_kDiskDrive));
    }


    static std::wstring ToWide (const char * text)
    {
        std::string  narrow (text);



        return TextEncoding::NarrowToWide (narrow);
    }
};
