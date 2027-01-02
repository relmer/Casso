#include "Pch.h"

#include "IZ80AccessSink.h"
#include "TestZ80Bus.h"
#include "Z80/CpuZ80.h"

#include "CppUnitTest.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Z80AccessSinkTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  AccessList
    //
    //  Each report as a word, in order.
    //
    ////////////////////////////////////////////////////////////////////////////////

    class AccessList : public IZ80AccessSink
    {
    public:
        void  OnZ80Instruction (Word pc)                                 override { text += std::format ("I{:04X} ", pc); }
        void  OnZ80Fetch       (Word address)                            override { text += std::format ("F{:04X} ", address); }
        void  OnZ80Read        (Word address)                            override { text += std::format ("R{:04X} ", address); }
        void  OnZ80Write       (Word address, Byte previous, Byte value) override { text += std::format ("W{:04X}:{:02X}>{:02X} ", address, previous, value); }

        std::string  text;
    };





    TEST_CLASS (Z80AccessSinkTests)
    {
    public:

        TestZ80Bus  m_bus;
        CpuZ80      m_cpu { m_bus };
        AccessList  m_list;

        void CheckStep (std::initializer_list<Byte> bytes, const char * expected)
        {
            Z80Registers  registers;
            uint32_t      tStates = 0;



            registers.af = 0x4100;
            registers.sp = 0x8000;
            registers.hl = 0x2000;
            registers.ix = 0x2000;
            m_bus.Load (0x0100, bytes);
            m_bus.memory[0x2000] = 0x11;
            m_bus.memory[0x2005] = 0x22;
            m_bus.memory[0x7FFF] = 0x00;
            m_bus.memory[0x7FFE] = 0x00;
            registers.pc = 0x0100;
            m_list.text.clear();
            m_cpu.SetRegisters  (registers);
            m_cpu.SetAccessSink (&m_list);
            (void) m_cpu.Step (tStates);

            Assert::AreEqual (std::string (expected), m_list.text);
        }



        TEST_METHOD (EachByteOfAnInstructionIsAFetchAndItsDataIsNot)
        {
            CheckStep ({ 0x3A, 0x00, 0x20 },       "I0100 F0100 F0101 F0102 R2000 ");
            CheckStep ({ 0x32, 0x00, 0x20 },       "I0100 F0100 F0101 F0102 W2000:11>41 ");
            CheckStep ({ 0x34 },                   "I0100 F0100 R2000 W2000:11>12 ");
            CheckStep ({ 0xCD, 0x34, 0x12 },       "I0100 F0100 F0101 F0102 W7FFF:00>01 W7FFE:00>03 ");
            CheckStep ({ 0xDD, 0xCB, 0x05, 0xC6 }, "I0100 F0100 F0101 F0102 F0103 R2005 W2005:22>23 ");
        }



        TEST_METHOD (AHaltedZ80ReportsNothing)
        {
            uint32_t  tStates = 0;



            CheckStep ({ 0x76 }, "I0100 F0100 ");
            m_list.text.clear();

            (void) m_cpu.Step (tStates);

            Assert::AreEqual (std::string(), m_list.text);
            Assert::AreEqual (4u, tStates);
        }



        TEST_METHOD (AnInterruptHasItsPushesAlone)
        {
            uint32_t  tStates = 0;



            CheckStep ({ 0x00 }, "I0100 F0100 ");
            m_list.text.clear();
            m_cpu.SetInterruptLine (CpuInterruptKind::kNonMaskable, true);

            (void) m_cpu.Step (tStates);

            Assert::AreEqual (std::string ("W7FFF:00>01 W7FFE:00>01 "), m_list.text);
        }



        TEST_METHOD (WithNoSinkNothingIsReported)
        {
            uint32_t  tStates = 0;



            CheckStep ({ 0x00 }, "I0100 F0100 ");
            m_list.text.clear();
            m_cpu.SetAccessSink (nullptr);

            (void) m_cpu.Step (tStates);

            Assert::AreEqual (std::string(), m_list.text);
        }
    };
}
