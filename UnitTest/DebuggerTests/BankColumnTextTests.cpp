#include "Pch.h"

#include "Ui/Debugger/BankColumnText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BankColumnTextTests
//
//  The Bank column's text: the space's word for an address in a fixed
//  space, "All banks" for one in the current view inside the switched
//  region, and nothing outside it.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BankColumnTextTests)
    {
    public:

        TEST_METHOD (FixedSpacesAreTheirWords)
        {
            Assert::AreEqual (std::string ("BANK2"),  BankColumnText::Format (DebugAddress::MakeBank (2, 0x3000),   0x3000, 0x3000));
            Assert::AreEqual (std::string ("BANKE"),  BankColumnText::Format (DebugAddress::MakeBank (0x0E, 0x9000), 0x9000, 0x9000));
            Assert::AreEqual (std::string ("SYSTEM"), BankColumnText::Format (DebugAddress::MakeSystem (0xA000),    0xA000, 0xA000));
            Assert::AreEqual (std::string ("ROM"),    BankColumnText::Format (DebugAddress::MakeRom (0xF000),       0xF000, 0xF000));
        }


        TEST_METHOD (CurrentViewInTheSwitchedRegionIsAllBanks)
        {
            Assert::AreEqual (std::string ("All banks"), BankColumnText::Format (DebugAddress(), 0x2000, 0x2000));
            Assert::AreEqual (std::string ("All banks"), BankColumnText::Format (DebugAddress(), 0x1F00, 0x2000), L"a range reaching into it");
            Assert::AreEqual (std::string ("All banks"), BankColumnText::Format (DebugAddress(), 0x9FFF, 0xA000));
        }


        TEST_METHOD (CurrentViewOutsideTheSwitchedRegionIsEmpty)
        {
            Assert::AreEqual (std::string(), BankColumnText::Format (DebugAddress(), 0x0300, 0x0300));
            Assert::AreEqual (std::string(), BankColumnText::Format (DebugAddress(), 0xA000, 0xBFFF));
        }
    };
}
