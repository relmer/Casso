#pragma once

#include "Pch.h"

#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  OmfRelocation and OmfSegmentImage
//
//  A segment's bytes as the loader lays them out, before it relocates them:
//  its CONST and LCONST bytes, zeros for each DS and expression, and the
//  fields its relocation records patch.
//
////////////////////////////////////////////////////////////////////////////////

struct OmfRelocation
{
    uint32_t  offset  = 0;   // the field's offset in the segment
    Byte      size    = 0;   // the field's bytes
    int8_t    shift   = 0;   // the bits the address is shifted left by; negative is right
    uint32_t  value   = 0;   // the offset the field refers to
    int       segment = 0;   // the segment referred to, or 0 for this one
};


struct OmfSegmentImage
{
    std::vector<Byte>                             bytes;
    std::vector<OmfRelocation>                    relocations;
    std::map<uint32_t, std::string>               labels;   // GLOBAL and LOCAL names, by offset
    std::map<uint32_t, std::vector<std::string>>  notes;    // records that aren't bytes, by offset
};





////////////////////////////////////////////////////////////////////////////////
//
//  OmfListing
//
//  A segment as a 65816 listing. Each relocated operand is a label, and each
//  label has a line of its own before the instruction it marks. A four-byte
//  relocated field is a pointer, listed as ADRL. A label no code jumps to,
//  over a Pascal string, is listed as STR. After a JSL to GS/OS, the call
//  number and the parameter block's address are data; after a JSL to the
//  toolbox, the call's name is a comment.
//
//  A data segment is listed as HEX, eight bytes a line.
//
////////////////////////////////////////////////////////////////////////////////

class OmfListing
{
public:
    static void  List (const OmfSegmentImage & image, uint32_t origin, bool code, std::vector<std::wstring> & outLines);

    //  The column a label line's text starts in: under the bytes.
    static constexpr const char *  kLabelIndent = "      ";

private:
    struct Item
    {
        uint32_t          offset = 0;
        DisassembledLine  line;
    };

    struct State
    {
        const OmfSegmentImage                    * image   = nullptr;
        uint32_t                                   origin  = 0;
        std::map<uint32_t, std::string>            labels;
        std::set<uint32_t>                         pointers;
        std::map<uint32_t, size_t>                 strings;     // offset to the string's length
        std::multimap<uint32_t, OmfRelocation>     fields;      // by the field's offset
        std::vector<Item>                          items;
    };

    static void         CollectTargets     (State & state);
    static void         WalkCode           (State & state);
    static void         WalkData           (State & state);
    static bool         TryAddDataItem     (State & state, uint32_t & ioAt);
    static void         AddOsCall          (State & state, uint32_t & ioAt);
    static void         ApplyRelocations   (const State & state, uint32_t fieldOffset, DisassembledLine & ioLine);
    static void         AddBranchLabels    (State & state);
    static void         Emit               (const State & state, std::vector<std::wstring> & outLines);
    static uint32_t     GetNextBoundary    (const State & state, uint32_t at);
    static bool         TryGetPascalString (std::span<const Byte> bytes, uint32_t at, size_t & outLength);
    static bool         IsJumpOperand      (std::span<const Byte> bytes, uint32_t fieldOffset);
    static std::string  MakeLabel          (uint32_t address);
    static void         ReplaceNumber      (std::string & ioOperand, const std::string & text);
    static uint32_t     ReadField          (std::span<const Byte> bytes, uint32_t at, size_t size);

    static constexpr size_t    kPointerSize    = 4;
    static constexpr size_t    kOsCallSize     = 2;
    static constexpr size_t    kHexPerLine     = 8;
    static constexpr size_t    kMinString      = 2;
    static constexpr int8_t    kBankShift      = -16;
    static constexpr Byte      kLdxImmediate   = 0xA2;
    static constexpr Byte      kJsl            = 0x22;
    static constexpr Byte      kFirstPrintable = 0x20;
    static constexpr Byte      kLastPrintable  = 0x7E;
    static constexpr uint32_t  kWordLimit      = 0x10000;
};
