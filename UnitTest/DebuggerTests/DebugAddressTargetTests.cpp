#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugMemoryView.h"
#include "MockDebugTarget.h"
#include "Shell/MachineHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugAddressTargetTests
//
//  The DebugAddress forms of the target's memory access on a machine without
//  banks: the current view reads and writes what the Word forms do, and every
//  other space fails.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DebugAddressTargetTests)
    {
    public:

        static constexpr Word  kRamAddress = 0x3000;
        static constexpr Word  kRomAddress = 0xF000;
        static constexpr Byte  kValue      = 0x5C;


        TEST_METHOD (CurrentView_ReadsAndWritesAsWordForms)
        {
            MockDebugTarget    mock;
            IDebugTarget     & target = mock;
            Byte               value  = 0;
            MemoryRegion       region = MemoryRegion::Io;



            Assert::IsTrue   (target.TryPoke (DebugAddress (kRamAddress), kValue));
            Assert::AreEqual (kValue, mock.memory[kRamAddress]);

            Assert::IsTrue   (target.TryPeek (DebugAddress (kRamAddress), value));
            Assert::AreEqual (kValue, value);

            Assert::IsTrue   (target.TryPatch (DebugAddress (kRomAddress), kValue));
            Assert::AreEqual (kValue, mock.memory[kRomAddress]);

            Assert::IsTrue   (target.TryGetRegion (DebugAddress (kRomAddress), region));
            Assert::IsTrue   (region == MemoryRegion::Rom);
        }


        TEST_METHOD (OtherSpaces_FailWithoutBanks)
        {
            MockDebugTarget       mock;
            IDebugTarget        & target      = mock;
            Byte                  value       = 0;
            MemoryRegion          region      = MemoryRegion::Io;
            const DebugAddress    addresses[] ={ DebugAddress::MakeBank (1, kRamAddress), DebugAddress::MakeSystem (kRamAddress), DebugAddress::MakeRom (kRomAddress) };



            for (const DebugAddress & address : addresses)
            {
                std::wstring  where = TextOf (address);



                Assert::IsFalse (target.TryPeek      (address, value),  where.c_str());
                Assert::IsFalse (target.TryPoke      (address, kValue), where.c_str());
                Assert::IsFalse (target.TryPatch     (address, kValue), where.c_str());
                Assert::IsFalse (target.TryGetRegion (address, region), where.c_str());
            }

            Assert::AreEqual ((Byte) 0, mock.memory[kRamAddress]);
            Assert::AreEqual ((Byte) 0, mock.memory[kRomAddress]);
        }


        TEST_METHOD (ResolveCurrentView_ReturnsCurrentViewWithoutBanks)
        {
            MockDebugTarget  mock;
            IDebugTarget   & target = mock;



            Assert::IsTrue (target.ResolveCurrentView (kRamAddress) == DebugAddress (kRamAddress));
        }


        TEST_METHOD (MemoryView_OtherSpacesFailWithoutBanks)
        {
            MachineHost         host;
            DebugMemoryView     view (host);
            Byte                value  = 0;
            MemoryRegion        region = MemoryRegion::Io;
            const DebugAddress  bank   = DebugAddress::MakeBank (1, kRamAddress);



            Assert::IsFalse (view.TryPeek      (bank, value));
            Assert::IsFalse (view.TryPoke      (bank, kValue));
            Assert::IsFalse (view.TryPatch     (bank, kValue));
            Assert::IsFalse (view.TryGetRegion (bank, region));
            Assert::IsTrue  (view.ResolveCurrentView (kRamAddress) == DebugAddress (kRamAddress));
        }


        static std::wstring TextOf (const DebugAddress & address)
        {
            return TextEncoding::NarrowToWide (address.Format (DebugAddress::kColon));
        }
    };
}
