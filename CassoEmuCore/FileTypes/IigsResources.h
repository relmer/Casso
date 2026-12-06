#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IigsResources
//
//  A IIgs resource fork, as the Resource Manager chapter of the Apple IIgs
//  Toolbox Reference sets it out: a header with the map's offset, and the
//  map's index of 20-byte entries, each a type, an ID, the resource's offset
//  in the fork, its attributes and its size, to an entry of type 0.
//
////////////////////////////////////////////////////////////////////////////////

class IigsResources
{
public:
    static constexpr Word  kStyleBlock = 0x8012;

    struct Entry
    {
        Word      type       = 0;
        uint32_t  id         = 0;
        Word      attributes = 0;
        uint32_t  offset     = 0;
        uint32_t  size       = 0;
    };

    //  Every entry of the fork's index, in index order. False when the fork
    //  has no map, or its index runs past the fork's end before the end
    //  entry; the entries read before that are returned either way. An
    //  entry whose resource runs past the fork's end is listed, and
    //  GetResource returns false for it.
    static bool  List (std::span<const Byte> fork, std::vector<Entry> & outEntries);

    //  The resource of a type and ID; false when the fork doesn't have one,
    //  or its index or the resource runs past the fork's end.
    static bool  Find (std::span<const Byte> fork, Word type, uint32_t id, std::span<const Byte> & outResource);

    //  An entry's bytes; false when they run past the fork's end.
    static bool  GetResource (std::span<const Byte> fork, const Entry & entry, std::span<const Byte> & outResource);

    //  The Toolbox Reference's name for a standard resource type, such as
    //  "rIcon" for $8001, or empty for any other type.
    static std::wstring_view  GetTypeName (Word type);

    //  A labeled run of the fork's bytes.
    struct Part
    {
        size_t        first = 0;
        size_t        count = 0;
        std::wstring  label;

        bool  operator== (const Part &) const = default;
    };

    //  The fork's header, its map, and each resource, labeled with its type
    //  and ID, in order of their first byte. A part that overlaps the one
    //  before it, or runs past the fork's end, is cut to fit. False, with no
    //  parts, when the fork's index can't be read to its end entry.
    static bool  ListParts (std::span<const Byte> fork, std::vector<Part> & outParts);

private:
    static constexpr size_t  kHeaderBytes = 140;
    static constexpr size_t  kMapSizeAt   = 8;

    static constexpr size_t  kMapAt          = 4;
    static constexpr size_t  kToIndex        = 14;
    static constexpr size_t  kEntryBytes     = 20;
    static constexpr size_t  kEntryId        = 2;
    static constexpr size_t  kEntryOffset    = 6;
    static constexpr size_t  kEntryAttribute = 10;
    static constexpr size_t  kEntrySize      = 12;

    static uint32_t  ReadLong (std::span<const Byte> bytes, size_t at);
    static Word      ReadWord (std::span<const Byte> bytes, size_t at);
};
