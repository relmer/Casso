#include "Pch.h"

#include "../TestHelpers.h"
#include "Assembler.h"
#include "Machines/Apple2/Common/ParallelFirmware.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  FirmwareParityTests
//
//  Re-assembles the embedded parallel-printer firmware source with the
//  in-repo assembler and asserts it matches the embedded byte array. This is
//  the FR-003 provenance gate: the shipped firmware is original work built
//  from in-repo source, and the source and bytes can never silently drift.
//
////////////////////////////////////////////////////////////////////////////////

namespace FirmwareParityTests
{
    TEST_CLASS (FirmwareParityTests)
    {
    public:

        TEST_METHOD (SourceAssemblesToEmbeddedBytes)
        {
            TestCpu         cpu;
            size_t          count  = 0;
            size_t          i      = 0;
            AssemblyResult  result;
            cpu.InitForTest();

            Assembler        asm6502 (cpu.GetInstructionSet());
            result = asm6502.Assemble (s_kParallelFirmwareSource);
            count = sizeof (s_kParallelFirmwareBytes);

            Assert::IsTrue (result.success, L"firmware source must assemble cleanly");
            Assert::AreEqual ((Word) s_kParallelFirmwareOrigin, result.startAddress);
            Assert::AreEqual (count, result.bytes.size());

            for (i = 0; i < count; i++)
            {
                Assert::AreEqual (s_kParallelFirmwareBytes[i], result.bytes[i]);
            }
        }


        // A printer card MUST NOT advertise the Pascal 1.1 intelligent-firmware
        // signature ($Cn05=$38 / $Cn07=$18 / $Cn0B=$01): on the Apple IIe that
        // makes PR#n hook the card for INPUT too, and our output-only stub then
        // floods the printer with echoed garbage (the "PR#1 spams Y" bug). This
        // pins the card as a dumb, output-only card so PR#n stays CSW-only.
        TEST_METHOD (DoesNotClaimThePascal11FirmwareSignature)
        {
            bool  isPascalFirmware = (s_kParallelFirmwareBytes[0x05] == 0x38) &&
                                     (s_kParallelFirmwareBytes[0x07] == 0x18) &&
                                     (s_kParallelFirmwareBytes[0x0B] == 0x01);

            Assert::IsFalse (isPascalFirmware,
                             L"the printer card must not claim the Pascal 1.1 protocol");
            Assert::AreEqual ((Byte) 0x18, s_kParallelFirmwareBytes[0], L"$Cn00 is CLC, then BCC to OUTPUT");
            Assert::AreEqual ((Byte) 0x90, s_kParallelFirmwareBytes[1], L"$Cn00 is CLC, then BCC to OUTPUT");
        }


        // The first and last slots a card can be in, and the most steps one
        // character takes.
        static constexpr int   kFirstSlot    = 1;
        static constexpr int   kLastSlot     = 7;
        static constexpr int   kStepCap      = 400;
        static constexpr Byte  kCallerX      = 0x5A;
        static constexpr Byte  kCallerY      = 0xA5;
        static constexpr Word  kSharedSlot   = 0x07F8;
        static constexpr Byte  kSharedValue  = 0xC3;
        static constexpr Byte  kStackPointer = 0xFF;


        static Word GetDataPort (int slot)
        {
            return (Word) (0xC080 + slot * 0x10);
        }


        // Loads the embedded firmware at the slot's ROM page, marks the card
        // ready, and enters OUTPUT the way COUT does (JMP $Cn00 with the
        // character in A). Runs to the RTS sentinel with a hard step cap so a
        // runaway fails instead of hanging. Returns the step count.
        static int RunOutput (TestCpu & cpu, Byte character, int slot = kFirstSlot, Byte interruptDisable = 0)
        {
            Word  romBase = (Word) (0xC000 + slot * 0x100);
            int   steps   = 0;



            cpu.InitForTest();

            for (size_t i = 0; i < sizeof (s_kParallelFirmwareBytes); i++)
            {
                cpu.Poke ((Word) (romBase + i), s_kParallelFirmwareBytes[i]);
            }

            cpu.Poke (kSharedSlot, kSharedValue);
            cpu.Poke ((Word) (GetDataPort (slot) + 1), 0x83);   // status port: ready (bit 7 set)
            cpu.RegSP() = kStackPointer;
            cpu.DoPushWord (0x7FFF);        // RTS returns here + 1 == 0x8000
            cpu.RegA()  = character;
            cpu.RegX()  = kCallerX;        // the COUT contract preserves X
            cpu.RegY()  = kCallerY;        // ... and Y
            cpu.RegPC() = romBase;
            cpu.Status().flags.interruptDisable = interruptDisable;

            while (cpu.RegPC() != 0x8000 && steps < kStepCap)
            {
                cpu.Step();
                steps++;
            }

            return steps;
        }


        // Every slot: the character is written to that slot's data port, a CR
        // adds a line feed, and A, X, Y, the stack pointer, and the interrupt
        // flag come back with the caller's values.
        TEST_METHOD (OutputWorksInEverySlot)
        {
            static constexpr Byte  kCharacters[] = { 0xC1, 0x8D, 0x0D };

            for (int slot = kFirstSlot; slot <= kLastSlot; slot++)
            {
                for (Byte character : kCharacters)
                {
                    for (Byte interruptDisable : { (Byte) 0, (Byte) 1 })
                    {
                        TestCpu       cpu;
                        int           steps   = RunOutput (cpu, character, slot, interruptDisable);
                        Byte          latched = (character == 0xC1) ? character : (Byte) 0x0A;
                        std::wstring  where   = std::format (L"slot {}, character ${:02X}", slot, character);



                        Assert::IsTrue   (steps < kStepCap, (where + L": returns").c_str());
                        Assert::AreEqual (latched, cpu.Peek (GetDataPort (slot)), (where + L": data port").c_str());
                        Assert::AreEqual (character, cpu.RegA(), (where + L": A").c_str());
                        Assert::AreEqual (kCallerX, cpu.RegX(), (where + L": X").c_str());
                        Assert::AreEqual (kCallerY, cpu.RegY(), (where + L": Y").c_str());
                        Assert::AreEqual (kStackPointer, cpu.RegSP(), (where + L": stack pointer").c_str());
                        Assert::AreEqual ((int) interruptDisable, (int) cpu.Status().flags.interruptDisable, (where + L": interrupt flag").c_str());
                    }
                }
            }
        }


        // The 80-column firmware and other cards use $07F8, and a program's
        // input is in the buffer at $0200 while it prints.
        TEST_METHOD (OutputPreservesSharedMemory)
        {
            TestCpu  cpu;

            RunOutput (cpu, 0xC1, kLastSlot);

            Assert::AreEqual (kSharedValue, cpu.Peek (kSharedSlot), L"$07F8 has the caller's value");

            for (Word address = 0x0200; address < 0x0300; address++)
            {
                Assert::AreEqual ((Byte) 0, cpu.Peek (address), L"the input buffer is not written");
            }
        }


        TEST_METHOD (OutputLatchesCharacterAndReturnsCleanly)
        {
            TestCpu  cpu;
            int      steps = RunOutput (cpu, 0xC1);   // 'A' | high bit

            Assert::IsTrue    (steps < kStepCap, L"OUTPUT must terminate -- no runaway");
            Assert::AreEqual  ((Byte) 0xC1, cpu.Peek (0xC090), L"character latched to the slot-1 data port");
            Assert::AreEqual  ((Byte) 0xC1, cpu.RegA(),       L"A (the character) preserved for COUT");
        }


        TEST_METHOD (OutputPreservesXAndY)
        {
            // The COUT-handler contract: X and Y come back untouched.
            // AppleSoft and DOS keep live state in X across COUT calls, so a
            // handler that clobbers it corrupts the caller -- this was the
            // "PR#1 floods the printer with garbage" bug.
            TestCpu  cpu;

            RunOutput (cpu, 0xC1);                    // plain character path
            Assert::AreEqual ((Byte) 0x5A, cpu.RegX(), L"X preserved (plain char)");
            Assert::AreEqual ((Byte) 0xA5, cpu.RegY(), L"Y preserved (plain char)");

            RunOutput (cpu, 0x8D);                    // CR + injected-LF path
            Assert::AreEqual ((Byte) 0x5A, cpu.RegX(), L"X preserved (CR path)");
            Assert::AreEqual ((Byte) 0xA5, cpu.RegY(), L"Y preserved (CR path)");
        }


        TEST_METHOD (OutputInjectsLineFeedAfterCarriageReturn)
        {
            // US6: BASIC / DOS listings send bare CRs; the card adds the LF.
            TestCpu  cpu;
            int      steps = RunOutput (cpu, 0x8D);   // CR (high bit)

            Assert::IsTrue   (steps < kStepCap, L"the CR + LF path must terminate");
            Assert::AreEqual ((Byte) 0x0A, cpu.Peek (0xC090), L"LF written to the data port after the CR");
            Assert::AreEqual ((Byte) 0x8D, cpu.RegA(),       L"the CR character is preserved for COUT");
        }


        TEST_METHOD (OutputPrintableCharDoesNotInjectLineFeed)
        {
            // A non-CR character latches once and returns -- no stray LF.
            TestCpu  cpu;
            RunOutput (cpu, 0xD9);   // 'Y' | high bit

            Assert::AreEqual ((Byte) 0xD9, cpu.Peek (0xC090), L"the character (not an LF) is the last byte latched");
        }
    };
}
