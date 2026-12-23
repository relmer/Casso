#include "Pch.h"

#include "FileTypes/WizardryItemRecords.h"
#include "FileTypes/WizardryScenario.h"
#include "FileTypes/WizardryText.h"
#include "FileTypes/WizardryVolume.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemRecords::TryDecode
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryItemRecords::TryDecode (std::span<const Byte> tree, std::span<const Byte> coded, std::vector<Byte> & outRecord)
{
    WizardryText::Bits  bits;
    Byte                length = 0;
    Byte                symbol = 0;
    bool                isRead = false;



    outRecord.clear();

    bits.data = coded;
    isRead    = WizardryText::ReadSymbol (tree, bits, length) && length == kRecordBytes;

    for (size_t i = 0; isRead && i < kRecordBytes; i++)
    {
        isRead = WizardryText::ReadSymbol (tree, bits, symbol);
        outRecord.push_back (symbol);
    }

    return isRead;
}





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryItemRecords::TryRead
//
////////////////////////////////////////////////////////////////////////////////

bool WizardryItemRecords::TryRead (std::span<const Byte> diskSectors, std::vector<Item> & outItems)
{
    std::vector<Byte>  tree;
    std::vector<Byte>  zone;
    std::vector<Byte>  record;
    bool               isRead = WizardryText::TryReadTree (diskSectors, tree) && WizardryVolume::TryReadZone (diskSectors, kZone, kCodedBytes, kItems * kCodedBytes, zone);



    outItems.clear();

    for (size_t i = 0; isRead && i < (size_t) kItems; i++)
    {
        Item  item;

        isRead = TryDecode (tree, std::span<const Byte> (zone).subspan (i * kCodedBytes, kCodedBytes), record);

        if (!isRead)
        {
            break;
        }

        item.type         = WizardryScenario::ReadWord (record, kTypeAt);
        item.alignment    = WizardryScenario::ReadWord (record, kAlignmentAt);
        item.isCursed     = (WizardryScenario::ReadWord (record, kBitsAt) & kCursedBit) != 0;
        item.isCritical   = (WizardryScenario::ReadWord (record, kBitsAt) & kCriticalBit) != 0;
        item.classes      = WizardryScenario::ReadWord (record, kClassesAt);
        item.healing      = WizardryScenario::ReadWord (record, kHealingAt);
        item.protection   = WizardryScenario::ReadWord (record, kProtectionAt);
        item.resistance   = WizardryScenario::ReadWord (record, kResistanceAt);
        item.armorClass   = WizardryScenario::ReadWord (record, kArmorClassAt);
        item.toHit        = WizardryScenario::ReadWord (record, kToHitAt);
        item.damageDice   = WizardryScenario::ReadWord (record, kDamageDiceAt);
        item.damageSides  = WizardryScenario::ReadWord (record, kDamageSidesAt);
        item.damageBonus  = WizardryScenario::ReadWord (record, kDamageBonusAt);
        item.swings       = WizardryScenario::ReadWord (record, kSwingsAt);
        item.monsterKinds = WizardryScenario::ReadWord (record, kMonsterKindsAt);
        item.bonuses      = { record[kBonusesAt], record[kBonusesAt + 1] };
        item.range        = WizardryScenario::ReadWord (record, kRangeAt);

        outItems.push_back (item);
    }

    if (!isRead)
    {
        outItems.clear();
    }

    return isRead;
}
