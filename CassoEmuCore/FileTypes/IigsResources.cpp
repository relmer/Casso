#include "Pch.h"

#include "FileTypes/IigsResources.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::ReadLong
//
////////////////////////////////////////////////////////////////////////////////

uint32_t IigsResources::ReadLong (std::span<const Byte> bytes, size_t at)
{
    return (uint32_t) bytes[at] | ((uint32_t) bytes[at + 1] << 8) | ((uint32_t) bytes[at + 2] << 16) | ((uint32_t) bytes[at + 3] << 24);
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::ReadWord
//
////////////////////////////////////////////////////////////////////////////////

Word IigsResources::ReadWord (std::span<const Byte> bytes, size_t at)
{
    return (Word) (bytes[at] | (bytes[at + 1] << 8));
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::List
//
//  The index starts at the map's offset to it, from the map's start.
//
////////////////////////////////////////////////////////////////////////////////

bool IigsResources::List (std::span<const Byte> fork, std::vector<Entry> & outEntries)
{
    size_t  map   = 0;
    size_t  entry = 0;



    outEntries.clear();

    if (fork.size() < kMapAt + 4)
    {
        return false;
    }

    map = ReadLong (fork, kMapAt);

    if (map > fork.size() || fork.size() - map < kToIndex + 2)
    {
        return false;
    }

    entry = map + ReadWord (fork, map + kToIndex);

    while (entry <= fork.size() && fork.size() - entry >= kEntryBytes)
    {
        Entry  found;

        found.type = ReadWord (fork, entry);

        if (found.type == 0)
        {
            return true;
        }

        found.id         = ReadLong (fork, entry + kEntryId);
        found.offset     = ReadLong (fork, entry + kEntryOffset);
        found.attributes = ReadWord (fork, entry + kEntryAttribute);
        found.size       = ReadLong (fork, entry + kEntrySize);

        outEntries.push_back (found);
        entry += kEntryBytes;
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::GetResource
//
////////////////////////////////////////////////////////////////////////////////

bool IigsResources::GetResource (std::span<const Byte> fork, const Entry & entry, std::span<const Byte> & outResource)
{
    if (entry.offset > fork.size() || entry.size > fork.size() - entry.offset)
    {
        return false;
    }

    outResource = fork.subspan (entry.offset, entry.size);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::Find
//
////////////////////////////////////////////////////////////////////////////////

bool IigsResources::Find (std::span<const Byte> fork, Word type, uint32_t id, std::span<const Byte> & outResource)
{
    std::vector<Entry>  entries;



    (void) List (fork, entries);

    for (const Entry & entry : entries)
    {
        if (entry.type == type && entry.id == id)
        {
            return GetResource (fork, entry, outResource);
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::GetTypeName
//
//  The standard types, $8001 to $802F and $C001 to $C003, from the Resource
//  Manager chapter of the Toolbox Reference.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring_view IigsResources::GetTypeName (Word type)
{
    static constexpr std::wstring_view  s_kAppleTypes[] =
    {
        L"rIcon",          L"rPicture",        L"rControlList",     L"rControlTemplate",
        L"rC1InputString", L"rPString",        L"rStringList",      L"rMenuBar",
        L"rMenu",          L"rMenuItem",       L"rTextForLETextBox2", L"rCtlDefProc",
        L"rCtlColorTbl",   L"rWindParam1",     L"rWindParam2",      L"rWindColor",
        L"rTextBlock",     L"rStyleBlock",     L"rToolStartup",     L"rResName",
        L"rAlertString",   L"rText",           L"rCodeResource",    L"rCDEVCode",
        L"rCDEVFlags",     L"rTwoRects",       L"rFileType",        L"rListRef",
        L"rCString",       L"rXCMD",           L"rXFCN",            L"rErrorString",
        L"rKTransTable",   L"rWString",        L"rC1OutputString",  L"rSoundSample",
        L"rTERuler",       L"rFSequence",      L"rCursor",          L"rItemStruct",
        L"rVersion",       L"rComment",        L"rBundle",          L"rFinderPath",
        L"rPaletteWindow", L"rTaggedStrings",  L"rPatternList",
    };
    static constexpr std::wstring_view  s_kHighTypes[] = { L"rRectList", L"rPrintRecord", L"rFont" };



    if (type >= 0x8001 && type < 0x8001 + std::size (s_kAppleTypes))
    {
        return s_kAppleTypes[type - 0x8001];
    }

    if (type >= 0xC001 && type < 0xC001 + std::size (s_kHighTypes))
    {
        return s_kHighTypes[type - 0xC001];
    }

    return {};
}





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources::ListParts
//
//  The header is the map's offset and size and the memo, ahead of
//  everything else. A resource with no standard type name is labeled with
//  its type number.
//
////////////////////////////////////////////////////////////////////////////////

bool IigsResources::ListParts (std::span<const Byte> fork, std::vector<Part> & outParts)
{
    std::vector<Entry>  entries;
    std::vector<Part>   parts;
    size_t              map     = 0;
    size_t              end     = 0;



    outParts.clear();

    if (!List (fork, entries))
    {
        return false;
    }

    map = ReadLong (fork, kMapAt);
    parts.push_back ({ 0, (std::min) (kHeaderBytes, map), L"Header" });
    parts.push_back ({ map, fork.size() >= kMapSizeAt + 4 ? ReadLong (fork, kMapSizeAt) : 0, L"Resource map" });

    for (const Entry & entry : entries)
    {
        std::wstring_view  typeName = GetTypeName (entry.type);
        std::wstring       type     = typeName.empty() ? std::format (L"${:04X}", entry.type) : std::wstring (typeName);

        parts.push_back ({ entry.offset, entry.size, std::format (L"{} ${:08X}", type, entry.id) });
    }

    std::stable_sort (parts.begin(), parts.end(), [] (const Part & a, const Part & b) { return a.first < b.first; });

    for (Part & part : parts)
    {
        size_t  first = (std::max) (part.first, end);
        size_t  last  = (std::min) (part.first + part.count, fork.size());

        if (first < last)
        {
            part.count = last - first;
            part.first = first;
            end        = last;
            outParts.push_back (std::move (part));
        }
    }

    return true;
}
