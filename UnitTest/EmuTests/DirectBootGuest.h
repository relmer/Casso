#pragma once

#include "Pch.h"

#include "../EhmTestHelper.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Devices/Disk/DiskImage.h"
#include "Machines/Apple2/Common/Denibblizer.h"
#include "Machines/Apple2/Common/DirectBootBuilder.h"
#include "Machines/Apple2/Common/Dos33Skeleton.h"
#include "Machines/Apple2/Common/NibbleFormat.h"
#include "Machines/Apple2/Common/Nibblizer.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/SectorInterleave.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DirectBootGuest
//
//  A direct-boot disk with a small program on it, and a machine that boots it.
//
//  The program doesn't use the monitor. A direct boot starts in the disk
//  controller's ROM and the monitor's cold start doesn't run, so zero page has
//  whatever was there at power-on. It sets the video soft switches, clears the
//  text page and stores its banner in screen memory. Then it stores two
//  signature bytes and jumps to itself.
//
////////////////////////////////////////////////////////////////////////////////

class DirectBootGuest
{
public:
    static constexpr const char *  kBanner = "CASSO DIRECT";

    //  Above the loader and the boot ROM's workspace, and clear of DOS 3.3.
    static constexpr Word  kLoadAddress = 0x6000;

    //  A jump to itself ahead of the program, for a check of the entry address.
    static constexpr Word  kTrapBytes = 3;

    //  Where the disk controller's ROM jumps after it reads track 0's first
    //  sector.
    static constexpr Word  kBootRomExit = 0x0801;

    //  The most cycles a boot may take. A cold DOS 3.3 boot takes under a
    //  third of it to run a binary.
    static constexpr uint64_t  kMeasureCap = 20'000'000ULL;


    struct BootOutcome
    {
        //  Cycles from power-on to the program, and the part of that before
        //  the disk's first byte ran.
        uint64_t                  cycles    = 0;
        uint64_t                  handoff   = 0;
        bool                      reached   = false;
        bool                      signature = false;
        std::vector<std::string>  rows;
        std::vector<Byte>         loaded;
    };


    static std::vector<Byte>  MakeProgram (Word programAddress)
    {
        std::vector<Byte>  code;
        Word               textAt = (Word) (programAddress + kTextOffset);
        Word               hangAt = GetHangAddress (programAddress);
        std::string        banner = kBanner;



        Absolute  (code, 0x8D, k80StoreOff);                       // STA 80STOREOFF
        Absolute  (code, 0x8D, k80ColumnOff);                      // STA 80COLOFF
        Absolute  (code, 0x8D, kAltCharsOff);                      // STA ALTCHARSETOFF
        Absolute  (code, 0xAD, kTextModeOn);                       // LDA TXTSET
        Absolute  (code, 0xAD, kTextPageOne);                      // LDA TXTPAGE1

        Immediate (code, 0xA9, kBlankCell);                        // LDA #$A0
        Immediate (code, 0xA2, 0x00);                              // LDX #$00
        Absolute  (code, 0x9D, (Word) (kTextPageBase + 0x0000));   // clear: STA $0400,X
        Absolute  (code, 0x9D, (Word) (kTextPageBase + 0x0100));   //        STA $0500,X
        Absolute  (code, 0x9D, (Word) (kTextPageBase + 0x0200));   //        STA $0600,X
        Absolute  (code, 0x9D, (Word) (kTextPageBase + 0x0300));   //        STA $0700,X
        code.push_back (0xE8);                                     //        INX
        Immediate (code, 0xD0, 0xF1);                              //        BNE clear

        Immediate (code, 0xA2, 0x00);                              // LDX #$00
        Absolute  (code, 0xBD, textAt);                            // print: LDA text,X
        Immediate (code, 0xF0, 0x06);                              //        BEQ done
        Absolute  (code, 0x9D, kBannerRow);                        //        STA row1,X
        code.push_back (0xE8);                                     //        INX
        Immediate (code, 0xD0, 0xF5);                              //        BNE print

        Immediate (code, 0xA9, kSignatureFirst);                   // done: LDA #
        Absolute  (code, 0x8D, kSignatureAddress);                 //       STA sig
        Immediate (code, 0xA9, kSignatureSecond);                  //       LDA #
        Absolute  (code, 0x8D, (Word) (kSignatureAddress + 1));    //       STA sig+1

        Assert::AreEqual (size_t (kHangOffset), code.size(), L"the jump's target is the jump");

        Absolute  (code, 0x4C, hangAt);                            // JMP self

        Assert::AreEqual (size_t (kTextOffset), code.size(), L"the text is where the code reads it");

        for (char c : banner)
        {
            code.push_back ((Byte) (c | kHighBit));
        }

        code.push_back (0);

        return code;
    }


    static Word  GetHangAddress (Word programAddress)
    {
        return (Word) (programAddress + kHangOffset);
    }


    //  The program with a trap in front of it, so a start at the load address
    //  and a start three bytes later have different results.
    static std::vector<Byte>  MakeTrappedProgram (Word loadAddress)
    {
        std::vector<Byte>  payload;
        std::vector<Byte>  program = MakeProgram ((Word) (loadAddress + kTrapBytes));



        Absolute (payload, 0x4C, loadAddress);                     // JMP loadAddress

        Assert::AreEqual (size_t (kTrapBytes), payload.size(), L"the trap's length is the entry offset");

        payload.insert (payload.end(), program.begin(), program.end());

        return payload;
    }


    //  The program and enough filler to run past the end of a track. Each
    //  filler byte is the number of its page, so a page in the wrong place is
    //  visible.
    static std::vector<Byte>  MakeProgramPaddedToPages (Word programAddress, size_t pages)
    {
        std::vector<Byte>  payload = MakeProgram (programAddress);



        Assert::IsTrue (payload.size() < kPageBytes, L"the program fits in the first page");

        for (size_t at = payload.size(); at < pages * kPageBytes; at++)
        {
            payload.push_back ((Byte) (at / kPageBytes));
        }

        return payload;
    }


    static std::vector<Byte>  BuildImage (const std::vector<Byte> & payload, Word loadAddress, Word entryAddress)
    {
        std::vector<Byte>  built;
        std::string        refusal;
        DirectBootSpec     spec;



        spec.loadAddress  = loadAddress;
        spec.entryAddress = entryAddress;

        AssertSucceeded (DirectBootBuilder::Build (payload, spec, built, refusal), L"the direct-boot image builds");
        Assert::AreEqual (std::string(), refusal);
        Assert::IsTrue (VolumeKind::Unknown == VolumeImage::DetectFilesystem (built), L"there is no filesystem on it");

        AssertFirstPageIsWhereTheLoaderReads (built, payload);

        return built;
    }


    //  Boots an image on a //e and runs it until the processor is at
    //  `hangAddress`.
    static BootOutcome  Boot (const std::vector<Byte> & image, Word hangAddress, Word loadAddress, size_t loadedBytes)
    {
        TestMachine        machine ("Apple2e");
        BootOutcome        outcome;
        std::vector<Byte>  signature;
        uint64_t           afterHandoff = 0;



        GuestSession::Mount (machine, image);
        machine.GetCpu()->EnableTrace (0);

        //  The controller's ROM recalibrates the head and reads track 0's
        //  first sector the same way for each disk. That part is measured
        //  separately so two disks can be compared without it.
        outcome.handoff = CyclesToReach (machine, kBootRomExit, kMeasureCap);

        afterHandoff    = CyclesToReach (machine, hangAddress, kMeasureCap);
        outcome.cycles  = outcome.handoff + afterHandoff;
        outcome.reached = afterHandoff < kMeasureCap;

        GuestSession::CollectRows (machine, outcome.rows);

        signature         = GuestSession::GuestBytesAt (machine, kSignatureAddress, 2);
        outcome.signature = signature[0] == kSignatureFirst && signature[1] == kSignatureSecond;

        if (loadedBytes > 0)
        {
            outcome.loaded = GuestSession::GuestBytesAt (machine, loadAddress, loadedBytes);
        }

        return outcome;
    }


private:
    using Assert = Microsoft::VisualStudio::CppUnitTestFramework::Assert;

    static constexpr size_t  kPageBytes    = 256;

    static constexpr Word    k80StoreOff   = 0xC000;
    static constexpr Word    k80ColumnOff  = 0xC00C;
    static constexpr Word    kAltCharsOff  = 0xC00E;
    static constexpr Word    kTextModeOn   = 0xC051;
    static constexpr Word    kTextPageOne  = 0xC054;

    //  The text page, and the start of its second row.
    static constexpr Word    kTextPageBase = 0x0400;
    static constexpr Word    kBannerRow    = 0x0480;
    static constexpr Byte    kBlankCell    = 0xA0;
    static constexpr Byte    kHighBit      = 0x80;

    static constexpr Word    kSignatureAddress = 0x0300;
    static constexpr Byte    kSignatureFirst   = 0x5A;
    static constexpr Byte    kSignatureSecond  = 0xA5;

    //  Where the program stops and where its text begins, from its first byte.
    static constexpr Word    kHangOffset = 0x39;
    static constexpr Word    kTextOffset = 0x3C;


    static void  Absolute (std::vector<Byte> & code, Byte opcode, Word operand)
    {
        code.push_back (opcode);
        code.push_back ((Byte) (operand & 0xFF));
        code.push_back ((Byte) (operand >> 8));
    }


    static void  Immediate (std::vector<Byte> & code, Byte opcode, Byte operand)
    {
        code.push_back (opcode);
        code.push_back (operand);
    }


    //  Checked before a processor starts, because an image with its payload in
    //  the wrong place makes the guest run whatever it read, and a Debug build
    //  writes a trace line for each illegal opcode.
    static void  AssertFirstPageIsWhereTheLoaderReads (const std::vector<Byte> & image, const std::vector<Byte> & payload)
    {
        DiskImage           decoded;
        SectorDecodeReport  report;
        std::vector<Byte>   sectors;
        size_t              at   = 0;
        size_t              span = 0;



        AssertSucceeded (Nibblizer::NibblizeDsk (image, decoded));
        AssertSucceeded (Denibblizer::Denibblize (decoded, DiskFormat::Dsk, sectors, report));

        Assert::AreEqual (1, (int) sectors[0], L"the loader is track 0's first sector, and the boot ROM reads only that one");

        at   = Dos33Skeleton::GetSectorOffset (DirectBootBuilder::kFirstPayloadTrack, SectorInterleave::GetDosFileIndexForPhysicalSector (0));
        span = (std::min) (payload.size(), (size_t) NibbleFormat::kSectorByteSize);

        for (size_t i = 0; i < span; i++)
        {
            Assert::AreEqual ((int) payload[i], (int) sectors[at + i], L"the first sector the loader reads is the payload's first page");
        }
    }


    //  Runs an instruction at a time until the processor is at `address`, and
    //  returns the cycles that took. The count is emulated cycles, so it is
    //  the same on every host.
    static uint64_t  CyclesToReach (MachineHost & machine, Word address, uint64_t cap)
    {
        uint64_t  start = machine.GetCpu()->GetTotalCycles();
        uint64_t  spent = 0;
        Byte      step  = 0;



        while (spent < cap && machine.GetCpu()->GetPC() != address)
        {
            machine.GetCpu()->StepOne();

            step = machine.GetCpu()->GetLastInstructionCycles();
            machine.GetCpu()->AddCycles (step);
            machine.GetRefs().diskController->Tick (step);

            spent = machine.GetCpu()->GetTotalCycles() - start;
        }

        return spent;
    }
};
