#include "Pch.h"

#include "Core/MemoryBus.h"
#include "Core/Prng.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/MemoryExpansionCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  MemoryExpansionCardTests
//
//  The memory expansion card's registers: the address and its rollover from
//  one byte to the next, the data register, the ends of each memory size, and
//  a slot card's registers off until its page is accessed.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (MemoryExpansionCardTests)
{
public:

    using Form = MemoryExpansionCard::Form;

    static constexpr int   kSlot   = 4;
    static constexpr Word  kLow    = 0xC0C0;
    static constexpr Word  kMiddle = 0xC0C1;
    static constexpr Word  kHigh   = 0xC0C2;
    static constexpr Word  kData   = 0xC0C3;


    static void SetSize (MemoryExpansionCard & card, int memoryKB)
    {
        std::string  errors;



        AssertSucceeded (card.SetMemory (memoryKB, errors));
        Assert::IsTrue (errors.empty());
    }


    static void SetAddress (MemoryExpansionCard & card, uint32_t address)
    {
        card.Write (kLow,    static_cast<Byte> (address));
        card.Write (kMiddle, static_cast<Byte> (address >> 8));
        card.Write (kHigh,   static_cast<Byte> (address >> 16));
    }


    static uint32_t GetAddress (MemoryExpansionCard & card)
    {
        return card.Read (kLow) | (card.Read (kMiddle) << 8) | (card.Read (kHigh) << 16);
    }


    TEST_METHOD (Data_EachAccessAddsOneToTheAddress)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::BuiltIn, bus);



        SetSize    (card, 1024);
        SetAddress (card, 0x012345);

        card.Write (kData, 0x11);
        card.Write (kData, 0x22);
        Assert::AreEqual (0xF12347u, GetAddress (card));

        SetAddress (card, 0x012345);
        Assert::AreEqual<Byte> (0x11, card.Read (kData));
        Assert::AreEqual<Byte> (0x22, card.Read (kData));
        Assert::AreEqual (0xF12347u, GetAddress (card));
    }


    TEST_METHOD (Data_RollsOverFromByteToByte)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::BuiltIn, bus);



        SetSize    (card, 1024);
        SetAddress (card, 0x01FFFF);

        card.Write (kData, 0x5A);
        Assert::AreEqual (0xF20000u, GetAddress (card));
    }


    TEST_METHOD (Address_ByteThatDropsBit7AddsOneToTheNext)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::BuiltIn, bus);



        SetSize    (card, 1024);
        SetAddress (card, 0x001080);

        card.Write (kLow, 0x00);
        Assert::AreEqual<Byte> (0x11, card.Read (kMiddle), L"bit 7 from 1 to 0");

        card.Write (kLow, 0x7F);
        Assert::AreEqual<Byte> (0x11, card.Read (kMiddle), L"bit 7 at 0");

        card.Write (kLow, 0xFF);
        Assert::AreEqual<Byte> (0x11, card.Read (kMiddle), L"bit 7 from 0 to 1");

        SetAddress (card, 0x02FF80);
        card.Write (kLow, 0x00);
        Assert::AreEqual<Byte> (0x00, card.Read (kMiddle));
        Assert::AreEqual<Byte> (0xF3, card.Read (kHigh), L"through both bytes");
    }


    //  With 1 MB or less, the high byte's top four bits aren't in the address.
    TEST_METHOD (Address_HighNibbleIsFUpTo1MB)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::BuiltIn, bus);



        SetSize    (card, 1024);
        SetAddress (card, 0x230000);
        card.Write (kData, 0x77);

        Assert::AreEqual<Byte> (0xF3, card.Read (kHigh));

        SetAddress (card, 0x030000);
        Assert::AreEqual<Byte> (0x77, card.Read (kData));
    }


    TEST_METHOD (Address_HighNibbleCountsAbove1MB)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::SlotCard, bus);



        SetSize (card, 4096);
        (void) card.GetSlotPage().Read (0xC400);

        SetAddress (card, 0x230000);
        card.Write (kData, 0x77);
        Assert::AreEqual<Byte> (0x23, card.Read (kHigh));

        SetAddress (card, 0x030000);
        Assert::AreEqual<Byte> (0x00, card.Read (kData));
    }


    TEST_METHOD (Data_PastTheEndReadsFF)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::BuiltIn, bus);



        SetSize    (card, 256);
        SetAddress (card, 0x03FFFF);

        card.Write (kData, 0x12);
        card.Write (kData, 0x34);

        SetAddress (card, 0x03FFFF);
        Assert::AreEqual<Byte> (0x12, card.Read (kData));
        Assert::AreEqual<Byte> (0xFF, card.Read (kData));
        Assert::AreEqual (0xF40001u, GetAddress (card));
    }


    TEST_METHOD (SlotCard_RegistersAreOffUntilItsPageIsAccessed)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::SlotCard, bus);
        Byte                 floating = bus.GetFloatingBusValue();



        SetSize (card, 256);

        card.Write (kLow, static_cast<Byte> (~floating));
        Assert::AreEqual (floating, card.Read (kLow), L"off at power on");

        (void) card.GetSlotPage().Read (0xC4FF);
        Assert::IsTrue (card.IsExpansionRomSelected());

        card.Write (kLow, 0x12);
        Assert::AreEqual<Byte> (0x12, card.Read (kLow));

        card.SoftReset();
        Assert::IsFalse (card.IsExpansionRomSelected());
        card.Write (kLow, 0x34);

        (void) card.GetSlotPage().Read (0xC400);
        Assert::AreEqual<Byte> (0x12, card.Read (kLow), L"a write while off is lost");
    }


    TEST_METHOD (Reset_DoesNotChangeTheMemory)
    {
        MemoryBus            bus;
        MemoryExpansionCard  card (kSlot, Form::BuiltIn, bus);
        Prng                 prng (1);
        int                  same = 0;



        SetSize    (card, 256);
        SetAddress (card, 0);

        for (int i = 0; i < 256; i++)
        {
            card.Write (kData, 0xA5);
        }

        card.SoftReset();
        SetAddress (card, 0);

        for (int i = 0; i < 256; i++)
        {
            Assert::AreEqual<Byte> (0xA5, card.Read (kData));
        }

        card.PowerCycle (prng);
        SetAddress (card, 0);

        for (int i = 0; i < 256; i++)
        {
            same += card.Read (kData) == 0xA5 ? 1 : 0;
        }

        Assert::IsTrue (same < 16, L"a power cycle clears the memory");
    }


    TEST_METHOD (Sizes_AreTheNearestSmallerOne)
    {
        Assert::AreEqual (256,  MemoryExpansionCard::GetNearestSizeKB (Form::SlotCard, 1));
        Assert::AreEqual (768,  MemoryExpansionCard::GetNearestSizeKB (Form::SlotCard, 1000));
        Assert::AreEqual (1024, MemoryExpansionCard::GetNearestSizeKB (Form::SlotCard, 2048));
        Assert::AreEqual (8192, MemoryExpansionCard::GetNearestSizeKB (Form::SlotCard, 100000));
        Assert::AreEqual (1024, MemoryExpansionCard::GetNearestSizeKB (Form::BuiltIn,  8192));

        Assert::AreEqual (std::wstring (L"768 KB"), MemoryExpansionCard::GetSizeText (768));
        Assert::AreEqual (std::wstring (L"4 MB"),   MemoryExpansionCard::GetSizeText (4096));
    }
};
