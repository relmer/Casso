#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "../EmuTests/BootMarker.h"
#include "../EmuTests/FakeDiskFileIo.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/KeystrokeInjector.h"
#include "../EmuTests/TestMachine.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ProFileCard.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Machines/Apple2/Common/NibbleFormat.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CardBootRig
//
//  A machine with one hard disk card and an image in memory, booted into a
//  small program in block 0 and not into an operating system.
//
////////////////////////////////////////////////////////////////////////////////

class CardBootRig
{
public:
    static constexpr const char *  kDiskPath    = "C:\\disks\\hd.po";
    static constexpr size_t        kBlockBytes  = BlockDeviceMedia::kBlockBytes;
    static constexpr size_t        kDiskBlocks  = 64;
    static constexpr int           kScsiSlot    = 7;
    static constexpr int           kProFileSlot = 5;
    static constexpr int           kScsiId      = 6;
    static constexpr uint64_t      kBootCap     = 10'000'000ULL;

    //  The block MakeSelfCopyingDisk's program writes.
    static constexpr size_t  kCopyBlock = 5;


    static void  AddDisk (FakeDiskFileIo & io, const std::vector<Byte> & image, const char * path = kDiskPath)
    {
        io.files[path]  = image;
        io.stamps[path] = FileStamp { image.size(), 1 };
    }


    static std::vector<Byte>  MakeMarkerDisk()
    {
        return BootMarker::MakeDisk (kDiskBlocks * kBlockBytes);
    }


    //  A SCSI card with one hard disk; an empty path is a card with no disk.
    static TestMachine::BlockCard  MakeScsiCard (const char * path = kDiskPath, bool isCassoFirmware = false)
    {
        TestMachine::BlockCard  card;



        card.slot          = kScsiSlot;
        card.device        = kpszAppleScsiCardDevice;
        card.cassoFirmware = isCassoFirmware;
        card.ports.resize (AppleScsiCard::kTargets);
        card.ports[kScsiId].device = kpszHd20scDevice;
        card.ports[kScsiId].image  = path;

        return card;
    }


    //  A 140K image put in the SCSI card's drive. The machine's builder doesn't
    //  mount a floppy-size image on a hard disk, but real cards mount one, so
    //  the image goes in the drive directly.
    static void  AttachToScsiDrive (TestMachine & machine, FakeDiskFileIo & io, const char * path = kDiskPath)
    {
        std::wstring  error;



        AssertSucceeded (machine.GetRefs().scsiCards[0]->GetTarget (kScsiId).GetMedia().Attach (io, path, BlockDeviceCatalog::kProDosMaxBlocks, {}, error), error.c_str());
    }


    static TestMachine::BlockCard  MakeProFileCard (const char * device, bool isRealTiming = false)
    {
        TestMachine::BlockCard  card;



        card.slot   = kProFileSlot;
        card.device = kpszProFileCardDevice;
        card.ports.resize (1);
        card.ports[0].device     = device;
        card.ports[0].image      = kDiskPath;
        card.ports[0].realTiming = isRealTiming;

        return card;
    }


    static void  PowerOn (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
    }


    //  Runs until the ROM's boot scan has found nothing it can boot and BASIC
    //  has its prompt.
    static void  RunUntilBasic (TestMachine & machine, const std::wstring & what)
    {
        GuestRun::RunUntil (machine, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, kBootCap, what, GuestRun::kTextSliceCycles);
    }


    //  Types PR#n and a Return, without a wait for the screen to settle.
    static void  TypeBootCommand (TestMachine & machine, int slot)
    {
        std::string  line = std::format ("PR#{}\r", slot);



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (line.size(), KeystrokeInjector::InjectString (machine, line), L"BASIC reads each key");
    }


    //  Powers on a model whose ROM boots only a slot with the Disk II's
    //  signature, so it stops at BASIC, and boots the card from there.
    static void  AssertBootsFromBasic (const char * modelId, const TestMachine::BlockCard & card)
    {
        FakeDiskFileIo  io;



        AddDisk (io, MakeMarkerDisk());

        {
            TestMachine  machine (modelId, TestMachine::Slots::Empty, { card }, io);

            PowerOn         (machine);
            RunUntilBasic   (machine, L"the scan passes over the card, to BASIC");
            TypeBootCommand (machine, card.slot);
            BootMarker::RunUntilBooted (machine, kBootCap, L"PR# boots the card's disk");
        }
    }


    //  A disk whose block 0 calls the slot's ProDOS block driver to write
    //  itself, at $0800, to kCopyBlock, and then does what BootMarker's
    //  program does. The driver's entry is $Cn00 plus the byte at $CnFF, and X
    //  is the slot times 16 when the program starts.
    static std::vector<Byte>  MakeSelfCopyingDisk()
    {
        constexpr Byte  kProgram[] =
        {
            0x01,                           //  one sector to load
            0x86, 0x43,                     //  $801  STX $43        unit
            0x8A,                           //  $803  TXA
            0x4A, 0x4A, 0x4A, 0x4A,         //  $804  LSR A, four times
            0x09, 0xC0,                     //  $808  ORA #$C0
            0x85, 0xFB,                     //  $80A  STA $FB
            0xA9, 0x00,                     //  $80C  LDA #0
            0x85, 0xFA,                     //  $80E  STA $FA
            0x85, 0x44,                     //  $810  STA $44        buffer, low
            0x85, 0x47,                     //  $812  STA $47        block, high
            0xA0, 0xFF,                     //  $814  LDY #$FF
            0xB1, 0xFA,                     //  $816  LDA ($FA),Y
            0x85, 0xFA,                     //  $818  STA $FA
            0xA9, 0x02,                     //  $81A  LDA #2
            0x85, 0x42,                     //  $81C  STA $42        write
            0xA9, 0x08,                     //  $81E  LDA #8
            0x85, 0x45,                     //  $820  STA $45        buffer, high
            0xA9, kCopyBlock,               //  $822  LDA #block
            0x85, 0x46,                     //  $824  STA $46        block, low
            0x20, 0x34, 0x08,               //  $826  JSR $0834
            0xB0, 0xFE,                     //  $829  BCS *          the driver's error
            0xA9, BootMarker::kMarker,      //  $82B  LDA #marker
            0x8D, 0x00, 0x09,               //  $82D  STA $0900
            0x4C, 0x30, 0x08,               //  $830  JMP $0830
            0x00,
            0x6C, 0xFA, 0x00,               //  $834  JMP ($00FA)
        };

        std::vector<Byte>  image (kDiskBlocks * kBlockBytes, 0);



        std::copy (std::begin (kProgram), std::end (kProgram), image.begin());

        return image;
    }


    static constexpr Word  kSelfCopyLoop = 0x0830;
};



