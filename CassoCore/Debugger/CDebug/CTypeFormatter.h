#pragma once

#include "Debugger/CDebug/CLocation.h"

class CDebugInfo;
struct CMember;
struct CType;





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatter
//
//  C types and values formatted for the debugger: integers signed or
//  unsigned by type, `char` as its code and the character, pointers as
//  `$hhhh` and the symbol there, enums by enumerator, structs, unions, and
//  arrays as a summary of their members, and a type the reader does not
//  decode as its raw bytes. Also the reverse, for an edit: the bytes of a
//  value typed as text.
//
////////////////////////////////////////////////////////////////////////////////

class CTypeFormatter
{
public:
    using SymbolLookup = std::function<bool (Word address, std::string & name)>;

    //  The placeholder texts for a variable with no value at the PC: one in
    //  a register or memory at other addresses is not live here, and one with
    //  no location at all is optimized out. Where a variable not live here is
    //  live is the detail, for a tip: `in RC3 from $20F0 to $20FB`.
    static constexpr const char  * kpszOptimizedOut  = "<optimized out>";
    static constexpr const char  * kpszNotLive       = "<not live here>";
    static constexpr const char  * kpszNotAvailable  = "not available";
    static constexpr const char  * kpszUnknownName   = "<unknown>";
    static constexpr const char  * kpszNotLiveFormat = "in {} from ${:04X} to ${:04X}";

    //  The type under any typedef, const, and volatile; -1 for void.
    static int          GetUnderlyingType (const CDebugInfo & info, int type);
    static std::string  GetTypeName       (const CDebugInfo & info, int type);
    static uint32_t     GetSize           (const CDebugInfo & info, int type);

    //  The size of one element of an array, all dimensions after the first
    //  included, and the first dimension's count (0 when not given).
    static uint32_t     GetElementSize    (const CDebugInfo & info, int arrayType, uint32_t & count);

    //  A struct, union, array, or pointer to a type with a size: what the
    //  watch pane can expand.
    static bool         IsExpandable      (const CDebugInfo & info, int type);

    //  `<optimized out>`, `<not live here>` or `not available` when any byte
    //  is, for a value that is not a struct, union, or array; empty when every
    //  byte is there.
    static std::string  GetMissingText    (const CValueBytes & value);

    //  Where a value not live here is live, for a tip; empty otherwise.
    static std::string  GetMissingDetail  (const CValueBytes & value);

    //  Where a variable with no value at a PC is live at other addresses;
    //  empty when it has no location at all.
    static std::string  GetNotLiveDetail  (const CVariableLocation & location, uint32_t pc);

    static std::string  FormatValue       (const CDebugInfo & info, int type, const CValueBytes & value, const SymbolLookup & lookup);

    //  A bit field's value from the bytes of its storage, which start at
    //  the member's byte offset.
    static std::string  FormatBitField    (const CDebugInfo & info, const CMember & member, const CValueBytes & storage);
    static uint64_t     GetBits           (std::span<const Byte> storage, uint32_t bitOffset, uint32_t bitSize);
    static void         SetBits           (std::span<Byte> storage, uint32_t bitOffset, uint32_t bitSize, uint64_t value);

    //  The bytes of a value typed for a scalar type: a decimal, `0x` or `$`
    //  hex number, a character in single quotes, an enumerator, or true or
    //  false. Fails with the reason for any other text, or for a number
    //  that does not fit.
    static bool         TryParseValue     (const CDebugInfo & info, int type, const std::string & text, std::vector<Byte> & bytes, std::string & error);
    static bool         TryParseInteger   (const CDebugInfo & info, int type, const std::string & text, int64_t & value, std::string & error);

private:
    static constexpr size_t    kMaxSummaryItems = 8;
    static constexpr int       kBitsPerByte     = 8;
    static constexpr uint32_t  kMaxIntegerBytes = sizeof (uint64_t);
    static constexpr char      kFirstPrintable  = 0x20;
    static constexpr char      kLastPrintable   = 0x7E;
    static constexpr uint32_t  kPointerSize     = sizeof (Word);
    static constexpr uint32_t  kMaxIntegerBits  = kMaxIntegerBytes * kBitsPerByte;

    //  How far one name or summary has gone into the types under it. Types
    //  from a malformed file can contain themselves, or grow without limit.
    struct Nesting
    {
        static constexpr int  kMaxDepth = 64;
        static constexpr int  kMaxParts = 4096;

        int   depth = 0;
        int   parts = 0;
        bool  isCut = false;
    };

    static bool         TryEnter          (Nesting & nesting);
    static uint64_t     GetUnsigned       (std::span<const Byte> bytes);
    static int64_t      SignExtend        (uint64_t value, uint32_t bitCount);
    static bool         IsSignedType      (const CDebugInfo & info, int type);
    static std::string  FormatScalar      (const CDebugInfo & info, int type, uint64_t raw, uint32_t bitCount, const SymbolLookup & lookup);
    static std::string  FormatCharacter   (int64_t code);
    static std::string  FormatRawBytes    (const CValueBytes & value);
    static std::string  FormatNested      (const CDebugInfo & info, int type, const CValueBytes & value, const SymbolLookup & lookup, Nesting & nesting);
    static std::string  FormatAggregate   (const CDebugInfo & info, const CType & type, const CValueBytes & value, const SymbolLookup & lookup, Nesting & nesting);
    static std::string  FormatArray       (const CDebugInfo & info, int arrayType, const CValueBytes & value, const SymbolLookup & lookup, Nesting & nesting);
    static CValueBytes  Slice             (const CValueBytes & value, uint32_t offset, uint32_t size);
    static std::string  GetPlaceText      (const CLocationExpression & expression);
    static std::string  GetNestedName     (const CDebugInfo & info, int type, Nesting & nesting);
    static std::string  GetDeclaratorName (const CDebugInfo & info, int type, const std::string & inner, Nesting & nesting);
    static std::string  GetParameterList  (const CDebugInfo & info, const CType & function, Nesting & nesting);
};
