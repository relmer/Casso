#pragma once

#include "Pch.h"

#include "Disassembler.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolOperand
//
//  The address an absolute or long operand refers to, which a listing writes
//  as the address's name when it has one.
//
////////////////////////////////////////////////////////////////////////////////

struct SymbolOperand
{
    uint32_t  address   = 0;
    bool      isLong    = false;   // a 24-bit address
    bool      isStore   = false;   // STA, STX, STY or STZ
    bool      isIndexed = false;   // indexed by X or Y
};





////////////////////////////////////////////////////////////////////////////////
//
//  Disassembler65816
//
//  A linear walk over 65816 code, from the opcode map of WDC's W65C816S
//  datasheet. An immediate operand of an accumulator instruction is two
//  bytes while the M flag is clear and one while it is set, and of an index
//  register instruction likewise by the X flag. The walk starts with both
//  flags clear when `longRegisters` is set and both set otherwise; with
//  `followFlags`, a REP clears and a SEP sets the flags its operand has.
//
////////////////////////////////////////////////////////////////////////////////

class Disassembler65816
{
public:
    static void  Disassemble (std::span<const Byte>                  bytes,
                              Word                                   origin,
                              bool                                   longRegisters,
                              bool                                   followFlags,
                              std::vector<DisassembledInstruction> & outLines);

    //  The instruction at `at`, and the flags after it; false when its operand
    //  runs past the end of the bytes.
    static bool  TryDecodeOne (std::span<const Byte>     bytes,
                               size_t                    at,
                               Word                      origin,
                               bool                      followFlags,
                               bool                    & ioWideM,
                               bool                    & ioWideX,
                               DisassembledInstruction & outLine);

    //  The target of a branch or BRL, or nothing for any other instruction.
    static std::optional<Word>  GetBranchTarget (const DisassembledInstruction & line);

    //  The address an absolute or long operand refers to, or nothing for any
    //  other operand. PEA's operand is a constant.
    static std::optional<SymbolOperand>  GetSymbolOperand (const DisassembledInstruction & line);

private:
    //  Each addressing mode is a letter in s_kModes.
    static constexpr char  kImplied          = 'i';
    static constexpr char  kAccumulator      = 'A';
    static constexpr char  kImmediateM       = 'M';
    static constexpr char  kImmediateX       = 'I';
    static constexpr char  kImmediate8       = '8';
    static constexpr char  kDirect           = 'd';
    static constexpr char  kDirectX          = 'x';
    static constexpr char  kDirectY          = 'y';
    static constexpr char  kDirectIndirect   = 'n';
    static constexpr char  kDirectXIndirect  = 'N';
    static constexpr char  kDirectIndirectY  = 'o';
    static constexpr char  kDirectLong       = 'l';
    static constexpr char  kDirectLongY      = 'L';
    static constexpr char  kAbsolute         = 'a';
    static constexpr char  kAbsoluteX        = 'X';
    static constexpr char  kAbsoluteY        = 'Y';
    static constexpr char  kLong             = 'f';
    static constexpr char  kLongX            = 'F';
    static constexpr char  kIndirect         = 'j';
    static constexpr char  kXIndirect        = 'J';
    static constexpr char  kIndirectLong     = 'k';
    static constexpr char  kStack            = 's';
    static constexpr char  kStackIndirectY   = 'S';
    static constexpr char  kRelative         = 'r';
    static constexpr char  kRelativeLong     = 'R';
    static constexpr char  kBlockMove        = 'm';

    static constexpr Byte  kPer   = 0x62;
    static constexpr Byte  kPea   = 0xF4;
    static constexpr Byte  kRep   = 0xC2;
    static constexpr Byte  kSep   = 0xE2;
    static constexpr Byte  kFlagM = 0x20;
    static constexpr Byte  kFlagX = 0x10;

    //  Three letters an opcode, in opcode order, and each opcode's mode.
    static constexpr const char *  s_kMnemonics =
        "BRKORACOPORATSBORAASLORAPHPORAASLPHDTSBORAASLORA"
        "BPLORAORAORATRBORAASLORACLCORAINCTCSTRBORAASLORA"
        "JSRANDJSLANDBITANDROLANDPLPANDROLPLDBITANDROLAND"
        "BMIANDANDANDBITANDROLANDSECANDDECTSCBITANDROLAND"
        "RTIEORWDMEORMVPEORLSREORPHAEORLSRPHKJMPEORLSREOR"
        "BVCEOREOREORMVNEORLSREORCLIEORPHYTCDJMLEORLSREOR"
        "RTSADCPERADCSTZADCRORADCPLAADCRORRTLJMPADCRORADC"
        "BVSADCADCADCSTZADCRORADCSEIADCPLYTDCJMPADCRORADC"
        "BRASTABRLSTASTYSTASTXSTADEYBITTXAPHBSTYSTASTXSTA"
        "BCCSTASTASTASTYSTASTXSTATYASTATXSTXYSTZSTASTZSTA"
        "LDYLDALDXLDALDYLDALDXLDATAYLDATAXPLBLDYLDALDXLDA"
        "BCSLDALDALDALDYLDALDXLDACLVLDATSXTYXLDYLDALDXLDA"
        "CPYCMPREPCMPCPYCMPDECCMPINYCMPDEXWAICPYCMPDECCMP"
        "BNECMPCMPCMPPEICMPDECCMPCLDCMPPHXSTPJMLCMPDECCMP"
        "CPXSBCSEPSBCCPXSBCINCSBCINXSBCNOPXBACPXSBCINCSBC"
        "BEQSBCSBCSBCPEASBCINCSBCSEDSBCPLXXCEJSRSBCINCSBC";

    static constexpr const char *  s_kModes =
        "8N8sdddliMAiaaaf"
        "ronSdxxLiYAiaXXF"
        "aNfsdddliMAiaaaf"
        "ronSxxxLiYAiXXXF"
        "iN8smddliMAiaaaf"
        "ronSmxxLiYiifXXF"
        "iNRsdddliMAijaaf"
        "ronSxxxLiYiiJXXF"
        "rNRsdddliMiiaaaf"
        "ronSxxyLiYiiaXXF"
        "INIsdddliMiiaaaf"
        "ronSxxyLiYiiXXYF"
        "IN8sdddliMiiaaaf"
        "ronSnxxLiYiikXXF"
        "IN8sdddliMiiaaaf"
        "ronSaxxLiYiiJXXF";

    static size_t       GetOperandSize (char mode, bool wideM, bool wideX);
    static std::string  FormatOperand  (char mode, std::span<const Byte> operand, Word next);
};
