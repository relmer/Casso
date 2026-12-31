#include "Pch.h"

#include "Debugger/Reply.h"
#include "Machines/Apple3/Apple3DebugRegisters.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugRegistersTests
//
//  E, B and Z as the debugger reads and sets them: through the VIA outputs,
//  so the memory map and the VIAs match, and the description of each one's
//  bits.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3DebugRegistersTests)
{
public:

    static constexpr Byte  kRomFill = 0xA5;


    struct Rig
    {
        MachineHost      host;
        Apple3System   * apple3 = nullptr;

        Rig()
        {
            auto               system = std::make_unique<Apple3System> (host.GetMemoryBus());
            std::vector<Byte>  rom (Apple3Mmu::kRomBytes, kRomFill);
            HRESULT            hr     = S_OK;



            hr = system->Initialize (host.GetInterruptController(), Apple3Mmu::kRam128K, rom);
            Assert::AreEqual (S_OK, hr);

            apple3 = system.get();
            host.SetApple3 (std::move (system));
        }
    };


    TEST_METHOD (GetRegisters_ListsEBAndZFromTheMemoryMap)
    {
        Rig                                rig;
        std::vector<DebugMachineRegister>  registers;



        rig.apple3->GetMmu().SetEnvironment (0x77);
        rig.apple3->GetMmu().SetBank        (0x01);
        rig.apple3->GetMmu().SetZeroPage    (0x1A);

        Apple3DebugRegisters::GetRegisters (*rig.apple3, registers);

        Assert::AreEqual ((size_t) 3, registers.size());
        Assert::AreEqual (std::string ("E"), registers[0].name);
        Assert::AreEqual ((int) 0x77,        (int) registers[0].value);
        Assert::AreEqual (std::string ("B"), registers[1].name);
        Assert::AreEqual ((int) 0x01,        (int) registers[1].value);
        Assert::AreEqual (std::string ("Z"), registers[2].name);
        Assert::AreEqual ((int) 0x1A,        (int) registers[2].value);
        Assert::IsFalse  (registers[0].bits.empty());
    }


    TEST_METHOD (SetEnvironment_MapsMemoryAgainAndDrivesTheVia)
    {
        static constexpr Byte  kRomOn  = 0x73;
        static constexpr Byte  kRomOff = 0x72;
        static constexpr Byte  kRam    = 0x12;
        Rig                    rig;
        Apple3Mmu            & mmu     = rig.apple3->GetMmu();
        Via6522              & d       = rig.apple3->GetVias().GetD();



        d.WriteRegister (0x03, 0xFF);

        Assert::IsTrue   (Apple3DebugRegisters::TrySetRegister (*rig.apple3, "E", kRomOff));
        Assert::AreEqual ((int) kRomOff, (int) mmu.GetEnvironment());
        mmu.Write (0xF000, kRam);
        Assert::AreEqual ((int) kRam, (int) mmu.Read (0xF000));

        Assert::IsTrue   (Apple3DebugRegisters::TrySetRegister (*rig.apple3, "E", kRomOn));
        Assert::AreEqual ((int) kRomOn,   (int) mmu.GetEnvironment());
        Assert::AreEqual ((int) kRomOn,   (int) d.GetOra());
        Assert::AreEqual ((int) kRomFill, (int) mmu.Read (0xF000));
    }


    TEST_METHOD (SetBankAndZeroPage_DriveTheVias)
    {
        Rig        rig;
        Via6522  & d   = rig.apple3->GetVias().GetD();
        Via6522  & e   = rig.apple3->GetVias().GetE();



        d.WriteRegister (0x02, 0xFF);
        e.WriteRegister (0x03, 0x0F);

        Assert::IsTrue   (Apple3DebugRegisters::TrySetRegister (*rig.apple3, "B", 0x02));
        Assert::IsTrue   (Apple3DebugRegisters::TrySetRegister (*rig.apple3, "Z", 0x18));
        Assert::AreEqual ((int) 0x02, (int) rig.apple3->GetMmu().GetBank());
        Assert::AreEqual ((int) 0x18, (int) rig.apple3->GetMmu().GetZeroPage());
        Assert::AreEqual ((int) 0x18, (int) d.GetOrb());
        Assert::IsFalse  (Apple3DebugRegisters::TrySetRegister (*rig.apple3, "Q", 0x00));
    }


    TEST_METHOD (DescribeEnvironment_ListsEachBit)
    {
        std::string  text = Apple3DebugRegisters::DescribeEnvironment (0x77);



        Assert::AreEqual (std::string ("Environment register $77\n"
                                       "Bit 7 = 0: Full speed\n"
                                       "Bit 6 = 1: I/O at $C000-$CFFF\n"
                                       "Bit 5 = 1: Video on\n"
                                       "Bit 4 = 1: Reset key on\n"
                                       "Bit 3 = 0: $C000-$FFFF writable\n"
                                       "Bit 2 = 1: Primary stack, page $01\n"
                                       "Bit 1 = 1: ROM select 2 on\n"
                                       "Bit 0 = 1: ROM at $F000-$FFFF"), text);
    }


    TEST_METHOD (DescribeBank_ReportsABankNotInstalled)
    {
        Assert::AreEqual (std::string ("Bank register $01\nBank 1 at $2000-$9FFF"), Apple3DebugRegisters::DescribeBank (0x01, 3));
        Assert::IsTrue   (Apple3DebugRegisters::DescribeBank (0x05, 3).find ("Not installed") != std::string::npos);
    }


    TEST_METHOD (DescribeZeroPage_ListsThePagesItSelects)
    {
        Assert::AreEqual (std::string ("Zero page register $18\nZero page at $1800\nAlternate stack at $1900\n"
                                       "Extension page at $1400\nEnhanced indirect addressing on"),
                          Apple3DebugRegisters::DescribeZeroPage (0x18));
        Assert::IsTrue   (Apple3DebugRegisters::DescribeZeroPage (0x00).find ("addressing off") != std::string::npos);
    }
};
