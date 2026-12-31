#pragma once

#include "Pch.h"

#include "Disassembler.h"
#include "FileTypes/CodeTracer.h"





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
//  label is on a separate line before the instruction it marks. A four-byte
//  relocated field is a pointer, listed as ADRL. A label no code jumps to,
//  over a Pascal string, is listed as STR. After a JSL to GS/OS, the call
//  number and the parameter block's address are data; after a JSL to the
//  toolbox, the call's name is a comment.
//
//  Code is found by following it from the segment's start and from each
//  relocated JSR, JMP, JSL and JML target. Each run of bytes on no path is
//  then decoded on trial, and is code only when nothing in it marks it as
//  data: a BRK, COP, WDM or STP, a branch out of the segment, or an
//  absolute address below $C000 or a JSL that has no relocation. The rest
//  is data: DS for zeros, ASC for text and HEX for anything else.
//
//  A long operand at an address `options` has a name for is written as the
//  name. A 16-bit absolute operand isn't: a segment loads into any bank, and
//  such an operand points into whatever the data bank is at run time.
//
//  A data segment is listed as data the same way.
//
//  ListFixed lists code loaded at a fixed address, such as a SYS or BIN
//  file. It has no relocations, so code is followed from the first byte and
//  through each JSR, JMP, JSL and JML into the program, and each address in
//  the program that an absolute operand refers to is a label. A call out of
//  the program is data unless it goes to the ROM, I/O or ProDOS area at
//  $BE00 and up, to page 3, or to the toolbox's banks. The program is in
//  bank 0, so any other absolute or long operand at an address with a name
//  in `options` is written as the name.
//
////////////////////////////////////////////////////////////////////////////////

class OmfListing
{
public:
    static void  List (const OmfSegmentImage     & image,
                       uint32_t                    origin,
                       bool                        code,
                       const DisassemblyContext  & options,
                       std::vector<std::wstring> & outLines);

    static void  ListFixed (std::span<const Byte>                  bytes,
                            Word                                   origin,
                            bool                                   longRegisters,
                            bool                                   followFlags,
                            const DisassemblyContext             & options,
                            std::vector<DisassembledInstruction> & outLines,
                            std::map<Word, std::string>          & outLabels);

    //  The column a label line's text starts in: under the bytes.
    static constexpr const char *  kLabelIndent = "      ";

private:
    struct Item
    {
        uint32_t                 offset = 0;
        DisassembledInstruction  line;
    };

    struct State
    {
        const OmfSegmentImage                    * image       = nullptr;
        const DisassemblyContext                 * options     = nullptr;
        uint32_t                                   origin      = 0;
        std::map<uint32_t, std::string>            labels;
        std::set<uint32_t>                         pointers;
        std::map<uint32_t, size_t>                 strings;     // offset to the string's length
        std::multimap<uint32_t, OmfRelocation>     fields;      // by the field's offset
        std::set<uint32_t>                         jumps;       // relocated JSR, JMP, JSL and JML targets
        std::map<uint32_t, CodeWidths>             code;        // each instruction's offset
        std::set<uint32_t>                         osCalls;     // each GS/OS call number's offset
        std::vector<Item>                          items;
        bool                                       fixed       = false;   // loaded at `origin`, with no relocations
        bool                                       followFlags = true;
        CodeWidths                                 start;                 // the widths at the first byte
    };

    //  A segment's bytes, as 65816 code, for the CodeTracer.
    class TraceTarget : public ICodeTraceTarget
    {
    public:
        explicit TraceTarget (const State & state) : m_state (state) {}

        bool  TryRead (uint32_t address, Byte & outValue) const override;
        bool  TryStep (uint32_t address, CodeWidths & ioWidths, CodeStep & outStep) const override;

    private:
        const State  & m_state;
    };

    static void         CollectTargets     (State & state);
    static void         FindCode           (State & state);
    static bool         IsPlausible        (const State & state, uint32_t at, const DisassembledInstruction & line);
    static void         AddFixedStep       (const State & state, const DisassembledInstruction & line, CodeStep & ioStep);
    static void         AddFixedLabels     (State & state);
    static void         WalkCode           (State & state);
    static void         WalkData           (State & state);
    static void         AddDataItem        (State & state, uint32_t & ioAt);
    static uint32_t     GetDataLimit       (const State & state, uint32_t at);
    static bool         TryAddDataItem     (State & state, uint32_t & ioAt);
    static void         AddOsCall          (State & state, uint32_t & ioAt);
    static void         ApplyRelocations   (const State & state, uint32_t fieldOffset, DisassembledInstruction & ioLine);
    static void         ApplySymbol        (const State & state, uint32_t fieldOffset, DisassembledInstruction & ioLine);
    static void         AddBranchLabels    (State & state);
    static void         Emit               (const State & state, std::vector<std::wstring> & outLines);
    static uint32_t     GetNextBoundary    (const State & state, uint32_t at);
    static bool         IsJumpOperand      (std::span<const Byte> bytes, uint32_t fieldOffset);
    static uint32_t     ReadField          (std::span<const Byte> bytes, uint32_t at, size_t size);

    static std::optional<uint32_t>  GetFixedTarget     (const State & state, const DisassembledInstruction & line);
    static std::optional<Word>      GetAbsoluteOperand (const DisassembledInstruction & line);

    static constexpr size_t    kPointerSize    = 4;
    static constexpr size_t    kOsCallSize     = 2;
    static constexpr int8_t    kBankShift      = -16;
    static constexpr int       kBankBits       = 16;
    static constexpr Byte      kLdxImmediate   = 0xA2;
    static constexpr Byte      kJsl            = 0x22;
    static constexpr size_t    kOsCallBytes    = kOsCallSize + kPointerSize;
    static constexpr size_t    kLdxBytes       = 3;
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
    static constexpr Word      kPage3          = 0x0300;
    static constexpr Word      kPage4          = 0x0400;
    static constexpr Word      kGlobals        = 0xBE00;
};
