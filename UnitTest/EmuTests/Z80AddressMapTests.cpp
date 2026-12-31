#include "Pch.h"

#include "Machines/Apple2/Common/Z80AddressMap.h"





using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Z80AddressMapTests
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Z80AddressMapTests)
{
public:

    //  Both ends of each row of the table in the SoftCard manual.
    TEST_METHOD (EachRangeMovesToItsAppleAddress)
    {
        struct Row
        {
            int    z80;
            int    apple;
        };

        static constexpr Row  kRows[] =
        {
            { 0x0000, 0x1000 }, { 0xAFFF, 0xBFFF },
            { 0xB000, 0xD000 }, { 0xBFFF, 0xDFFF },
            { 0xC000, 0xE000 }, { 0xCFFF, 0xEFFF },
            { 0xD000, 0xF000 }, { 0xDFFF, 0xFFFF },
            { 0xE000, 0xC000 }, { 0xEFFF, 0xCFFF },
            { 0xF000, 0x0000 }, { 0xFFFF, 0x0FFF },
        };



        for (const Row & row : kRows)
        {
            Assert::AreEqual (row.apple, (int) Z80AddressMap::ToApple ((Word) row.z80));
        }
    }





    TEST_METHOD (EveryAppleAddressHasOneZ80Address)
    {
        std::vector<int>  uses (0x10000);



        for (int address = 0; address < 0x10000; address++)
        {
            uses[Z80AddressMap::ToApple ((Word) address)]++;
            Assert::AreEqual (address, (int) Z80AddressMap::ToZ80 (Z80AddressMap::ToApple ((Word) address)));
        }

        Assert::IsTrue (std::all_of (uses.begin(), uses.end(), [] (int count) { return count == 1; }));
    }
};
