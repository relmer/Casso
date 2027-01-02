#include "Pch.h"
#include "../EhmTestHelper.h"
#include "UltimaEditSessionFixture.h"
#include "../FileTypes/Ultima1981DiskBuilder.h"
#include "../FileTypes/Ultima1DiskBuilder.h"
#include "../FileTypes/Ultima2DiskBuilder.h"
#include "../FileTypes/Ultima3DiskBuilder.h"
#include "../FileTypes/Ultima4DiskBuilder.h"
#include "../FileTypes/Ultima5DiskBuilder.h"
#include "CassoExplorer/Model/UltimaEditSession.h"
#include "Machines/Apple2/Common/IUltimaGameTables.h"
#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima2Save.h"
#include "Machines/Apple2/Common/Ultima3Save.h"
#include "Machines/Apple2/Common/Ultima4Save.h"
#include "Machines/Apple2/Common/Ultima5Items.h"
#include "Machines/Apple2/Common/Ultima5Save.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"
#include "Machines/Apple2/Common/UltimaRules.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaEditSessionGameTests
//
//  What an edit session does in one game only, and the party: the level, the
//  safe place, and the party's members.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaEditSessionGameTests), public UltimaEditSessionFixture
{
public:

    TEST_METHOD (AnUltima4CompanionWhoHasntJoinedIsReadOnly)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        OpenUltima4 (session);

        AssertEntry     (session, 1, Kind::Member, L"JAMES");
        AssertEntry     (session, 2, Kind::Other,  L"MARIAH");
        Assert::IsFalse (session.GetEdit (1).IsLocked());
        Assert::IsTrue  (session.GetEdit (2).IsLocked());

        for (const UltimaField & field : session.GetEdit (2).GetFields())
        {
            Assert::IsTrue (session.GetEdit (2).IsReadOnly (field), field.label);
        }

        session.SetName   (2, L"KATRINA");
        session.SetStatus (2, L'D');
        session.SetChoice (2, GetField (session, 2, Id::EquippedWeapon), 5);
        SetNumber (session, 2, Id::Attribute, L"40");

        Assert::IsFalse (session.GetEdit (2).IsChanged());
    }


    TEST_METHOD (AnUltima4MembersLevelIsTheHundredsOfTheMostHitPoints)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        OpenUltima4 (session);

        Assert::AreEqual (3, *session.GetLevel (1));
        Assert::AreEqual (std::wstring (L"Bard"),   session.GetEntries()[1].className);
        Assert::AreEqual (std::wstring (L"male"),   session.GetEntries()[1].sex);
        Assert::AreEqual (std::wstring (L"female"), session.GetEntries()[2].sex);
        Assert::AreEqual ((int64_t) 16, session.GetEdit (1).GetMost (GetField (session, 1, Id::MagicPoints)), L"a bard's intelligence");
    }


    TEST_METHOD (AnUltima4VirtueIsANumberOrAvatar)
    {
        UltimaGameTables    tables;
        UltimaEditSession   session (tables);
        UltimaField         honesty;
        const wchar_t     * message = L"Enter each virtue from 1 to 99, or check Avatar.";



        OpenUltima4 (session);
        honesty = GetField (session, kParty, Id::Virtue);

        session.SetAvatar (kParty, honesty, true);
        Assert::AreEqual  ((int64_t) 0, GetValue (session, kParty, Id::Virtue));
        AssertValid       (session, kParty);

        session.SetAvatar (kParty, honesty, false);
        Assert::AreEqual  ((int64_t) 50, GetValue (session, kParty, Id::Virtue), L"the number on the disk");

        SetNumber     (session, kParty, Id::Virtue, L"0");
        AssertProblem (session, kParty, Id::Virtue, message);
        SetNumber     (session, kParty, Id::Virtue, L"");
        AssertProblem (session, kParty, Id::Virtue, message);
        SetNumber     (session, kParty, Id::Virtue, L"100");
        AssertProblem (session, kParty, Id::Virtue, message);
        SetNumber     (session, kParty, Id::Virtue, L"99");
        AssertValid   (session, kParty);
        Assert::IsTrue (session.CanCommit());
    }


    TEST_METHOD (AnUltima4VirtueCompleteOnTheDiskIs99WhenItsAvatarIsCleared)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();



        roster[0x100] = 0;
        Open (session, Ultima4DiskBuilder::MakeDisk (roster, 1));

        AssertValid       (session, kParty);
        session.SetAvatar (kParty, GetField (session, kParty, Id::Virtue), false);
        Assert::AreEqual  ((int64_t) 99, GetValue (session, kParty, Id::Virtue));
    }


    TEST_METHOD (Ultima4HasAWarningForEachCombinationTheGameCantProduce)
    {
        UltimaGameTables     tables;
        UltimaEditSession    session (tables);
        const std::wstring   order   = L"The bell, book, and candle are used in that order in the game.";
        const std::wstring   rune    = L"The party is an Avatar in Honesty without its rune. The game can't produce this.";
        const std::wstring   members = L"In the game, a party can't have more members than the first character's level.";



        OpenUltima4 (session);
        Assert::IsTrue (session.GetWarnings (kParty).empty());

        session.SetAvatar (kParty, GetField (session, kParty, Id::Virtue), true);
        Assert::IsTrue    (session.GetWarnings (kParty) == std::vector<std::wstring> { rune });
        session.SetFlag   (kParty, GetField (session, kParty, Id::Rune), true);
        Assert::IsTrue    (session.GetWarnings (kParty).empty());

        session.SetChoice (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kCandle), 0x11);
        Assert::IsTrue    (session.GetWarnings (kParty) == std::vector<std::wstring> { order });
        session.SetChoice (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kBook), 0x22);
        Assert::IsTrue    (session.GetWarnings (kParty) == std::vector<std::wstring> { order });
        session.SetChoice (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kBell), 0x44);
        Assert::IsTrue    (session.GetWarnings (kParty).empty());
        Assert::IsTrue    (session.CanCommit());

        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();
        roster[0x1A] = 0x01;
        Open (session, Ultima4DiskBuilder::MakeDisk (roster, 2));
        Assert::IsTrue (session.GetWarnings (kParty) == std::vector<std::wstring> { members });
    }


    TEST_METHOD (AnUltima4QuestItemHasThreeStates)
    {
        UltimaGameTables                           tables;
        UltimaEditSession                          session (tables);
        std::vector<std::pair<int, std::wstring>>  bell  = { { 0, L"None" }, { 0x04, L"In the party" }, { 0x44, L"Used" } };
        std::vector<std::pair<int, std::wstring>>  skull = { { 0, L"None" }, { 0x01, L"In the party" }, { 0xFF, L"Used" } };



        OpenUltima4 (session);

        Assert::IsTrue (session.GetChoices (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kBell))  == bell);
        Assert::IsTrue (session.GetChoices (kParty, GetField (session, kParty, Id::QuestItem, Ultima4Save::kSkull)) == skull);
    }


    TEST_METHOD (AnUltima4EquippedItemCanHaveACountOf0)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        OpenUltima4 (session);

        session.SetChoice (1, GetField (session, 1, Id::EquippedWeapon), 15);
        Assert::AreEqual  ((int64_t) 0, GetValue (session, kParty, Id::Weapon, 15));
        AssertValid       (session, 1);
        AssertValid       (session, kParty);
        Assert::IsTrue    (session.CanCommit());
    }


    TEST_METHOD (Ultima1sLevelFollowsTheEditedExperience)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));

        Assert::IsFalse  (session.HasParty());
        Assert::AreEqual ((size_t) 1, session.GetEntries().size());
        Assert::AreEqual (std::wstring (L"Dwarf"), session.GetEntries()[0].race);
        Assert::AreEqual (std::wstring (L"Thief"), session.GetEntries()[0].className);
        Assert::AreEqual (1, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"4000");
        Assert::AreEqual (5, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"10000");
        Assert::AreEqual ((size_t) 1, session.Validate (0).size());
        Assert::AreEqual (std::wstring (L"Enter the experience from 0 to 9,999."), session.Validate (0)[0].message);
    }


    TEST_METHOD (AnUltima1EquippedItemNeedsACountOf1)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));
        session.SetNumber (0, GetField (session, 0, Id::Weapon, 1), L"0");

        Assert::AreEqual ((size_t) 1, session.Validate (0).size());
        Assert::AreEqual (std::wstring (L"Dagger is equipped, so its count must be at least 1."), session.Validate (0)[0].message);
        session.RemoveEmptyEquipment (0, GetField (session, 0, Id::Weapon, 1));
        Assert::AreEqual ((int64_t) 0, GetValue (session, 0, Id::EquippedWeapon));
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (AnUltima1ReadiedSpellDoesNotChangeItsCount)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaField        spell;



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));
        spell = GetField (session, 0, Id::ReadiedSpell);

        Assert::AreEqual ((size_t) 11, session.GetChoices (0, spell).size());
        Assert::AreEqual (std::wstring (L"Prayer"), session.GetChoices (0, spell)[0].second);
        session.SetChoice (0, spell, 1);
        Assert::AreEqual ((int64_t) 1, GetValue (session, 0, Id::ReadiedSpell));
        Assert::AreEqual ((int64_t) 0, GetValue (session, 0, Id::Spell, 1));
        Assert::IsTrue   (session.CanCommit());
    }


    TEST_METHOD (Ultima1sPlaceAndVehiclesAreReadOnly)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));

        Assert::IsTrue   (session.GetLocationText (0).ends_with (L" (column 39, row 33)"));
        Assert::AreEqual (std::wstring (L"On foot"), session.GetTransportText (0));
        Assert::AreEqual (std::wstring (L"Horse (1)"), session.GetVehiclesText (0));
        session.SetNumber (0, GetField (session, 0, Id::Vehicle, 1), L"5");
        session.SetNumber (0, GetField (session, 0, Id::Column),     L"5");
        Assert::IsFalse  (session.CanCommit());
    }


    TEST_METHOD (Ultima1981sLevelFollowsTheTimeAndNotTheExperience)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima1981DiskBuilder::MakeFullDisk());

        Assert::AreEqual (std::wstring (L"Dwarf"), session.GetEntries()[0].race);
        Assert::AreEqual (std::wstring (L"Thief"), session.GetEntries()[0].className);
        Assert::AreEqual (3, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"99999");
        session.SetNumber (0, GetField (session, 0, Id::Time),       L"9000");
        Assert::AreEqual (3, *session.GetLevel (0));
        Assert::IsTrue   (session.CanCommit());
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"100000");
        Assert::AreEqual (std::wstring (L"Enter the experience from 0 to 99,999."), session.Validate (0)[0].message);
        Assert::AreEqual (std::wstring (L"The Lands of the Feudal Lords (column 40, row 34)"), session.GetLocationText (0));
        Assert::AreEqual (std::wstring (L"Frigate"), session.GetTransportText (0));
        Assert::IsTrue   (session.GetVehiclesText (0).empty());
    }


    TEST_METHOD (AnUltima1981GoldEditHasNoEffectOnTheFoodsFraction)
    {
        UltimaGameTables     tables;
        UltimaEditSession    session (tables);
        std::vector<Byte>    disk    = Ultima1981DiskBuilder::MakeFullDisk();
        std::vector<Byte>    sectors;
        std::vector<size_t>  places;
        std::vector<size_t>  changed;



        Open (session, disk);
        session.SetNumber (0, GetField (session, 0, Id::Gold), L"99999");
        AssertSucceeded   (session.BuildSectors (sectors));
        Assert::IsTrue    (Ultima1981Save::TryFindRecord (disk, places));

        for (size_t i = 0; i < disk.size(); i++)
        {
            if (disk[i] != sectors[i])
            {
                changed.push_back (i);
            }
        }

        Assert::IsFalse  (changed.empty());
        Assert::IsTrue   (std::ranges::all_of (changed, [&places] (size_t at) { return at >= places[35] && at <= places[39]; }));
        Assert::AreEqual (96.5, Ultima1981Save::ReadFloat (UltimaSavedGame::ReadBytes (sectors, places), Ultima1981Save::kFoodAt));
    }


    TEST_METHOD (AnUltima1981GemIsAddedToASaveWithNone)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaEditSession  again   (tables);
        std::vector<Byte>  sectors;



        Open (session, Ultima1981DiskBuilder::MakeFullDisk());

        Assert::AreEqual  ((int64_t) 0, GetValue (session, 0, Id::Gem, 2));
        session.SetNumber (0, GetField (session, 0, Id::Gem, 2), L"4");
        AssertSucceeded   (session.BuildSectors (sectors));

        Open (again, sectors);
        Assert::AreEqual ((int64_t) 4,    GetValue (again, 0, Id::Gem, 2));
        Assert::AreEqual ((int64_t) 0,    GetValue (again, 0, Id::Gem, 3));
        Assert::AreEqual ((int64_t) 3,    GetValue (again, 0, Id::Spell, 3));
        Assert::AreEqual ((int64_t) 1,    GetValue (again, 0, Id::EquippedArmor));
        Assert::AreEqual ((int64_t) 2500, GetValue (again, 0, Id::Time));
    }


    TEST_METHOD (AnUltima2CharacterIsEdited)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima2DiskBuilder::MakeDisk());

        Assert::IsFalse  (session.HasParty());
        Assert::AreEqual ((size_t) 1, session.GetEntries().size());
        Assert::AreEqual (std::wstring (L"Dwarf"),  session.GetEntries()[0].race);
        Assert::AreEqual (std::wstring (L"Thief"),  session.GetEntries()[0].className);
        Assert::AreEqual (0, *session.GetLevel (0));
        Assert::AreEqual (std::wstring (L"1423 B.C. (column 18, row 20)"), session.GetLocationText (0));
        Assert::AreEqual (std::wstring(), session.GetTransportText (0), L"the names of its transport aren't known");
        session.SetNumber (0, GetField (session, 0, Id::Experience), L"4567");
        Assert::AreEqual (45, *session.GetLevel (0));
        session.SetNumber (0, GetField (session, 0, Id::Item, 7), L"1");
        Assert::IsTrue   (session.CanCommit());
        session.SetNumber (0, GetField (session, 0, Id::Item, 7), L"100");
        Assert::AreEqual (std::wstring (L"Ankh: enter a count from 0 to 99."), session.Validate (0)[0].message);
    }


    TEST_METHOD (AnUltima2ItemHasAWarningForALowAttribute)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima2DiskBuilder::MakeDisk());
        session.SetChoice (0, GetField (session, 0, Id::EquippedWeapon), 4);
        session.SetChoice (0, GetField (session, 0, Id::EquippedArmor),  4);
        Assert::IsTrue   (session.GetWarnings (0).empty());
        session.SetChoice (0, GetField (session, 0, Id::EquippedWeapon), 5);
        session.SetChoice (0, GetField (session, 0, Id::EquippedArmor),  5);

        Assert::AreEqual ((size_t) 2, session.GetWarnings (0).size());
        Assert::AreEqual (std::wstring (L"The character needs a higher agility to use Sword in the game."),     session.GetWarnings (0)[0]);
        Assert::AreEqual (std::wstring (L"The character needs a higher strength to use Reflect in the game."), session.GetWarnings (0)[1]);
        Assert::IsTrue   (session.CanCommit());
        session.SetNumber (0, GetField (session, 0, Id::Attribute, 0), L"30");
        session.SetNumber (0, GetField (session, 0, Id::Attribute, 1), L"30");
        Assert::IsTrue   (session.GetWarnings (0).empty());
    }


    //  IOLO isn't in the party, and is edited as a member is.


    TEST_METHOD (AnUltima5CharacterIsEdited)
    {
        constexpr size_t   kIolo   = 2;
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaEditSession  again   (tables);



        Open (session, Ultima5DiskBuilder::MakeDisk());

        Assert::AreEqual ((size_t) 3, session.GetEntries().size());
        Assert::AreEqual (std::wstring (L"Avatar"), session.GetEntries()[1].className);
        Assert::AreEqual (std::wstring (L"Bard"),   session.GetEntries()[kIolo].className);
        Assert::IsFalse  (session.GetEdit (kIolo).IsLocked());
        Assert::AreEqual (3, *session.GetLevel (kIolo));

        session.SetName   (kIolo, L"Bob");
        session.SetStatus (kIolo, L'C');
        SetNumber (session, kIolo, Id::Attribute,   L"30", UltimaRules::kIntelligence);
        SetNumber (session, kIolo, Id::MagicPoints, L"15");
        SetNumber (session, 0, Id::Food,        L"9999");
        SetNumber (session, 0, Id::SpecialItem, L"1", 3);
        SetNumber (session, 0, Id::Jewelry,     L"2", 47);
        Assert::IsTrue (session.CanCommit());

        Open (again, Build (session));
        Assert::AreEqual (std::wstring (L"Bob"),     again.GetName (kIolo));
        Assert::AreEqual (std::wstring (L"Charmed"), again.GetStatusName ((wchar_t) GetValue (again, kIolo, Id::Status)));
        Assert::AreEqual ((int64_t) 15,   GetValue (again, kIolo, Id::MagicPoints));
        Assert::AreEqual ((int64_t) 9999, GetValue (again, 0, Id::Food));
        Assert::AreEqual ((int64_t) 1,    GetValue (again, 0, Id::SpecialItem, 3));
        Assert::AreEqual ((int64_t) 2,    GetValue (again, 0, Id::Jewelry, 47));

        SetNumber (again, kIolo, Id::MagicPoints, L"16");
        AssertProblem (again, kIolo, Id::MagicPoints, L"Enter the magic points from 0 to 15.");
    }

    //  The chain coif is in the last slot, and an item for an empty place goes
    //  in an empty slot.


    TEST_METHOD (Ultima5sEquipmentIsInAnySlot)
    {
        constexpr int      kHalberd   = 35;
        constexpr int      kMagicAxe  = 39;
        constexpr int      kChainCoif = 2;
        constexpr int      kIronHelm  = 3;
        std::vector<Byte>  roster     = Ultima5DiskBuilder::MakeRoster();
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  after;
        std::vector<Byte>  bytes;
        UltimaSavedGame    save;



        roster[Ultima5Save::kEquipmentAt]     = kMagicAxe;
        roster[Ultima5Save::kEquipmentAt + 5] = kChainCoif;
        Open (session, Ultima5DiskBuilder::MakeDisk (roster));

        Assert::AreEqual ((int64_t) kChainCoif, GetValue (session, 1, Id::Equipment, Ultima5Items::kHelmet));
        Assert::AreEqual ((int64_t) kMagicAxe,  GetValue (session, 1, Id::Equipment, Ultima5Items::kLeftHand));
        Assert::AreEqual (std::wstring (L"None"), session.GetChoices (1, GetField (session, 1, Id::Equipment, Ultima5Items::kRing))[0].second);
        Assert::IsTrue   (session.GetWarnings (1).empty());

        session.SetChoice (1, GetField (session, 1, Id::Equipment, Ultima5Items::kHelmet),    kIronHelm);
        session.SetChoice (1, GetField (session, 1, Id::Equipment, Ultima5Items::kRightHand), kHalberd);
        Assert::AreEqual ((size_t) 1, session.GetWarnings (1).size());
        Assert::AreEqual (std::wstring (L"The character needs both hands to use Halberd in the game."), session.GetWarnings (1)[0]);
        SetNumber (session, 1, Id::Attribute, L"19");
        Assert::AreEqual (std::wstring (L"The character needs a strength of 20 to use all of this equipment in the game."), session.GetWarnings (1)[1]);
        Assert::IsTrue   (session.CanCommit());

        after = Build (session);
        AssertSucceeded (save.Open (after));
        bytes = UltimaSavedGame::ReadBytes (after, save.GetPartyPlaces());

        Assert::AreEqual ((Byte) kMagicAxe, bytes[Ultima5Save::kEquipmentAt]);
        Assert::AreEqual ((Byte) kIronHelm, bytes[Ultima5Save::kEquipmentAt + 5]);
        Assert::AreEqual ((ptrdiff_t) 1, std::ranges::count (std::span (bytes).subspan (Ultima5Save::kEquipmentAt, Ultima5Save::kSlots), (Byte) kHalberd));
    }


    TEST_METHOD (ADiskWithNoPartyHasNoPlaceAndNoOneToAdd)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima3DiskBuilder::MakeDiskWithNoParty());
        Assert::AreEqual (0, session.CountMembers());
        Assert::AreEqual (std::wstring (L"No party is formed on this disk."), session.GetLocationText (kParty));
        Assert::AreEqual (std::wstring (L"No party is formed on this disk."), session.GetAddMemberProblem (1));
        Assert::IsFalse  (session.CanMoveToSafePlace (kParty));
    }


    TEST_METHOD (ThePartyHasItsMembersAndPlace)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);



        Open (session, Ultima3DiskBuilder::MakeDisk());
        Assert::AreEqual (2, session.CountMembers());
        Assert::AreEqual (std::wstring (L"Rob, Mandi"),                  session.GetMembersText());
        Assert::AreEqual (std::wstring (L"Sosaria (column 6, row 13)"),   session.GetLocationText (kParty));
        Assert::AreEqual (std::wstring (L"Transport 0"),                 session.GetTransportText (kParty));

        OpenUltima4 (session);
        Assert::AreEqual (std::wstring (L"James"),                         session.GetMembersText());
        Assert::AreEqual (std::wstring (L"Britannia (column 86, row 107)"), session.GetLocationText (0));

        Open (session, Ultima5DiskBuilder::MakeDisk());
        Assert::AreEqual (std::wstring (L"Britannia (column 74, row 9)"),   session.GetLocationText (0));
    }


    TEST_METHOD (ALevelInUltima4HealsTheCharacter)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaLevelPlan    plan;



        OpenUltima4 (session);
        session.SetStatus (1, L'P');
        Assert::AreEqual (3, session.GetLevelStart (1).level);
        Assert::AreEqual ((size_t) 3, session.GetLevelStart (1).attributes.size());

        plan.experience    = 800;
        plan.level         = 5;
        plan.hitPointsMost = 500;
        plan.attributes    = { 24, 26, 16 };
        plan.changes       = { 3, 0, 0 };
        plan.isRaised      = true;
        session.ApplyLevelPlan (1, plan);

        Assert::AreEqual ((int64_t) 800, GetValue (session, 1, Id::Experience));
        Assert::AreEqual ((int64_t) 500, GetValue (session, 1, Id::HitPointsMost));
        Assert::AreEqual ((int64_t) 500, GetValue (session, 1, Id::HitPointsLeft));
        Assert::AreEqual ((int64_t) L'G', GetValue (session, 1, Id::Status));
        Assert::AreEqual ((int64_t) 24,  GetValue (session, 1, Id::Attribute, 0));
        Assert::AreEqual (5, *session.GetLevel (1));
        AssertValid (session, 1);
    }


    TEST_METHOD (OnlyUltima4sMaximumHitPointsAreSetByTheLevel)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaField        most;



        most.id = Id::HitPointsMost;

        OpenUltima4 (session);
        Assert::IsTrue  (session.GetEdit (1).IsReadOnly (most));

        Open (session, Ultima3DiskBuilder::MakeDisk());
        Assert::IsFalse (session.GetEdit (1).IsReadOnly (most));

        Open (session, Ultima5DiskBuilder::MakeDisk());
        Assert::IsFalse (session.GetEdit (1).IsReadOnly (most));
    }


    TEST_METHOD (ALevelInUltima5IsWrittenWithTheMagicPoints)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaLevelPlan    plan;



        Open (session, Ultima5DiskBuilder::MakeDisk());

        plan.experience    = 400;
        plan.level         = 4;
        plan.hitPointsMost = 120;
        plan.attributes    = { 21, 19, 16 };
        plan.changes       = { 0, 0, 1 };
        plan.isRaised      = true;
        session.ApplyLevelPlan (1, plan);

        Assert::AreEqual (4, *session.GetLevel (1));
        Assert::AreEqual ((int64_t) 120, GetValue (session, 1, Id::HitPointsLeft));
        Assert::AreEqual ((int64_t) 16,  GetValue (session, 1, Id::MagicPoints), L"the Avatar's intelligence");
        AssertValid (session, 1);
    }


    TEST_METHOD (ALowerLevelLimitsTheHitPointsLeft)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        UltimaLevelPlan    plan;



        OpenUltima4 (session);

        plan.experience    = 100;
        plan.level         = 2;
        plan.hitPointsMost = 200;
        plan.attributes    = { 21, 26, 16 };
        plan.changes       = { 0, 0, 0 };
        session.ApplyLevelPlan (1, plan);

        Assert::AreEqual ((int64_t) 200, GetValue (session, 1, Id::HitPointsLeft));
        Assert::AreEqual (2, *session.GetLevel (1));
        AssertValid (session, 1);

        session.ApplyLevelPlan (2, plan);
        Assert::IsFalse (session.GetEdit (2).IsChanged(), L"a companion who hasn't joined");
    }


    TEST_METHOD (ThePartysFieldsAreInTheDialogsOrder)
    {
        const std::vector<Id>  s_kPlace   = { Id::Map, Id::Column, Id::Row, Id::Transport };
        const std::vector<Id>  s_kUltima4 = { Id::Food, Id::Gold, Id::Torch, Id::Gem, Id::Key, Id::Sextant, Id::Weapon, Id::Armor, Id::Reagent, Id::Mixture, Id::Virtue };
        UltimaGameTables       tables;
        UltimaEditSession      session (tables);
        std::vector<Id>        order;



        Open (session, Ultima3DiskBuilder::MakeDisk());

        for (const UltimaField & field : session.GetFields (kParty))
        {
            order.push_back (field.id);
        }

        Assert::IsTrue (order == s_kPlace);
        order.clear();
        OpenUltima4 (session);

        for (const UltimaField & field : session.GetFields (0))
        {
            if (order.empty() || order.back() != field.id)
            {
                order.push_back (field.id);
            }
        }

        Assert::IsTrue (std::ranges::equal (s_kUltima4, std::span (order).first (s_kUltima4.size())));
        Assert::IsTrue (std::ranges::equal (s_kPlace,   std::span (order).last  (s_kPlace.size())));
    }


    TEST_METHOD (TheMoveToASafePlaceSetsThePlaceAndTheTransport)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();
        std::vector<Byte>  expected;

        disk[Ultima3DiskBuilder::kPartyAt] = 0x16;
        expected                           = disk;
        Open (session, disk);

        Assert::IsTrue   (session.CanMoveToSafePlace (kParty));
        Assert::AreEqual (std::wstring(), session.GetSafePlaceNote (kParty));

        session.MoveToSafePlace (kParty);
        expected[Ultima3DiskBuilder::kPartyAt]     = Ultima3Save::kOnFoot;
        expected[Ultima3DiskBuilder::kPartyAt + 3] = 44;
        expected[Ultima3DiskBuilder::kPartyAt + 4] = 20;

        Assert::AreEqual (std::wstring (L"The party will be outside Lord British's castle, on foot. The ship is lost."), session.GetSafePlaceNote (kParty));
        Assert::IsTrue   (session.CanCommit());
        Assert::IsTrue   (expected == Build (session));

        session.UndoChanges (kParty);
        Assert::IsFalse (session.CanCommit());
    }


    TEST_METHOD (APartyAtTheSafePlaceCannotMoveThere)
    {
        UltimaGameTables   tables;
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        disk[Ultima3DiskBuilder::kPartyAt]     = Ultima3Save::kOnFoot;
        disk[Ultima3DiskBuilder::kPartyAt + 3] = 44;
        disk[Ultima3DiskBuilder::kPartyAt + 4] = 20;
        Open (session, disk);

        Assert::IsFalse (session.CanMoveToSafePlace (kParty));
    }


    TEST_METHOD (TheOnlyCharacterMovesToTheStartOfTheGame)
    {
        UltimaGameTables   tables;
        std::vector<Byte>  vars    = Ultima1DiskBuilder::MakeVars();
        std::vector<Byte>  ultima2 = Ultima2DiskBuilder::MakeDisk();

        vars[0x06]                                             = 5;
        ultima2[Ultima2Save::kRecordAt + Ultima2Save::kXAt]    = 5;

        for (const std::vector<Byte> & disk : { Ultima1981DiskBuilder::MakeDisk(), Ultima1DiskBuilder::MakeDisk (vars), ultima2 })
        {
            UltimaEditSession  session (tables);

            Open (session, disk);
            Assert::IsTrue (session.CanMoveToSafePlace (0));

            session.MoveToSafePlace (0);
            Assert::IsTrue (session.GetSafePlaceNote (0).starts_with (L"The character will be at the starting place of a new game, on foot."));
            Assert::IsTrue (session.CanCommit());
            Build (session);
        }
    }


    TEST_METHOD (ANewMemberIsLastWithTheEdits)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  sectors;

        Open (session, Ultima3DiskBuilder::MakeDisk());
        SetNumber (session, kLokil, Id::Gold, L"321");
        session.AddMember (kLokil);
        sectors = Build (session);

        AssertEntry (session, kLokil, Kind::Member, L"LOKIL");
        Assert::AreEqual (std::wstring (L"Rob, Mandi, Lokil"), session.GetMembersText());
        Assert::IsTrue   (session.IsChanged (kParty));
        Assert::AreEqual ((Byte) 0x21, sectors[kRobAt + 2 * Ultima3DiskBuilder::kRecord + kGoldAt + 1]);
        Assert::AreEqual (std::wstring (L"Discard changes to the party and 1 character?"), session.GetDiscardQuestion());
    }


    TEST_METHOD (TheLastMemberCannotBeRemoved)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);

        Open (session, Ultima3DiskBuilder::MakeDisk());
        session.RemoveMember (kRob);

        Assert::AreEqual (1, session.CountMembers());
        Assert::AreEqual (std::wstring (L"The party needs at least one member."), session.GetRemoveMemberProblem (kMandi));

        session.RemoveMember (kMandi);
        Assert::AreEqual (1, session.CountMembers());

        session.UndoChanges (kParty);
        Assert::AreEqual (std::wstring (L"Rob, Mandi"), session.GetMembersText());
        Assert::IsFalse  (session.CanCommit());
    }


    TEST_METHOD (ThePartyWithADamagedMemberCannotChange)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  four    (tables);
        std::vector<Byte>  roster  = Ultima4DiskBuilder::MakeRoster();
        std::wstring       damaged = L"The record of a party member is damaged on this disk.";

        Ultima4DiskBuilder::PutCharacter (roster, 2 * Ultima4DiskBuilder::kRecord, "IOLO", false, 2);
        roster[Ultima4DiskBuilder::kRecord + 0x13] = 0xFF;
        Open (four, Ultima4DiskBuilder::MakeDisk (roster, 2));

        Assert::AreEqual (damaged, four.GetAddMemberProblem (four.GetEntries().size() - 1));

        four.AddMember (four.GetEntries().size() - 1);
        Assert::AreEqual (1, four.CountMembers());
    }


    TEST_METHOD (AFullPartyHasNoNewMember)
    {
        FakeTables         tables  = MakeTables();
        UltimaEditSession  session (tables);
        std::vector<Byte>  disk    = Ultima3DiskBuilder::MakeDisk();

        Ultima3DiskBuilder::PutCharacter (disk, Ultima3DiskBuilder::kRosterAt + 3 * Ultima3DiskBuilder::kRecord, "ANN", true);
        Ultima3DiskBuilder::PutCharacter (disk, Ultima3DiskBuilder::kRosterAt + 4 * Ultima3DiskBuilder::kRecord, "BO",  true);
        Open (session, disk);

        for (size_t entry = kLokil; entry < session.GetEntries().size(); entry++)
        {
            session.AddMember (entry);
        }

        Assert::AreEqual (4, session.CountMembers());
        Assert::AreEqual (std::wstring (L"The party is full."), session.GetAddMemberProblem (session.GetEntries().size() - 1));
    }


    TEST_METHOD (AnUltima4CompanionIsEditedOnlyInTheParty)
    {
        FakeTables         tables     = MakeTables();
        UltimaEditSession  session    (tables);
        constexpr size_t   kFirst     = 1;
        constexpr size_t   kCompanion = 2;

        Open (session, Ultima4DiskBuilder::MakeDisk (Ultima4DiskBuilder::MakeRoster(), 1));

        Assert::AreEqual (std::wstring (L"The first character can't leave the party."), session.GetRemoveMemberProblem (kFirst));
        Assert::IsTrue   (session.GetEdit (kCompanion).IsLocked());

        session.AddMember (kCompanion);
        Assert::IsFalse (session.GetEdit (kCompanion).IsLocked());
        SetNumber (session, kCompanion, Id::HitPointsLeft, L"77");
        Assert::IsTrue (session.IsChanged (kCompanion));

        session.RemoveMember (kCompanion);
        Assert::IsTrue  (session.GetEdit (kCompanion).IsLocked());
        Assert::IsFalse (session.IsChanged (kCompanion));
        Assert::IsFalse (session.CanCommit());
    }
};
