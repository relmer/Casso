#include "Pch.h"
#include "Machines/Apple2/Common/Ultima5Items.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima5ItemsTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ultima5ItemsTests)
{
public:

    static constexpr int  kChainCoif = 2;
    static constexpr int  kPlate     = 15;
    static constexpr int  kDagger    = 17;
    static constexpr int  kHalberd   = 35;
    static constexpr int  kMagicAxe  = 39;
    static constexpr int  kAnkh      = 48;


    static void AssertPlace (const std::vector<Byte> & equipment, int place, int item)
    {
        Assert::AreEqual (item, (int) equipment[Ultima5Items::GetSlots (equipment)[(size_t) place]]);
    }


    TEST_METHOD (EachItemIsInThePlaceOfItsKind)
    {
        const std::vector<Byte>  equipment = { kMagicAxe, 0, kAnkh, kMagicAxe, kPlate, kChainCoif };



        AssertPlace (equipment, Ultima5Items::kHelmet,    kChainCoif);
        AssertPlace (equipment, Ultima5Items::kArmor,     kPlate);
        AssertPlace (equipment, Ultima5Items::kLeftHand,  kMagicAxe);
        AssertPlace (equipment, Ultima5Items::kRightHand, kMagicAxe);
        AssertPlace (equipment, Ultima5Items::kRing,      0);
        AssertPlace (equipment, Ultima5Items::kAmulet,    kAnkh);
    }


    TEST_METHOD (EverySlotHasOnePlace)
    {
        const std::vector<std::vector<Byte>>  disks = { { 0, 0, 0, 0, 0, 0 }, { kPlate, kPlate, kPlate, 0, 0, 0 }, { 200, 201, 202, 203, 204, 205 }, { kDagger, kDagger, kDagger, 28, 0, kAnkh } };



        for (const std::vector<Byte> & equipment : disks)
        {
            auto  slots = Ultima5Items::GetSlots (equipment);



            Assert::AreEqual (slots.size(), std::set<size_t> (slots.begin(), slots.end()).size());
            Assert::IsTrue   (std::ranges::max (slots) < equipment.size());
        }
    }


    TEST_METHOD (AHandHasItemsForOneHandAndForBoth)
    {
        std::vector<int>  hands   = Ultima5Items::GetEquipmentChoices (Ultima5Items::kLeftHand);
        std::vector<int>  helmets = Ultima5Items::GetEquipmentChoices (Ultima5Items::kHelmet);



        Assert::IsTrue  (helmets == std::vector<int> { 0, 1, 2, 3, 4 });
        Assert::IsTrue  (std::ranges::contains (hands, kDagger));
        Assert::IsTrue  (std::ranges::contains (hands, kHalberd));
        Assert::IsFalse (std::ranges::contains (hands, kPlate));
        Assert::IsFalse (std::ranges::contains (hands, 28), L"arrows");
        Assert::IsTrue  (hands == Ultima5Items::GetEquipmentChoices (Ultima5Items::kRightHand));
    }


    TEST_METHOD (AnItemHasItsNameAndNeeds)
    {
        Assert::AreEqual (std::wstring (L"None"),     Ultima5Items::GetEquipmentName (0));
        Assert::AreEqual (std::wstring (L"Halberd"),  Ultima5Items::GetEquipmentName (kHalberd));
        Assert::AreEqual (std::wstring (L"Item 200"), Ultima5Items::GetEquipmentName (200));
        Assert::AreEqual (18, Ultima5Items::GetStrengthNeed (kHalberd));
        Assert::AreEqual (0,  Ultima5Items::GetStrengthNeed (0));
        Assert::IsTrue   (Ultima5Items::NeedsBothHands (kHalberd));
        Assert::IsFalse  (Ultima5Items::NeedsBothHands (kMagicAxe));
    }
};
