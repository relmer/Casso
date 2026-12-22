#include "Pch.h"

#include "Core/MachineConfig.h"
#include "Core/TextEncoding.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"
#include "Machines/Apple2/Common/MemoryExpansionFirmware.h"
#include "TestMachine.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionFirmwareTests
//
//  Casso's firmware for the memory expansion card, called by 6502 code the way
//  ProDOS and SmartPort programs call it: the ID bytes, the format of a blank
//  card, each call and its errors, and the boot entry.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionFirmwareTests)
{
public:

    static constexpr int       kSlot       = 7;
    static constexpr int       kMemoryKB   = 256;
    static constexpr int       kBlocks     = kMemoryKB * 2;
    static constexpr size_t    kBlockBytes = 512;
    static constexpr Word      kProgram    = 0x0300;
    static constexpr Word      kResult     = 0x0380;
    static constexpr Word      kList       = 0x0390;
    static constexpr Word      kBuffer     = 0x2000;
    static constexpr Word      kEntryByte  = 0xC7FF;
    static constexpr Word      kPowerHole  = 0x04FF;
    static constexpr uint64_t  kCallCycles = 4'000'000;
    static constexpr uint64_t  kSlice      = 2'000;

    static constexpr Byte  kProDosStatus = 0;
    static constexpr Byte  kProDosRead   = 1;
    static constexpr Byte  kProDosWrite  = 2;
    static constexpr Byte  kProDosFormat = 3;


    struct Result
    {
        Byte  a       = 0;
        Byte  x       = 0;
        Byte  y       = 0;
        bool  isError = false;
    };


    static std::function<void (MachineConfig &)> WithCard (int slot = kSlot, int memoryKB = kMemoryKB)
    {
        return [slot, memoryKB] (MachineConfig & config)
        {
            SlotConfig  card;



            std::erase_if (config.slots, [slot] (const SlotConfig & s) { return s.slot == slot; });

            card.slot     = slot;
            card.device   = kpszMemoryExpansionDevice;
            card.memoryKB = memoryKB;
            config.slots.push_back (card);
        };
    }


    static Byte Peek (TestMachine & machine, Word address)
    {
        return machine.GetCpu()->ReadByte (address);
    }


    static void Poke (TestMachine & machine, Word address, const std::vector<Byte> & bytes)
    {
        for (size_t i = 0; i < bytes.size(); i++)
        {
            machine.GetCpu()->WriteByte (static_cast<Word> (address + i), bytes[i]);
        }
    }


    //  Runs JSR `entry`, with `inlineBytes` after it, and returns the registers.
    static Result Call (TestMachine & machine, Word entry, const std::vector<Byte> & inlineBytes)
    {
        std::vector<Byte>  code   = { 0x20, static_cast<Byte> (entry), static_cast<Byte> (entry >> 8) };
        std::vector<Byte>  after  = { 0x08,                         // PHP
                                      0x8D, 0x80, 0x03,             // STA $0380
                                      0x8E, 0x81, 0x03,             // STX $0381
                                      0x8C, 0x82, 0x03,             // STY $0382
                                      0x68,                         // PLA
                                      0x8D, 0x83, 0x03,             // STA $0383
                                      0xA9, 0xA5,                   // LDA #$A5
                                      0x8D, 0x84, 0x03,             // STA $0384
                                      0xF0, 0xFE, 0xD0, 0xFE };     // BEQ *, BNE *
        Result             result;
        uint64_t           spent  = 0;



        code.insert (code.end(), inlineBytes.begin(), inlineBytes.end());
        code.insert (code.end(), after.begin(),       after.end());

        Poke (machine, kResult, { 0, 0, 0, 0, 0 });
        Poke (machine, kProgram, code);
        machine.GetCpu()->SetPC (kProgram);

        while (spent < kCallCycles && Peek (machine, kResult + 4) != 0xA5)
        {
            spent += machine.GetRunner().RunCycles (kSlice);
        }

        Assert::AreEqual<Byte> (0xA5, Peek (machine, kResult + 4), L"the call returned past its inline bytes");

        result.a       = Peek (machine, kResult);
        result.x       = Peek (machine, kResult + 1);
        result.y       = Peek (machine, kResult + 2);
        result.isError = (Peek (machine, kResult + 3) & 1) != 0;

        return result;
    }


    static Result CallProDos (TestMachine & machine, Byte command, int block = 0, Byte unit = kSlot * 16)
    {
        Word  entry = static_cast<Word> (0xC700 | Peek (machine, kEntryByte));



        Poke (machine, 0x42, { command, unit, 0x00, 0x20, static_cast<Byte> (block), static_cast<Byte> (block >> 8) });

        return Call (machine, entry, {});
    }


    static Result CallSmartPort (TestMachine & machine, Byte command, const std::vector<Byte> & list)
    {
        Word  entry = static_cast<Word> ((0xC700 | Peek (machine, kEntryByte)) + 3);



        Poke (machine, kList, list);

        return Call (machine, entry, { command, static_cast<Byte> (kList), static_cast<Byte> (kList >> 8) });
    }


    static std::vector<Byte> ReadBuffer (TestMachine & machine, size_t count = kBlockBytes)
    {
        std::vector<Byte>  bytes (count);



        for (size_t i = 0; i < count; i++)
        {
            bytes[i] = Peek (machine, static_cast<Word> (kBuffer + i));
        }

        return bytes;
    }


    static void FillBuffer (TestMachine & machine, Byte seed)
    {
        std::vector<Byte>  bytes (kBlockBytes);



        for (size_t i = 0; i < bytes.size(); i++)
        {
            bytes[i] = static_cast<Byte> (seed + i * 3 + (i >> 8));
        }

        Poke (machine, kBuffer, bytes);
    }


    TEST_METHOD (Build_EverySlotAndSizeHasTheIdBytes)
    {
        for (int slot = 1; slot <= 7; slot++)
        {
            for (int size : MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::SlotCard))
            {
                constexpr Byte           kIds[] = { 0xC9, 0x20, 0xC9, 0x00, 0xC9, 0x03, 0xC9, 0x00 };
                MemoryExpansionFirmware  firmware;
                std::string              errors;



                AssertSucceeded (firmware.Build (slot, size, errors), TextEncoding::NarrowToWide (errors).c_str());

                for (Word i = 0; i < std::size (kIds); i++)
                {
                    Assert::AreEqual (kIds[i], firmware.GetSlotByte (i));
                }

                Assert::AreEqual<Byte> (1,    static_cast<Byte> (firmware.GetSlotByte (0xFB) & 1), L"a RAM card");
                Assert::AreEqual<Byte> (0x00, firmware.GetSlotByte (0xFC));
                Assert::AreEqual<Byte> (0x00, firmware.GetSlotByte (0xFD));
                Assert::AreEqual<Byte> (0x4F, firmware.GetSlotByte (0xFE));
            }
        }
    }


    TEST_METHOD (ProDos_StatusReturnsTheBlockCount)
    {
        for (int size : MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::SlotCard))
        {
            TestMachine  machine ("Apple2Plus", WithCard (kSlot, size));
            Result       result;



            machine.PowerCycle();
            result = CallProDos (machine, kProDosStatus);

            Assert::IsFalse (result.isError);
            Assert::AreEqual (size * 2, result.x | (result.y << 8));
        }
    }


    TEST_METHOD (ProDos_DriveTwoAndBadCallsAndBlocksFail)
    {
        TestMachine  machine ("Apple2Plus", WithCard());
        Result       result;



        machine.PowerCycle();

        result = CallProDos (machine, kProDosStatus, 0, 0x80 | (kSlot * 16));
        Assert::IsTrue (result.isError);
        Assert::AreEqual<Byte> (0x28, result.a);

        result = CallProDos (machine, 4);
        Assert::IsTrue (result.isError);
        Assert::AreEqual<Byte> (0x01, result.a);

        for (Byte command : { kProDosRead, kProDosWrite })
        {
            result = CallProDos (machine, command, kBlocks);
            Assert::IsTrue (result.isError);
            Assert::AreEqual<Byte> (0x27, result.a);

            result = CallProDos (machine, command, kBlocks - 1);
            Assert::IsFalse (result.isError);
            Assert::AreEqual<Byte> (0x00, result.a);
        }
    }


    TEST_METHOD (ProDos_WrittenBlocksReadBack)
    {
        for (const char * id : { "Apple2", "Apple2Plus", "Apple2e", "Apple2eEnhanced" })
        {
            TestMachine                     machine (id, WithCard());
            std::vector<std::vector<Byte>>  written;
            Byte                            seed = 1;



            machine.PowerCycle();

            for (int block : { 7, 8, 127, 128, 255, 256, kBlocks - 1 })
            {
                FillBuffer (machine, seed++);
                written.push_back (ReadBuffer (machine));
                Assert::IsFalse (CallProDos (machine, kProDosWrite, block).isError);
            }

            for (int block : { 7, 8, 127, 128, 255, 256, kBlocks - 1 })
            {
                Assert::IsFalse (CallProDos (machine, kProDosRead, block).isError);
                Assert::IsTrue  (written.front() == ReadBuffer (machine));
                written.erase   (written.begin());

                Assert::AreEqual<Byte> (0x20, Peek (machine, 0x45), L"the buffer's address is the same after the call");
            }
        }
    }


    TEST_METHOD (Format_ABlankCardIsAnEmptyProDosVolume)
    {
        for (int size : MemoryExpansionCard::GetMemorySizes (MemoryExpansionCard::Form::SlotCard))
        {
            TestMachine        machine ("Apple2Plus", WithCard (kSlot, size));
            int                blocks    = size * 2;
            int                mapBlocks = (blocks + 4095) / 4096;
            int                used      = 6 + mapBlocks;
            int                freeCount = 0;
            std::vector<Byte>  bytes;



            machine.PowerCycle();

            for (int block = 2; block <= 5; block++)
            {
                AssertSucceeded (CallProDos (machine, kProDosRead, block).isError ? E_FAIL : S_OK);
                bytes = ReadBuffer (machine);

                Assert::AreEqual (block == 2 ? 0 : block - 1, bytes[0] | (bytes[1] << 8), L"the previous block");
                Assert::AreEqual (block == 5 ? 0 : block + 1, bytes[2] | (bytes[3] << 8), L"the next block");

                if (block == 2)
                {
                    Assert::AreEqual<Byte> (0xF4, bytes[0x04]);
                    Assert::AreEqual (std::string ("RAM7"), std::string (bytes.begin() + 5, bytes.begin() + 9));
                    Assert::AreEqual<Byte> (0xC3, bytes[0x22]);
                    Assert::AreEqual<Byte> (0x27, bytes[0x23]);
                    Assert::AreEqual<Byte> (0x0D, bytes[0x24]);
                    Assert::AreEqual (0,      bytes[0x25] | (bytes[0x26] << 8), L"files");
                    Assert::AreEqual (6,      bytes[0x27] | (bytes[0x28] << 8), L"the bitmap");
                    Assert::AreEqual (blocks, bytes[0x29] | (bytes[0x2A] << 8), L"the volume's blocks");
                }
            }

            for (int map = 0; map < mapBlocks; map++)
            {
                AssertSucceeded (CallProDos (machine, kProDosRead, 6 + map).isError ? E_FAIL : S_OK);
                bytes = ReadBuffer (machine);

                for (size_t bit = 0; bit < bytes.size() * 8; bit++)
                {
                    int   block  = map * 4096 + (int) bit;
                    bool  isFree = (bytes[bit / 8] & (0x80 >> (bit % 8))) != 0;

                    Assert::AreEqual (block >= used && block < blocks, isFree, std::format (L"{} KB, block {}", size, block).c_str());
                    freeCount += isFree ? 1 : 0;
                }
            }

            Assert::AreEqual (blocks - used, freeCount);
        }
    }


    //  A program that clears the screen holes, or a reset, doesn't lose files.
    TEST_METHOD (Format_IsSkippedForAProDosVolume)
    {
        TestMachine        machine ("Apple2Plus", WithCard());
        std::vector<Byte>  written;



        machine.PowerCycle();
        (void) CallProDos (machine, kProDosStatus);

        FillBuffer (machine, 0x33);
        written = ReadBuffer (machine);
        Assert::IsFalse (CallProDos (machine, kProDosWrite, 100).isError);

        machine.SoftReset();
        Poke (machine, kPowerHole, { 0 });
        Poke (machine, 0x047F,     { 0 });

        Assert::IsFalse (CallProDos (machine, kProDosRead, 100).isError);
        Assert::IsTrue (written == ReadBuffer (machine));
        Assert::AreEqual<Byte> (0xA5, Peek (machine, kPowerHole));
        Assert::AreEqual<Byte> (kMemoryKB / 64, Peek (machine, 0x047F));
    }


    TEST_METHOD (Format_CallErasesTheVolume)
    {
        TestMachine        machine ("Apple2Plus", WithCard());
        std::vector<Byte>  directory;



        machine.PowerCycle();
        Assert::IsFalse (CallProDos (machine, kProDosRead, 2).isError);
        directory = ReadBuffer (machine);

        FillBuffer (machine, 0x33);
        Assert::IsFalse (CallProDos (machine, kProDosWrite, 2).isError);
        Assert::IsFalse (CallProDos (machine, kProDosFormat).isError);
        Assert::IsFalse (CallProDos (machine, kProDosRead, 2).isError);
        Assert::IsTrue  (directory == ReadBuffer (machine));
    }


    TEST_METHOD (SmartPort_Status)
    {
        TestMachine        machine ("Apple2Plus", WithCard());
        Result             result;
        std::vector<Byte>  bytes;



        machine.PowerCycle();

        result = CallSmartPort (machine, 0, { 3, 0, 0x00, 0x20, 0 });
        Assert::IsFalse (result.isError);
        Assert::AreEqual<Byte> (8, result.x);
        Assert::AreEqual<Byte> (0, result.y);
        Assert::IsTrue (ReadBuffer (machine, 8) == std::vector<Byte> { 1, 0, 0, 0, 0, 0, 0, 0 });

        result = CallSmartPort (machine, 0, { 3, 1, 0x00, 0x20, 0 });
        Assert::IsFalse (result.isError);
        Assert::AreEqual<Byte> (4, result.x);
        Assert::IsTrue (ReadBuffer (machine, 4) == std::vector<Byte> { 0xF8, 0x00, 0x02, 0x00 });

        result = CallSmartPort (machine, 0, { 3, 1, 0x00, 0x20, 3 });
        bytes  = ReadBuffer (machine, 25);
        Assert::IsFalse (result.isError);
        Assert::AreEqual<Byte> (25, result.x);
        Assert::AreEqual<Byte> (0xF8, bytes[0]);
        Assert::AreEqual<Byte> (7, bytes[4]);
        Assert::AreEqual (std::string ("RAMCARD         "), std::string (bytes.begin() + 5, bytes.begin() + 21));
    }


    TEST_METHOD (SmartPort_Errors)
    {
        struct Case
        {
            Byte               command;
            std::vector<Byte>  list;
            Byte               error;
        };

        const Case   cases[] =
        {
            { 0,  { 3, 0, 0x00, 0x20, 3 },                         0x21 },
            { 0,  { 3, 1, 0x00, 0x20, 1 },                         0x21 },
            { 0,  { 2, 1, 0x00, 0x20, 0 },                         0x04 },
            { 0,  { 3, 2, 0x00, 0x20, 0 },                         0x11 },
            { 1,  { 3, 0, 0x00, 0x20, 0, 0, 0 },                   0x11 },
            { 1,  { 3, 1, 0x00, 0x20, 0x00, 0x02, 0 },             0x2D },
            { 2,  { 3, 1, 0x00, 0x20, 0x00, 0x00, 1 },             0x2D },
            { 3,  { 1, 1 },                                        0x00 },
            { 3,  { 1, 0 },                                        0x11 },
            { 4,  { 3, 0, 0x00, 0x20, 0 },                         0x00 },
            { 4,  { 3, 1, 0x00, 0x20, 4 },                         0x21 },
            { 5,  { 1, 0 },                                        0x00 },
            { 6,  { 1, 1 },                                        0x01 },
            { 7,  { 1, 1 },                                        0x01 },
            { 8,  { 4, 1, 0x00, 0x20, 0x02, 0, 0xFF, 0xFF, 0x03 }, 0x2D },
            { 10, { 1, 1 },                                        0x01 },
            { 64, { 3, 1 },                                        0x01 },
        };
        TestMachine  machine ("Apple2Plus", WithCard());



        machine.PowerCycle();

        for (const Case & test : cases)
        {
            const std::vector<Byte>  zeroPage = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14 };
            std::wstring             name     = std::format (L"call {}, unit {}", test.command, test.list[1]);
            Result                   result;



            Poke (machine, 0x42, zeroPage);
            result = CallSmartPort (machine, test.command, test.list);

            Assert::AreEqual (test.error,      result.a,       name.c_str());
            Assert::AreEqual (test.error != 0, result.isError, name.c_str());

            for (size_t i = 0; i < zeroPage.size(); i++)
            {
                Assert::AreEqual (zeroPage[i], Peek (machine, static_cast<Word> (0x42 + i)), L"zero page is restored");
            }
        }
    }


    TEST_METHOD (SmartPort_BlocksReadBack)
    {
        TestMachine        machine ("Apple2Plus", WithCard());
        std::vector<Byte>  written;
        Result             result;



        machine.PowerCycle();
        FillBuffer (machine, 0x44);
        written = ReadBuffer (machine);

        result = CallSmartPort (machine, 2, { 3, 1, 0x00, 0x20, 0x01, 0x01, 0 });
        Assert::IsFalse (result.isError);
        Assert::AreEqual (0x200, result.x | (result.y << 8));

        FillBuffer (machine, 0);
        result = CallSmartPort (machine, 1, { 3, 1, 0x00, 0x20, 0x01, 0x01, 0 });
        Assert::IsFalse (result.isError);
        Assert::IsTrue (written == ReadBuffer (machine));

        // ProDOS's driver reads the same block.
        FillBuffer (machine, 0);
        Assert::IsFalse (CallProDos (machine, kProDosRead, 0x101).isError);
        Assert::IsTrue (written == ReadBuffer (machine));
    }


    TEST_METHOD (SmartPort_BytesReadBack)
    {
        constexpr int      kCount = 0x103;
        TestMachine        machine ("Apple2Plus", WithCard());
        std::vector<Byte>  written;
        Result             result;



        machine.PowerCycle();
        FillBuffer (machine, 0x55);
        written = ReadBuffer (machine, kCount);

        // The last bytes on the card.
        result = CallSmartPort (machine, 9, { 4, 1, 0x00, 0x20, 0x03, 0x01, 0xFD, 0xFE, 0x03 });
        Assert::IsFalse (result.isError);
        Assert::AreEqual (kCount, result.x | (result.y << 8));

        FillBuffer (machine, 0);
        result = CallSmartPort (machine, 8, { 4, 1, 0x00, 0x20, 0x03, 0x01, 0xFD, 0xFE, 0x03 });
        Assert::IsFalse (result.isError);
        Assert::IsTrue (written == ReadBuffer (machine, kCount));

        result = CallSmartPort (machine, 8, { 4, 1, 0x00, 0x20, 0x00, 0x00, 0x00, 0x00, 0x00 });
        Assert::IsFalse (result.isError, L"no bytes");
    }


    //  Bit 7 of the address's high byte selects a buffer in auxiliary memory,
    //  and the memory switches are the same after the call.
    TEST_METHOD (SmartPort_BytesReadBackThroughAuxiliaryMemory)
    {
        constexpr int      kCount = 0x40;
        TestMachine        machine ("Apple2e", WithCard());
        MemoryBus        & bus    = machine.GetMemoryBus();
        std::vector<Byte>  written;
        Result             result;



        machine.PowerCycle();
        FillBuffer (machine, 0x66);
        written = ReadBuffer (machine, kCount);

        result = CallSmartPort (machine, 9, { 4, 1, 0x00, 0x20, 0x40, 0x00, 0x00, 0x80, 0x00 });
        Assert::IsFalse (result.isError);

        // From the card to $2000 in auxiliary memory.
        FillBuffer (machine, 0);
        result = CallSmartPort (machine, 8, { 4, 1, 0x00, 0x20, 0x40, 0x00, 0x00, 0x80, 0x80 });
        Assert::IsFalse (result.isError);
        Assert::IsFalse (written == ReadBuffer (machine, kCount), L"main memory is the same");
        Assert::AreEqual (0, bus.ReadByte (0xC014) & 0x80, L"RAMWRT is off");

        // From there back to the card, and then to main memory.
        result = CallSmartPort (machine, 9, { 4, 1, 0x00, 0x20, 0x40, 0x00, 0x00, 0x90, 0x80 });
        Assert::IsFalse (result.isError);
        Assert::AreEqual (0, bus.ReadByte (0xC013) & 0x80, L"RAMRD is off");

        result = CallSmartPort (machine, 8, { 4, 1, 0x00, 0x20, 0x40, 0x00, 0x00, 0x90, 0x00 });
        Assert::IsFalse (result.isError);
        Assert::IsTrue (written == ReadBuffer (machine, kCount));
    }


    //  With a boot block, the boot entry runs it with the slot in X.
    TEST_METHOD (Boot_RunsTheBootBlock)
    {
        TestMachine  machine ("Apple2Plus", WithCard());



        machine.PowerCycle();
        FillBuffer (machine, 0);
        Poke (machine, kBuffer, { 0x01, 0x8E, 0x85, 0x03, 0x4C, 0x04, 0x08 });     // STX $0385, JMP *
        Assert::IsFalse (CallProDos (machine, kProDosWrite, 0).isError);

        Poke (machine, 0x0385, { 0 });
        machine.GetCpu()->SetPC (0xC700);
        machine.GetRunner().RunCycles (100'000);

        Assert::AreEqual<Byte> (kSlot * 16, Peek (machine, 0x0385));
        Assert::AreEqual<Word> (0x0804, machine.GetCpu()->GetPC());
    }


    //  With no boot block, the boot ROM's scan goes on to the next slot, and
    //  memory at $0800 isn't overwritten.
    TEST_METHOD (Boot_WithNothingToBootContinuesTheScan)
    {
        TestMachine  machine ("Apple2Plus", WithCard());
        bool         isInSlot6 = false;



        machine.PowerCycle();
        Poke (machine, 0x0800, { 0x12, 0x34 });
        Poke (machine, 0x0000, { 0x00, 0xC7 });
        machine.GetCpu()->SetPC (0xC700);

        for (int i = 0; i < 400'000 && !isInSlot6; i++)
        {
            machine.GetRunner().StepOne();
            isInSlot6 = (machine.GetCpu()->GetPC() & 0xFF00) == 0xC600;
        }

        Assert::IsTrue (isInSlot6);
        Assert::AreEqual<Byte> (0x12, Peek (machine, 0x0800));
        Assert::AreEqual<Byte> (0x34, Peek (machine, 0x0801));
    }


    TEST_METHOD (Boot_FromBasicWithNothingToBootReturnsToBasic)
    {
        TestMachine  machine ("Apple2Plus", WithCard());
        bool         isInBasic = false;



        machine.PowerCycle();
        Poke (machine, 0x0000, { 0x4C, 0x3C });
        Poke (machine, 0x0036, { 0x00, 0xC7 });
        machine.GetCpu()->SetPC (0xC700);

        for (int i = 0; i < 400'000 && !isInBasic; i++)
        {
            machine.GetRunner().StepOne();
            isInBasic = machine.GetCpu()->GetPC() == 0xE003;
        }

        Assert::IsTrue (isInBasic);
        Assert::AreEqual<Byte> (0xF0, Peek (machine, 0x0036), L"output is on the screen again");
        Assert::AreEqual<Byte> (0xFD, Peek (machine, 0x0037));
    }
};
