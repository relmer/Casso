#include "Pch.h"

#include "Debugger/Pascal/PCodeStackTracker.h"

#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "PCodeDisassembler.h"





//  The words each standard procedure pops and pushes, by its number.
static constexpr PCodeCallee  s_kStandard[] =
{
    { 0, 0 }, { 2, 0 }, { 5, 0 }, { 5, 0 }, { 2, 0 }, { 6, 0 }, { 6, 0 }, { 2, 0 },     // IOC to IDS
    { 3, 1 }, { 2, 0 }, { 4, 0 }, { 6, 1 }, { 4, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 },     // TRS to USTAT
    { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 0, 0 }, { 1, 0 }, { 1, 0 }, { 2, 1 },     // LDSEG to TRC
    { 2, 1 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 }, { 2, 2 },     // RND to SQRT
    { 1, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 }, { 1, 2 }, { 1, 0 }, { 1, 0 }, { 0, 0 },     // MRK to HLT
    { 0, 1 },                                                                           // MEMAV
};





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::Push
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::Push (int words, std::optional<int> constant)
{
    if (words > 0)
    {
        m_items.push_back ({ words, constant, false });
        m_pushed = m_pushed.has_value() ? std::optional<int> (*m_pushed + words) : std::nullopt;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::PushSet
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::PushSet()
{
    m_items.push_back ({ 0, std::nullopt, true });
    m_pushed = std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::Pop
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::Pop (int words)
{
    while (words > 0 && !m_items.empty())
    {
        Item & top = m_items.back();



        m_popped += (std::min) (top.words, words);

        if (top.isSet || top.words <= words)
        {
            words    -= top.isSet ? words : top.words;
            m_isExact = m_isExact && !top.isSet;
            m_items.pop_back();
        }
        else
        {
            top.words   -= words;
            top.constant = std::nullopt;
            words        = 0;
        }
    }

    m_isExact = m_isExact && words == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::PopSet
//
//  A set an instruction made, or a count and as many words.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::PopSet()
{
    std::optional<int>  count;
    bool                isSet = !m_items.empty() && m_items.back().isSet;



    if (isSet)
    {
        m_items.pop_back();
        return;
    }

    count = m_items.empty() ? std::nullopt : m_items.back().constant;

    Pop();

    if (count.has_value())
    {
        Pop (*count);
    }
    else
    {
        m_isExact = false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::RunLongInteger
//
//  The operation is pushed last: 0 changes the size, 2 adds, 4 subtracts, 6
//  negates, 8 multiplies, 10 divides, 12 makes a string, 14 truncates to an
//  integer, 16 compares, and 18 makes a long integer of an integer. A long
//  integer is on the stack as its words and their count, as a set is, and as
//  its words alone after its size is changed.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::RunLongInteger()
{
    enum Operation { Adjust = 0, Add = 2, Subtract = 4, Negate = 6, Multiply = 8, Divide = 10, ToString = 12, FromIntegerBelow = 14, Compare = 16, FromInteger = 18, Truncate = 20 };

    std::optional<int>  operation = m_items.empty() ? std::nullopt : m_items.back().constant;
    std::optional<int>  size;



    Pop();
    size = m_items.empty() ? std::nullopt : m_items.back().constant;

    switch (operation.value_or (-1))
    {
    case Adjust:       Pop();     PopSet();  Push (size.value_or (0));  break;
    case Add:
    case Subtract:
    case Multiply:
    case Divide:       PopSet();  PopSet();  PushSet();                 break;
    case Negate:       PopSet();  PushSet();                            break;
    case ToString:     Pop (2);   PopSet();                             break;
    case Truncate:     PopSet();  Push();                               break;
    case Compare:      Pop();     PopSet();  PopSet();  Push();         break;
    case FromInteger:  Pop();     PushSet();                            break;

    //  The integer is under a long integer.
    case FromIntegerBelow:  PopSet();  Pop();  PushSet();  PushSet();   break;

    default:
        m_isExact = false;
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::RunCall
//
//  With nothing known of the callee, it is taken to be a statement's end.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::RunCall (const PCodeLine & line, PCodeOp op)
{
    bool                        isOther   = op == PCodeOp::Cxp;
    int                         segment   = isOther ? line.first : m_segment;
    int                         procedure = isOther ? line.second : line.first;
    std::optional<PCodeCallee>  callee    = m_callees.Find (segment, procedure);



    if (segment == PCodeCalleeTable::kLongIntegerSegment && procedure == PCodeCalleeTable::kLongIntegerProcedure)
    {
        RunLongInteger();
        return;
    }

    if (!callee.has_value())
    {
        m_isExact = false;
        Clear();
        return;
    }

    Pop  (callee->parameterWords);
    Push (callee->resultWords);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::RunCompare
//
//  The type compared: 2 is reals and 8 is sets, and the others are by one word
//  each, a value or an address.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::RunCompare (const PCodeLine & line)
{
    constexpr int  kReal = 2;
    constexpr int  kSet  = 8;



    if (line.first == kSet)
    {
        PopSet();
        PopSet();
    }
    else
    {
        Pop ((line.first == kReal) ? 4 : 2);
    }

    Push();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::RunStandard
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::RunStandard (int procedure)
{
    if (procedure < 0 || procedure >= (int) std::size (s_kStandard))
    {
        m_isExact = false;
        Clear();
        return;
    }

    Pop  (s_kStandard[procedure].parameterWords);
    Push (s_kStandard[procedure].resultWords);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::Run
//
////////////////////////////////////////////////////////////////////////////////

void PCodeStackTracker::Run (const PCodeLine & line)
{
    PCodeOp  op = (PCodeOp) line.opcode;



    m_popped = 0;
    m_pushed = 0;

    if (line.isCase)
    {
        return;
    }

    if (!line.isDefined)
    {
        m_isExact = false;
        Clear();
        return;
    }

    if (line.opcode < (Byte) PCodeOp::Abi)
    {
        Push (1, line.opcode);
        return;
    }

    if (line.opcode >= (Byte) PCodeOp::Sind)
    {
        Pop();
        Push();
        return;
    }

    if (line.opcode >= (Byte) PCodeOp::Sldl)
    {
        Push();
        return;
    }

    switch (op)
    {
    case PCodeOp::Ldci:
        Push (1, line.first);
        break;

    case PCodeOp::Ldl:  case PCodeOp::Ldo:  case PCodeOp::Lod:  case PCodeOp::Lde:
    case PCodeOp::Lla:  case PCodeOp::Lao:  case PCodeOp::Lda:  case PCodeOp::Lae:
    case PCodeOp::Lsa:  case PCodeOp::Lpa:  case PCodeOp::Ldcn:
        Push();
        break;

    case PCodeOp::Ind:  case PCodeOp::Inc:  case PCodeOp::Abi:  case PCodeOp::Ngi:
    case PCodeOp::Sqi:  case PCodeOp::Lnot:
        Pop();
        Push();
        break;

    case PCodeOp::Stl:  case PCodeOp::Sro:  case PCodeOp::Str:  case PCodeOp::Ste:
    case PCodeOp::Fjp:
        Pop();
        break;

    case PCodeOp::Sto:  case PCodeOp::Mov:  case PCodeOp::Sas:  case PCodeOp::Efj:
    case PCodeOp::Nfj:
        Pop (2);
        break;

    case PCodeOp::Ldc:
        Push ((int) line.words.size());
        break;

    case PCodeOp::Ldm:
        Pop();
        Push (line.first);
        break;

    //  A set is stored with no count.
    case PCodeOp::Stm:
        if (!m_items.empty() && m_items.back().isSet)
        {
            m_items.pop_back();
        }
        else
        {
            Pop (line.first);
        }

        Pop();
        break;

    case PCodeOp::Ldb:  case PCodeOp::Ixa:  case PCodeOp::Adi:  case PCodeOp::Sbi:
    case PCodeOp::Mpi:  case PCodeOp::Dvi:  case PCodeOp::Modi: case PCodeOp::Land:
    case PCodeOp::Lor:  case PCodeOp::Equi: case PCodeOp::Neqi: case PCodeOp::Leqi:
    case PCodeOp::Lesi: case PCodeOp::Geqi: case PCodeOp::Grti:
        Pop (2);
        Push();
        break;

    case PCodeOp::Stb:
        Pop (3);
        break;

    //  A packed field's place is an address, a width and a bit number.
    case PCodeOp::Ixp:
        Pop (2);
        Push (3);
        break;

    case PCodeOp::Ldp:
        Pop (3);
        Push();
        break;

    case PCodeOp::Stp:
        Pop (4);
        break;

    //  It checks a string's index, and both operands stay on the stack.
    case PCodeOp::Ixs:
        Pop (2);
        Push();
        Push();
        break;

    case PCodeOp::Chk:
        Pop (3);
        Push();
        break;

    case PCodeOp::Abr:  case PCodeOp::Ngr:  case PCodeOp::Sqr:
        Pop (2);
        Push (2);
        break;

    case PCodeOp::Adr:  case PCodeOp::Sbr:  case PCodeOp::Mpr:  case PCodeOp::Dvr:
        Pop (4);
        Push (2);
        break;

    case PCodeOp::Flt:
        Pop();
        Push (2);
        break;

    //  It converts the word under the real at the top.
    case PCodeOp::Flo:
        Pop (3);
        Push (2);
        Push (2);
        break;

    case PCodeOp::Sgs:
        Pop();
        PushSet();
        break;

    case PCodeOp::Srs:
        Pop (2);
        PushSet();
        break;

    case PCodeOp::Inn:
        PopSet();
        Pop();
        Push();
        break;

    case PCodeOp::Uni:  case PCodeOp::Int:  case PCodeOp::Dif:
        PopSet();
        PopSet();
        PushSet();
        break;

    //  A set of a known size has no count.
    case PCodeOp::Adj:
        PopSet();
        Push (line.first);
        break;

    case PCodeOp::Equ:  case PCodeOp::Neq:  case PCodeOp::Leq:  case PCodeOp::Les:
    case PCodeOp::Geq:  case PCodeOp::Grt:
        RunCompare (line);
        break;

    case PCodeOp::Csp:
        RunStandard (line.first);
        break;

    case PCodeOp::Cxp:  case PCodeOp::Clp:  case PCodeOp::Cgp:  case PCodeOp::Cip:
    case PCodeOp::Cbp:
        RunCall (line, op);
        break;

    case PCodeOp::Ujp:  case PCodeOp::Xjp:  case PCodeOp::Rnp:  case PCodeOp::Rbp:
    case PCodeOp::Xit:
        Clear();
        break;

    default:
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeStackTracker::GetWords
//
////////////////////////////////////////////////////////////////////////////////

int PCodeStackTracker::GetWords() const
{
    return std::accumulate (m_items.begin(), m_items.end(), 0, [] (int total, const Item & item) { return total + item.words; });
}
