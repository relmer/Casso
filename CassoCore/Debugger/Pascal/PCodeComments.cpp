#include "Pch.h"

#include "Debugger/Pascal/PCodeComments.h"

#include "PCodeDisassembler.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PascalValueText.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::IsRealConstant
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeComments::IsRealConstant (const std::vector<PCodeLine> & lines, size_t at)
{
    constexpr size_t  kRealWords = 2;



    return (PCodeOp) lines[at].opcode == PCodeOp::Ldc && lines[at].words.size() == kRealWords &&
           (at + 1 == lines.size() || lines[at + 1].opcode != (Byte) kRealWords);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::FormatWords
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::FormatWords (int count)
{
    return (count == 1) ? std::string ("1 word") : std::format ("{} words", count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::FindText
//
//  The instructions whose text has nothing of their operand.
//
////////////////////////////////////////////////////////////////////////////////

const char * PCodeComments::FindText (PCodeOp op)
{
    struct Row
    {
        PCodeOp       op;
        const char  * text;
    };

    static constexpr Row  s_kRows[] =
    {
        { PCodeOp::Abi,  "Pop an integer, push its absolute value" },
        { PCodeOp::Abr,  "Pop a real, push its absolute value" },
        { PCodeOp::Adi,  "Pop two integers, push their sum" },
        { PCodeOp::Adr,  "Pop two reals, push their sum" },
        { PCodeOp::Land, "Pop two Booleans, push the first AND the second" },
        { PCodeOp::Dif,  "Pop two sets, push the first without the members of the second" },
        { PCodeOp::Dvi,  "Pop two integers, push the first DIV the second" },
        { PCodeOp::Dvr,  "Pop two reals, push the first / the second" },
        { PCodeOp::Chk,  "Pop a value and its limits, check it, push it again" },
        { PCodeOp::Flo,  "Convert the integer under the top real to a real" },
        { PCodeOp::Flt,  "Pop an integer, push it as a real" },
        { PCodeOp::Inn,  "Pop a value and a set, push TRUE if the value is in the set" },
        { PCodeOp::Int,  "Pop two sets, push the members in both" },
        { PCodeOp::Lor,  "Pop two Booleans, push the first OR the second" },
        { PCodeOp::Modi, "Pop two integers, push the first MOD the second" },
        { PCodeOp::Mpi,  "Pop two integers, push their product" },
        { PCodeOp::Mpr,  "Pop two reals, push their product" },
        { PCodeOp::Ngi,  "Pop an integer, push its negative" },
        { PCodeOp::Ngr,  "Pop a real, push its negative" },
        { PCodeOp::Lnot, "Pop a Boolean, push NOT of it" },
        { PCodeOp::Srs,  "Pop two values, push the set of the values from the first to the second" },
        { PCodeOp::Sbi,  "Pop two integers, push the first minus the second" },
        { PCodeOp::Sbr,  "Pop two reals, push the first minus the second" },
        { PCodeOp::Sgs,  "Pop a value, push the set with only that member" },
        { PCodeOp::Sqi,  "Pop an integer, push its square" },
        { PCodeOp::Sqr,  "Pop a real, push its square" },
        { PCodeOp::Sto,  "Pop an address and a value, store the value there" },
        { PCodeOp::Ixs,  "Check that a string has the character at the index on top" },
        { PCodeOp::Uni,  "Pop two sets, push the members in either" },
        { PCodeOp::Ldcn, "Push NIL" },
        { PCodeOp::Lsa,  "Push the address of the string" },
        { PCodeOp::Lpa,  "Push the address of the characters" },
        { PCodeOp::Ldp,  "Pop the place of a packed field, push the field" },
        { PCodeOp::Stp,  "Pop the place of a packed field and a value, store the value there" },
        { PCodeOp::Ldb,  "Pop an address and an index, push the byte there" },
        { PCodeOp::Stb,  "Pop an address, an index, and a byte, store the byte there" },
        { PCodeOp::Bpt,  "Breakpoint" },
        { PCodeOp::Xit,  "Exit to the operating system" },
        { PCodeOp::Nop,  "Do nothing" },
    };
    const Row  * found = std::ranges::find (s_kRows, op, &Row::op);



    return (found != std::end (s_kRows)) ? found->text : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::FindStandardText
//
////////////////////////////////////////////////////////////////////////////////

const char * PCodeComments::FindStandardText (int procedure)
{
    switch ((PCodeStandard) procedure)
    {
        case PCodeStandard::Ioc:             return "Stop with an error if the last I/O failed";
        case PCodeStandard::New:             return "NEW: make a dynamic variable";
        case PCodeStandard::MoveLeft:        return "MOVELEFT: copy bytes, the first one first";
        case PCodeStandard::MoveRight:       return "MOVERIGHT: copy bytes, the last one first";
        case PCodeStandard::Exit:            return "EXIT: return from a procedure";
        case PCodeStandard::UnitRead:        return "UNITREAD: read from a device";
        case PCodeStandard::UnitWrite:       return "UNITWRITE: write to a device";
        case PCodeStandard::IdSearch:        return "IDSEARCH: look up a reserved word";
        case PCodeStandard::TreeSearch:      return "TREESEARCH: look up an identifier in a tree";
        case PCodeStandard::Time:            return "TIME: read the clock";
        case PCodeStandard::FillChar:        return "FILLCHAR: fill memory with a character";
        case PCodeStandard::Scan:            return "SCAN: look for a character";
        case PCodeStandard::UnitStatus:      return "UNITSTATUS: get the status of a device";
        case PCodeStandard::LoadSegment:     return "Load a segment from the disk";
        case PCodeStandard::ReleaseSegment:  return "Release a segment's memory";
        case PCodeStandard::Trunc:           return "TRUNC: pop a real, push its whole part";
        case PCodeStandard::Round:           return "ROUND: pop a real, push the nearest integer";
        case PCodeStandard::Sin:             return "SIN: pop a real, push its sine";
        case PCodeStandard::Cos:             return "COS: pop a real, push its cosine";
        case PCodeStandard::Log:             return "LOG: pop a real, push its base 10 logarithm";
        case PCodeStandard::Atan:            return "ATAN: pop a real, push its arctangent";
        case PCodeStandard::Ln:              return "LN: pop a real, push its natural logarithm";
        case PCodeStandard::Exp:             return "EXP: pop a real, push e to that power";
        case PCodeStandard::Sqrt:            return "SQRT: pop a real, push its square root";
        case PCodeStandard::Mark:            return "MARK: save where the heap ends";
        case PCodeStandard::Release:         return "RELEASE: free the heap back to a mark";
        case PCodeStandard::IoResult:        return "IORESULT: push the result of the last I/O";
        case PCodeStandard::UnitBusy:        return "UNITBUSY: push TRUE if a device is busy";
        case PCodeStandard::PowerOfTen:      return "PWROFTEN: pop an integer, push 10 to that power";
        case PCodeStandard::UnitWait:        return "UNITWAIT: wait for a device";
        case PCodeStandard::UnitClear:       return "UNITCLEAR: reset a device";
        case PCodeStandard::Halt:            return "HALT: stop the program";
        case PCodeStandard::MemAvail:        return "MEMAVAIL: push the count of free words";
        default:                             return nullptr;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeVariable
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeVariable (const PCodeLine & line, PCodeOp op, const Identifiers & identifiers)
{
    bool         isLocal    = op == PCodeOp::Ldl || op == PCodeOp::Lla || op == PCodeOp::Stl;
    bool         isOuter    = op == PCodeOp::Lod || op == PCodeOp::Lda || op == PCodeOp::Str;
    bool         isOther    = op == PCodeOp::Lde || op == PCodeOp::Lae || op == PCodeOp::Ste;
    bool         isGlobal   = op == PCodeOp::Ldo || op == PCodeOp::Lao || op == PCodeOp::Sro;
    bool         isAddress  = op == PCodeOp::Lla || op == PCodeOp::Lao || op == PCodeOp::Lda || op == PCodeOp::Lae;
    bool         isStore    = op == PCodeOp::Stl || op == PCodeOp::Sro || op == PCodeOp::Str || op == PCodeOp::Ste;
    std::string  identifier;



    if (!isLocal && !isOuter && !isOther && !isGlobal)
    {
        return std::string();
    }

    if (!isOther && identifiers.findVariable)
    {
        identifier = identifiers.findVariable (isLocal ? Scope::Local : isOuter ? Scope::Outer : Scope::Global, isOuter ? line.first : 0, isOuter ? line.second : line.first);
    }

    if (identifier.empty())
    {
        identifier = isLocal ? std::format ("local word {}", line.first)
                   : isOuter ? std::format ("word {} of the procedure {} out", line.second, (line.first == 1) ? std::string ("1 level") : std::format ("{} levels", line.first))
                   : isOther ? std::format ("global word {} of segment {}", line.second, line.first)
                   :           std::format ("global word {}", line.first);
    }

    return std::format ("{}{}", isStore ? "Pop into " : isAddress ? "Push the address of " : "Push ", identifier);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeCall
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeCall (const PCodeLine & line, PCodeOp op, int segment, const Identifiers & identifiers)
{
    bool                      isOther   = op == PCodeOp::Cxp;
    int                       callee    = isOther ? line.second : line.first;
    int                       from      = isOther ? line.first  : segment;
    const PCodeSystemCall   * system    = nullptr;
    std::string               identifier;



    if (op == PCodeOp::Rnp || op == PCodeOp::Rbp)
    {
        return (line.first == 0) ? std::string ("Return") : std::format ("Return, with {} of result", FormatWords (line.first));
    }

    if (op == PCodeOp::Csp)
    {
        return (FindStandardText (line.first) != nullptr) ? std::string (FindStandardText (line.first)) : std::format ("Call standard procedure {}", line.first);
    }

    if (!isOther && op != PCodeOp::Cip && op != PCodeOp::Clp && op != PCodeOp::Cgp && op != PCodeOp::Cbp)
    {
        return std::string();
    }

    system     = isOther ? PCodeSystemCall::Find (from, callee) : nullptr;
    identifier = identifiers.findProcedure ? identifiers.findProcedure (from, callee) : std::string();
    identifier = (identifier.empty() && system != nullptr) ? std::string (system->identifier) : identifier;

    return !identifier.empty() ? std::format ("Call {}", identifier)
         : isOther             ? std::format ("Call procedure {} of segment {}", callee, from)
         :                       std::format ("Call procedure {}", callee);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeJump
//
//  A target is an offset as the pane's Offset column has it.
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeJump (const PCodeLine & line, PCodeOp op)
{
    std::string  target = line.target.has_value() ? std::to_string (*line.target) : line.operand;



    switch (op)
    {
        case PCodeOp::Ujp:  return std::format ("Jump to {}", target);
        case PCodeOp::Fjp:  return std::format ("Pop a Boolean, jump to {} if it is FALSE", target);
        case PCodeOp::Efj:  return std::format ("Pop two integers, jump to {} if they are not equal", target);
        case PCodeOp::Nfj:  return std::format ("Pop two integers, jump to {} if they are equal", target);
        case PCodeOp::Xjp:  return std::format ("CASE: pop a value, jump to the case for {} to {}, or go on", line.first, line.second);
        default:            return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeCompare
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeCompare (const PCodeLine & line, PCodeOp op)
{
    static constexpr const char  * kTypes[] = { nullptr, "reals", "strings", "Booleans", "sets", "addresses of bytes", "addresses of words" };
    constexpr int                  kSet     = 8;
    bool                           isSet    = false;
    const char                   * type     = "integers";
    const char                   * relation = nullptr;



    switch (op)
    {
        case PCodeOp::Equi:  case PCodeOp::Equ:  relation = "they are equal";                    break;
        case PCodeOp::Neqi:  case PCodeOp::Neq:  relation = "they are not equal";                break;
        case PCodeOp::Lesi:  case PCodeOp::Les:  relation = "the first is less";                 break;
        case PCodeOp::Leqi:  case PCodeOp::Leq:  relation = "the first is less or equal";        break;
        case PCodeOp::Grti:  case PCodeOp::Grt:  relation = "the first is greater";              break;
        case PCodeOp::Geqi:  case PCodeOp::Geq:  relation = "the first is greater or equal";     break;
        default:                                 return std::string();
    }

    if (op == PCodeOp::Equ || op == PCodeOp::Neq || op == PCodeOp::Les || op == PCodeOp::Leq || op == PCodeOp::Grt || op == PCodeOp::Geq)
    {
        type  = ((line.first & 1) == 0 && line.first > 0 && line.first / 2 < (int) std::size (kTypes)) ? kTypes[line.first / 2] : "values";
        isSet = line.first == kSet;
    }

    relation = (isSet && op == PCodeOp::Leq) ? "the second has all of the first" : (isSet && op == PCodeOp::Geq) ? "the first has all of the second" : relation;

    return std::format ("Pop two {}, push TRUE if {}", type, relation);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeConstant
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeConstant (const std::vector<PCodeLine> & lines, size_t at)
{
    const PCodeLine    & line  = lines[at];
    std::vector<Word>    words = line.words;



    if (line.opcode < (Byte) PCodeOp::Abi || (PCodeOp) line.opcode == PCodeOp::Ldci)
    {
        return std::format ("Push {}", line.first);
    }

    if ((PCodeOp) line.opcode != PCodeOp::Ldc)
    {
        return std::string();
    }

    std::ranges::reverse (words);

    return IsRealConstant (lines, at) ? std::format ("Push {:g}", PascalValueText::GetReal (words))
                                      : std::format ("Push a constant of {}", FormatWords ((int) words.size()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeMemory
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeMemory (const PCodeLine & line, PCodeOp op)
{
    switch (op)
    {
        case PCodeOp::Ind:  return (line.first == 0) ? std::string ("Pop an address, push the word there") : std::format ("Pop an address, push the word {} past it", FormatWords (line.first));
        case PCodeOp::Inc:  return std::format ("Move the address on top up {}", FormatWords (line.first));
        case PCodeOp::Ixa:  return std::format ("Pop an array's address and an index, push the element's address ({} each)", FormatWords (line.first));
        case PCodeOp::Ixp:  return std::format ("Pop a packed array's address and an index, push the element's place ({} to a word)", line.first);
        case PCodeOp::Ldm:  return std::format ("Pop an address, push the {} there", FormatWords (line.first));
        case PCodeOp::Stm:  return std::format ("Pop an address and {}, store them there", FormatWords (line.first));
        case PCodeOp::Mov:  return std::format ("Pop two addresses, copy {} from the second to the first", FormatWords (line.first));
        case PCodeOp::Sas:  return std::format ("Pop two addresses, copy the second's string to the first (up to {} characters)", line.first);
        case PCodeOp::Adj:  return std::format ("Make the set on top {} long", FormatWords (line.first));
        default:            return std::string();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::DescribeCase
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::DescribeCase (const std::vector<PCodeLine> & lines, size_t at)
{
    size_t  first = at;



    while (first > 0 && lines[first].isCase)
    {
        first--;
    }

    //  The case jump is ahead of the jump that the table follows.
    return (first > 0 && lines[at].target.has_value()) ? std::format ("Case {}: go to {}", lines[first - 1].first + (int) (at - first) - 1, *lines[at].target) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeComments::Describe
//
////////////////////////////////////////////////////////////////////////////////

std::string PCodeComments::Describe (const std::vector<PCodeLine> & lines, size_t at, int segment, const Identifiers & identifiers)
{
    const PCodeLine  & line = lines[at];
    PCodeOp            op   = (line.opcode >= (Byte) PCodeOp::Sind) ? PCodeOp::Ind
                            : (line.opcode >= (Byte) PCodeOp::Sldo) ? PCodeOp::Ldo
                            : (line.opcode >= (Byte) PCodeOp::Sldl) ? PCodeOp::Ldl
                            :                                         (PCodeOp) line.opcode;
    std::string        text;



    if (line.isCase)
    {
        return DescribeCase (lines, at);
    }

    if (!line.isDefined)
    {
        return std::string();
    }

    text = DescribeConstant (lines, at);
    text = text.empty() ? DescribeVariable (line, op, identifiers)          : text;
    text = text.empty() ? DescribeCall     (line, op, segment, identifiers) : text;
    text = text.empty() ? DescribeJump     (line, op)                       : text;
    text = text.empty() ? DescribeCompare  (line, op)                       : text;
    text = text.empty() ? DescribeMemory   (line, op)                       : text;

    return (text.empty() && FindText (op) != nullptr) ? std::string (FindText (op)) : text;
}
