#include "Pch.h"

#include "Machines/Apple2/Common/Ultima1981Save.h"
#include "Machines/Apple2/Common/Ultima1Map.h"
#include "Machines/Apple2/Common/Dos33Volume.h"
#include "Machines/Apple2/Common/UltimaFields.h"





//  The names of the counts in arrays PW, AR and SP, from 0. The first of
//  each, hands, skin and prayer, isn't an item and isn't listed.
static constexpr const wchar_t * s_kWeapons[] = { L"Hands", L"Dagger", L"Mace", L"Axe", L"Rope and spikes", L"Sword", L"Great sword",
                                                  L"Bow and arrows", L"Amulet", L"Wand", L"Staff", L"Triangle", L"Pistol",
                                                  L"Light sword", L"Phazor", L"Blaster" };
static constexpr const wchar_t * s_kArmor[]   = { L"Skin", L"Leather armor", L"Chain mail", L"Plate mail", L"Vacuum suit", L"Reflect suit" };
static constexpr const wchar_t * s_kSpells[]  = { L"Prayer", L"Open", L"Unlock", L"Magic missile", L"Steal", L"Ladder down", L"Ladder up",
                                                  L"Blink", L"Create", L"Destroy", L"Kill" };
static constexpr const wchar_t * s_kGemNames[] = { L"Red gem", L"Green gem", L"Blue gem", L"White gem" };

//  The numbers of the transport in use, from 0.
static constexpr const wchar_t * s_kTransport[] = { L"On foot", L"Horse", L"Cart", L"Raft", L"Frigate", L"Air car", L"Shuttle", L"Phantom",
                                                    L"Star cruiser", L"Battle base", L"Time machine" };





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetImage
//
//  Sectors 427 down to 416 of the disk, in the order the game saves memory
//  to them: the file BEVERY, on track 32 of the player disk's 13-sector
//  tracks.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> Ultima1981Save::GetImage (const std::vector<Byte> & sectors)
{
    constexpr int      kSectorsPerTrack = 16;
    std::vector<Byte>  image;



    for (int s = kSaveSectors - 1; s >= 0; s--)
    {
        size_t  at = ((size_t) kSaveTrack * kSectorsPerTrack + (size_t) s) * kSectorBytes;

        image.insert (image.end(), sectors.begin() + (ptrdiff_t) at, sectors.begin() + (ptrdiff_t) (at + kSectorBytes));
    }

    return image;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::ReadFloat
//
//  An Applesoft five-byte float: an exponent biased by 128, zero for zero,
//  then a mantissa whose top bit is the sign.
//
////////////////////////////////////////////////////////////////////////////////

double Ultima1981Save::ReadFloat (std::span<const Byte> bytes, size_t at)
{
    constexpr int     kBias       = 128;
    constexpr int     kMantBits   = 32;
    constexpr Byte    kSignBit    = 0x80;
    constexpr int     kByteBits   = 8;
    constexpr size_t  kMantBytes  = 4;
    uint64_t          mantissa    = 0;
    double            value       = 0;



    if (bytes[at] == 0)
    {
        return 0;
    }

    for (size_t i = 0; i < kMantBytes; i++)
    {
        Byte  b = bytes[at + 1 + i];

        if (i == 0)
        {
            b |= kSignBit;
        }

        mantissa = (mantissa << kByteBits) | b;
    }

    value = std::ldexp ((double) mantissa, bytes[at] - kBias - kMantBits);

    return (bytes[at + 1] & kSignBit) ? -value : value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::WriteFloat
//
//  A whole number as the five bytes ReadFloat reads. Its magnitude is at most
//  32 bits, which the mantissa stores exactly.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima1981Save::WriteFloat (std::span<Byte> bytes, size_t at, int64_t value)
{
    constexpr int      kBias       = 128;
    constexpr int      kMantBits   = 32;
    constexpr Byte     kSignBit    = 0x80;
    constexpr int      kByteBits   = 8;
    constexpr size_t   kMantBytes  = 4;
    constexpr size_t   kFloatBytes = 1 + kMantBytes;
    constexpr int64_t  kMost       = std::numeric_limits<uint32_t>::max();
    HRESULT            hr          = S_OK;
    bool               isInBuffer  = at <= bytes.size() && bytes.size() - at >= kFloatBytes;
    uint32_t           mantissa    = 0;
    int                exponent    = 0;



    CBREx (isInBuffer,                        HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF));
    CBREx (value >= -kMost && value <= kMost, HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW));

    mantissa = (uint32_t) (value < 0 ? -value : value);

    if (mantissa != 0)
    {
        exponent   = kMantBits - std::countl_zero (mantissa);
        mantissa <<= kMantBits - exponent;
        exponent  += kBias;
    }

    bytes[at] = (Byte) exponent;

    for (size_t i = 0; i < kMantBytes; i++)
    {
        bytes[at + 1 + i] = (Byte) (mantissa >> ((kMantBytes - 1 - i) * kByteBits));
    }

    //  The mantissa's top bit is always set, so the sign is stored there.
    bytes[at + 1] = (Byte) ((bytes[at + 1] & ~kSignBit) | (value < 0 ? kSignBit : 0));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::IsVariableName
//
//  An Applesoft variable's two name bytes, each with its high bit set or
//  clear to mark its kind: a letter, then a letter, a digit or nothing.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::IsVariableName (Byte first, Byte second)
{
    constexpr Byte  kLowMask = 0x7F;
    Byte            a        = first  & kLowMask;
    Byte            b        = second & kLowMask;



    return a >= 'A' && a <= 'Z' && (b == 0 || (b >= 'A' && b <= 'Z') || (b >= '0' && b <= '9'));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryFindStats
//
//  The offset of array C's values: the array begins the array table, a
//  header of the name C, its size, one dimension and its 10 elements,
//  then ten floats.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryFindStats (std::span<const Byte> image, size_t & outAt)
{
    static constexpr Byte  kHeader[] = { 'C', 0x00, 0x39, 0x00, 0x01, 0x00, 0x0A };



    for (size_t at = 0; at + sizeof (kHeader) + kStatsCount * 5 <= image.size(); at++)
    {
        if (std::equal (std::begin (kHeader), std::end (kHeader), image.begin() + (ptrdiff_t) at))
        {
            outAt = at;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::FindVariables
//
//  Where the table of simple variables begins. It ends at array C, so the
//  table is found by walking back from there a seven-byte entry at a time.
//
////////////////////////////////////////////////////////////////////////////////

size_t Ultima1981Save::FindVariables (std::span<const Byte> image, size_t statsAt)
{
    size_t  tableAt = statsAt;



    while (tableAt >= kEntryBytes && IsVariableName (image[tableAt - kEntryBytes], image[tableAt - kEntryBytes + 1]))
    {
        tableAt -= kEntryBytes;
    }

    return tableAt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryFindVariable
//
//  Where a simple float variable's value is, from the table of seven-byte
//  entries between tableAt and tableEnd.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryFindVariable (std::span<const Byte> image, size_t tableAt, size_t tableEnd, char first, char second, size_t & outAt)
{
    constexpr size_t  kNameBytes = 2;



    for (size_t at = tableAt; at + kEntryBytes <= tableEnd; at += kEntryBytes)
    {
        if (image[at] == (Byte) first && image[at + 1] == (Byte) second)
        {
            outAt = at + kNameBytes;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryReadVariable
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryReadVariable (std::span<const Byte> image, size_t tableAt, size_t tableEnd, char first, char second, double & outValue)
{
    size_t  at      = 0;
    bool    isFound = TryFindVariable (image, tableAt, tableEnd, first, second, at);



    if (isFound)
    {
        outValue = ReadFloat (image, at);
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::CollectArrays
//
//  Walks the array table from array C, each array its two name bytes, its
//  size in bytes, its dimension count and bounds, then its values.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Ultima1981Save::Array> Ultima1981Save::CollectArrays (std::span<const Byte> image, size_t statsAt)
{
    constexpr size_t    kHeaderBytes = 7;
    constexpr int       kByteBits    = 8;
    std::vector<Array>  arrays;
    size_t              at           = statsAt;



    while (at + kHeaderBytes <= image.size() && IsVariableName (image[at], image[at + 1]))
    {
        size_t  bytes = image[at + 2] | ((size_t) image[at + 3] << kByteBits);

        if (bytes < kHeaderBytes || at + bytes > image.size())
        {
            break;
        }

        arrays.push_back ({ image[at], image[at + 1], at, bytes });
        at += bytes;
    }

    return arrays;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::AddInventory
//
//  Adds each item in arrays PW, AR and SP whose count is more than zero.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima1981Save::AddInventory (std::span<const Byte> image, size_t statsAt, Character & ioCharacter)
{
    constexpr size_t  kHeaderBytes = 7;
    constexpr size_t  kFloatBytes  = 5;



    for (const Array & array : CollectArrays (image, statsAt))
    {
        std::span<const wchar_t * const>  names;

        if (array.first == 'P' && array.second == 'W')
        {
            names = s_kWeapons;
        }
        else if (array.first == 'A' && array.second == 'R')
        {
            names = s_kArmor;
        }
        else if (array.first == 'S' && array.second == 'P')
        {
            names = s_kSpells;
        }

        for (size_t i = 1; i < names.size() && kHeaderBytes + (i + 1) * kFloatBytes <= array.bytes; i++)
        {
            int  count = (int) ReadFloat (image, array.at + kHeaderBytes + i * kFloatBytes);

            if (count > 0)
            {
                ioCharacter.inventory.emplace_back (names[i], count);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryReadName
//
//  The character's name, from the catalog's file NAME=<name>.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryReadName (const std::vector<Byte> & sectors, std::wstring & outName)
{
    static constexpr char  kPrefix[] = "NAME=";
    constexpr size_t       kPrefixLen = sizeof (kPrefix) - 1;
    HRESULT                hr         = S_OK;
    VolumeListing          listing;



    hr = Dos33Volume (sectors).Enumerate (listing);
    CHR (hr);

    for (const FileEntry & entry : listing.entries)
    {
        if (entry.name.size() > kPrefixLen && entry.name.starts_with (kPrefix))
        {
            outName.assign (entry.name.begin() + (ptrdiff_t) kPrefixLen, entry.name.end());
            return true;
        }
    }

Error:
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryParse
//
//  Fails without a name in the catalog, array C, or any variable but FA.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryParse (const std::vector<Byte> & sectors, Character & outCharacter)
{
    constexpr size_t   kFloatBytes        = 5;
    std::vector<Byte>  image;
    size_t             statsAt            = 0;
    size_t             tableAt            = 0;
    size_t             valuesAt           = 0;
    double             value[kStatsCount] = {};
    double             food               = 0;
    double             experience         = 0;
    double             x                  = 0;
    double             y                  = 0;
    double             continent          = 0;
    Character          c;



    if (sectors.size() < kSaveEndBytes || !TryReadName (sectors, c.name))
    {
        return false;
    }

    image = GetImage (sectors);

    if (!TryFindStats (image, statsAt))
    {
        return false;
    }

    tableAt = FindVariables (image, statsAt);

    if (!TryReadVariable (image, tableAt, statsAt, 'F', 'O', food)
        || !TryReadVariable (image, tableAt, statsAt, 'E', 'P', experience)
        || !TryReadVariable (image, tableAt, statsAt, 'T', 'X', x)
        || !TryReadVariable (image, tableAt, statsAt, 'T', 'Y', y))
    {
        return false;
    }

    //  FA is the continent the player is on, the n of the file BTERRAn that
    //  has its map. A save without it is on the first.
    TryReadVariable (image, tableAt, statsAt, 'F', 'A', continent);

    valuesAt = statsAt + kEntryBytes;

    for (size_t i = 0; i < kStatsCount; i++)
    {
        value[i] = ReadFloat (image, valuesAt + i * kFloatBytes);
    }

    c.hitPoints      = (int) value[0];
    c.strength       = (int) value[1];
    c.agility        = (int) value[2];
    c.stamina        = (int) value[3];
    c.charisma       = (int) value[4];
    c.wisdom         = (int) value[5];
    c.intelligence   = (int) value[6];
    c.gold           = (int) value[7];
    c.race           = (int) value[8];
    c.characterClass = (int) value[9];
    c.food           = (int) food;
    c.experience     = (int) experience;
    c.x              = (int) x;
    c.y              = (int) y;
    c.continent      = (int) continent;

    AddInventory (image, statsAt, c);

    outCharacter = std::move (c);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::SetPlaces
//
//  The places on the disk of `bytes` bytes of the save, which is in the order
//  of GetImage: the last of its sectors first.
//
////////////////////////////////////////////////////////////////////////////////

void Ultima1981Save::SetPlaces (std::vector<size_t> & ioPlaces, size_t recordAt, size_t imageAt, size_t bytes)
{
    constexpr size_t  kFirstSector = (size_t) kSaveTrack * 16;



    for (size_t i = 0; i < bytes; i++)
    {
        size_t  at     = imageAt + i;
        size_t  sector = kFirstSector + (size_t) kSaveSectors - 1 - at / kSectorBytes;

        ioPlaces[recordAt + i] = sector * kSectorBytes + at % kSectorBytes;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryFindRecord
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryFindRecord (const std::vector<Byte> & sectors, std::vector<size_t> & outPlaces)
{
    struct Variable
    {
        char    first;
        char    second;
        size_t  recordAt;
    };

    struct Counts
    {
        char    first;
        char    second;
        size_t  recordAt;
        size_t  bytes;
    };

    static constexpr Variable  kVariables[] =
    {
        { 'F', 'O', kFoodAt       },
        { 'E', 'P', kExperienceAt },
        { 'T', 'X', kXAt          },
        { 'T', 'Y', kYAt          },
        { 'F', 'A', kContinentAt  },
        { 'G', '1', kGemsAt                    },
        { 'G', '2', kGemsAt + 1 * kNumberBytes },
        { 'G', '3', kGemsAt + 2 * kNumberBytes },
        { 'G', '4', kGemsAt + 3 * kNumberBytes },
        { 'T', 'I', kTimeAt                    },
    };

    static constexpr Counts  kCounts[] =
    {
        { 'P', 'W', kWeaponsAt, kArmorAt     - kWeaponsAt },
        { 'A', 'R', kArmorAt,   kSpellsAt    - kArmorAt   },
        { 'S', 'P', kSpellsAt,  kSpellAt     - kSpellsAt  },
        { 'R', 'E', kSpellAt,   kGemsAt      - kSpellAt   },
    };

    constexpr size_t   kHeaderBytes = 7;
    std::vector<Byte>  image;
    size_t             statsAt      = 0;
    size_t             tableAt      = 0;
    size_t             at           = 0;



    outPlaces.clear();

    if (!IsFound (sectors))
    {
        return false;
    }

    image = GetImage (sectors);

    if (!TryFindStats (image, statsAt))
    {
        return false;
    }

    outPlaces.assign (kRecordBytes, UltimaFields::kNoPlace);
    SetPlaces (outPlaces, 0, statsAt + kHeaderBytes, kStatsCount * kNumberBytes);

    tableAt = FindVariables (image, statsAt);

    for (const Variable & variable : kVariables)
    {
        if (TryFindVariable (image, tableAt, statsAt, variable.first, variable.second, at))
        {
            SetPlaces (outPlaces, variable.recordAt, at, kNumberBytes);
        }
    }

    for (const Array & array : CollectArrays (image, statsAt))
    {
        for (const Counts & counts : kCounts)
        {
            if (array.first == (Byte) counts.first && array.second == (Byte) counts.second)
            {
                SetPlaces (outPlaces, counts.recordAt, array.at + kHeaderBytes, (std::min) (counts.bytes, array.bytes - kHeaderBytes));
            }
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word Ultima1981Save::ReadWord (std::span<const Byte> image, size_t at)
{
    constexpr int  kByteBits = 8;



    return (Word) (image[at] | (image[at + 1] << kByteBits));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetFileSectors
//
//  The sectors of the file BEVERY in order, from its track and sector list:
//  the save's twelve, which are together, and the others, which aren't. Empty
//  when the list isn't there.
//
//
////////////////////////////////////////////////////////////////////////////////

std::vector<size_t> Ultima1981Save::GetFileSectors (std::span<const Byte> sectors)
{
    constexpr size_t     kListSector      = (size_t) kSaveTrack * 16 + kSaveSectors;
    constexpr size_t     kFirstPair       = 12;
    constexpr size_t     kPairBytes       = 2;
    constexpr size_t     kSectorsPerTrack = 13;
    std::vector<size_t>  found;



    if (sectors.size() < (kListSector + 1) * kSectorBytes)
    {
        return found;
    }

    for (size_t at = kFirstPair; at < kSectorBytes; at += kPairBytes)
    {
        size_t  track    = sectors[kListSector * kSectorBytes + at];
        size_t  sector   = sectors[kListSector * kSectorBytes + at + 1];
        size_t  number   = track * kSectorsPerTrack + sector;
        size_t  expected = kListSector - 1 - found.size();

        if (track == 0 && sector == 0)
        {
            break;
        }

        if (sector >= kSectorsPerTrack || (number + 1) * kSectorBytes > sectors.size() || (found.size() < kSaveSectors && number != expected))
        {
            return {};
        }

        found.push_back (number);
    }

    return found.size() < kSaveSectors ? std::vector<size_t>() : found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryFindTables
//
//  From the pointers the game saves at the start of the file. They must agree
//  with the arrays.
//
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryFindTables (std::span<const Byte> image, Tables & outTables)
{
    constexpr size_t    kPointersEnd = kStringsPtrAt + sizeof (Word);
    constexpr size_t    kHeaderBytes = 4;
    size_t              statsAt      = 0;
    size_t              base         = 0;
    size_t              strings      = 0;
    std::vector<Array>  arrays;



    if (image.size() < kPointersEnd || !TryFindStats (image, statsAt) || ReadWord (image, 0) < kHeaderBytes)
    {
        return false;
    }

    //  The address in memory of the file's first byte, which is its header.
    base = ReadWord (image, 0) - kHeaderBytes;

    if (ReadWord (image, kArraysPtrAt) < base || ReadWord (image, kFreePtrAt) < base)
    {
        return false;
    }

    outTables.arraysAt  = ReadWord (image, kArraysPtrAt) - base;
    outTables.arraysEnd = ReadWord (image, kFreePtrAt)   - base;
    strings             = (std::min) ((size_t) ReadWord (image, kStringsPtrAt), base + image.size());

    if (outTables.arraysAt != statsAt || outTables.arraysEnd + base > strings)
    {
        return false;
    }

    outTables.freeBytes = strings - base - outTables.arraysEnd;
    arrays              = CollectArrays (image, statsAt);

    return std::ranges::any_of (arrays, [&outTables] (const Array & array) { return array.at + array.bytes == outTables.arraysEnd; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::CanAddGems
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::CanAddGems (std::span<const Byte> sectors)
{
    std::vector<Byte>  image;
    Tables             tables;



    for (size_t sector : GetFileSectors (sectors))
    {
        std::ranges::copy (sectors.subspan (sector * kSectorBytes, kSectorBytes), std::back_inserter (image));
    }

    return TryFindTables (image, tables) && tables.freeBytes >= kGems * kEntryBytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::AddGems
//
//  The strings are at the end of the file, and nothing in it has the address
//  of an array, so only the arrays and two pointers change.
//
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima1981Save::AddGems (std::span<Byte> ioSectors, std::vector<size_t> & outPlaces)
{
    constexpr int        kByteBits = 8;
    HRESULT              hr        = S_OK;
    bool                 canAdd    = CanAddGems (ioSectors);
    bool                 isFound   = false;
    std::vector<size_t>  sectors   = GetFileSectors (ioSectors);
    std::vector<Byte>    image;
    std::vector<Byte>    added;
    Tables               tables;
    size_t               at        = 0;
    size_t               tableAt   = 0;



    CBREx (canAdd, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t sector : sectors)
    {
        std::ranges::copy (ioSectors.subspan (sector * kSectorBytes, kSectorBytes), std::back_inserter (image));
    }

    isFound = TryFindTables (image, tables);
    CBRA (isFound);

    tableAt = FindVariables (image, tables.arraysAt);

    for (int gem = 1; gem <= kGems; gem++)
    {
        if (!TryFindVariable (image, tableAt, tables.arraysAt, 'G', (char) ('0' + gem), at))
        {
            added.push_back ('G');
            added.push_back ((Byte) ('0' + gem));
            added.insert    (added.end(), kNumberBytes, (Byte) 0);
        }
    }

    std::copy_backward (image.begin() + (ptrdiff_t) tables.arraysAt, image.begin() + (ptrdiff_t) tables.arraysEnd, image.begin() + (ptrdiff_t) (tables.arraysEnd + added.size()));
    std::ranges::copy  (added, image.begin() + (ptrdiff_t) tables.arraysAt);

    for (size_t pointer : { kArraysPtrAt, kFreePtrAt })
    {
        Word  value = (Word) (ReadWord (image, pointer) + added.size());

        image[pointer]     = (Byte) value;
        image[pointer + 1] = (Byte) (value >> kByteBits);
    }

    for (size_t i = 0; i < sectors.size(); i++)
    {
        std::ranges::copy (std::span (image).subspan (i * kSectorBytes, kSectorBytes), ioSectors.begin() + (ptrdiff_t) (sectors[i] * kSectorBytes));
    }

    isFound = TryFindRecord (std::vector<Byte> (ioSectors.begin(), ioSectors.end()), outPlaces);
    CBRA (isFound);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetName (std::span<const wchar_t * const> names, int index)
{
    bool  isKnown = index >= 0 && (size_t) index < names.size();



    return isKnown ? std::wstring (names[(size_t) index]) : std::format (L"{}", index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetWeaponName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetWeaponName (int weapon)
{
    return GetName (s_kWeapons, weapon);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetArmorName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetArmorName (int armor)
{
    return GetName (s_kArmor, armor);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetSpellName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetSpellName (int spell)
{
    return GetName (s_kSpells, spell);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetTransportName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetTransportName (int transport)
{
    return GetName (s_kTransport, transport);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetWeaponNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1981Save::GetWeaponNames()
{
    return s_kWeapons;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetArmorNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1981Save::GetArmorNames()
{
    return s_kArmor;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetSpellNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1981Save::GetSpellNames()
{
    return s_kSpells;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetGemNames
//
////////////////////////////////////////////////////////////////////////////////

std::span<const wchar_t * const> Ultima1981Save::GetGemNames()
{
    return s_kGemNames;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryReadFile
//
//  A binary file by its catalog entry, without its four-byte header. The
//  game's files are in a second catalog that isn't chained from the VTOC,
//  so every sector is searched for an entry with the name. The disk is read as 13-sector unless it's the size of a 16-sector
//  one.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryReadFile (const std::vector<Byte> & sectors, const std::string & name, std::vector<Byte> & outBytes)
{
    constexpr size_t  kEntriesAt   = 11;
    constexpr size_t  kEntryLength = 35;
    constexpr size_t  kEntries     = 7;
    constexpr size_t  kNameAt      = 3;
    constexpr size_t  kNameLength  = 30;
    constexpr size_t  kPairsAt     = 12;
    constexpr size_t  kHeaderBytes = 4;
    constexpr int     kTracks      = 35;
    constexpr Byte    kHighBit     = 0x80;
    constexpr Byte    kSpace       = 0xA0;
    int               perTrack     = sectors.size() == (size_t) kTracks * 16 * kSectorBytes ? 16 : 13;
    size_t            count        = sectors.size() / kSectorBytes;



    outBytes.clear();

    for (size_t sector = 0; sector < count && outBytes.empty(); sector++)
    {
        const Byte  * b = sectors.data() + sector * kSectorBytes;

        for (size_t e = 0; e < kEntries && outBytes.empty(); e++)
        {
            const Byte  * entry   = b + kEntriesAt + e * kEntryLength;
            bool          isMatch = entry[0] < kTracks && entry[1] < perTrack;

            for (size_t i = 0; i < kNameLength && isMatch; i++)
            {
                isMatch = entry[kNameAt + i] == (i < name.size() ? (Byte) (name[i] | kHighBit) : kSpace);
            }

            if (!isMatch)
            {
                continue;
            }

            const Byte  * list = sectors.data() + ((size_t) entry[0] * (size_t) perTrack + entry[1]) * kSectorBytes;

            for (size_t at = kPairsAt; at + 1 < kSectorBytes && list[at] != 0 && list[at] < kTracks && list[at + 1] < perTrack; at += 2)
            {
                const Byte  * data = sectors.data() + ((size_t) list[at] * (size_t) perTrack + list[at + 1]) * kSectorBytes;

                outBytes.insert (outBytes.end(), data, data + kSectorBytes);
            }
        }
    }

    if (outBytes.size() < kHeaderBytes)
    {
        outBytes.clear();
        return false;
    }

    outBytes.erase (outBytes.begin(), outBytes.begin() + kHeaderBytes);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::TryReadTerrain
//
//  The continent's map from the file BTERRAn: 64 by 64 bytes, each a tile
//  of Ultima1Map's in its high nibble and the place it is, such as which
//  town, in its low nibble. The game loads it at $1000.
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::TryReadTerrain (const std::vector<Byte> & sectors, int continent, std::vector<Byte> & outTiles)
{
    constexpr size_t   kTiles    = (size_t) Ultima1Map::kMapSide * Ultima1Map::kMapSide;
    constexpr int      kTileBits = 4;
    std::vector<Byte>  bytes;



    outTiles.clear();

    if (!TryReadFile (sectors, std::format ("BTERRA{}", continent), bytes) || bytes.size() < kTiles)
    {
        return false;
    }

    for (size_t i = 0; i < kTiles; i++)
    {
        outTiles.push_back ((Byte) (bytes[i] >> kTileBits));
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::IsFound
//
////////////////////////////////////////////////////////////////////////////////

bool Ultima1981Save::IsFound (const std::vector<Byte> & sectors)
{
    Character  character;



    return TryParse (sectors, character);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetRaceName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetRaceName (int race)
{
    switch (race)
    {
        case 1:  return L"Human";
        case 2:  return L"Elf";
        case 3:  return L"Dwarf";
        case 4:  return L"Hobbit";
        default: return std::format (L"Race {}", race);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::GetClassName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring Ultima1981Save::GetClassName (int characterClass)
{
    switch (characterClass)
    {
        case 1:  return L"Fighter";
        case 2:  return L"Cleric";
        case 3:  return L"Wizard";
        case 4:  return L"Thief";
        default: return std::format (L"Class {}", characterClass);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::MakeParagraph
//
////////////////////////////////////////////////////////////////////////////////

Paragraph Ultima1981Save::MakeParagraph (std::vector<Run> runs)
{
    Paragraph  paragraph;



    paragraph.runs = std::move (runs);

    return paragraph;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::MakeLabel
//
////////////////////////////////////////////////////////////////////////////////

Run Ultima1981Save::MakeLabel (const std::wstring & text)
{
    return Run { text, false, false, false, RunColor::Muted };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::MakeValue
//
////////////////////////////////////////////////////////////////////////////////

Run Ultima1981Save::MakeValue (const std::wstring & text)
{
    return Run { text, true, false, false, RunColor::Keyword };
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ultima1981Save::Decode
//
//  The title and position, the player's continent with the player marked,
//  then the character: name, race and class, hit points, food, gold and
//  experience, the six stats, and the inventory.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Ultima1981Save::Decode (const std::vector<Byte> & sectors, std::span<const bool> unreadable, DecodedFile & outFile, std::wstring & outError)
{
    HRESULT            hr       = S_OK;
    Character          c;
    std::wstring       items;
    std::vector<Byte>  tiles;
    bool               isParsed = TryParse (sectors, c);



    UNREFERENCED_PARAMETER (unreadable);

    outFile        = DecodedFile();
    outFile.format = FileFormat::UltimaSave;
    outFile.kind   = DecodedFile::Kind::Document;

    CBRFEx (isParsed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), outError = L"The disk doesn't have an Ultima saved game.");

    outFile.paragraphs.push_back (MakeParagraph ({ Run { L"Ultima (1981)", true } }));
    outFile.paragraphs.push_back (MakeParagraph ({ Run { std::format (L"Saved game, the player in {} at column {}, row {}", Ultima1Map::GetContinentName (c.continent), c.x, c.y), false, false, false, RunColor::Muted } }));

    if (TryReadTerrain (sectors, c.continent, tiles))
    {
        Paragraph  map;

        Ultima1Map::RenderMap (tiles, c.x, c.y, map);
        outFile.paragraphs.push_back (std::move (map));
        Ultima1Map::AddLegend (outFile.paragraphs, true);
    }

    outFile.paragraphs.push_back (Paragraph());
    outFile.paragraphs.push_back (MakeParagraph ({ Run { c.name, true },
                                                   Run { std::format (L"   {} {}", GetRaceName (c.race), GetClassName (c.characterClass)), false, true, false, RunColor::Muted } }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"HP "),      MakeValue (std::format (L"{}", c.hitPoints)),
                                                   MakeLabel (L"   Food "), MakeValue (std::format (L"{}", c.food)),
                                                   MakeLabel (L"   Gold "), MakeValue (std::format (L"{}", c.gold)),
                                                   MakeLabel (L"   Exp "),  MakeValue (std::format (L"{}", c.experience)) }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Str "),     MakeValue (std::format (L"{}", c.strength)),
                                                   MakeLabel (L"   Agi "),  MakeValue (std::format (L"{}", c.agility)),
                                                   MakeLabel (L"   Sta "),  MakeValue (std::format (L"{}", c.stamina)) }));
    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Cha "),     MakeValue (std::format (L"{}", c.charisma)),
                                                   MakeLabel (L"   Wis "),  MakeValue (std::format (L"{}", c.wisdom)),
                                                   MakeLabel (L"   Int "),  MakeValue (std::format (L"{}", c.intelligence)) }));

    for (const auto & [name, count] : c.inventory)
    {
        items += std::format (L"{}{} {}", items.empty() ? L"" : L", ", count, name);
    }

    outFile.paragraphs.push_back (MakeParagraph ({ MakeLabel (L"Inventory "), MakeValue (items.empty() ? L"none" : items) }));

Error:
    return hr;
}
