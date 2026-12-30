#pragma once

#include "Pch.h"

#include "Debugger/Pascal/PascalAddress.h"
#include "Debugger/Pascal/PCodeDialect.h"

class IPascalMemory;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalVersion / PascalBuild
//
//  Unknown is an interpreter that PascalInterpreterSearch found.
//
////////////////////////////////////////////////////////////////////////////////

enum class PascalVersion
{
    Unknown,
    Apple2_10,
    Apple2_11,
    Apple2_12,
    Apple2_13,
    Apple3_10,
    Apple3_11,
    Apple3_12,
};

enum class PascalBuild
{
    Development,     // SYSTEM.APPLE
    RunTime,         // RTSTRP.APPLE, for a program sold without the compiler
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterInfo
//
//  Where one interpreter build has the parts the debugger reads. The
//  registers are zero-page addresses. otherFetches has 0 in the places a build
//  doesn't use, and error is 0 for an interpreter whose error routine wasn't
//  found.
//
//  On the Apple ///, the frames and the heap are in extended memory, and each
//  segment can be in another pair of banks. After the segment addresses are the
//  extension bytes of the segments, a byte each.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalInterpreterInfo
{
    PascalVersion        version       = PascalVersion::Unknown;
    PascalBuild          build         = PascalBuild::Development;
    bool                 is128K        = false;
    Word                 opcodeTable   = 0;
    Word                 fetch         = 0;
    std::array<Word, 3>  otherFetches  = {};
    Word                 error         = 0;
    Word                 loader        = 0;   // the routine that brings a segment into memory
    Word                 segmentTable  = 0;   // a word per segment: the address of its last word
    Word                 segmentCounts = 0;   // a word per segment: how many calls into it are active
    Byte                 base          = 0;
    Byte                 mp            = 0;
    Byte                 jtab          = 0;
    Byte                 seg           = 0;
    Byte                 ipc           = 0;
    Byte                 np            = 0;
    Byte                 kp            = 0;
    PCodeDialectId       dialect       = PCodeDialectId::Apple2;

    bool  IsApple3        ()        const { return version == PascalVersion::Apple3_10 || version == PascalVersion::Apple3_11 || version == PascalVersion::Apple3_12; }
    bool  IsFetch         (Word pc) const { return pc != 0 && (pc == fetch || std::ranges::contains (otherFetches, pc)); }
    int   GetSegmentCount ()        const { return IsApple3() ? kApple3Segments : (segmentTable - segmentCounts) / 2; }
    Word  GetExtensions   ()        const { return IsApple3() ? (Word) (segmentTable + kApple3Segments * 2) : (Word) 0; }

    //  The first instruction of the error routine: STA on the Apple II, and LDY
    //  on the Apple ///.
    Byte  GetErrorOpcode  ()        const { return IsApple3() ? (Byte) 0xA0 : (Byte) 0x8D; }

    //  No variable is on the zero page, the 6502's stack, or the Apple II's text
    //  screen.
    Word  GetHeapFirst    ()        const { return IsApple3() ? (Word) 0x0100 : (Word) 0x0800; }

    static constexpr int  kApple3Segments = 64;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalInterpreterTable
//
//  The interpreter builds Casso has met, each recognized by the first bytes
//  of its segment loader at the loader's address. The loader is above the
//  banked part of the language card, so it is mapped during a call to code in
//  the card's other bank.
//
////////////////////////////////////////////////////////////////////////////////

class PascalInterpreterTable
{
public:
    static constexpr size_t  kSignatureBytes = 7;

    struct Row
    {
        PascalInterpreterInfo              info;
        std::array<Byte, kSignatureBytes>  signature;
    };

    static std::span<const Row>           GetRows();

    //  The row whose signature is in memory, or null.
    static const PascalInterpreterInfo  * Find    (const IPascalMemory & memory);
    static bool                           Matches (const Row & row, const IPascalMemory & memory);

    static std::string                    GetText (const PascalInterpreterInfo & info);
};
