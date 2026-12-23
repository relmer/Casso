#pragma once

#include "Pch.h"

#include "WizardryScenarioBuilder.h"
#include "FileTypes/WizardrySaveSlot.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardrySaveSlotBuilder
//
//  Wizardry IV's WERDNA.DATA in memory: eight free slots, then blocks after
//  them filled with a pattern. FillSlot turns a slot into a saved game with
//  two summoned groups, two items, and a value in each word whose meaning
//  isn't known. FillLevelZero turns one into a game saved before the first
//  pentagram but after the first camp, which changes the combat fields.
//
////////////////////////////////////////////////////////////////////////////////

class WizardrySaveSlotBuilder
{
public:
    static constexpr size_t  kBlockBytes  = WizardrySaveSlot::kBlockBytes;
    static constexpr size_t  kFileBlocks  = 24;
    static constexpr int     kUnknownAt[] = { 202, 204, 280, 290, 294 };


    static std::vector<Byte> MakeFile()
    {
        std::vector<Byte>  bytes (kFileBlocks * kBlockBytes, 0xA5);
        std::vector<Byte>  start = WizardrySaveSlot::MakeStartBlock();



        for (size_t slot = 0; slot < (size_t) WizardrySaveSlot::kSlots; slot++)
        {
            std::copy (start.begin(), start.end(), bytes.begin() + slot * kBlockBytes);
        }

        return bytes;
    }


    static void PutWord (std::vector<Byte> & bytes, int slot, size_t at, int value)
    {
        WizardryScenarioBuilder::PutWord (bytes, (size_t) slot * kBlockBytes + at, value);
    }


    static int GetWord (std::span<const Byte> bytes, int slot, size_t at)
    {
        return WizardryScenario::ReadWord (bytes, (size_t) slot * kBlockBytes + at);
    }


    static void FillLevelZero (std::vector<Byte> & bytes, int slot)
    {
        PutWord (bytes, slot, 48,  20082);
        PutWord (bytes, slot, 50,  531);
        PutWord (bytes, slot, 124, 9991);
        PutWord (bytes, slot, 174, 0);
        PutWord (bytes, slot, 184, 2);
        PutWord (bytes, slot, 186, 2);
    }


    static void FillSlot (std::vector<Byte> & bytes, int slot, int level = 1)
    {
        size_t  start = (size_t) slot * kBlockBytes;



        PutWord (bytes, slot, 40,  2);
        PutWord (bytes, slot, 44,  9 | (9 << 5) | (9 << 10));
        PutWord (bytes, slot, 46,  9 | (9 << 5) | (9 << 10));
        PutWord (bytes, slot, 52,  879);
        PutWord (bytes, slot, 58,  2);
        PutWord (bytes, slot, 66,  35);
        PutWord (bytes, slot, 68,  1);
        PutWord (bytes, slot, 74,  36);
        PutWord (bytes, slot, 124, 9845);
        PutWord (bytes, slot, 132, level);
        PutWord (bytes, slot, 134, 7);
        PutWord (bytes, slot, 136, 10);
        PutWord (bytes, slot, 146, 8);
        PutWord (bytes, slot, 208, 7);
        PutWord (bytes, slot, 210, 1);
        PutWord (bytes, slot, 214, 11);
        PutWord (bytes, slot, 216, 0);
        PutWord (bytes, slot, 270, 9);
        PutWord (bytes, slot, 272, 5);
        PutWord (bytes, slot, 274, 11);
        PutWord (bytes, slot, 276, 2);

        WizardryScenarioBuilder::PutString (bytes, start + 220, "BATS");
        WizardryScenarioBuilder::PutString (bytes, start + 236, "RAT");
        WizardryScenarioBuilder::PutString (bytes, start + 252, "OLD TEXT");

        for (int at : kUnknownAt)
        {
            PutWord (bytes, slot, (size_t) at, 1000 + at);
        }
    }
};
