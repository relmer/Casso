#include "Pch.h"
#include "../EhmTestHelper.h"
#include "../FileTypes/Ultima3DiskBuilder.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "CassoExplorer/Model/UltimaInventory.h"
#include "CassoExplorer/Model/UltimaItemPicker.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaInventoryTests
//
//  The items of ROB on an Ultima III disk, in the list of what is carried and
//  in the dialog that adds items.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaInventoryTests)
{
public:

    using Id = UltimaField::Id;

    static constexpr size_t  kRob       = 1;
    static constexpr size_t  kRobAt     = Ultima3DiskBuilder::kMembersAt;
    static constexpr size_t  kArmorAt   = kRobAt + 0x28;
    static constexpr size_t  kWeaponAt  = kRobAt + 0x30;
    static constexpr int     kDagger    = 1;
    static constexpr int     kMace      = 2;
    static constexpr int     kSling     = 3;

    //  A dagger that is equipped, two maces, and no other item.
    static std::vector<Byte> MakeDisk()
    {
        std::vector<Byte>  disk = Ultima3DiskBuilder::MakeDisk();

        std::fill_n (disk.begin() + kRobAt + 0x0F, 1, (Byte) 0);
        std::fill_n (disk.begin() + kRobAt + 0x25, 3, (Byte) 0);
        std::fill_n (disk.begin() + kArmorAt,      8, (Byte) 0);
        std::fill_n (disk.begin() + kWeaponAt,    16, (Byte) 0);

        disk[kWeaponAt]           = (Byte) kDagger;
        disk[kWeaponAt + kDagger] = 1;
        disk[kWeaponAt + kMace]   = 2;

        return disk;
    }

    static UltimaField GetField (const UltimaEditSession & session, Id id, int index = 0)
    {
        return session.GetEdit (kRob).Find (id, index)->field;
    }

    static std::wstring GetText (const std::vector<UltimaItemRow> & rows)
    {
        std::wstring  text;

        for (const UltimaItemRow & row : rows)
        {
            text += row.field.has_value() ? std::format (L"{}={} ", row.text, row.count) : std::format (L"[{}] ", row.text);
        }

        return text;
    }

    static std::wstring GetCarried (const UltimaEditSession & session)
    {
        return GetText (UltimaInventory::GetCarriedRows (session.GetEdit (kRob)));
    }

    TEST_METHOD (OnlyWhatIsCarriedIsListed)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));

        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 Mace=2 "), GetCarried (session));
    }

    TEST_METHOD (AnItemLoweredTo0IsListedAndMutedUntilTheEditorCloses)
    {
        UltimaGameTables            tables;
        UltimaEditSession           session (tables);
        std::vector<UltimaItemRow>  rows;

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));

        session.SetNumber (kRob, GetField (session, Id::Weapon, kMace), L"0");
        session.SetNumber (kRob, GetField (session, Id::Gem), L"5");
        session.SetNumber (kRob, GetField (session, Id::Gem), L"0");
        rows = UltimaInventory::GetCarriedRows (session.GetEdit (kRob));

        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 Mace=0 [Items] Gems=0 "), GetText (rows));
        Assert::IsFalse  (rows[1].isMuted);
        Assert::IsTrue   (rows[2].isMuted);

        session.UndoChanges (kRob);
        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 Mace=2 "), GetCarried (session));
    }

    TEST_METHOD (AnItemLoweredTo0IsNotListedWhenTheDiskIsOpenedAgain)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaEditSession  again   (tables);
        std::vector<Byte>  sectors;

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));
        session.SetNumber (kRob, GetField (session, Id::Weapon, kMace), L"0");
        AssertSucceeded (session.BuildSectors (sectors));
        AssertSucceeded (again.Open (sectors, L"player.dsk"));

        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 "), GetCarried (again));
    }

    TEST_METHOD (EquippingAnItemThatIsNotCarriedAddsOne)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));

        session.SetEquipped (kRob, GetField (session, Id::EquippedWeapon), kSling);
        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 Mace=2 Sling=1 "), GetCarried (session));
        Assert::IsTrue   (session.Validate (kRob).empty());

        session.SetEquipped (kRob, GetField (session, Id::EquippedWeapon), kMace);
        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 Mace=2 "), GetCarried (session), L"the sling it added is removed");
    }

    TEST_METHOD (AnEquippedItemWithACountOf0IsNoLongerEquipped)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaField        count;

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));
        count = GetField (session, Id::Weapon, kDagger);

        session.RemoveEmptyEquipment (kRob, count);
        Assert::AreEqual ((int64_t) kDagger, session.GetEdit (kRob).Find (Id::EquippedWeapon)->edited);

        session.SetNumber            (kRob, count, L"0");
        session.RemoveEmptyEquipment (kRob, count);
        Assert::AreEqual ((int64_t) 0, session.GetEdit (kRob).Find (Id::EquippedWeapon)->edited);
        Assert::IsTrue   (session.Validate (kRob).empty());
    }

    TEST_METHOD (ThePickerHasEveryItemAndFiltersInAnyCase)
    {
        UltimaGameTables    tables;
        UltimaEditSession   session (tables);

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));

        UltimaItemPicker  picker (session, kRob);

        Assert::AreEqual ((size_t) 3, (size_t) std::ranges::count_if (picker.GetRows (L""), [] (const UltimaItemRow & row) { return !row.field.has_value(); }));
        Assert::AreEqual (std::wstring (L"[Items] Gems=0 "), GetText (picker.GetRows (L"GEM")));
        Assert::IsTrue   (picker.GetRows (L"no such item").empty());
    }

    TEST_METHOD (ThePickerChangesTheEntryOnlyWhenApplied)
    {
        UltimaGameTables    tables;
        UltimaEditSession   session (tables);

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));

        UltimaItemPicker  picker (session, kRob);

        Assert::IsFalse (picker.CanApply());
        picker.SetCount (GetField (session, Id::Gem), L"7");
        Assert::IsTrue  (picker.CanApply());
        Assert::IsFalse (session.GetEdit (kRob).IsChanged());

        picker.Apply (session);
        Assert::AreEqual (std::wstring (L"[Weapons] Dagger=1 Mace=2 [Items] Gems=7 "), GetCarried (session));
    }

    TEST_METHOD (ThePickerHasAMessageForACountOutOfRange)
    {
        UltimaGameTables    tables;
        UltimaEditSession   session (tables);

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));

        UltimaItemPicker  picker (session, kRob);

        picker.SetCount (GetField (session, Id::Gem), L"100");
        Assert::AreEqual (std::wstring (L"Gems: enter a count from 0 to 99."), picker.GetMessage());
        Assert::IsFalse  (picker.CanApply());

        picker.SetCount (GetField (session, Id::Gem), L"");
        Assert::IsFalse  (picker.CanApply());

        picker.SetCount (GetField (session, Id::Gem), L"99");
        Assert::IsTrue   (picker.GetMessage().empty());
        Assert::IsTrue   (picker.CanApply());
    }

    TEST_METHOD (ANameInCapitalsIsDisplayedInMixedCaseAndWrittenInCapitals)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);

        AssertSucceeded (session.Open (MakeDisk(), L"player.dsk"));
        Assert::AreEqual (std::wstring (L"Rob"), session.GetName (kRob));

        session.SetName (kRob, L"Rob");
        Assert::IsFalse  (session.GetEdit (kRob).IsChanged());

        session.SetName (kRob, L"Robin");
        Assert::AreEqual (std::wstring (L"Robin"), session.GetName (kRob));
        Assert::AreEqual (std::wstring (L"ROBIN"), session.GetEdit (kRob).Find (Id::Name)->editedText);
    }

    TEST_METHOD (ANameWithALowercaseLetterIsAsOnTheDisk)
    {
        Assert::AreEqual (std::wstring (L"Sir Rob"), UltimaSavedGame::GetDisplayName (L"SIR ROB"));
        Assert::AreEqual (std::wstring (L"McROB"),   UltimaSavedGame::GetDisplayName (L"McROB"));
        Assert::AreEqual (std::wstring(),            UltimaSavedGame::GetDisplayName (L""));
    }
};
