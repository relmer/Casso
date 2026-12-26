#include "Pch.h"

#include "Core/Cpu65C02.h"
#include "Core/MemoryBus.h"
#include "Core/MemoryBusCpu.h"
#include "Core/MemoryDevice.h"
#include "ICpu.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CpuBusCycleTests
//
//  The accesses that each addressing mode makes to a device, and the cycle of
//  each one within its instruction, on both cores.
//
//  The expected accesses are from the per-cycle traces in Tom Harte's 65x02
//  vectors, with one exception: the 65C02's stores, INC and DEC in abs,X and
//  abs,Y without a page crossing. See Cpu::IndexAddress.
//
////////////////////////////////////////////////////////////////////////////////

namespace CpuBusCycleTests
{
    static constexpr Word   kStartPc     = 0x0800;
    static constexpr Word   kDeviceStart = 0xC100;
    static constexpr Word   kDeviceEnd   = 0xC2FF;
    static constexpr Byte   kZpPointer   = 0x20;
    static constexpr Byte   kAccumulator = 0x42;
    static constexpr Byte   kIndex       = 0x10;
    static constexpr Byte   kDecimalBit  = 0x08;
    static constexpr Byte   kIrqMaskBit  = 0x04;





    ////////////////////////////////////////////////////////////////////////////
    //
    //  RecordingDevice
    //
    //  Two pages of memory that log each access as "cycle:R address" or
    //  "cycle:W address=value", with the cycle counted from the start of the
    //  instruction.
    //
    ////////////////////////////////////////////////////////////////////////////

    class RecordingDevice : public MemoryDevice
    {
    public:
        Byte  Read (Word address) override
        {
            Log ('R', address, "");

            return m_bytes[address - kDeviceStart];
        }

        void  Write (Word address, Byte value) override
        {
            Log ('W', address, std::format ("={:02X}", value));
            m_bytes[address - kDeviceStart] = value;
        }

        Word  GetStart() const override { return kDeviceStart; }
        Word  GetEnd  () const override { return kDeviceEnd; }
        void  Reset   () override       {}

        void  SetClock (const uint64_t * busCycle, const uint64_t * totalCycles)
        {
            m_busCycle    = busCycle;
            m_totalCycles = totalCycles;
        }

        void  Poke     (Word address, Byte value) { m_bytes[address - kDeviceStart] = value; }

        const std::string &  GetLog() const { return m_log; }

    private:
        void  Log (char kind, Word address, const std::string & value)
        {
            m_log += std::format ("{}{}:{} {:04X}{}", m_log.empty() ? "" : " ", *m_busCycle - *m_totalCycles, kind, address, value);
        }

        std::array<Byte, kDeviceEnd - kDeviceStart + 1>    m_bytes       = {};
        std::string                                        m_log;
        const uint64_t                                   * m_busCycle    = nullptr;
        const uint64_t                                   * m_totalCycles = nullptr;
    };





    TEST_CLASS (CpuBusCycleTests)
    {
    public:

        TEST_METHOD (Nmos_AbsoluteAccessesTheAddressOnce)
        {
            CheckNmos ("3:R C110",    { 0xAD, 0x10, 0xC1 });                 // LDA
            CheckNmos ("3:W C110=42", { 0x8D, 0x10, 0xC1 });                 // STA
            CheckNmos ("3:R C110",    { 0x0C, 0x10, 0xC1 });                 // undocumented NOP
        }


        TEST_METHOD (Nmos_IndexedReadThatCrossesReadsTheUncorrectedAddress)
        {
            CheckNmos ("3:R C110",          { 0xBD, 0x00, 0xC1 });           // LDA abs,X
            CheckNmos ("3:R C108 4:R C208", { 0xBD, 0xF8, 0xC1 });
            CheckNmos ("3:R C108 4:R C208", { 0xB9, 0xF8, 0xC1 });           // LDA abs,Y
            CheckNmos ("4:R C110",          { 0xB1, kZpPointer }, 0xC100);   // LDA (zp),Y
            CheckNmos ("4:R C108 5:R C208", { 0xB1, kZpPointer }, 0xC1F8);
        }


        TEST_METHOD (Nmos_IndexedStoreReadsBeforeItWrites)
        {
            CheckNmos ("3:R C110 4:W C110=42", { 0x9D, 0x00, 0xC1 });        // STA abs,X
            CheckNmos ("3:R C108 4:W C208=42", { 0x9D, 0xF8, 0xC1 });
            CheckNmos ("3:R C110 4:W C110=42", { 0x99, 0x00, 0xC1 });        // STA abs,Y
            CheckNmos ("4:R C110 5:W C110=42", { 0x91, kZpPointer }, 0xC100);
            CheckNmos ("4:R C108 5:W C208=42", { 0x91, kZpPointer }, 0xC1F8);
        }


        TEST_METHOD (Nmos_IndexedIndirectAccessesTheAddressOnce)
        {
            CheckNmos ("5:R C110",    { 0xA1, kZpPointer - kIndex }, 0xC110);
            CheckNmos ("5:W C110=42", { 0x81, kZpPointer - kIndex }, 0xC110);
        }


        TEST_METHOD (Nmos_ReadModifyWriteWritesTheOldValueFirst)
        {
            CheckNmos ("3:R C110 4:W C110=00 5:W C110=01",          { 0xEE, 0x10, 0xC1 });           // INC abs
            CheckNmos ("3:R C110 4:R C110 5:W C110=00 6:W C110=01", { 0xFE, 0x00, 0xC1 });           // INC abs,X
            CheckNmos ("3:R C108 4:R C208 5:W C208=00 6:W C208=01", { 0xFE, 0xF8, 0xC1 });
            CheckNmos ("3:R C108 4:R C208 5:W C208=00 6:W C208=00", { 0x1E, 0xF8, 0xC1 });           // ASL abs,X
            CheckNmos ("4:R C108 5:R C208 6:W C208=00 7:W C208=00", { 0x13, kZpPointer }, 0xC1F8);   // SLO (zp),Y
        }


        TEST_METHOD (Nmos_JumpIndirectReadsThePointerOnce)
        {
            CheckNmos ("3:R C110 4:R C111", { 0x6C, 0x10, 0xC1 });
            CheckNmos ("3:R C1FF 4:R C100", { 0x6C, 0xFF, 0xC1 });
        }


        TEST_METHOD (Cmos_IndexedReadThatCrossesReadsTheAddressOnce)
        {
            CheckCmos ("3:R C110", { 0xBD, 0x00, 0xC1 });
            CheckCmos ("4:R C208", { 0xBD, 0xF8, 0xC1 });
            CheckCmos ("4:R C208", { 0xB9, 0xF8, 0xC1 });
            CheckCmos ("5:R C208", { 0xB1, kZpPointer }, 0xC1F8);
            CheckCmos ("4:R C110", { 0xB2, kZpPointer }, 0xC110);            // LDA (zp)
        }


        TEST_METHOD (Cmos_AbsoluteIndexedStoreReadsFirstOnlyWithinThePage)
        {
            CheckCmos ("3:R C110 4:W C110=42", { 0x9D, 0x00, 0xC1 });
            CheckCmos ("4:W C208=42",          { 0x9D, 0xF8, 0xC1 });
            CheckCmos ("3:R C110 4:W C110=42", { 0x99, 0x00, 0xC1 });
            CheckCmos ("4:W C208=42",          { 0x99, 0xF8, 0xC1 });
            CheckCmos ("3:R C110 4:W C110=00", { 0x9E, 0x00, 0xC1 });        // STZ abs,X
        }


        TEST_METHOD (Cmos_IndirectStoreDoesNotReadTheAddress)
        {
            CheckCmos ("5:W C110=42", { 0x91, kZpPointer }, 0xC100);         // STA (zp),Y
            CheckCmos ("5:W C208=42", { 0x91, kZpPointer }, 0xC1F8);
            CheckCmos ("4:W C110=42", { 0x92, kZpPointer }, 0xC110);         // STA (zp)
        }


        TEST_METHOD (Cmos_ReadModifyWriteReadsTwice)
        {
            CheckCmos ("3:R C110 4:R C110 5:W C110=01",          { 0xEE, 0x10, 0xC1 });   // INC abs
            CheckCmos ("3:R C110 4:R C110 5:W C110=42",          { 0x0C, 0x10, 0xC1 });   // TSB abs
            CheckCmos ("3:R C110 4:R C110 5:R C110 6:W C110=01", { 0xFE, 0x00, 0xC1 });   // INC abs,X; the read on cycle 3 is inferred, see Cpu::IndexAddress
            CheckCmos ("4:R C208 5:R C208 6:W C208=01",          { 0xFE, 0xF8, 0xC1 });
            CheckCmos ("3:R C110 4:R C110 5:W C110=00",          { 0x1E, 0x00, 0xC1 });   // ASL abs,X
            CheckCmos ("4:R C208 5:R C208 6:W C208=00",          { 0x1E, 0xF8, 0xC1 });
        }


        TEST_METHOD (Cmos_DecimalArithmeticReadsTheOperandAgain)
        {
            CheckCmos ("3:R C110",          { 0x6D, 0x10, 0xC1 });                                       // ADC abs
            CheckCmos ("3:R C110 4:R C110", { 0x6D, 0x10, 0xC1 }, 0, kDecimalBit);
            CheckCmos ("4:R C208 5:R C208", { 0xFD, 0xF8, 0xC1 }, 0, kDecimalBit);                       // SBC abs,X
            CheckNmos ("3:R C110",          { 0x6D, 0x10, 0xC1 }, 0, kDecimalBit);
        }


        TEST_METHOD (Cmos_JumpIndirectReadsThePointerHighByteTwice)
        {
            CheckCmos ("3:R C110 4:R C111 5:R C111", { 0x6C, 0x10, 0xC1 });
            CheckCmos ("3:R C1FF 4:R C100 5:R C200", { 0x6C, 0xFF, 0xC1 });
            CheckCmos ("4:R C110 5:R C111",          { 0x7C, 0x00, 0xC1 });                              // JMP (abs,X)
        }


        TEST_METHOD (Cmos_ReservedNopDoesNotReadItsAbsoluteAddress)
        {
            CheckCmos ("", { 0x5C, 0x10, 0xC1 });
            CheckCmos ("", { 0xDC, 0x10, 0xC1 });
            CheckCmos ("", { 0xFC, 0x10, 0xC1 });
        }


        TEST_METHOD (InstructionBytesAreReadOnTheirCycles)
        {
            CheckFetch<MemoryBusCpu> ("0:R C100 1:R C101 2:R C102 3:R C110", { 0xAD, 0x10, 0xC1 });      // LDA abs
            CheckFetch<MemoryBusCpu> ("0:R C100 1:R C101 5:R C102",          { 0x20, 0x00, 0x09 });      // JSR
            CheckFetch<Cpu65C02>     ("0:R C100 1:R C101 4:R C102",          { 0x0F, 0x30, 0x10 });      // BBR0
        }


        TEST_METHOD (UnusedReadOfADirectPageIsSkipped)
        {
            MemoryBus     bus;
            MemoryBusCpu  cpu (bus);



            // LDA abs,X from RAM with a page crossing doesn't access the bus,
            // so the bus cycle doesn't change.
            LoadProgram (cpu, { 0xBD, 0xF8, 0x02 }, kStartPc, 0);
            cpu.StepOne();

            Assert::AreEqual<Byte>     (5, cpu.GetLastInstructionCycles());
            Assert::AreEqual<uint64_t> (0, *cpu.GetBusCyclePtr());
        }


    private:

        static void CheckNmos (const char * expected, std::vector<Byte> code, Word pointer = 0, Byte flags = 0)
        {
            Assert::AreEqual (std::string (expected), Run<MemoryBusCpu> (code, pointer, flags));
        }

        static void CheckCmos (const char * expected, std::vector<Byte> code, Word pointer = 0, Byte flags = 0)
        {
            Assert::AreEqual (std::string (expected), Run<Cpu65C02> (code, pointer, flags));
        }

        // Runs one instruction from RAM, with `pointer` in page zero, and
        // returns the device's log.
        template <typename TCpu>
        static std::string Run (const std::vector<Byte> & code, Word pointer, Byte flags)
        {
            MemoryBus              bus;
            RecordingDevice        device;
            std::unique_ptr<TCpu>  cpu = std::make_unique<TCpu> (bus);



            bus.AddDevice (&device);
            device.SetClock (cpu->GetBusCyclePtr(), cpu->GetCycleCounterPtr());

            cpu->PokeByte (kZpPointer,     static_cast<Byte> (pointer & 0xFF));
            cpu->PokeByte (kZpPointer + 1, static_cast<Byte> (pointer >> 8));
            LoadProgram   (*cpu, code, kStartPc, flags);
            cpu->StepOne();

            return device.GetLog();
        }

        // Runs one instruction from the device's memory.
        template <typename TCpu>
        static void CheckFetch (const char * expected, const std::vector<Byte> & code)
        {
            MemoryBus              bus;
            RecordingDevice        device;
            std::unique_ptr<TCpu>  cpu     = std::make_unique<TCpu> (bus);
            Word                   address = kDeviceStart;



            bus.AddDevice (&device);
            device.SetClock (cpu->GetBusCyclePtr(), cpu->GetCycleCounterPtr());

            for (Byte value : code)
            {
                device.Poke (address++, value);
            }

            LoadProgram (*cpu, {}, kDeviceStart, 0);
            cpu->StepOne();

            Assert::AreEqual (std::string (expected), device.GetLog());
        }

        static void LoadProgram (MemoryBusCpu & cpu, const std::vector<Byte> & code, Word pc, Byte flags)
        {
            Cpu6502Registers  regs;
            Word              address = pc;



            for (Byte value : code)
            {
                cpu.PokeByte (address++, value);
            }

            regs.pc = pc;
            regs.a  = kAccumulator;
            regs.x  = kIndex;
            regs.y  = kIndex;
            regs.sp = 0xFF;
            regs.p  = static_cast<Byte> (kIrqMaskBit | flags);
            cpu.SetRegisters (regs);
        }
    };
}
