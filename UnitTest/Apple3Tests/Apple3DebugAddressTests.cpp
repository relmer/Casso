#include "Pch.h"

#include "Debugger/AppleWinFormatter.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugMemoryView.h"
#include "Debugger/IDebugTarget.h"
#include "Machines/Apple3/Apple3System.h"
#include "Shell/MachineHost.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3DebugAddressTests
//
//  The debugger's access to the Apple ///'s fixed spaces through
//  DebugMemoryView: any installed bank, the system bank and the ROM,
//  whatever the registers select and without changing them, and the
//  current view resolved to the space the registers map there.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Apple3DebugAddressTests)
{
public:

    static constexpr Byte  kRomFill  = 0xA5;
    static constexpr Byte  kValue    = 0x3C;
    static constexpr Byte  kZeroPage = 0x1A;


    //  A machine with a 128K Apple /// and a recognizable ROM.
    struct Rig
    {
        MachineHost        host;
        Apple3System     * apple3 = nullptr;
        DebugMemoryView    view   { host };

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

        Apple3Mmu & Mmu() { return apple3->GetMmu(); }
    };


    TEST_METHOD (Bank_ReadsAndWritesAnyInstalledBank)
    {
        Rig   rig;
        Byte  value = 0;



        rig.Mmu().SetBank (0);

        Assert::IsTrue   (rig.view.TryPoke (DebugAddress::MakeBank (2, 0x3000), kValue));
        Assert::AreEqual (kValue, rig.Mmu().PeekPhysical (2, 0x1000));
        Assert::IsTrue   (rig.view.TryPeek (DebugAddress::MakeBank (2, 0x3000), value));
        Assert::AreEqual (kValue, value);
        Assert::AreEqual ((Byte) 0, rig.Mmu().GetBank(), L"bank register");
    }


    TEST_METHOD (Bank_OutsideSwitchedRegionOrAbsent_Fails)
    {
        Rig   rig;
        Byte  value = 0;



        Assert::IsFalse (rig.view.TryPeek (DebugAddress::MakeBank (1, 0xA000), value), L"outside $2000-$9FFF");
        Assert::IsFalse (rig.view.TryPeek (DebugAddress::MakeBank (5, 0x3000), value), L"absent bank");
        Assert::IsFalse (rig.view.TryPoke (DebugAddress::MakeBank (5, 0x3000), kValue), L"absent bank");
    }


    TEST_METHOD (System_ReadsAndWritesBothParts)
    {
        Rig   rig;
        Byte  value = 0;



        Assert::IsTrue   (rig.view.TryPoke (DebugAddress::MakeSystem (0x1000), kValue));
        Assert::IsTrue   (rig.view.TryPoke (DebugAddress::MakeSystem (0xB000), (Byte) (kValue + 1)));
        Assert::AreEqual (kValue,               rig.Mmu().PeekSystem (0x1000));
        Assert::AreEqual ((Byte) (kValue + 1),  rig.Mmu().PeekSystem (0xB000));
        Assert::IsTrue   (rig.view.TryPeek (DebugAddress::MakeSystem (0xB000), value));
        Assert::AreEqual ((Byte) (kValue + 1),  value);
        Assert::IsFalse  (rig.view.TryPeek (DebugAddress::MakeSystem (0x3000), value), L"switched region");
    }


    TEST_METHOD (Rom_ReadsWhileDeselected_PatchOnly)
    {
        Rig           rig;
        Byte          value  = 0;
        MemoryRegion  region = MemoryRegion::MainRam;



        rig.Mmu().SetEnvironment (0);

        Assert::IsTrue   (rig.view.TryPeek (DebugAddress::MakeRom (0xF010), value));
        Assert::AreEqual (kRomFill, value);
        Assert::IsFalse  (rig.view.TryPeek (DebugAddress::MakeRom (0xE000), value), L"below the ROM");
        Assert::IsFalse  (rig.view.TryPoke (DebugAddress::MakeRom (0xF010), kValue), L"poke");
        Assert::IsTrue   (rig.view.TryPatch (DebugAddress::MakeRom (0xF010), kValue), L"patch");

        rig.Mmu().SetEnvironment (Apple3Mmu::kEnvRomSelect);
        Assert::AreEqual (kValue, rig.host.GetMemoryBus().ReadByte (0xF010));

        Assert::IsTrue (rig.view.TryGetRegion (DebugAddress::MakeRom (0xF010), region));
        Assert::IsTrue (region == MemoryRegion::Rom);
    }


    TEST_METHOD (ResolveCurrentView_FollowsTheRegisters)
    {
        Rig  rig;



        rig.Mmu().SetBank (2);
        rig.Mmu().SetZeroPage (kZeroPage);
        rig.Mmu().SetEnvironment (Apple3Mmu::kEnvRomSelect | Apple3Mmu::kEnvPrimaryStack);

        Assert::IsTrue (rig.view.ResolveCurrentView (0x3000) == DebugAddress::MakeBank (2, 0x3000), L"$3000");
        Assert::IsTrue (rig.view.ResolveCurrentView (0xB000) == DebugAddress::MakeSystem (0xB000),  L"$B000");
        Assert::IsTrue (rig.view.ResolveCurrentView (0xF000) == DebugAddress::MakeRom (0xF000),     L"$F000");
        Assert::IsTrue (rig.view.ResolveCurrentView (0xFFC4) == DebugAddress::MakeSystem (0xFFC4),  L"$FFC4");
        Assert::IsTrue (rig.view.ResolveCurrentView (0x0050) == DebugAddress::MakeSystem (0x1A50),  L"zero page");
        Assert::IsTrue (rig.view.ResolveCurrentView (0x0150) == DebugAddress::MakeSystem (0x0150),  L"primary stack");
    }


    TEST_METHOD (GetSpaces_ListsInstalledBanksSystemAndRom)
    {
        Rig                            rig;
        std::vector<DebugMemorySpace>  spaces;
        std::vector<std::string>       words;



        rig.view.GetSpaces (spaces);

        for (const DebugMemorySpace & space : spaces)
        {
            words.push_back (std::format ("{} {:04X}-{:04X}", space.word, space.first, space.last));
        }

        Assert::IsTrue (words == std::vector<std::string> { "BANK0 2000-9FFF", "BANK1 2000-9FFF", "BANK2 2000-9FFF",
                                                            "SYSTEM 0000-1FFF", "SYSTEM A000-FFFF", "ROM F000-FFFF" });
    }


    TEST_METHOD (TrySelectSpace_ReadsTheBankWithItsOwnRegion)
    {
        Rig   rig;
        Byte  value = 0;



        rig.Mmu().SetBank (0);
        Assert::IsTrue (rig.view.TryPoke (DebugAddress::MakeBank (2, 0x3000), kValue));

        Assert::IsTrue   (rig.view.TrySelectSpace ("BANK2"));
        Assert::IsTrue   (rig.view.TryPeek ((Word) 0x3000, value));
        Assert::AreEqual (kValue, value);
        Assert::AreEqual (std::string ("BANK2:"), AppleWinFormatter::GetBankPrefix (rig.view.GetRegion (0x3000), ':'));

        Assert::IsTrue   (rig.view.TrySelectSpace ("SYSTEM"));
        Assert::AreEqual (std::string ("SYSTEM/"), AppleWinFormatter::GetBankPrefix (rig.view.GetRegion (0xB000), '/'));

        Assert::IsTrue   (rig.view.TrySelectSpace (std::string()));
        Assert::AreEqual (std::string(), AppleWinFormatter::GetBankPrefix (rig.view.GetRegion (0x3000), ':'), L"the current view has no prefix");
    }


    TEST_METHOD (TrySelectSpace_AbsentBankOrOtherMachinesWordsFail)
    {
        Rig  rig;



        Assert::IsFalse (rig.view.TrySelectSpace ("BANK5"), L"128K has banks 0 to 2");
        Assert::IsFalse (rig.view.TrySelectSpace ("AUX"));
        Assert::IsFalse (rig.view.TrySelectSpace ("LC1"));
    }


    TEST_METHOD (TrySelectSpace_RomTakesAPatchButNotAPoke)
    {
        Rig   rig;
        Byte  value = 0;



        Assert::IsTrue   (rig.view.TrySelectSpace ("ROM"));
        Assert::IsTrue   (rig.view.TryPeek ((Word) 0xF010, value));
        Assert::AreEqual (kRomFill, value);
        Assert::IsFalse  (rig.view.TryPoke ((Word) 0xF010, kValue));
        Assert::IsTrue   (rig.view.TryPatch ((Word) 0xF010, kValue));
        Assert::IsTrue   (rig.view.TryPeek ((Word) 0xF010, value));
        Assert::AreEqual (kValue, value);
    }
};
