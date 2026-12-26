#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaField
//
//  One value of a character or a party: its place in the saved game, how it
//  is stored, and the range the game accepts.
//
////////////////////////////////////////////////////////////////////////////////

struct UltimaField
{
    enum class Id
    {
        Name,
        HitPointsLeft,
        HitPointsMost,
        Attribute,
        Experience,
        Level,
        Food,
        Gold,
        MagicPoints,
        Status,
        Gem,
        Key,
        Powder,
        Torch,
        Tool,
        Sextant,
        Weapon,
        Armor,
        Spell,
        Item,
        Reagent,
        Mixture,
        Scroll,
        Potion,
        Jewelry,
        SpecialItem,
        EquippedWeapon,
        EquippedArmor,
        Equipment,        // of Ultima V, where the index is an Ultima5Items::Place
        ReadiedSpell,
        Mark,
        Card,
        Virtue,
        Stone,
        Rune,
        QuestItem,
        QuestFlag,
        Vehicle,
        Map,              // the part of the world, and a second copy with index 1
        Column,
        Row,
        Transport,
        Time,             // in the 1981 Ultima, which computes the level from it
    };

    enum class Scope
    {
        Character,
        Party,
    };

    enum class Encoding
    {
        Byte,      // 0 to 255
        Word,      // two bytes, the low byte first
        Bcd1,      // one byte of binary-coded decimal
        Bcd2,      // two bytes of binary-coded decimal, the high byte first
        Float,     // an Applesoft number, as a whole number
        Letter,    // ASCII with the high bit set
        Bit,       // one bit of a byte
        Mask,      // some of the bits of a byte
        Flag,      // one byte, 0 or FF
        Index,     // one byte, the number of an entry in a list

        Text,          // ASCII, with zeros after the last character
        HighText,      // the same, with the high bit set
        HighTextEnd,   // the same, with the high bit clear in the last character
    };

    Id               id          = Id::HitPointsLeft;
    int              index       = 0;                   // which one, for a field in a list
    const wchar_t  * label       = L"";
    Scope            scope       = Scope::Character;
    size_t           offset      = 0;                   // from the start of the character's record or the party's data
    Encoding         encoding    = Encoding::Byte;
    int              bit         = 0;                   // for Encoding::Bit, 0 for the low bit
    Byte             mask        = 0;                   // for Encoding::Mask, the field's bits
    int64_t          least       = 0;
    int64_t          most        = 0;                   // for text, the most characters
    size_t           textBytes   = 0;                   // for text, the size of the field
    bool             isConfirmed = false;               // false until its place is confirmed in the game
};





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFields
//
//  Reads and writes one field in a character's record or a party's data.
//
////////////////////////////////////////////////////////////////////////////////

class UltimaFields
{
public:
    //  The offset of a byte with no place in the disk's buffer, as in a sparse
    //  block of a file.
    static constexpr size_t  kNoPlace = SIZE_MAX;

    static HRESULT  Read         (std::span<const Byte> buffer, const UltimaField & field, int64_t & outValue);
    static HRESULT  Write        (std::span<Byte>       buffer, const UltimaField & field, int64_t   value);

    static HRESULT  ReadText     (std::span<const Byte> buffer, const UltimaField & field, std::wstring & outText);
    static HRESULT  WriteText    (std::span<Byte>       buffer, const UltimaField & field, std::wstring_view text);

    static bool     IsText       (UltimaField::Encoding encoding);
    static size_t   GetByteCount (const UltimaField & field);

    //  The highest number the encoding can store. The lowest is 0.
    static int64_t  GetMost      (UltimaField::Encoding encoding);

private:
    static constexpr int   kByteBits = 8;
    static constexpr int   kNibble   = 4;
    static constexpr int   kTen      = 10;
    static constexpr int   kHundred  = 100;
    static constexpr Byte  kLowMask  = 0x0F;
    static constexpr Byte  kHighBit  = 0x80;

    static bool     IsInBuffer (size_t bufferBytes, const UltimaField & field);
    static HRESULT  ReadBcd    (std::span<const Byte> bytes, int64_t & outValue);
    static HRESULT  ReadFloat  (std::span<const Byte> bytes, int64_t & outValue);
    static void     WriteBcd   (std::span<Byte> bytes, int64_t value);
};
