#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Ultima1DiskBuilder.h"
#include "FileTypes/DiskSaveTable.h"
#include "Machines/Apple2/Common/Ultima1Save.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1SaveTests
//
//  A player disk built here in the layout Ultima I: The Beginning writes: a
//  ProDOS disk with U1.VARS for a female dwarf thief at column 39, row 33.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ultima1SaveTests)
{
public:

    using Builder = Ultima1DiskBuilder;


    TEST_METHOD (TheCharacterIsParsed)
    {
        Ultima1Save::Character  c;

        Assert::IsTrue   (Ultima1Save::TryParse (Builder::MakeVars(), c));
        Assert::AreEqual (std::wstring (L"Casso"), c.name);
        Assert::IsTrue   (c.isFemale);
        Assert::AreEqual (std::wstring (L"Dwarf"), Ultima1Save::GetRaceName (c.race));
        Assert::AreEqual (std::wstring (L"Thief"), Ultima1Save::GetClassName (c.characterClass));
        Assert::AreEqual (150, c.hitPoints);
        Assert::AreEqual (15,  c.intelligence);
        Assert::AreEqual (100, c.gold);
        Assert::AreEqual (39,  c.x);
        Assert::AreEqual (33,  c.y);
        Assert::AreEqual (200, c.food);
        Assert::AreEqual (std::wstring (L"Dagger"),         c.weapon);
        Assert::AreEqual (std::wstring (L"Leather armor"), c.armor);
        Assert::AreEqual ((size_t) 3, c.inventory.size());
        Assert::AreEqual (2,                              c.inventory[1].second);
        Assert::AreEqual (std::wstring (L"Horse"),        c.inventory[2].first);
    }


    TEST_METHOD (ARaceOutOfRangeIsNotACharacter)
    {
        std::vector<Byte>       vars = Builder::MakeVars();
        Ultima1Save::Character  c;

        Builder::PutWord (vars, 0x69, 9);

        Assert::IsFalse (Ultima1Save::TryParse (vars, c));
    }


    TEST_METHOD (TheSaveTableFindsAPlayerDisk)
    {
        std::vector<Byte>             disk  = Builder::MakeDisk (Builder::MakeVars());
        const DiskSaveTable::Entry  * entry = DiskSaveTable::Find (disk);
        DecodedFile                   decoded;
        std::wstring                  text;

        Assert::IsNotNull (entry);
        AssertSucceeded (entry->decode (disk, {}, decoded));

        for (const Paragraph & paragraph : FlattenRecordTables (decoded.paragraphs))
        {
            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }
        }

        Assert::IsTrue (text.find (L"Ultima I: The Beginning") != std::wstring::npos);
        Assert::IsTrue (text.find (L"Dwarf thief, female") != std::wstring::npos);
        Assert::IsTrue (text.find (L"column 39, row 33") != std::wstring::npos);
    }


    TEST_METHOD (TheRecordHasThePlaceOfEachByteOfTheFile)
    {
        std::vector<Byte>    vars   = Builder::MakeVars();
        std::vector<Byte>    disk   = Builder::MakeDisk (vars);
        std::vector<size_t>  places;

        Assert::IsTrue   (Ultima1Save::TryFindRecord (disk, places));
        Assert::AreEqual (vars.size(), places.size());

        for (size_t i = 0; i < vars.size(); i++)
        {
            Assert::AreEqual (vars[i], disk[places[i]]);
        }

        Assert::IsFalse (Ultima1Save::TryFindRecord (std::vector<Byte> (disk.size(), 0), places));
    }


    TEST_METHOD (TheExperienceLevelGemsSpellAndTransportAreParsed)
    {
        std::vector<Byte>       vars = Builder::MakeVars();
        Ultima1Save::Character  c;



        Builder::PutWord (vars, Ultima1Save::kExperienceAt, 3999);
        vars[Ultima1Save::kGemsAt + 1] = 2;
        vars[Ultima1Save::kSpellAt]     = 5;
        vars[Ultima1Save::kTransportAt] = 4;

        Assert::IsTrue   (Ultima1Save::TryParse (vars, c));
        Assert::AreEqual (3999, c.experience);
        Assert::AreEqual (4,    c.level);
        Assert::AreEqual (4,    c.transport);
        Assert::AreEqual (std::wstring (L"Ladder down"), c.spell);
        Assert::AreEqual (std::wstring (L"Green gem"),   c.inventory.back().first);
        Assert::AreEqual (2,                             c.inventory.back().second);
    }


    TEST_METHOD (TheReadiedItemsHaveNamesFromNone)
    {
        Assert::AreEqual (std::wstring (L"Hands"),        Ultima1Save::GetWeaponName    (0));
        Assert::AreEqual (std::wstring (L"Blaster"),      Ultima1Save::GetWeaponName    (15));
        Assert::AreEqual (std::wstring (L"Skin"),         Ultima1Save::GetArmorName     (0));
        Assert::AreEqual (std::wstring (L"Reflect suit"), Ultima1Save::GetArmorName     (5));
        Assert::AreEqual (std::wstring (L"Prayer"),       Ultima1Save::GetSpellName     (0));
        Assert::AreEqual (std::wstring (L"Kill"),         Ultima1Save::GetSpellName     (10));
        Assert::AreEqual (std::wstring (L"On foot"),      Ultima1Save::GetTransportName (0));
        Assert::AreEqual (std::wstring (L"Transport 11"), Ultima1Save::GetTransportName (11));
    }
};
