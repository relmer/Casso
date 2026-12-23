#include "Pch.h"

#include "Core/TextEncoding.h"
#include "FileTypes/WizardryMaze.h"
#include "FileTypes/WizardryMessages.h"
#include "FileTypes/WizardrySaveSlot.h"
#include "FileTypes/WizardryScenario.h"





//  The words of the starting Werdna that aren't zero, by their offsets, from
//  a slot no game was saved to.
static constexpr struct { size_t at; int value; }  s_kStartWords[] =
{
    {  34, 1      },    // Human
    {  36, 1      },    // Mage
    {  38, 5200   },    // 100 years, in weeks
    {  42, 3      },    // Evil
    {  44, 0x2108 },    // the attributes, all 8
    {  46, 0x2108 },
    {  48, 0x4210 },    // the saving throws
    {  50, 0x0210 },
    { 124, 9996   },    // the keys
    { 126, 99     },
    { 134, 1      },    // the hit points left and most
    { 136, 1      },
    { 138, 0xFFFE },    // every mage spell known
    { 140, 0x003F },
    { 174, 1      },    // the to-hit bonus
    { 176, 10     },    // the armor class
    { 182, 1      },    // the swings
    { 184, 1      },    // the damage, 1d4
    { 186, 4      },
    { 202, 1009   },
    { 204, 11     },
    { 214, -1     },    // no summoned groups
    { 216, -1     },
    { 218, -1     },
    { 270, 10     },    // the place in the maze and the facing
    { 272, 9      },
    { 274, 11     },
    { 276, 3      },
    { 280, 1      },
    { 282, 10     },    // the square before it
    { 284, 9      },
    { 286, 11     },
    { 294, 1      },
};





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::Decode
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySaveSlot::Decode (std::span<const Byte> block, int index, WizardrySaveSlot & outSlot)
{
    outSlot = WizardrySaveSlot();

    WizardryCharacter::Decode (block.first (kRecordBytes), WizardryCharacter::Game::Wizardry4, index, outSlot.werdna);

    for (int i = 0; i < kGroups; i++)
    {
        outSlot.groups[i].members = WizardryScenario::ReadWord   (block, kMembersAt  + 2 * (size_t) i);
        outSlot.groups[i].monster = WizardryScenario::ReadWord   (block, kMonstersAt + 2 * (size_t) i);
        outSlot.groups[i].name    = WizardryScenario::ReadString (block, kNamesAt    + kNameBytes * (size_t) i, kNameMax);

        std::copy_n (block.begin() + kNamesAt + kNameBytes * (size_t) i, kNameBytes, outSlot.groups[i].nameBytes.begin());
    }

    outSlot.east   = WizardryScenario::ReadWord (block, kEastAt);
    outSlot.north  = WizardryScenario::ReadWord (block, kNorthAt);
    outSlot.level  = WizardryScenario::ReadWord (block, kLevelAt);
    outSlot.facing = WizardryScenario::ReadWord (block, kFacingAt);
    outSlot.isUsed = !IsUnused (block, outSlot);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::IsUnused
//
//  A difference in any one of the fields is enough to treat the slot as a
//  saved game, so that a copy never replaces one without a question.
//
////////////////////////////////////////////////////////////////////////////////

bool WizardrySaveSlot::IsUnused (std::span<const Byte> block, const WizardrySaveSlot & slot)
{
    std::vector<Byte>  start   = MakeStartBlock();
    auto               isStart = [&] (size_t at) { return WizardryScenario::ReadWord (block, at) == WizardryScenario::ReadWord (start, at); };
    bool               hasKeys = std::find (std::begin (kUnusedKeys), std::end (kUnusedKeys), slot.werdna.experience) != std::end (kUnusedKeys);
    bool               isPlace = isStart (kEastAt) && isStart (kNorthAt) && isStart (kLevelAt) && isStart (kFacingAt);



    return slot.werdna.level <= 0 && hasKeys && isPlace && std::all_of (std::begin (kCombatAt), std::end (kCombatAt), isStart);
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::Encode
//
//  Each field that differs between `original` and `edited`, into the block
//  `original` was decoded from. The groups' monsters and Werdna's place are
//  not written.
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySaveSlot::Encode (const WizardrySaveSlot & original, const WizardrySaveSlot & edited, std::span<Byte> ioBlock)
{
    WizardryCharacter::Encode (original.werdna, edited.werdna, WizardryCharacter::Game::Wizardry4, ioBlock.first (kRecordBytes));

    for (int i = 0; i < kGroups; i++)
    {
        if (edited.groups[i].members != original.groups[i].members)
        {
            WizardryScenario::WriteWord (ioBlock, kMembersAt + 2 * (size_t) i, edited.groups[i].members);
        }

        if (edited.groups[i].nameBytes != original.groups[i].nameBytes)
        {
            std::copy_n (edited.groups[i].nameBytes.begin(), kNameBytes, ioBlock.begin() + kNamesAt + kNameBytes * (size_t) i);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetPlaceText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetPlaceText (int east, int north, int level)
{
    return std::format (L"{} East {} North {} Down", east, north, WizardryMaze::GetDown (level));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetFacingText
//
//  Empty for a facing out of range.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetFacingText() const
{
    static constexpr const wchar_t *  kFacings[] = { L"North", L"East", L"South", L"West" };



    return (facing >= 0 && facing < (int) std::size (kFacings)) ? std::format (L", facing {}", kFacings[facing]) : std::wstring();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetPositionText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetPositionText() const
{
    return GetPlaceText (east, north, level) + GetFacingText();
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetGroupsText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetGroupsText() const
{
    std::wstring  text;



    for (int i = 0; i < kGroups; i++)
    {
        if (HasGroup (i))
        {
            text += std::format (L"{}{} ({})", text.empty() ? L"" : L", ", groups[i].name, groups[i].members);
        }
    }

    return text.empty() ? std::wstring (L"None") : text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetItemsText
//
//  An item with no name in the messages is listed by number.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetItemsText (const WizardryMessages & messages) const
{
    std::wstring  text;
    std::wstring  name;



    if (werdna.items.empty())
    {
        return L"None";
    }

    for (const WizardryCharacter::Item & item : werdna.items)
    {
        if (!messages.IsOpen())
        {
            name = std::format (L"{}", item.item);
        }
        else if (!messages.TryGetItemName (item.item, name))
        {
            name = std::format (L"Item {}", item.item);
        }

        text += std::format (L"{}{}{}", text.empty() ? L"" : L", ", name, item.equipped ? L" (equipped)" : L"");
    }

    return messages.IsOpen() ? text : L"Item numbers " + text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetItemsList
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetItemsList (const WizardryMessages & messages) const
{
    std::wstring  text;
    std::wstring  name;



    for (const WizardryCharacter::Item & item : werdna.items)
    {
        if (!messages.IsOpen() || !messages.TryGetItemName (item.item, name))
        {
            name = std::format (L"Item {}", item.item);
        }

        text += std::format (L"{}{}{}", text.empty() ? L"" : L"\n", name, item.equipped ? L" (equipped)" : L"");
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::SetName
//
////////////////////////////////////////////////////////////////////////////////

void WizardrySaveSlot::SetName (Group & ioGroup, const std::string & name)
{
    size_t  length = (std::min) (name.size(), kNameMax);



    ioGroup.nameBytes[0] = (Byte) length;
    std::copy_n (name.begin(), length, ioGroup.nameBytes.begin() + 1);

    ioGroup.name = TextEncoding::NarrowToWide (name.substr (0, length));
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::MakeStartBlock
//
//  The leftover bytes from other uses of the game's memory, in the groups'
//  text and from offset 302, are zero here.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> WizardrySaveSlot::MakeStartBlock()
{
    std::vector<Byte>  block (kBlockBytes, 0);



    WizardryScenario::WriteString (block, 0, kNameMax, L"WERDNA");

    for (const auto & word : s_kStartWords)
    {
        WizardryScenario::WriteWord (block, word.at, word.value);
    }

    return block;
}
