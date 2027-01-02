#include "Pch.h"
#include "FakeDiskFileIo.h"
#include "FixtureProvider.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "TestMachine.h"
#include "Devices/Disk/DiskImageStore.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Core/JsonParser.h"
#include "Core/JsonWriter.h"
#include "Core/MachineCards.h"
#include "Core/TextEncoding.h"
#include "Shell/MachineStateFile.h"
#include "Shell/MachineStateStream.h"
#include "Shell/MachineStorage.h"
#include "Devices/Disk/ISavedImageDrive.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "HResultAssert.h"
#include "Devices/Disk/Store/DiskFileCommit.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineStateCompatibilityTests
//
//  A machine state saved by a release of Casso loads in every later build:
//  each state under UnitTest/Fixtures/States/ is loaded into a machine of
//  its kind, built with the cards the state was saved with, and run for a
//  second. A change to a part's saved state that
//  stops an older form from loading fails here rather than for the users
//  whose automatic states were saved by that release.
//
//  The fixtures are saved with the fixture ROMs, which are the ROMs every
//  test machine uses, so a state's ROM identity matches the machine it loads
//  into. A release saves its set by running WriteStateFixturesForARelease
//  with CASSO_WRITE_STATE_FIXTURES set to the folder to write.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineStateCompatibilityTests)
{
public:

    static constexpr const char *     kStatesFolder     = "States";
    static constexpr const char *     kDiskFixture      = "synthetic.dsk";
    static constexpr const wchar_t *  kWriteVariable    = L"CASSO_WRITE_STATE_FIXTURES";
    static constexpr uint64_t         kOneSecondCycles  = 1020484;
    static constexpr uint64_t         kBootCycles       = 3000000;
    static constexpr int              kDiskSlot         = 6;
    static constexpr int              kDiskDrive        = 0;
    static constexpr int              kMockingboardSlot = 4;
    static constexpr int              kUniDiskSlot      = 5;
    static constexpr int              kSoftCardSlot     = 5;
    static constexpr int              kScsiSlot         = 7;
    static constexpr int              kRamWorksKB       = 1024;
    static constexpr size_t           kBlockBytes       = 512;
    static constexpr size_t           kHardDiskBlocks   = 4096;
    static constexpr size_t           kFloppyBlocks     = 1600;

    TEST_METHOD (EveryReleasedStateLoadsAndRuns)
    {
        FixtureProvider        fixtures;
        std::filesystem::path  root   = std::filesystem::path (fixtures.GetRoot()) / kStatesFolder;
        std::error_code        ec;
        size_t                 loaded = 0;



        for (const std::filesystem::directory_entry & entry : std::filesystem::recursive_directory_iterator (root, ec))
        {
            if (entry.path().extension() != std::wstring (L".") + MachineStateFile::kExtension)
            {
                continue;
            }

            LoadAndRun (entry.path());
            loaded++;
        }

        Assert::IsTrue (loaded > 0, L"UnitTest/Fixtures/States/ holds at least one saved state");
    }


    //  The release step's tool: with CASSO_WRITE_STATE_FIXTURES set to a
    //  folder, saves one state per machine kind there, each machine booted
    //  from a synthetic disk where it has a disk drive, and one of a //e
    //  without its stock Mockingboard, one of an enhanced //e with a RamWorks
    //  and a SoftCard, and one of an enhanced //e with a small hard disk and a
    //  3.5-inch disk. The //c Plus gets a Disk IIc on its disk port for the
    //  disk. Without the variable it writes nothing.
    TEST_METHOD (WriteStateFixturesForARelease)
    {
        constexpr DWORD   kPathChars         = 1024;
        wchar_t           folder[kPathChars] = {};
        DWORD             length             = GetEnvironmentVariableW (kWriteVariable, folder, kPathChars);
        std::error_code   ec;



        if (length == 0 || length >= kPathChars)
        {
            return;
        }

        std::filesystem::create_directories (folder, ec);

        for (const char * machineId : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced", "Apple2c", "Apple3", "Apple3Plus" })
        {
            WriteFixture (machineId, machineId, std::filesystem::path (folder), [] (MachineConfig &) {});
        }

        WriteFixture ("Apple2cPlus", "Apple2cPlus", std::filesystem::path (folder), [] (MachineConfig & config)
        {
            PortConfig  drive;



            drive.device = kpszDiskIicDevice;

            for (PortConfig & port : config.ports)
            {
                if (port.name == "disk")
                {
                    port.chain.push_back (drive);
                }
            }
        });

        WriteFixture ("Apple2e", "Apple2eWithoutMockingboard", std::filesystem::path (folder), [] (MachineConfig & config)
        {
            std::erase_if (config.slots, [] (const SlotConfig & slot) { return slot.slot == kMockingboardSlot; });
        });

        WriteFixture ("Apple2eEnhanced", "Apple2eEnhancedWithRamWorksAndSoftCard", std::filesystem::path (folder), [] (MachineConfig & config)
        {
            SlotConfig  softCard;



            softCard.slot   = kSoftCardSlot;
            softCard.device = kpszSoftCardDevice;

            config.slots.push_back (softCard);
            config.auxCard     = kpszRamWorksDevice;
            config.auxMemoryKB = kRamWorksKB;
        });

        WriteHardDiskFixture (std::filesystem::path (folder));
    }


private:

    static void LoadAndRun (const std::filesystem::path & path)
    {
        std::vector<Byte>             bytes;
        MachineStateContents          contents;
        MachineStateError             error;
        std::string                   machineId;
        std::string                   cards;
        std::unique_ptr<TestMachine>  machine;
        uint64_t                      before    = 0;
        size_t                        images    = 0;
        HRESULT                       hr        = S_OK;



        bytes = ReadFile (path);

        hr = MachineStateFile::Parse (bytes, contents, error);
        AssertSucceeded (hr, std::format (L"{} parses", path.filename().wstring()).c_str());

        for (wchar_t ch : contents.machineName)
        {
            machineId.push_back (static_cast<char> (ch));
        }

        hr = MachineStateStream::ReadSavedCards (contents.machineState, cards);
        AssertSucceeded (hr, std::format (L"{} has its cards", path.filename().wstring()).c_str());

        machine = std::make_unique<TestMachine> (machineId, [&] (MachineConfig & config)
        {
            config = MachineConfig();
            TestMachine::LoadConfigJson (machineId, Splice (TestMachine::GetShippedJson (machineId), cards), config);
        });

        Assert::AreEqual (cards, MachineCards::Write (machine->GetConfig()),
                          std::format (L"{} builds the cards it was saved with", path.filename().wstring()).c_str());

        hr = MachineStateFile::Apply (*machine, contents, error);
        AssertSucceeded (hr, std::format (L"{} loads into a {}: {} {}", path.filename().wstring(), contents.machineName,
                                          TextEncoding::NarrowToWide (error.label), TextEncoding::NarrowToWide (error.detail)).c_str());

        machine->GetStorage().VisitImageDrives ([&images] (ISavedImageDrive & drive, bool, int, int) { images += drive.HasImage() ? 1 : 0; });
        Assert::AreEqual (contents.images.size(), images, std::format (L"{} has its hard disks and 3.5-inch disks", path.filename().wstring()).c_str());

        before = machine->GetCpu()->GetTotalCycles();
        machine->GetRunner().RunCycles (kOneSecondCycles);

        Assert::IsTrue (machine->GetCpu()->GetTotalCycles() >= before + kOneSecondCycles,
                        std::format (L"{} runs a second after it loads", path.filename().wstring()).c_str());
    }


    //  configure changes the stock machine's cards before the machine is built.
    static void WriteFixture (
        const char                                  * machineId,
        const char                                  * fileName,
        const std::filesystem::path                 & folder,
        const std::function<void (MachineConfig &)> & configure)
    {
        TestMachine            machine (machineId, configure);
        std::vector<Byte>      disk;
        std::filesystem::path  path     = folder / (std::string (fileName) + ".cassostate");
        bool                   isApple3 = machine.GetApple3() != nullptr;
        HRESULT                hr       = S_OK;



        disk = MakeSyntheticDisk (isApple3);

        machine.PowerCycle();

        // A machine with a Disk II controller boots the disk, so its state has
        // a disk in it; one without saves a state with none. The disk is made
        // here rather than taken from a real one, so the fixtures contain no
        // third-party software.
        if (isApple3 || machine.GetRefs().diskController != nullptr)
        {
            hr = machine.GetDiskStore().MountFromBytes (kDiskSlot, kDiskDrive, kDiskFixture, DiskFormat::Dsk, disk);
            AssertSucceeded (hr, std::format (L"the disk mounts in the {}", std::wstring (machineId, machineId + strlen (machineId))).c_str());

            machine.GetStorage().ConnectDiskToController (kDiskSlot, kDiskDrive);
        }

        machine.GetRunner().RunCycles (kBootCycles);
        Save (machine, path);
    }


    //  The machine boots the hard disk, whose first block jumps to itself.
    static void WriteHardDiskFixture (const std::filesystem::path & folder)
    {
        constexpr const char  * kMachineId    = "Apple2eEnhanced";
        constexpr const char  * kHardDiskPath = "synthetic.hdv";
        constexpr const char  * kFloppyPath   = "synthetic.po";
        FakeDiskFileIo          io;
        std::wstring            error;
        HRESULT                 hr            = S_OK;



        io.files[kHardDiskPath]  = MakePatternBlocks (kHardDiskBlocks);
        io.stamps[kHardDiskPath] = FileStamp { io.files[kHardDiskPath].size(), 1 };
        io.files[kFloppyPath]    = MakePatternBlocks (kFloppyBlocks);
        io.stamps[kFloppyPath]   = FileStamp { io.files[kFloppyPath].size(), 1 };

        TestMachine  machine (kMachineId, [&] (MachineConfig & config)
        {
            config.slots = { MakeCard (kMachineId, kUniDiskSlot, kpszLironCardDevice,     kpszUniDisk35Device),
                             MakeCard (kMachineId, kScsiSlot,    kpszAppleScsiCardDevice, kpszHd20scDevice) };
        });

        machine.GetStorage().SetBlockMediaFileIo (&io);

        hr = machine.GetStorage().AttachHardDisk (kScsiSlot, 0, kHardDiskPath, error);
        AssertSucceeded (hr, L"the hard disk is attached");

        hr = machine.GetStorage().FindFloppy35 (kUniDiskSlot, 0)->Insert (io, kFloppyPath, {}, error);
        AssertSucceeded (hr, L"the 3.5-inch disk is inserted");

        machine.PowerCycle();
        machine.GetRunner().RunCycles (kBootCycles);
        Save (machine, folder / "Apple2eEnhancedWithHardDisk.cassostate");
    }


    static SlotConfig MakeCard (const char * machineId, int slot, const char * device, const char * drive)
    {
        const BlockCardSpec  * spec = BlockDeviceCatalog::FindCard (device);
        SlotConfig             card;
        PortConfig             port;



        Assert::IsNotNull (spec);

        port.device   = drive;
        card.slot     = slot;
        card.device   = device;
        card.ports    = { port };
        card.firmware = spec->defaultFirmware;

        TestMachine::ResolveCard (machineId, card);

        return card;
    }


    static void Save (TestMachine & machine, const std::filesystem::path & path)
    {
        std::vector<Byte>  bytes;
        MachineStateError  error;
        HRESULT            hr    = S_OK;



        hr = MachineStateFile::Build (machine, bytes, error);
        AssertSucceeded (hr, L"Build");

        hr = DiskFileCommit::WriteFileAtomically (path.string(), bytes);
        AssertSucceeded (hr, L"write the fixture");
    }


    //  A block-order image: the boot block is a jump to itself at $0801, and
    //  each other block is filled with its number.
    static std::vector<Byte> MakePatternBlocks (size_t blocks)
    {
        constexpr Byte     kBoot[] = { 0x01, 0x4C, 0x01, 0x08 };
        std::vector<Byte>  image (blocks * kBlockBytes, 0);



        for (size_t i = kBlockBytes; i < image.size(); i++)
        {
            image[i] = static_cast<Byte> (i / kBlockBytes);
        }

        memcpy (image.data(), kBoot, sizeof (kBoot));

        return image;
    }


    //  A 140 KB DOS-order image original to this test: the boot sector jumps
    //  to itself at $0801, or at $A000 on an Apple ///, so a machine that boots
    //  it runs in legal code, and every other byte follows a fixed pattern so
    //  the saved disk has content.
    static std::vector<Byte> MakeSyntheticDisk (bool isApple3)
    {
        constexpr Byte     kJmp        = 0x4C;
        constexpr Word     kBootEntry  = 0x0801;
        constexpr Word     kApple3Boot = 0xA000;
        constexpr size_t   kSectorSize = 256;
        constexpr size_t   kPatternMod = 251;
        std::vector<Byte>  disk (NibbleFormat::kImageByteSize, 0);
        size_t             i           = 0;



        for (i = kSectorSize; i < disk.size(); i++)
        {
            disk[i] = static_cast<Byte> (i % kPatternMod);
        }

        if (isApple3)
        {
            disk[0] = kJmp;
            disk[1] = static_cast<Byte> (kApple3Boot);
            disk[2] = static_cast<Byte> (kApple3Boot >> CHAR_BIT);
        }
        else
        {
            disk[1] = kJmp;
            disk[2] = static_cast<Byte> (kBootEntry);
            disk[3] = static_cast<Byte> (kBootEntry >> CHAR_BIT);
        }

        return disk;
    }


    static std::string Splice (const std::string & json, const std::string & cards)
    {
        JsonValue       root;
        JsonParseError  error;
        HRESULT         hr   = S_OK;



        hr = JsonParser::Parse (json, root, error);
        AssertSucceeded (hr, L"Parse");

        hr = MachineCards::Splice (cards, root);
        AssertSucceeded (hr, L"Splice");

        return JsonWriter::Write (root);
    }


    static std::vector<Byte> ReadFile (const std::filesystem::path & path)
    {
        std::ifstream      in (path, std::ios::binary);
        std::vector<Byte>  bytes ((std::istreambuf_iterator<char> (in)), std::istreambuf_iterator<char>());



        Assert::IsTrue (in.good() || in.eof(), std::format (L"{} reads", path.filename().wstring()).c_str());

        return bytes;
    }
};





