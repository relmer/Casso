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
//  Code is found by following it from the segment's start and from each
//  relocated JSR, JMP, JSL and JML target. Each run of bytes not reached is
//  then decoded on trial, and kept as code only when nothing in it marks it
//  as data: a BRK, COP, WDM or STP, a branch out of the segment, or an
//  absolute address below $C000 or a JSL that has no relocation. The rest
//  is data: DS for zeros, ASC for text and HEX for anything else.
//
//  A data segment is listed as data the same way.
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

    //  The accumulator and index widths an instruction is decoded with.
    struct Widths
    {
        bool  wideM = true;
        bool  wideX = true;
    };

    struct Pending
    {
        uint32_t  offset = 0;
        Widths    widths;
    };

    struct State
    {
        const OmfSegmentImage                    * image   = nullptr;
        uint32_t                                   origin  = 0;
        std::map<uint32_t, std::string>            labels;
        std::set<uint32_t>                         pointers;
        std::map<uint32_t, size_t>                 strings;     // offset to the string's length
        std::multimap<uint32_t, OmfRelocation>     fields;      // by the field's offset
        std::set<uint32_t>                         jumps;       // relocated JSR, JMP, JSL and JML targets
        std::map<uint32_t, Widths>                 code;        // each instruction's offset
        std::set<uint32_t>                         osCalls;     // each GS/OS call number's offset
        std::vector<bool>                          covered;     // bytes of code, pointers, strings and calls
        std::vector<Item>                          items;
    };

    //  One trial at following code: what it found, kept only if it succeeds.
    struct Trace
    {
        std::vector<bool>           covered;
        std::map<uint32_t, Widths>  code;
        std::set<uint32_t>          osCalls;
        std::vector<Pending>        pending;
        size_t                      count = 0;
    };

    static void                   CollectTargets     (State & state);
    static void                   FindCode           (State & state);
    static std::vector<uint32_t>  GetTrialStarts     (const State & state);
    static bool                   TryTrace           (State & state, uint32_t start, bool trial);
    static bool                   TracePath          (const State & state, const Pending & from, bool trial, Trace & ioTrace);
    static bool                   IsPlausible        (const State & state, uint32_t at, const DisassembledLine & line);
    static void                   WalkCode           (State & state);
    static void                   WalkData           (State & state);
    static void                   AddDataItem        (State & state, uint32_t & ioAt);
    static uint32_t               GetDataLimit       (const State & state, uint32_t at);
    static size_t                 CountZeros         (std::span<const Byte> bytes, uint32_t at, uint32_t limit);
    static size_t                 CountText          (std::span<const Byte> bytes, uint32_t at, uint32_t limit);
    static bool                   TryAddDataItem     (State & state, uint32_t & ioAt);
    static void                   AddOsCall          (State & state, uint32_t & ioAt);
    static void                   ApplyRelocations   (const State & state, uint32_t fieldOffset, DisassembledLine & ioLine);
    static void                   AddBranchLabels    (State & state);
    static void                   Emit               (const State & state, std::vector<std::wstring> & outLines);
    static uint32_t               GetNextBoundary    (const State & state, uint32_t at);
    static bool                   TryGetPascalString (std::span<const Byte> bytes, uint32_t at, size_t & outLength);
    static bool                   IsJumpOperand      (std::span<const Byte> bytes, uint32_t fieldOffset);
    static std::string            MakeLabel          (uint32_t address);
    static void                   ReplaceNumber      (std::string & ioOperand, const std::string & text);
    static uint32_t               ReadField          (std::span<const Byte> bytes, uint32_t at, size_t size);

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
    static constexpr size_t    kOsCallBytes    = kOsCallSize + kPointerSize;
    static constexpr size_t    kMinZeroRun     = 4;
    static constexpr size_t    kMinText        = 4;
    static constexpr size_t    kMaxTrialCount  = 4096;
    static constexpr Word      kIoBase         = 0xC000;
    static constexpr Word      kSysFailMgr     = 0x1503;
    static constexpr Word      kQuitProDos16   = 0x0029;
    static constexpr Word      kQuitGsOs       = 0x2029;
    static constexpr Byte      kToolBankLow    = 0xE0;
    static constexpr Byte      kToolBankHigh   = 0xE1;
    static constexpr Byte      kJsr            = 0x20;
    static constexpr Byte      kJmp            = 0x4C;
    static constexpr Byte      kJml            = 0x5C;
    static constexpr Byte      kBra            = 0x80;
    static constexpr Byte      kBrl            = 0x82;
    static constexpr Byte      kPea            = 0xF4;
    static constexpr Byte      kPer            = 0x62;
};
