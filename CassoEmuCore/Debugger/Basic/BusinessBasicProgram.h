#pragma once

#include "Pch.h"

#include "Debugger/Basic/ApplesoftProgram.h"
#include "Debugger/Basic/IBasicProgram.h"
#include "Debugger/DebugAddress.h"





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgram
//
//  The Apple ///'s Business BASIC 1.23 program and its state (research R19).
//  The interpreter's zero page is $1A00 with its extension bytes at $1600,
//  and its stack is $1B00; all three are in the system bank's first 8K,
//  which is always in the 64K view. The program, the variables and the
//  strings are in the switched banks, accessed through the extended
//  pointers: an address and an extension byte $8n, where $0000 to $7FFF is
//  in bank n and $8000 up is in bank n + 1. BasicLine::address and the text
//  pointer count bytes from the start of the program.
//
////////////////////////////////////////////////////////////////////////////////

class BusinessBasicProgram : public IBasicProgram
{
public:
    using PeekView = std::function<Byte (Word)>;
    using PeekBank = std::function<bool (Byte bank, Word address, Byte & value)>;

    static constexpr Byte  kSystemBank  = 0xFF;      // PeekBank's bank for the system bank

    static constexpr Word  kZeroPage    = 0x1A00;
    static constexpr Word  kExtension   = 0x1600;
    static constexpr Word  kStack       = 0x1B00;
    static constexpr Byte  kTxtTab      = 0x39;
    static constexpr Byte  kVarTab      = 0x3B;
    static constexpr Byte  kAryTab      = 0x3D;
    static constexpr Byte  kStrEnd      = 0x3F;
    static constexpr Byte  kFreTop      = 0x41;
    static constexpr Byte  kMemSiz      = 0x49;
    static constexpr Byte  kCurLin      = 0x4B;
    static constexpr Byte  kErrNum      = 0x95;
    static constexpr Byte  kErrFlg      = 0x96;
    static constexpr Byte  kRemStk      = 0x97;
    static constexpr Byte  kTxtPtr      = 0xBC;

    //  Release 1.23's code, in the 64K view with the interpreter's bank in.
    static constexpr Word  kNewStt      = 0x67E9;
    static constexpr Word  kStatement   = 0x685C;    // the JSR to the statement dispatcher
    static constexpr Word  kProgramEnd  = 0x6886;    // NEWSTT at the program's end
    static constexpr Word  kError       = 0x5E3C;    // ERROR, the error's code in X

    static constexpr Byte  kEscape      = 0xFF;      // a word from the second list follows
    static constexpr Byte  kGosubToken  = 0xBE;
    static constexpr Byte  kForToken    = 0x81;
    static constexpr int   kGosubBytes  = 6;
    static constexpr int   kForBytes    = 20;
    static constexpr int   kListColumn  = 6;         // LIST's column for a line's first statement

    BusinessBasicProgram (PeekView view, PeekBank bank) : m_view (std::move (view)), m_bank (std::move (bank)) {}

    //  Whether release 1.23's statement loop and ERROR are in the view.
    static bool         IsPresent       (const PeekView & view);
    static bool         IsPresentInBank (const PeekBank & bank);

    //  The bytes IsPresent compares at kNewStt and at kError.
    static std::span<const Byte>  GetStatementSignature ();
    static std::span<const Byte>  GetErrorSignature     ();

    //  The word for a token: a statement word, or with isEscape the word
    //  after $FF; null for an unused token.
    static const char * GetKeyword   (Byte token, bool isEscape);

    //  A real as PRINT prints it, from its four bytes: the exponent, then
    //  three mantissa bytes with the sign in the first one's top bit.
    static std::string  FormatReal   (const std::array<Byte, 4> & bytes);
    static std::string  FormatNumber (double value);

    //  The rows LIST prints for the lines.
    static std::vector<std::string>  GetListRows (const std::vector<BasicLine> & lines);

    //  A variable or array element as a program writes it: a letter, then
    //  letters, digits and periods, a type character and the subscripts.
    static bool         TryParseReference (const std::string & text, BasicReference & reference);

    //  The type character a program writes after a name, empty for a real.
    static const char * GetSuffix         (BasicType type);

    //  The writes that make a tokenized program the one in memory, as NEW
    //  and typing its lines do: its bytes from TXTTAB, the arrays and the
    //  variables empty after it, and string space from MEMSIZ down. False,
    //  with no writes, for a program that ends at MEMSIZ or above it.
    struct Write
    {
        DebugAddress  at;
        Byte          value = 0;
    };

    bool                 TryMakeLoadWrites (std::span<const Byte> tokenized, std::vector<Write> & writes) const;

    static constexpr const char * kNoRoom = "The listing does not fit in the memory Business BASIC has for the program.";

    //  The bytes from TXTTAB through the zero length and number that end
    //  the program.
    std::vector<Byte>    GetProgramBytes   () const;

    // IBasicProgram
    const char         * GetDialectName   () const override { return "Business BASIC"; }
    bool                 HasLongNames     () const override { return true; }
    bool                 TryGetListing    (std::vector<BasicLine> & lines) const override;
    std::optional<Word>  GetCurrentLine   () const override;
    bool                 IsAtPrompt       (Byte stackPointer) const override;
    bool                 HasTables        () const override { return true; }   // not checked for Business BASIC
    void                 GetVariables     (std::vector<BasicVariable> & variables) const override;
    void                 GetArrays        (std::vector<BasicArray> & arrays) const override;
    void                 GetFrames        (std::vector<BasicFrame> & frames) const override;
    Word                 GetTextPointer   (bool isAtStatement) const override;
    bool                 ParseReference   (const std::string & text, BasicReference & reference) const override { return TryParseReference (text, reference); }
    bool                 HasValue         (const BasicReference & reference) const override { return FindValue (reference).has_value(); }
    std::vector<Byte>    GetValueBytes    (const BasicReference & reference) const override;
    std::string          GetValueText     (const BasicReference & reference) const override;
    std::string          FormatValueBytes (BasicType type, const std::vector<Byte> & bytes) const override;

    Word                 GetStatementAddress  () const override { return kStatement; }
    Word                 GetProgramEndAddress () const override { return kProgramEnd; }
    Word                 GetErrorAddress      () const override { return kError; }
    bool                 IsAtLineStart        (Word line) const override;
    Word                 GetStatementStack    () const override;
    bool                 IsErrorHandled       () const override;
    std::string          GetErrorMessage      (Byte code) const override;
private:
    using Linear = uint32_t;     // bank n's offset o is n * $8000 + o

    struct VariableEntry
    {
        std::string  name;       // without the type character
        BasicType    type  = BasicType::Real;
        Linear       value = 0;
    };

    struct ArrayEntry
    {
        std::string        name;
        BasicType          type   = BasicType::Real;
        Linear             at     = 0;
        Linear             values = 0;
        Linear             end    = 0;
        std::vector<Word>  sizes;
    };

    std::vector<VariableEntry>  ReadVariables () const;
    std::vector<ArrayEntry>     ReadArrays    () const;

    Byte         PeekZero      (Byte offset) const { return m_view ((Word) (kZeroPage + offset)); }
    Word         PeekZeroWord  (Byte offset) const;
    Linear       PeekPointer   (Byte offset) const;
    Byte         PeekFar       (Linear at) const;
    Word         PeekFarWord   (Linear at) const;    // high byte first
    std::string  FormatValue   (Linear at, BasicType type) const;
    std::string  ReadName      (Linear at, int length) const;
    bool         IsName        (Linear at, int length) const;

    std::optional<Linear>  FindValue (const BasicReference & reference) const;

    DebugAddress  GetFarAddress    (Linear at) const;
    void          AddPointerWrites (Byte offset, Linear value, std::vector<Write> & writes) const;

    static int           GetWidth        (BasicType type);
    static BasicType     GetType         (Byte code);
    static Byte          GetCode         (BasicType type);
    static bool          IsNameCharacter (Byte ch);
    static double        ToDouble        (Byte exponent, uint32_t mantissa, int bits, bool isNegative);

    PeekView  m_view;
    PeekBank  m_bank;
};
