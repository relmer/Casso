#include "Pch.h"

#include "GuestRun.h"
#include "GuestSession.h"
#include "TestMachine.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple2cMemoryExpansionTests
//
//  The RAM disk in the //c's ROM 4, called the way ProDOS calls a block
//  driver, at each memory size and with no memory. ProDOS finds a disk by the
//  ID bytes in its slot's ROM and calls the entry point beside them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple2cMemoryExpansionTests)
{
public:

    static constexpr int       kSlot       = MemoryExpansionCard::kApple2cSlot;
    static constexpr Word      kSlotRom    = 0xC000 | (kSlot << 8);
    static constexpr Byte      kUnit       = kSlot << 4;
    static constexpr size_t    kBlockBytes = 512;
    static constexpr Word      kProgram    = 0x0300;
    static constexpr Word      kResult     = 0x0380;
    static constexpr Word      kParameters = 0x0042;
    static constexpr Word      kBuffer     = 0x2000;
    static constexpr Byte      kReturned   = 0xA5;
    static constexpr uint64_t  kStartCap   = 5'000'000ULL;
    static constexpr uint64_t  kCallCap    = 1'000'000ULL;

    static constexpr Byte  kStatus = 0;
    static constexpr Byte  kRead   = 1;
    static constexpr Byte  kWrite  = 2;


    struct Result
    {
        int   blocks  = 0;
        bool  isError = false;
    };


    static void Poke (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (size_t i = 0; i < bytes.size(); i++)
        {
            machine.GetMemoryBus().WriteByte (static_cast<Word> (address + i), bytes[i]);
        }
    }


    //  Ctrl-Reset, then the ROM's BASIC prompt, where the main ROM bank is
    //  selected.
    static void Reset (TestMachine & machine)
    {
        machine.SoftReset();
        GuestRun::RunUntil (machine, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, kStartCap, L"BASIC's prompt");
    }


    static void PowerOn (TestMachine & machine)
    {
        machine.PowerCycle();
        GuestSession::StartFromPowerOn (machine);
        GuestRun::RunUntilText (machine, "Apple", kStartCap, L"the ROM's banner");
        Reset (machine);
    }


    //  The ID bytes ProDOS looks for in a slot's ROM.
    static bool HasBlockDevice (TestMachine & machine)
    {
        constexpr std::pair<Word, Byte>  kIds[] = { { 1, 0x20 }, { 3, 0x00 }, { 5, 0x03 } };



        return std::ranges::all_of (kIds, [&machine] (const std::pair<Word, Byte> & id)
        {
            return machine.GetMemoryBus().ReadByte (static_cast<Word> (kSlotRom + id.first)) == id.second;
        });
    }


    static Result Call (TestMachine & machine, Byte command, int block)
    {
        constexpr Word  kEntryByte = kSlotRom + 0xFF;

        Byte               entry = machine.GetMemoryBus().ReadByte (kEntryByte);
        std::vector<Byte>  code  = { 0x20, entry, kSlotRom >> 8,        // JSR driver
                                     0x08,                              // PHP
                                     0x8E, 0x80, 0x03,                  // STX $0380
                                     0x8C, 0x81, 0x03,                  // STY $0381
                                     0x68,                              // PLA
                                     0x8D, 0x82, 0x03,                  // STA $0382
                                     0xA9, kReturned,                   // LDA #$A5
                                     0x8D, 0x83, 0x03,                  // STA $0383
                                     0x4C, 0x13, 0x03 };                // JMP *
        std::vector<Byte>  registers;
        Result             result;



        Poke (machine, kParameters, { command, kUnit, static_cast<Byte> (kBuffer), kBuffer >> 8, static_cast<Byte> (block), static_cast<Byte> (block >> 8) });
        Poke (machine, kResult,     { 0, 0, 0, 0 });
        Poke (machine, kProgram,    code);
        machine.GetCpu()->SetPC (kProgram);

        GuestRun::RunUntil (machine, [&machine] () { return machine.GetMemoryBus().ReadByte (kResult + 3) == kReturned; }, kCallCap, L"the driver returns", kSlice);

        registers      = GuestSession::GuestBytesAt (machine, kResult, 3);
        result.blocks  = registers[0] | (registers[1] << 8);
        result.isError = (registers[2] & 1) != 0;

        return result;
    }


    static std::vector<Byte> MakeBlock (Byte seed)
    {
        std::vector<Byte>  bytes (kBlockBytes);



        for (size_t i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> (seed + i * 3 + (i >> 8));
        }

        return bytes;
    }


    //  The ROM's driver reports the size as blocks, and the volume's first and
    //  last blocks read back after a reset, as ProDOS's files do.
    static void AssertRamDiskWorks (int memoryKB)
    {
        TestMachine  machine ("Apple2c", TestMachine::Video::Timed, [memoryKB] (MachineConfig & config) { config.memoryExpansionKB = memoryKB; });
        int          blocks  = memoryKB * 2;
        Byte         seed    = 1;
        Result       status;



        PowerOn (machine);
        Assert::IsTrue (HasBlockDevice (machine), L"slot 4's ROM has the ID bytes of a disk");

        status = Call (machine, kStatus, 0);
        Assert::IsFalse  (status.isError, L"the status call succeeds");
        Assert::AreEqual (blocks, status.blocks);

        for (int block : { 2, blocks - 1 })
        {
            Poke (machine, kBuffer, MakeBlock (seed++));
            Assert::IsFalse (Call (machine, kWrite, block).isError, L"a block is written");
        }

        Assert::IsTrue (Call (machine, kRead, blocks).isError, L"there is no block past the last");

        Reset (machine);
        seed = 1;

        for (int block : { 2, blocks - 1 })
        {
            Poke (machine, kBuffer, std::vector<Byte> (kBlockBytes, 0));
            Assert::IsFalse (Call (machine, kRead, block).isError, L"a block is read");
            Assert::IsTrue  (GuestSession::GuestBytesAt (machine, kBuffer, kBlockBytes) == MakeBlock (seed++), L"and is the one written before the reset");
        }
    }


    TEST_METHOD (Apple2c_ProDosUsesA256KRamDisk)
    {
        AssertRamDiskWorks (256);
    }


    TEST_METHOD (Apple2c_ProDosUsesA512KRamDisk)
    {
        AssertRamDiskWorks (512);
    }


    TEST_METHOD (Apple2c_ProDosUsesA768KRamDisk)
    {
        AssertRamDiskWorks (768);
    }


    //  Slot 4's ROM is the same with no memory, so ProDOS finds a disk there and
    //  calls it, and the size it returns is zero.
    TEST_METHOD (Apple2c_WithoutTheMemoryHasNoRamDisk)
    {
        TestMachine  machine ("Apple2c", TestMachine::Video::Timed);



        PowerOn (machine);
        Assert::IsTrue   (HasBlockDevice (machine), L"slot 4's ROM has the ID bytes of a disk");
        Assert::AreEqual (0, Call (machine, kStatus, 0).blocks);
    }


    //  A Z-RAM is in the space the memory expansion needs.
    TEST_METHOD (Apple2c_WithAZRamHasNoRamDisk)
    {
        TestMachine  machine ("Apple2c", TestMachine::Video::Timed, [] (MachineConfig & config) { config.memoryExpansionKB = 512; config.zramModel = 3; });



        PowerOn (machine);
        Assert::AreEqual (0, Call (machine, kStatus, 0).blocks);
    }


private:
    static constexpr uint64_t  kSlice = 500ULL;
};
