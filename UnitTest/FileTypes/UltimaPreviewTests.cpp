#include "Pch.h"
#include "../EhmTestHelper.h"
#include "CassoExplorer/Model/PreviewText.h"
#include "Core/UnicodeSymbols.h"
#include "FileTypes/DiskSaveTable.h"
#include "Machines/Apple2/Common/Ultima5Items.h"
#include "Machines/Apple2/Common/UltimaGameTables.h"
#include "Machines/Apple2/Common/UltimaPreview.h"
#include "Ultima1981DiskBuilder.h"
#include "Ultima1DiskBuilder.h"
#include "Ultima2DiskBuilder.h"
#include "Ultima3DiskBuilder.h"
#include "Ultima4DiskBuilder.h"
#include "Ultima5DiskBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaPreviewTests
//
//  The characters and the party's stores in the preview of each game.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaPreviewTests)
{
public:

    using Id = UltimaField::Id;


    static std::vector<std::vector<Byte>> MakeDisks()
    {
        return { Ultima1981DiskBuilder::MakeFullDisk(), Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()), Ultima2DiskBuilder::MakeDisk(),
                 Ultima3DiskBuilder::MakeDisk(),        Ultima4DiskBuilder::MakeDisk(),                                Ultima5DiskBuilder::MakeDisk() };
    }


    static DecodedFile Decode (const std::vector<Byte> & disk)
    {
        const DiskSaveTable::Entry  * entry = DiskSaveTable::Find (disk);
        DecodedFile                   decoded;



        Assert::IsNotNull (entry);
        AssertSucceeded (entry->decode (disk, {}, decoded));

        return decoded;
    }


    //  With a space for each one that doesn't break.
    static std::wstring GetText (const std::vector<Paragraph> & paragraphs)
    {
        std::wstring  text;



        for (const Paragraph & paragraph : FlattenRecordTables (paragraphs))
        {
            for (const Run & run : paragraph.runs)
            {
                text += run.text;
            }

            text += L"\n";
        }

        std::ranges::replace (text, s_kchNoBreakSpace, L' ');

        return text;
    }


    static std::wstring GetText (const std::vector<Byte> & disk)
    {
        return GetText (Decode (disk).paragraphs);
    }


    //  Without the map, which takes most of the time of a decode.
    static std::wstring GetCharactersText (const std::vector<Byte> & disk)
    {
        std::vector<Paragraph>  paragraphs;



        UltimaPreview::AddCharacters (disk, paragraphs);

        return GetText (paragraphs);
    }


    static void AssertHas (const std::wstring & text, const wchar_t * line)
    {
        Assert::IsTrue (text.find (std::wstring (line) + L"\n") != std::wstring::npos, (std::wstring (line) + L" isn't in:\n" + text).c_str());
    }


    //  Another value that the game can have in the field. The count
    //  of a weapon or an armor in the preview is without the equipped one, so
    //  it is changed by two.
    static int64_t GetOtherValue (const UltimaField & field, int64_t value)
    {
        switch (field.id)
        {
            case Id::Status:    return L'P';
            case Id::QuestItem: return field.encoding == UltimaField::Encoding::Mask ? field.mask : 1;
            case Id::Equipment: return Ultima5Items::GetEquipmentChoices (field.index).back();
            case Id::Weapon:
            case Id::Armor:     return value + 2;
            default:            return value == 0 ? 1 : value - 1;
        }
    }


    //  The disk with another value in one field, or empty when the disk doesn't
    //  have a place for it.
    static std::vector<Byte> ChangeField (const UltimaSavedGame & save, std::span<const size_t> places, const UltimaField & field)
    {
        std::vector<Byte>  disk   = save.GetSectors();
        std::vector<Byte>  bytes  = UltimaSavedGame::ReadBytes (disk, places);
        int64_t            value  = 0;
        size_t             count  = UltimaFields::GetByteCount (field);
        bool               isText = UltimaFields::IsText (field.encoding);



        if (field.offset + count > places.size() || places[field.offset] == UltimaFields::kNoPlace)
        {
            return {};
        }

        if (isText)
        {
            AssertSucceeded (UltimaFields::WriteText (bytes, field, L"Zed"));
        }
        else
        {
            AssertSucceeded (UltimaFields::Read  (bytes, field, value));
            AssertSucceeded (UltimaFields::Write (bytes, field, GetOtherValue (field, value)));
        }

        for (size_t i = field.offset; i < field.offset + count; i++)
        {
            disk[places[i]] = bytes[i];
        }

        return disk;
    }


    //  The place of the party is on the line under the title, and the travel
    //  and the second byte of the map aren't in the preview. In the 1981
    //  Ultima, the preview has the level in place of the time.
    static bool IsInCharacters (Id id)
    {
        return id != Id::Map && id != Id::Column && id != Id::Row && id != Id::Transport && id != Id::Time;
    }


    TEST_METHOD (EveryFieldTheEditorHas_IsInThePreview)
    {
        UltimaGameTables  tables;



        for (const std::vector<Byte> & disk : MakeDisks())
        {
            UltimaSavedGame  save;
            std::wstring     text   = GetCharactersText (disk);
            int              fields = 0;

            AssertSucceeded (save.Open (disk));

            for (const UltimaField & field : tables.GetFields (save.GetGame()))
            {
                bool               isParty = field.scope == UltimaField::Scope::Party;
                std::vector<Byte>  changed = !IsInCharacters (field.id) ? std::vector<Byte>()
                                                                       : ChangeField (save, isParty ? save.GetPartyPlaces() : save.GetCharacters().front().places, field);

                if (!changed.empty())
                {
                    Assert::AreNotEqual (text, GetCharactersText (changed), std::format (L"{} of game {}", field.label, (int) save.GetGame()).c_str());
                    fields++;
                }
            }

            Assert::IsTrue (fields > 0);
        }
    }


    TEST_METHOD (Ultima3_HasEachCharactersDetails)
    {
        using Disk = Ultima3DiskBuilder;

        std::vector<Byte>  disk = Disk::MakeDisk();
        std::wstring       text;



        disk[Disk::kMembersAt + 0x0E] = 0x21;
        disk[Disk::kMembersAt + 0x0F] = 0x05;
        disk[Disk::kMembersAt + 0x31] = 0x03;
        disk[Disk::kMembersAt + 0x35] = 0x01;
        text                          = GetText (disk);

        AssertHas (text, L"In the party");
        AssertHas (text, L"ROB   Male Elf Paladin, level 1");
        AssertHas (text, L"Status Good   Hit points 123/150");
        AssertHas (text, L"Strength 20   Dexterity 15   Intelligence 5   Wisdom 10");
        AssertHas (text, L"Magic 2   Gold 55   Exp 30   Food 35   Torches 5   Gems 0   Keys 0   Powders 0");
        AssertHas (text, L"Equipped\tBow, Leather");
        AssertHas (text, L"Carried\tDagger (3)");
        AssertHas (text, L"Marks\tFire");
        AssertHas (text, L"Cards\tLove");
        AssertHas (text, L"Not in the party");
        Assert::IsTrue (text.find (L"Cards") < text.find (L"Equipped") && text.find (L"Equipped") < text.find (L"Carried"));
        Assert::IsTrue (text.find (L"In the party") < text.find (L"MANDI") && text.find (L"MANDI") < text.find (L"Not in the party"));
        Assert::IsTrue (text.find (L"Not in the party") < text.find (L"LOKIL"));
    }


    TEST_METHOD (Ultima4_HasThePartysStoresAndVirtues)
    {
        std::vector<Byte>  roster = Ultima4DiskBuilder::MakeRoster();
        std::wstring       text;



        roster[Ultima4Save::kVirtuesAt]     = 0;
        roster[Ultima4Save::kFoodAt]        = 0x02;
        roster[Ultima4Save::kFoodAt + 1]    = 0x99;
        roster[Ultima4Save::kStonesAt]      = 0x80;
        roster[Ultima4Save::kSkullAt]       = Ultima4Save::kSkullUsed;
        roster[Ultima4Save::kHornAt]        = 1;
        roster[Ultima4Save::kReagentsAt]    = 0x12;
        text                                = GetText (Ultima4DiskBuilder::MakeDisk (roster, 1));

        AssertHas (text, L"JAMES   Male Bard, level 3");
        AssertHas (text, L"Status Good   Hit points 300/300");
        AssertHas (text, L"Magic 16   Exp 240");
        AssertHas (text, L"Strength 21   Dexterity 26   Intelligence 16");
        AssertHas (text, L"Equipped\tSling, Cloth");
        AssertHas (text, L"Party");
        AssertHas (text, L"Gold 0   Food 299   Torches 0   Gems 0   Keys 0   Sextants 0");
        AssertHas (text, L"Virtues\tHonesty Avatar   Compassion 51   Valor 52   Justice 53   Sacrifice 54   Honor 55   Spirituality 56   Humility 57");
        AssertHas (text, std::format (L"Reagents\t{} (12)", Ultima4Save::GetReagentNames()[0]).c_str());
        AssertHas (text, std::format (L"Stones\t{}", Ultima4Save::GetStoneNames()[0]).c_str());
        AssertHas (text, std::format (L"Quest items\t{} (used), {}", Ultima4Save::GetQuestItemNames()[Ultima4Save::kSkull], Ultima4Save::GetQuestFlagNames()[0]).c_str());
        Assert::IsTrue (text.find (L"Runes") == std::wstring::npos, L"A list with no items has no line");
    }


    TEST_METHOD (Ultima5_HasTheEquipmentAndTheStores)
    {
        std::vector<Byte>  roster = Ultima5DiskBuilder::MakeRoster();
        std::wstring       text;



        roster[Ultima5Save::kGrappleAt] = 0xFF;
        text                            = GetText (Ultima5DiskBuilder::MakeDisk (roster));

        AssertHas (text, L"CASSO   Male Avatar, level 3");
        AssertHas (text, L"Status Good   Hit points 120/240");
        AssertHas (text, L"Strength 21   Dexterity 19   Intelligence 15");
        AssertHas (text, L"Equipped\tNone");
        AssertHas (text, L"Gold 660   Food 234   Torches 0   Gems 0   Keys 0");
        AssertHas (text, L"Items\tGrapple");
        Assert::IsTrue (text.find (L"Scrolls") == std::wstring::npos, L"A list with no items has no line");
        Assert::IsTrue (text.find (L"Carried") == std::wstring::npos, L"The party has the items");
        Assert::IsTrue (text.find (L"Not in the party") < text.find (L"IOLO"));
    }


    TEST_METHOD (TheOneCharacterOfTheOtherGames_HasNoHeading)
    {
        std::wstring  first  = GetText (Ultima1981DiskBuilder::MakeFullDisk());
        std::wstring  second = GetText (Ultima1DiskBuilder::MakeDisk (Ultima1DiskBuilder::MakeVars()));
        std::wstring  third  = GetText (Ultima2DiskBuilder::MakeDisk());



        for (const std::wstring & text : { first, second, third })
        {
            Assert::IsTrue (text.find (L"arty\n") == std::wstring::npos);
            Assert::IsTrue (text.find (L"Status") == std::wstring::npos);
        }

        AssertHas (second, L"Casso   Female Dwarf Thief, level 1");
        AssertHas (second, L"Strength 25   Agility 25   Stamina 17   Charisma 10   Wisdom 13   Intelligence 15");
        AssertHas (third,  L"CASSO   Female Dwarf Thief, level 0");
        AssertHas (third,  L"Strength 25   Agility 25   Stamina 18   Charisma 22   Wisdom 10   Intelligence 15");
    }


    //  The fields under the heading are the Wizardry previews' status line,
    //  and the items are in the text color, with no bold.
    TEST_METHOD (EachCharacter_HasTheStyleOfTheWizardryPreviews)
    {
        for (const std::vector<Byte> & disk : MakeDisks())
        {
            std::vector<Paragraph>  paragraphs;
            size_t                  characters = 0;



            UltimaPreview::AddCharacters (disk, paragraphs);

            for (const Paragraph & paragraph : paragraphs)
            {
                if (paragraph.table == nullptr || paragraph.table->headings[0] != L"Name")
                {
                    continue;
                }

                const RecordTable  & table = *paragraph.table;

                Assert::AreEqual (std::wstring (L"Level"), table.headings[1]);

                for (size_t i = 0; i < table.headings.size(); i++)
                {
                    bool  isField = table.headings[i] == L"Status" || table.headings[i] == L"Hit points";

                    Assert::AreEqual (!isField, table.notInFields.contains (i), table.headings[i].c_str());
                }

                for (const RecordTable::Record & record : table.records)
                {
                    bool  hasEquipped = false;

                    for (const Paragraph & detail : record.details)
                    {
                        if (detail.runs.size() > 1 && detail.runs[1].text == L"\t")
                        {
                            Assert::IsFalse (detail.runs[2].bold, detail.runs[0].text.c_str());
                            Assert::IsTrue  (detail.runs[2].color == RunColor::Text, detail.runs[0].text.c_str());
                            hasEquipped = hasEquipped || detail.runs[0].text == L"Equipped";
                        }
                    }

                    Assert::IsTrue (hasEquipped);
                    characters++;
                }
            }

            Assert::IsTrue (characters > 0);
        }
    }


    //  Ultima 1981, I, and II have no maximum to compare with.
    TEST_METHOD (HitPointsWithNoMaximumAreGood)
    {
        std::vector<std::vector<Byte>>  disks = MakeDisks();



        disks.resize (3);

        for (const std::vector<Byte> & disk : disks)
        {
            std::vector<Paragraph>  paragraphs;
            bool                    hasColor   = false;

            UltimaPreview::AddCharacters (disk, paragraphs);

            for (const Paragraph & paragraph : FlattenRecordTables (paragraphs))
            {
                for (size_t i = 0; i + 1 < paragraph.runs.size(); i++)
                {
                    std::wstring  label = paragraph.runs[i].text;

                    std::ranges::replace (label, s_kchNoBreakSpace, L' ');

                    if (label.find (L"Hit points") != std::wstring::npos)
                    {
                        Assert::IsTrue (paragraph.runs[i + 1].color == RunColor::Good);
                        hasColor = true;
                    }
                }
            }

            Assert::IsTrue (hasColor);
        }
    }


    //  In every form of the table, and with each length of the labels.
    TEST_METHOD (EachAttribute_IsBesideItsLabel)
    {
        for (const std::vector<Byte> & disk : MakeDisks())
        {
            std::vector<Paragraph>  paragraphs = Decode (disk).paragraphs;

            for (TableForm form : { TableForm::Table, TableForm::FourFields, TableForm::TwoFields, TableForm::Cards })
            {
                for (bool isShort : { false, true })
                {
                    std::vector<DxuiTextView::Row>  rows    = PreviewText::BuildDocumentRows (paragraphs, {}, form, nullptr, 0, isShort);
                    const wchar_t                 * label   = isShort ? L"Str\x00A0" : L"Strength\x00A0";
                    int                             lines   = 0;

                    for (const DxuiTextView::Row & row : rows)
                    {
                        size_t  at = row.cells.empty() ? std::wstring::npos : row.cells[0].find (label);

                        if (at != std::wstring::npos)
                        {
                            Assert::IsTrue   (iswdigit (row.cells[0][at + wcslen (label)]) != 0);
                            Assert::AreEqual ((size_t) 1, row.cells.size(), L"The attributes aren't in columns");
                            lines++;
                        }
                    }

                    Assert::IsTrue (lines > 0);
                }
            }
        }
    }


    TEST_METHOD (SectorsWithNoSavedGame_AddNothing)
    {
        std::vector<Paragraph>  paragraphs;



        UltimaPreview::AddCharacters (std::vector<Byte> (Ultima3Save::kImageBytes, 0), paragraphs);

        Assert::IsTrue (paragraphs.empty());
    }
};
