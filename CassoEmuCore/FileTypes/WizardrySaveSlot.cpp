#include "Pch.h"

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
    }

    outSlot.east   = WizardryScenario::ReadWord (block, kEastAt);
    outSlot.north  = WizardryScenario::ReadWord (block, kNorthAt);
    outSlot.level  = WizardryScenario::ReadWord (block, kLevelAt);
    outSlot.facing = WizardryScenario::ReadWord (block, kFacingAt);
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
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlot::GetPositionText
//
//  The level is stored one higher than the game displays it. That was
//  compared on one level only.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring WizardrySaveSlot::GetPositionText() const
{
    static constexpr const wchar_t *  kFacings[] = { L"North", L"East", L"South", L"West" };
    std::wstring                      text       = std::format (L"{} East {} North {} Down", east, north, level - 1);



    if (facing >= 0 && facing < (int) std::size (kFacings))
    {
        text += std::format (L", facing {}", kFacings[facing]);
    }

    return text;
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
