#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "FixtureProvider.h"
#include "GuestRun.h"
#include "GuestSession.h"
#include "ProDosVolumeFixtures.h"
#include "TestMachine.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/Disk/FilePath.h"
#include "Machines/Apple2/Common/CassoNscInstaller.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple2/Common/ProDosSkeleton.h"
#include "Machines/Apple2/Common/ProDosVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ProDosMliGuest
//
//  ProDOS 1.1.1, from the committed /APPLESOFT disk, booted from a small volume
//  built in memory. Its system files put a number in memory and jump to
//  themselves, so a boot ends as soon as ProDOS starts one, and a test then
//  calls the MLI as a program does. BASIC.SYSTEM and typed commands aren't
//  used.
//
////////////////////////////////////////////////////////////////////////////////

class ProDosMliGuest
{
public:
    static constexpr const char *  kDiskPath = "C:\\disks\\prodos.po";
    static constexpr uint64_t      kBootCap  = 30'000'000ULL;
    static constexpr uint64_t      kCallCap  = 5'000'000ULL;

    static constexpr int  kCardSlot = 7;
    static constexpr int  kScsiId   = 6;

    //  The MLI's calls, and the addresses in its global page.
    static constexpr Byte  kGetTime     = 0x82;
    static constexpr Byte  kCreate      = 0xC0;
    static constexpr Byte  kGetFileInfo = 0xC4;
    static constexpr Byte  kOnLine      = 0xC5;
    static constexpr Byte  kOpen        = 0xC8;
    static constexpr Byte  kRead        = 0xCA;
    static constexpr Byte  kWrite       = 0xCB;
    static constexpr Byte  kClose       = 0xCC;
    static constexpr Word  kDevCount    = 0xBF31;
    static constexpr Word  kDevList     = 0xBF32;
    static constexpr Word  kDateTime    = 0xBF90;
    static constexpr Word  kMachId      = 0xBF98;

    //  A call's parameter list, and memory no system file here uses.
    static constexpr Word  kParameters = 0x0390;
    static constexpr Word  kPath       = 0x1C00;
    static constexpr Word  kBuffer     = 0x1D00;
    static constexpr Word  kFileBuffer = 0x1800;

    //  A system file of MakeVolume's, and where it stops.
    static constexpr Word  kNumberAddress = 0x1FFF;
    static constexpr Word  kLoopAddress   = 0x2005;

    struct SystemFile
    {
        std::string  name;
        Byte         number = 1;
    };


    static std::vector<Byte>  MakeSystemFile (Byte number)
    {
        return { 0xA9, number,                  //  $2000  LDA #number
                 0x8D, 0xFF, 0x1F,              //  $2002  STA $1FFF
                 0x4C, 0x05, 0x20 };            //  $2005  JMP $2005
    }


    //  A 140K volume in DOS sector order: the fixture's boot blocks and PRODOS,
    //  then each system file in turn. With `hasKernel` false PRODOS isn't on
    //  it, for a test that calls StartKernel.
    static std::vector<Byte>  MakeVolume (const std::vector<SystemFile> & files = { { "FIRST.SYSTEM", 1 } }, bool hasKernel = true)
    {
        std::vector<Byte>  source = LoadSourceDisk();
        std::vector<Byte>  volume = ProDosVolumeFixtures::MakeVolume ("GUEST");



        for (int block = 0; block < kBootBlocks; block++)
        {
            for (size_t i = 0; i < BlockDeviceMedia::kBlockBytes; i++)
            {
                size_t  at = ProDosSkeleton::GetBlockByteOffset (block, i);

                volume[at] = source[at];
            }
        }

        if (hasKernel)
        {
            WriteFile (volume, "PRODOS", ReadKernel (source));
        }

        for (const SystemFile & file : files)
        {
            WriteFile (volume, file.name, MakeSystemFile (file.number));
        }

        return volume;
    }


    //  The volume as a hard disk image: ProDOS block order, and longer than
    //  any floppy.
    static std::vector<Byte>  ToHardDisk (const std::vector<Byte> & volume)
    {
        constexpr size_t   kBlocks = 2048;
        std::vector<Byte>  image;



        CassoNscInstaller::ToProDosOrder (volume, image);
        image.resize (kBlocks * BlockDeviceMedia::kBlockBytes, 0);

        return image;
    }


    //  A machine with the volume on a hard disk in slot 7, which boots from it
    //  on every model with slots. Casso's firmware reads a block in one step,
    //  so ProDOS loads quickly.
    static std::unique_ptr<TestMachine>  MakeHardDiskMachine (FakeDiskFileIo                                & io,
                                                              const char                                    * modelId,
                                                              const std::vector<Byte>                       & volume,
                                                              const std::function<void (MachineConfig &)>   & configure = {})
    {
        TestMachine::BlockCard  card;
        std::vector<Byte>       image = ToHardDisk (volume);



        io.files[kDiskPath]  = image;
        io.stamps[kDiskPath] = FileStamp { image.size(), 1 };

        card.slot          = kCardSlot;
        card.device        = kpszAppleScsiCardDevice;
        card.cassoFirmware = true;
        card.ports.resize (AppleScsiCard::kTargets);
        card.ports[kScsiId].device = kpszHd20scDevice;
        card.ports[kScsiId].image  = kDiskPath;

        return std::make_unique<TestMachine> (modelId, TestMachine::Slots::Empty, std::vector<TestMachine::BlockCard> { card }, io,
                                              [&configure] (MachineConfig & config, MachineBuildServices &)
        {
            config.bootSlot = kCardSlot;

            if (configure)
            {
                configure (config);
            }
        });
    }


    //  Powers on, and returns the number of the system file ProDOS started.
    static Byte  Boot (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);

        return RunUntilStarted (machine);
    }


    //  Runs a //c or //c Plus with no disk from power-on to its ROM's BASIC
    //  prompt, by Ctrl-Reset once the ROM looks for a disk.
    static void  RunUntilRomBasic (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, "Apple", kBootCap, L"the ROM's banner");
        machine.SoftReset();
        GuestRun::RunUntil (machine, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, kBootCap, L"BASIC's prompt");
    }


    //  Puts a volume in the memory expansion's RAM disk, through the card's
    //  address and data registers. The ROM's block driver makes an empty volume
    //  the first time it is called, so the status call comes first.
    static void  WriteRamDisk (TestMachine & machine, int slot, const std::vector<Byte> & volume)
    {
        constexpr Word     kDriverParameters = 0x0042;
        constexpr Word     kDriverReturn     = kProgram + 3;
        Word               registers         = static_cast<Word> (MemoryExpansionCard::kSlotIoBase + slot * MemoryExpansionCard::kSlotIoStride);
        Byte               page              = static_cast<Byte> (0xC0 | slot);
        Byte               entry             = machine.GetMemoryBus().ReadByte (static_cast<Word> ((page << 8) | 0xFF));
        std::vector<Byte>  blocks;



        Poke (machine, kDriverParameters, { 0, static_cast<Byte> (slot << 4), LowByte (kBuffer), HighByte (kBuffer), 0, 0 });
        Poke (machine, kProgram, { 0x20, entry, page,                                               //  $300  JSR driver
                                   0x4C, LowByte (kDriverReturn), HighByte (kDriverReturn) });      //  $303  JMP $0303
        machine.GetCpu()->SetPC (kProgram);
        GuestRun::RunUntilPc (machine, kDriverReturn, kCallCap, L"the RAM disk's driver returns");

        CassoNscInstaller::ToProDosOrder (volume, blocks);
        Poke (machine, registers, { 0, 0, 0 });

        for (Byte value : blocks)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (registers + MemoryExpansionCard::kData), value);
        }
    }


    //  Puts PRODOS where the boot block loads it and starts it, as if it was
    //  read from the slot's drive 1.
    static void  StartKernel (TestMachine & machine, int slot)
    {
        constexpr Word  kUnitAddress = 0x0043;
        constexpr Word  kKernel      = 0x2000;



        Poke (machine, kKernel,      ReadKernel (LoadSourceDisk()));
        Poke (machine, kUnitAddress, { static_cast<Byte> (slot << 4) });
        machine.GetCpu()->SetPC (kKernel);
    }


    static Byte  RunUntilStarted (TestMachine & machine)
    {
        uint64_t  spent = GuestRun::RunUntil (machine, [&machine] () { return IsAtLoop (machine); }, kBootCap, L"ProDOS starts a system file");



        Microsoft::VisualStudio::CppUnitTestFramework::Logger::WriteMessage (std::format ("{} cycles\n", spent).c_str());

        return machine.GetMemoryBus().ReadByte (kNumberAddress);
    }


    static void  Poke (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (size_t i = 0; i < bytes.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (address + i), bytes[i]);
        }
    }


    static void  PokePath (TestMachine & machine, const std::string & path)
    {
        std::vector<Byte>  bytes = { static_cast<Byte> (path.size()) };



        bytes.insert (bytes.end(), path.begin(), path.end());
        Poke (machine, kPath, bytes);
    }


    //  Calls the MLI with a parameter list, and returns its error code, which
    //  is 0 for a call that worked. The list has the call's results after it.
    static Byte  Call (TestMachine & machine, Byte command, const std::vector<Byte> & parameters)
    {
        constexpr Word     kError     = 0x0380;
        constexpr Word     kReturned  = 0x0381;
        constexpr Byte     kDone      = 0xA5;
        constexpr uint64_t kSlice     = 500ULL;
        std::vector<Byte>  code       = { 0x20, 0x00, 0xBF,             //  $300  JSR $BF00
                                          command,
                                          kParameters & 0xFF,
                                          kParameters >> 8,
                                          0xB0, 0x02,                   //  $306  BCS $30A
                                          0xA9, 0x00,                   //  $308  LDA #0
                                          0x8D, 0x80, 0x03,             //  $30A  STA $0380
                                          0xA9, kDone,                  //  $30D  LDA #$A5
                                          0x8D, 0x81, 0x03,             //  $30F  STA $0381
                                          0x4C, LowByte (kCallLoop), HighByte (kCallLoop) };    //  $312  JMP $0312



        Poke (machine, kParameters, parameters);
        Poke (machine, kError,      { 0xFF, 0 });
        Poke (machine, kProgram,    code);

        machine.GetCpu()->SetPC (kProgram);

        GuestRun::RunUntil (machine, [&machine] () { return machine.GetMemoryBus().ReadByte (kReturned) == kDone; }, kCallCap,
                            std::format (L"MLI call ${:02X} returns", command), kSlice);

        return machine.GetMemoryBus().ReadByte (kError);
    }


    //  Ctrl-Reset, with the reset vector set to the jump the last call ended
    //  at, so a program doesn't have to start again.
    static void  Reset (TestMachine & machine)
    {
        constexpr Word  kResetVector = 0x03F2;
        constexpr Byte  kPowerUpMask = 0xA5;



        Poke (machine, kResetVector, { LowByte (kCallLoop), HighByte (kCallLoop), static_cast<Byte> (HighByte (kCallLoop) ^ kPowerUpMask) });
        machine.SoftReset();
        GuestRun::RunUntilPc (machine, kCallLoop, kCallCap, L"the ROM's reset routine ends at the vector");
    }


    //  Whether ProDOS's device list has the slot's drive 1.
    static bool  IsDeviceListed (TestMachine & machine, int slot)
    {
        constexpr Byte     kUnitMask = 0xF0;
        size_t             count     = static_cast<size_t> (machine.GetMemoryBus().ReadByte (kDevCount)) + 1;
        std::vector<Byte>  list      = GuestSession::GuestBytesAt (machine, kDevList, count);



        return std::ranges::any_of (list, [slot] (Byte unit) { return (unit & kUnitMask) == slot << 4; });
    }


    static Byte  LowByte  (Word value) { return static_cast<Byte> (value); }
    static Byte  HighByte (Word value) { return static_cast<Byte> (value >> 8); }


private:
    static constexpr Word  kProgram    = 0x0300;
    static constexpr Word  kCallLoop   = 0x0312;
    static constexpr int   kBootBlocks = 2;


    static std::vector<Byte>  LoadSourceDisk()
    {
        FixtureProvider    fixtures;
        std::vector<Byte>  source;



        AssertSucceeded (fixtures.OpenFixture ("Disks/Merlin-proProdos2.33-b.dsk", source));

        return source;
    }


    static std::vector<Byte>  ReadKernel (const std::vector<Byte> & source)
    {
        FilePayload  payload;



        AssertSucceeded (ProDosVolume (source).Read (FilePath::Parse ("PRODOS"), payload));

        return payload.bytes;
    }


    static void  WriteFile (std::vector<Byte> & ioVolume, const std::string & name, const std::vector<Byte> & bytes)
    {
        constexpr Word     kSystemLoadAddress = 0x2000;
        FilePayload        payload;
        std::vector<Byte>  written;



        payload.bytes      = bytes;
        payload.type       = ProDosVolume::kTypeSystem;
        payload.auxType    = kSystemLoadAddress;
        payload.hasAuxType = true;

        AssertSucceeded (ProDosVolume (ioVolume).Write (FilePath::Parse (name), payload, written));
        ioVolume = std::move (written);
    }


    //  PRODOS loads at $2000 as well, so the jump is checked and not only the
    //  address.
    static bool  IsAtLoop (TestMachine & machine)
    {
        return machine.GetCpu()->GetPC() == kLoopAddress
               && machine.GetMemoryBus().ReadByte (kLoopAddress)     == 0x4C
               && machine.GetMemoryBus().ReadByte (kLoopAddress + 1) == LowByte (kLoopAddress)
               && machine.GetMemoryBus().ReadByte (kLoopAddress + 2) == HighByte (kLoopAddress);
    }
};



