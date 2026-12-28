#include "Pch.h"

#include "Ui/Settings/MachineKeyRows.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MachineKeyRowsTests
//
//  The fixed keys listed for a machine. A row for a key the machine doesn't have
//  would send the user looking for a fault in the emulator, so its absence is
//  tested too.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MachineKeyRowsTests)
{
public:

    static MachineKeyFacts MakeTwoPlus() { return { .displayName = L"Apple ][+", .hasAppleKeys = false, .hasGamePort = true }; }
    static MachineKeyFacts MakeTwoe()    { return { .displayName = L"Apple //e", .hasAppleKeys = true,  .hasGamePort = true }; }


    static std::wstring FindAppleKey (const std::vector<MachineKeyRow> & rows, const std::wstring & pcKey)
    {
        auto  row = std::ranges::find (rows, pcKey, &MachineKeyRow::pcKey);



        return (row != rows.end()) ? row->appleKey : std::wstring();
    }


    TEST_METHOD (AMachineWithAGamePort_HasTheJoystickRows)
    {
        for (const MachineKeyFacts & machine : { MakeTwoPlus(), MakeTwoe() })
        {
            std::vector<MachineKeyRow>  rows = MachineKeyRows::Build (machine, MachineKeys());



            Assert::AreEqual ((size_t) 3, rows.size());
            Assert::AreEqual (std::wstring (L"Left arrow, the Apple's backspace"),             FindAppleKey (rows, L"Backspace"));
            Assert::AreEqual (std::wstring (L"Joystick, in joystick mode"),                    FindAppleKey (rows, L"Arrow keys"));
            Assert::AreEqual (std::wstring (L"Buttons 0 and 1, in joystick mode"), FindAppleKey (rows, L"Left Alt / Right Alt"));
        }
    }


    TEST_METHOD (NoGamePort_HasNoJoystickRows)
    {
        MachineKeyFacts             machine = MakeTwoe();
        std::vector<MachineKeyRow>  rows;



        machine.hasGamePort = false;
        rows                = MachineKeyRows::Build (machine, MachineKeys());

        Assert::AreEqual ((size_t) 1, rows.size());
        Assert::AreEqual (std::wstring (L"Backspace"), rows[0].pcKey);
    }


    TEST_METHOD (AChangedAppleKey_IsInTheRow)
    {
        MachineKeys  keys;



        keys.SetAppleKey (AppleKeyFamily::AppleII, AppleKeyId::Closed, AppleKeyChoice::Menu);

        Assert::IsFalse (FindAppleKey (MachineKeyRows::Build (MakeTwoe(), keys), L"Left Alt / Menu").empty());
    }


    TEST_METHOD (NoRow_IsForAKeyWithTheSameName)
    {
        for (const MachineKeyFacts & machine : { MakeTwoPlus(), MakeTwoe() })
        {
            for (const MachineKeyRow & row : MachineKeyRows::Build (machine, MachineKeys()))
            {
                Assert::AreNotEqual (row.pcKey, row.appleKey);
                Assert::IsFalse     (row.pcKey.empty());
            }
        }
    }
};
