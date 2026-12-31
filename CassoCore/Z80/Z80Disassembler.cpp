#include "Pch.h"

#include "Z80/Z80Disassembler.h"





static constexpr Byte          s_kPrefixCb      = 0xCB;
static constexpr Byte          s_kPrefixDd      = 0xDD;
static constexpr Byte          s_kPrefixEd      = 0xED;
static constexpr Byte          s_kPrefixFd      = 0xFD;
static constexpr Byte          s_kHalt          = 0x76;
static constexpr int           s_kMemoryOperand = 6;    // the register code that means (HL)
static constexpr int           s_kRestartBytes  = 8;    // between the RST targets
static constexpr const char  * s_kRegisters[]   = { "B", "C", "D", "E", "H", "L", "(HL)", "A" };
static constexpr const char  * s_kConditions[]  = { "NZ", "Z", "NC", "C", "PO", "PE", "P", "M" };





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::TryDecode
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Disassembler::TryDecode (Word address, std::span<const Byte> bytes, Z80Instruction & outInstruction)
{
    DisassembledInstruction  & line       = outInstruction.line;
    Layout                     layout;
    bool                       isComplete = TryReadLayout (bytes, layout);
    size_t                     count      = isComplete ? layout.length : (std::min) (bytes.size(), kMaxInstructionBytes);



    outInstruction = {};
    line.address   = address;
    line.bytes.assign (bytes.begin(), bytes.begin() + count);

    if (!isComplete)
    {
        line.mnemonic = kUndefinedMnemonic;
        return false;
    }

    switch (layout.group)
    {
        case Group::kMain:  FormatMain (layout, line);                break;
        case Group::kCb:    FormatCb   (layout, line);                break;
        case Group::kEd:    FormatEd   (layout, line);                break;
        default:            SetText    (line, kNoOperationMnemonic);  break;
    }

    line.isDefined      = true;
    line.documented     = IsDocumented  (layout);
    outInstruction.kind = GetLayoutKind (layout);

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetLength
//
////////////////////////////////////////////////////////////////////////////////

size_t Z80Disassembler::GetLength (std::span<const Byte> bytes)
{
    Layout  layout;



    return TryReadLayout (bytes, layout) ? layout.length : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetKind
//
////////////////////////////////////////////////////////////////////////////////

Z80FlowKind Z80Disassembler::GetKind (std::span<const Byte> bytes)
{
    Layout  layout;



    return TryReadLayout (bytes, layout) ? GetLayoutKind (layout) : Z80FlowKind::Plain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::TryReadLayout
//
//  The displacement of an indexed instruction is before its immediate operand,
//  and in the DDCB and FDCB groups it is before the opcode.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Disassembler::TryReadLayout (std::span<const Byte> bytes, Layout & outLayout)
{
    size_t  count = (std::min) (bytes.size(), kMaxInstructionBytes);
    size_t  at    = 1;
    Byte    next  = 0;



    if (count == 0)
    {
        return false;
    }

    outLayout = {};
    std::copy_n (bytes.begin(), count, outLayout.bytes.begin());
    outLayout.opcode = outLayout.bytes[0];

    if (outLayout.opcode == s_kPrefixDd || outLayout.opcode == s_kPrefixFd)
    {
        next = outLayout.bytes[at];

        if (count > at && (next == s_kPrefixDd || next == s_kPrefixFd || next == s_kPrefixEd))
        {
            outLayout.group  = Group::kPrefixAlone;
            outLayout.length = at;
            return true;
        }

        outLayout.index  = outLayout.opcode == s_kPrefixDd ? Index::kIX : Index::kIY;
        outLayout.opcode = next;
        at++;
    }

    if (outLayout.opcode == s_kPrefixCb)
    {
        outLayout.group = Group::kCb;

        if (outLayout.index != Index::kHL)
        {
            outLayout.displacementAt = at++;
        }

        outLayout.opcode = outLayout.bytes[at++];
    }
    else if (outLayout.opcode == s_kPrefixEd)
    {
        outLayout.group     = Group::kEd;
        outLayout.opcode    = outLayout.bytes[at++];
        outLayout.operandAt = at;
        at                 += outLayout.GetX() == 1 && outLayout.GetZ() == 3 ? 2 : 0;
    }
    else
    {
        if (outLayout.index != Index::kHL && IsMemoryForm (outLayout.opcode))
        {
            outLayout.displacementAt = at++;
        }

        outLayout.operandAt = at;
        at                 += GetOperandSize (outLayout.opcode);
    }

    outLayout.length = at;
    return at <= count;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetOperandSize
//
//  The immediate bytes of an opcode in the main group.
//
////////////////////////////////////////////////////////////////////////////////

size_t Z80Disassembler::GetOperandSize (Byte opcode)
{
    int     y    = (opcode >> 3) & 7;
    int     z    = opcode & 7;
    size_t  size = 0;



    if ((opcode >> 6) == 0)
    {
        switch (z)
        {
            case 0:   size = y >= 2 ? 1 : 0;        break;
            case 1:   size = (y & 1) == 0 ? 2 : 0;  break;
            case 2:   size = y >= 4 ? 2 : 0;        break;
            case 6:   size = 1;                     break;
            default:                                break;
        }
    }
    else if ((opcode >> 6) == 3)
    {
        switch (z)
        {
            case 2:   size = 2;                                      break;
            case 3:   size = y == 0 ? 2 : y == 2 || y == 3 ? 1 : 0;  break;
            case 4:   size = 2;                                      break;
            case 5:   size = y == 1 ? 2 : 0;                         break;
            case 6:   size = 1;                                      break;
            default:                                                 break;
        }
    }

    return size;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::IsMemoryForm
//
//  Whether an opcode in the main group has the operand (HL), which a prefix
//  changes to (IX+d) or (IY+d). JP (HL) isn't one: its operand is HL itself.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Disassembler::IsMemoryForm (Byte opcode)
{
    int   y        = (opcode >> 3) & 7;
    int   z        = opcode & 7;
    bool  isMemory = false;



    switch (opcode >> 6)
    {
        case 0:   isMemory = y == s_kMemoryOperand && z >= 4 && z <= 6;                              break;
        case 1:   isMemory = (y == s_kMemoryOperand || z == s_kMemoryOperand) && opcode != s_kHalt;  break;
        case 2:   isMemory = z == s_kMemoryOperand;                                                  break;
        default:                                                                                     break;
    }

    return isMemory;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::IsIndexPairForm
//
//  Whether an opcode in the main group has HL as a whole pair, which a prefix
//  changes to IX or IY. EX DE,HL isn't one: it uses HL whatever the prefix.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Disassembler::IsIndexPairForm (Byte opcode)
{
    static constexpr Byte  kForms[] = { 0x09, 0x19, 0x21, 0x22, 0x23, 0x29, 0x2A, 0x2B, 0x39, 0xE1, 0xE3, 0xE5, 0xE9, 0xF9 };



    return std::ranges::find (kForms, opcode) != std::end (kForms);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::IsDocumented
//
//  Whether Zilog's manual has the instruction. Shift 6 of the CB group is SLL,
//  which it doesn't have.
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Disassembler::IsDocumented (const Layout & layout)
{
    static constexpr int  kSll         = 6;
    bool                  isDocumented = false;



    switch (layout.group)
    {
        case Group::kMain:
            isDocumented = layout.index == Index::kHL || IsMemoryForm (layout.opcode) || IsIndexPairForm (layout.opcode);
            break;

        case Group::kCb:
            isDocumented = (layout.GetX()  != 0           || layout.GetY() != kSll)
                        && (layout.index   == Index::kHL || layout.GetZ() == s_kMemoryOperand);
            break;

        case Group::kEd:
            isDocumented = IsEdDocumented (layout);
            break;

        default:
            break;
    }

    return isDocumented;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::IsEdDocumented
//
////////////////////////////////////////////////////////////////////////////////

bool Z80Disassembler::IsEdDocumented (const Layout & layout)
{
    int   y            = layout.GetY();
    int   z            = layout.GetZ();
    bool  isDocumented = false;



    if (layout.GetX() == 2)
    {
        return y >= 4 && z <= 3;
    }

    if (layout.GetX() != 1)
    {
        return false;
    }

    switch (z)
    {
        case 0:
        case 1:   isDocumented = y != s_kMemoryOperand;  break;
        case 4:   isDocumented = y == 0;                 break;
        case 5:   isDocumented = y <= 1;                 break;
        case 6:   isDocumented = y <= 3 && y != 1;       break;
        case 7:   isDocumented = y <= 5;                 break;
        default:  isDocumented = true;                   break;
    }

    return isDocumented;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetLayoutKind
//
////////////////////////////////////////////////////////////////////////////////

Z80FlowKind Z80Disassembler::GetLayoutKind (const Layout & layout)
{
    static constexpr int  kReturnColumn = 5;
    static constexpr int  kFirstRepeat  = 6;
    Z80FlowKind           kind          = Z80FlowKind::Plain;



    if (layout.group == Group::kMain)
    {
        kind = GetMainKind (layout);
    }
    else if (layout.group == Group::kEd && layout.GetX() == 1 && layout.GetZ() == kReturnColumn)
    {
        kind = Z80FlowKind::Return;
    }
    else if (layout.group == Group::kEd && layout.GetX() == 2 && layout.GetY() >= kFirstRepeat && layout.GetZ() <= 3)
    {
        kind = Z80FlowKind::RepeatingBlock;
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetMainKind
//
////////////////////////////////////////////////////////////////////////////////

Z80FlowKind Z80Disassembler::GetMainKind (const Layout & layout)
{
    static constexpr Byte  kDjnz        = 0x10;
    static constexpr Byte  kJr          = 0x18;
    static constexpr Byte  kJrFirst     = 0x20;    // JR NZ, and the other three follow
    static constexpr Byte  kJrMask      = 0xE7;
    static constexpr Byte  kJp          = 0xC3;
    static constexpr Byte  kRet         = 0xC9;
    static constexpr Byte  kCall        = 0xCD;
    static constexpr Byte  kJpHl        = 0xE9;
    static constexpr int   kColumnRet   = 0;
    static constexpr int   kColumnJp    = 2;
    static constexpr int   kColumnCall  = 4;
    static constexpr int   kColumnRst   = 7;
    Z80FlowKind            kind         = Z80FlowKind::Plain;



    switch (layout.opcode)
    {
        case s_kHalt:  return Z80FlowKind::Halt;
        case kDjnz:    return Z80FlowKind::ConditionalJump;
        case kJr:      return Z80FlowKind::Jump;
        case kJp:      return Z80FlowKind::Jump;
        case kJpHl:    return Z80FlowKind::Jump;
        case kRet:     return Z80FlowKind::Return;
        case kCall:    return Z80FlowKind::Call;
        default:       break;
    }

    if ((layout.opcode & kJrMask) == kJrFirst)
    {
        kind = Z80FlowKind::ConditionalJump;
    }
    else if (layout.GetX() == 3)
    {
        switch (layout.GetZ())
        {
            case kColumnRet:   kind = Z80FlowKind::ConditionalReturn;  break;
            case kColumnJp:    kind = Z80FlowKind::ConditionalJump;    break;
            case kColumnCall:  kind = Z80FlowKind::ConditionalCall;    break;
            case kColumnRst:   kind = Z80FlowKind::Restart;            break;
            default:                                                   break;
        }
    }

    return kind;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatMain
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatMain (const Layout & layout, DisassembledInstruction & line)
{
    switch (layout.GetX())
    {
        case 0:
            FormatBlock0 (layout, line);
            break;

        case 1:
            if (layout.opcode == s_kHalt)
            {
                SetText (line, "HALT");
            }
            else
            {
                SetText (line, "LD", GetRegisterText (layout, layout.GetY()) + "," + GetRegisterText (layout, layout.GetZ()));
            }

            break;

        case 2:
            FormatAlu (layout.GetY(), GetRegisterText (layout, layout.GetZ()), line);
            break;

        default:
            FormatBlock3 (layout, line);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatBlock0
//
//  Opcodes 00-3F.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatBlock0 (const Layout & layout, DisassembledInstruction & line)
{
    static constexpr const char  * kAccumulatorGroup[] = { "RLCA", "RRCA", "RLA", "RRA", "DAA", "CPL", "SCF", "CCF" };
    int                            y                   = layout.GetY();
    bool                           isOdd               = (y & 1) != 0;
    std::string                    pair                = GetPairText (layout, y >> 1);



    switch (layout.GetZ())
    {
        case 0:
            FormatRelativeGroup (layout, line);
            break;

        case 1:
            if (isOdd)
            {
                SetText (line, "ADD", GetIndexText (layout) + "," + pair);
            }
            else
            {
                SetText (line, "LD", pair + "," + FormatWord (layout.GetWord()));
            }

            break;

        case 2:
            FormatIndirectLoad (layout, line);
            break;

        case 3:
            SetText (line, isOdd ? "DEC" : "INC", pair);
            break;

        case 4:
            SetText (line, "INC", GetRegisterText (layout, y));
            break;

        case 5:
            SetText (line, "DEC", GetRegisterText (layout, y));
            break;

        case 6:
            SetText (line, "LD", GetRegisterText (layout, y) + "," + FormatByte (layout.GetByte()));
            break;

        default:
            SetText (line, kAccumulatorGroup[y]);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatRelativeGroup
//
//  A relative jump's operand is written as its target address.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatRelativeGroup (const Layout & layout, DisassembledInstruction & line)
{
    int   y      = layout.GetY();
    Word  target = (Word) (line.address + layout.length + (SByte) layout.GetByte());



    if (y == 0)
    {
        SetText (line, "NOP");
        return;
    }

    if (y == 1)
    {
        SetText (line, "EX", "AF,AF'");
        return;
    }

    if (y == 2)
    {
        SetText (line, "DJNZ", FormatWord (target));
    }
    else if (y == 3)
    {
        SetText (line, "JR", FormatWord (target));
    }
    else
    {
        SetText (line, "JR", std::string (s_kConditions[y - 4]) + "," + FormatWord (target));
    }

    SetTarget (line, target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatIndirectLoad
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatIndirectLoad (const Layout & layout, DisassembledInstruction & line)
{
    int          y       = layout.GetY();
    bool         isRead  = (y & 1) != 0;
    std::string  value   = (y >> 1) == 2 ? GetIndexText (layout) : "A";
    std::string  address;



    switch (y >> 1)
    {
        case 0:
            address = "(BC)";
            break;

        case 1:
            address = "(DE)";
            break;

        default:
            address = "(" + FormatWord (layout.GetWord()) + ")";
            SetAddress (line, layout.GetWord());
            break;
    }

    SetText (line, "LD", isRead ? value + "," + address : address + "," + value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatBlock3
//
//  Opcodes C0-FF.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatBlock3 (const Layout & layout, DisassembledInstruction & line)
{
    int          y         = layout.GetY();
    std::string  condition = s_kConditions[y];
    Word         restart   = (Word) (y * s_kRestartBytes);



    switch (layout.GetZ())
    {
        case 0:
            SetText (line, "RET", condition);
            break;

        case 1:
            FormatPopGroup (layout, line);
            break;

        case 2:
            SetText   (line, "JP", condition + "," + FormatWord (layout.GetWord()));
            SetTarget (line, layout.GetWord());
            break;

        case 3:
            FormatJumpGroup (layout, line);
            break;

        case 4:
            SetText   (line, "CALL", condition + "," + FormatWord (layout.GetWord()));
            SetTarget (line, layout.GetWord());
            break;

        case 5:
            FormatPushGroup (layout, line);
            break;

        case 6:
            FormatAlu (y, FormatByte (layout.GetByte()), line);
            break;

        default:
            SetText (line, "RST", FormatByte ((Byte) restart));
            line.hasTarget = true;
            line.target    = restart;
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatPopGroup
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatPopGroup (const Layout & layout, DisassembledInstruction & line)
{
    int  y = layout.GetY();



    switch (y)
    {
        case 1:   SetText (line, "RET");                                     break;
        case 3:   SetText (line, "EXX");                                     break;
        case 5:   SetText (line, "JP",  "(" + GetIndexText (layout) + ")");  break;
        case 6:   SetText (line, "POP", "AF");                               break;
        case 7:   SetText (line, "LD",  "SP," + GetIndexText (layout));      break;
        default:  SetText (line, "POP", GetPairText (layout, y >> 1));       break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatJumpGroup
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatJumpGroup (const Layout & layout, DisassembledInstruction & line)
{
    std::string  port = "(" + FormatByte (layout.GetByte()) + ")";



    switch (layout.GetY())
    {
        case 0:
            SetText   (line, "JP", FormatWord (layout.GetWord()));
            SetTarget (line, layout.GetWord());
            break;

        case 2:   SetText (line, "OUT", port + ",A");                      break;
        case 3:   SetText (line, "IN",  "A," + port);                      break;
        case 4:   SetText (line, "EX",  "(SP)," + GetIndexText (layout));  break;
        case 5:   SetText (line, "EX",  "DE,HL");                          break;
        case 6:   SetText (line, "DI");                                    break;
        default:  SetText (line, "EI");                                    break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatPushGroup
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatPushGroup (const Layout & layout, DisassembledInstruction & line)
{
    static constexpr int  kPushAf = 6;
    int                   y       = layout.GetY();



    if (y == 1)
    {
        SetText   (line, "CALL", FormatWord (layout.GetWord()));
        SetTarget (line, layout.GetWord());
    }
    else
    {
        SetText (line, "PUSH", y == kPushAf ? "AF" : GetPairText (layout, y >> 1));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatAlu
//
//  Zilog's manual has A as an operand of ADD, ADC, and SBC, which also have a
//  form for HL. The other operations have only the second operand.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatAlu (int operation, const std::string & value, DisassembledInstruction & line)
{
    static constexpr const char  * kOperations[] = { "ADD", "ADC", "SUB", "SBC", "AND", "XOR", "OR", "CP" };
    bool                           hasA          = operation == 0 || operation == 1 || operation == 3;



    SetText (line, kOperations[operation], (hasA ? "A," : "") + value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatCb
//
//  In the DDCB and FDCB groups, a shift, RES, or SET whose low three bits
//  select a register also copies the result there. BIT has no result to copy,
//  so its operand is the memory alone.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatCb (const Layout & layout, DisassembledInstruction & line)
{
    static constexpr const char  * kShifts[]     = { "RLC", "RRC", "RL", "RR", "SLA", "SRA", "SLL", "SRL" };
    static constexpr const char  * kBitGroups[]  = { "", "BIT", "RES", "SET" };
    static constexpr int           kGroupBit     = 1;
    int                            x             = layout.GetX();
    int                            z             = layout.GetZ();
    std::string                    operand       = GetRegisterText (layout, z);



    if (layout.index != Index::kHL)
    {
        operand = GetMemoryText (layout);

        if (x != kGroupBit && z != s_kMemoryOperand)
        {
            operand += std::string (",") + s_kRegisters[z];
        }
    }

    if (x == 0)
    {
        SetText (line, kShifts[layout.GetY()], operand);
    }
    else
    {
        SetText (line, kBitGroups[x], std::to_string (layout.GetY()) + "," + operand);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatEd
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatEd (const Layout & layout, DisassembledInstruction & line)
{
    static constexpr int           kFirstRow   = 4;
    static constexpr int           kColumns    = 4;
    static constexpr const char  * kBlocks[][kColumns] =
    {
        { "LDI",  "CPI",  "INI",  "OUTI" },
        { "LDD",  "CPD",  "IND",  "OUTD" },
        { "LDIR", "CPIR", "INIR", "OTIR" },
        { "LDDR", "CPDR", "INDR", "OTDR" },
    };



    if (layout.GetX() == 1)
    {
        FormatEdBlock1 (layout, line);
    }
    else if (layout.GetX() == 2 && layout.GetY() >= kFirstRow && layout.GetZ() < kColumns)
    {
        SetText (line, kBlocks[layout.GetY() - kFirstRow][layout.GetZ()]);
    }
    else
    {
        SetText (line, kNoOperationMnemonic);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatEdBlock1
//
//  Opcodes ED 40-7F. IN with register code 6 sets only the flags, and OUT with
//  it writes 0.
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::FormatEdBlock1 (const Layout & layout, DisassembledInstruction & line)
{
    static constexpr const char  * kModes[]         = { "0", "0", "1", "2" };
    static constexpr const char  * kMiscellaneous[] = { "LD", "LD", "LD", "LD", "RRD", "RLD", kNoOperationMnemonic, kNoOperationMnemonic };
    static constexpr const char  * kLoads[]         = { "I,A", "R,A", "A,I", "A,R", "", "", "", "" };
    int                            y                = layout.GetY();
    bool                           isOdd            = (y & 1) != 0;
    bool                           isMemoryCode     = y == s_kMemoryOperand;
    std::string                    pair             = GetPairText (layout, y >> 1);
    std::string                    address;



    switch (layout.GetZ())
    {
        case 0:
            SetText (line, "IN", std::string (isMemoryCode ? "F" : s_kRegisters[y]) + ",(C)");
            break;

        case 1:
            SetText (line, "OUT", std::string ("(C),") + (isMemoryCode ? "0" : s_kRegisters[y]));
            break;

        case 2:
            SetText (line, isOdd ? "ADC" : "SBC", "HL," + pair);
            break;

        case 3:
            address = "(" + FormatWord (layout.GetWord()) + ")";
            SetText    (line, "LD", isOdd ? pair + "," + address : address + "," + pair);
            SetAddress (line, layout.GetWord());
            break;

        case 4:
            SetText (line, "NEG");
            break;

        case 5:
            SetText (line, y == 1 ? "RETI" : "RETN");
            break;

        case 6:
            SetText (line, "IM", kModes[y & 3]);
            break;

        default:
            SetText (line, kMiscellaneous[y], kLoads[y]);
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::SetText
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::SetText (DisassembledInstruction & line, const std::string & mnemonic, const std::string & operand)
{
    line.mnemonic = mnemonic;
    line.operand  = operand;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::SetTarget
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::SetTarget (DisassembledInstruction & line, Word target)
{
    line.hasTarget = true;
    line.target    = target;

    SetAddress (line, target);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::SetAddress
//
////////////////////////////////////////////////////////////////////////////////

void Z80Disassembler::SetAddress (DisassembledInstruction & line, Word address)
{
    line.hasOperandAddress = true;
    line.operandAddress    = address;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetRegisterText
//
//  A prefix changes H and L to the halves of IX or IY, except in an
//  instruction that has (IX+d) or (IY+d) as its other operand.
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Disassembler::GetRegisterText (const Layout & layout, int code)
{
    static constexpr int  kH     = 4;
    static constexpr int  kL     = 5;
    bool                  isHalf = (code == kH || code == kL) && layout.index != Index::kHL && !IsMemoryForm (layout.opcode);



    if (code == s_kMemoryOperand)
    {
        return GetMemoryText (layout);
    }

    return isHalf ? GetIndexText (layout) + s_kRegisters[code] : s_kRegisters[code];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetMemoryText
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Disassembler::GetMemoryText (const Layout & layout)
{
    int   displacement = (SByte) layout.bytes[layout.displacementAt];
    bool  isNegative   = displacement < 0;



    if (layout.index == Index::kHL)
    {
        return s_kRegisters[s_kMemoryOperand];
    }

    return "(" + GetIndexText (layout) + (isNegative ? "-" : "+") + FormatByte ((Byte) (isNegative ? -displacement : displacement)) + ")";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetIndexText
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Disassembler::GetIndexText (const Layout & layout)
{
    static constexpr const char  * kIndexes[] = { "HL", "IX", "IY" };



    return kIndexes[(int) layout.index];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::GetPairText
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Disassembler::GetPairText (const Layout & layout, int code)
{
    static constexpr const char  * kPairs[] = { "BC", "DE", "HL", "SP" };
    static constexpr int           kHl      = 2;



    return code == kHl ? GetIndexText (layout) : kPairs[code];
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatByte
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Disassembler::FormatByte (Byte value)
{
    return "$" + Disassembler::FormatHexByte (value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Z80Disassembler::FormatWord
//
////////////////////////////////////////////////////////////////////////////////

std::string Z80Disassembler::FormatWord (Word value)
{
    return "$" + Disassembler::FormatHexWord (value);
}
