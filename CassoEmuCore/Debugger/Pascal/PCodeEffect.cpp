#include "Pch.h"

#include "Debugger/Pascal/PCodeEffect.h"

#include "PCodeDisassembler.h"
#include "Debugger/Pascal/PCodeComments.h"
#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalValueText.h"
#include "Debugger/Pascal/PascalView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::Value::GetStackWords
//
//  A set has its count over it.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> PCodeEffect::Value::GetStackWords() const
{
    std::vector<Word>  all = words;



    if (format == Format::Set)
    {
        all.insert (all.begin(), (Word) words.size());
    }

    return all;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::PCodeEffect
//
////////////////////////////////////////////////////////////////////////////////

PCodeEffect::PCodeEffect (const PascalView & view, const std::vector<PCodeLine> & lines, size_t at, const PCodeTouches::Result & touches, const ReadWord & readWord) :
    m_view     (view),
    m_lines    (lines),
    m_at       (at),
    m_line     (lines[at]),
    m_touches  (touches),
    m_readWord (readWord)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::Find
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PCodeEffect::Result> PCodeEffect::Find (const PascalView & view, const ReadWord & readWord)
{
    std::optional<PCodeTouches::Result>  touches = view.isAtFetch ? PCodeTouches::Find (view, 0, readWord) : std::nullopt;
    std::vector<PCodeLine>               lines;
    size_t                               at      = 0;



    if (!touches.has_value())
    {
        return std::nullopt;
    }

    view.FindSegment (view.frames.front().position.segment)->code->GetInstructions (view.frames.front().position.procedure, lines);
    at = PCodeTouches::FindLine (lines, view.frames.front().position.offset);

    PCodeEffect  effect (view, lines, at, *touches, readWord);

    effect.Run();
    return std::move (effect.m_result);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::Run
//
//  A short form is the long one with its operand in the opcode.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::Run()
{
    PCodeOp  op = (m_line.opcode < (Byte) PCodeOp::Abi)   ? PCodeOp::Ldci
                : (m_line.opcode >= (Byte) PCodeOp::Sind) ? PCodeOp::Ind
                : (m_line.opcode >= (Byte) PCodeOp::Sldo) ? PCodeOp::Ldo
                : (m_line.opcode >= (Byte) PCodeOp::Sldl) ? PCodeOp::Ldl
                :                                           (PCodeOp) m_line.opcode;



    m_result.isKnown = true;

    if (!RunLoad (op) && !RunStore (op) && !RunIndex (op) && !RunInteger (op) && !RunReal (op) && !RunSet (op) && !RunCompare (op) && !RunJump (op))
    {
        RunUnknown();
    }

    if (!m_result.isKnown)
    {
        m_result.results.clear();
        m_result.target.reset();
        m_result.isJump = false;
    }

    SetNumbers();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunLoad
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunLoad (PCodeOp op)
{
    const PCodeTouches::Item  * variable = m_touches.items.empty() ? nullptr : &m_touches.items.front();
    std::vector<Word>           words;
    Word                        address  = 0;
    Word                        index    = 0;



    switch (op)
    {
        case PCodeOp::Ldci:  PushWord (Format::Integer, m_line.first);  return true;
        case PCodeOp::Ldcn:  PushWord (Format::Address, 0);             return true;

        //  The words are pushed in the order the code has them.
        case PCodeOp::Ldc:
            words = m_line.words;
            std::ranges::reverse (words);
            Push (PCodeComments::IsRealConstant (m_lines, m_at) ? Format::Real : Format::Words, std::move (words));
            return true;

        case PCodeOp::Ldl:
        case PCodeOp::Ldo:
        case PCodeOp::Lod:
            m_result.isKnown = variable != nullptr;

            if (variable != nullptr)
            {
                Push (Format::Integer, LoadWords (variable->kind, variable->number, variable->address, 1), variable->address);
            }

            return true;

        case PCodeOp::Lla:
        case PCodeOp::Lao:
        case PCodeOp::Lda:
            m_result.isKnown = variable != nullptr;
            PushWord (Format::Address, (variable != nullptr) ? variable->address : 0);
            return true;

        case PCodeOp::Ind:
            address = (Word) (Take (Format::Address) + m_line.first * kWordBytes);
            Push (Format::Integer, LoadWords (Kind::Memory, 0, address, 1), address);
            return true;

        case PCodeOp::Ldm:
            address = Take (Format::Address);
            Push (Format::Words, LoadWords (Kind::Memory, 0, address, m_line.first), address);
            return true;

        case PCodeOp::Ldb:
            index   = Take (Format::Integer);
            address = Take (Format::Address);
            PushWord (Format::Byte, LoadByte ((Word) (address + index)));
            return true;

        //  The place is an address, the field's width, and its first bit.
        case PCodeOp::Ldp:
            words            = { TakeBit(), Take (Format::Integer) };
            address          = Take (Format::Address);
            m_result.isKnown = m_result.isKnown && words[0] < kWordBits && words[1] <= kWordBits;

            if (m_result.isKnown)
            {
                PushWord (Format::Integer, (LoadWords (Kind::Memory, 0, address, 1).front() >> words[0]) & ((1 << words[1]) - 1));
            }

            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunStore
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunStore (PCodeOp op)
{
    std::vector<Word>  words;
    Word               address = 0;
    Word               source  = 0;
    Word               mask    = 0;
    std::vector<Byte>  bytes;



    switch (op)
    {
        case PCodeOp::Stl:
        case PCodeOp::Sro:
        case PCodeOp::Str:
            words = TakeWords (Format::Integer, 1);

            if (!m_result.isKnown || m_touches.items.empty() || !m_touches.items.front().isWrite)
            {
                m_result.isKnown = false;
                return true;
            }

            m_result.inputs.back().typeAddress = m_touches.items.front().address;
            Write (m_touches.items.front().kind, m_touches.items.front().number, m_touches.items.front().address, Format::Integer, std::move (words));
            return true;

        case PCodeOp::Sto:
        case PCodeOp::Stm:
            words   = TakeWords ((op == PCodeOp::Sto) ? Format::Integer : Format::Words, (op == PCodeOp::Sto) ? 1 : m_line.first);
            address = Take (Format::Address);

            if (!m_result.isKnown)
            {
                return true;
            }

            m_result.inputs.back().typeAddress = address;
            Write (Kind::Memory, 0, address, m_result.inputs.back().format, std::move (words));
            return true;

        case PCodeOp::Stb:
            words   = { Take (Format::Byte), Take (Format::Integer) };
            address = (Word) (Take (Format::Address) + words[1]);
            Write (Kind::Memory, 0, address, Format::Byte, { (Word) (words[0] & 0xFF) });
            return true;

        case PCodeOp::Stp:
            words            = { Take (Format::Integer), TakeBit(), Take (Format::Integer) };
            address          = Take (Format::Address);
            m_result.isKnown = m_result.isKnown && words[1] < kWordBits && words[2] <= kWordBits;

            if (m_result.isKnown)
            {
                mask   = (Word) (((1 << words[2]) - 1) << words[1]);
                source = ReadWords (address, 1).front();
                Write (Kind::Memory, 0, address, Format::Integer, { (Word) ((source & ~mask) | ((words[0] << words[1]) & mask)) });
            }

            return true;

        case PCodeOp::Mov:
            source  = Take (Format::Address);
            address = Take (Format::Address);
            Write (Kind::Memory, 0, address, Format::Words, ReadWords (source, m_line.first));
            return true;

        //  A string, or a character in place of its address.
        case PCodeOp::Sas:
            source  = Take (Format::Address);
            address = Take (Format::Address);

            if (!m_result.isKnown)
            {
                return true;
            }

            if (source < kByteValues)
            {
                m_result.inputs.back().format = Format::Byte;
                Write (Kind::Memory, 0, address, Format::String, { (Word) (1 | (source << 8)) });
                return true;
            }

            bytes            = ReadBytes (source, ReadBytes (source, 1).front() + 1);
            m_result.isKnown = m_result.isKnown && bytes.front() <= m_line.first;
            bytes.resize ((bytes.size() + 1) & ~(size_t) 1);

            for (size_t i = 0; i < bytes.size(); i += kWordBytes)
            {
                words.push_back ((Word) (bytes[i] | (bytes[i + 1] << 8)));
            }

            Write (Kind::Memory, 0, address, Format::String, std::move (words));
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunIndex
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunIndex (PCodeOp op)
{
    Word  index   = 0;
    Word  address = 0;



    switch (op)
    {
        case PCodeOp::Inc:
            PushWord (Format::Address, Take (Format::Address) + m_line.first * kWordBytes);
            return true;

        case PCodeOp::Ixa:
            index = Take (Format::Integer);
            PushWord (Format::Address, Take (Format::Address) + index * m_line.first * kWordBytes);
            return true;

        //  The index is checked, and both words stay on the stack.
        case PCodeOp::Ixs:
            index   = Take (Format::Integer);
            address = Take (Format::Address);
            PushWord (Format::Address, address);
            PushWord (Format::Integer, index);
            return true;

        //  The operands are the elements in a word, and the width of one. The
        //  interpreter's word has the first bit in its low byte.
        case PCodeOp::Ixp:
            index            = Take (Format::Integer);
            address          = Take (Format::Address);
            m_result.isKnown = m_result.isKnown && m_line.first > 0;

            if (m_result.isKnown)
            {
                PushWord (Format::Address, address + index / m_line.first * kWordBytes);
                PushWord (Format::Integer, m_line.second);
                PushWord (Format::Integer, index % m_line.first * m_line.second);
            }

            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunInteger
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunInteger (PCodeOp op)
{
    bool     isOne     = op == PCodeOp::Abi || op == PCodeOp::Ngi || op == PCodeOp::Sqi || op == PCodeOp::Lnot;
    bool     isBoolean = op == PCodeOp::Lnot || op == PCodeOp::Land || op == PCodeOp::Lor;
    bool     isTwo     = op == PCodeOp::Adi || op == PCodeOp::Sbi || op == PCodeOp::Mpi || op == PCodeOp::Dvi || op == PCodeOp::Modi || op == PCodeOp::Land || op == PCodeOp::Lor;
    Format   format    = isBoolean ? Format::Boolean : Format::Integer;
    int      second    = 0;
    int      first     = 0;
    int      least     = 0;



    if (op == PCodeOp::Chk)
    {
        second           = (int16_t) Take (Format::Integer);
        least            = (int16_t) Take (Format::Integer);
        first            = (int16_t) Take (Format::Integer);
        m_result.isKnown = m_result.isKnown && first >= least && first <= second;
        PushWord (Format::Integer, first);
        return true;
    }

    if (!isOne && !isTwo)
    {
        return false;
    }

    second = (int16_t) Take (format);
    first  = isTwo ? (int16_t) Take (format) : 0;

    switch (op)
    {
        case PCodeOp::Abi:   PushWord (format, std::abs (second));  break;
        case PCodeOp::Ngi:   PushWord (format, -second);            break;
        case PCodeOp::Sqi:   PushWord (format, second * second);    break;
        case PCodeOp::Lnot:  PushWord (format, ~second);            break;
        case PCodeOp::Adi:   PushWord (format, first + second);     break;
        case PCodeOp::Sbi:   PushWord (format, first - second);     break;
        case PCodeOp::Mpi:   PushWord (format, first * second);     break;
        case PCodeOp::Land:  PushWord (format, first & second);     break;
        case PCodeOp::Lor:   PushWord (format, first | second);     break;

        default:
            m_result.isKnown = m_result.isKnown && second != 0;
            PushWord (format, (second == 0) ? 0 : (op == PCodeOp::Dvi) ? first / second : first % second);
            break;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunReal
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunReal (PCodeOp op)
{
    float  second = 0;
    float  first  = 0;



    switch (op)
    {
        case PCodeOp::Flt:
            PushReal ((float) (int16_t) Take (Format::Integer));
            return true;

        //  The integer is under a real.
        case PCodeOp::Flo:
            second = TakeReal();
            first  = (float) (int16_t) Take (Format::Integer);
            PushReal (first);
            PushReal (second);
            return true;

        case PCodeOp::Abr:  PushReal (std::fabs (TakeReal()));                     return true;
        case PCodeOp::Ngr:  PushReal (-TakeReal());                                return true;
        case PCodeOp::Sqr:  second = TakeReal();  PushReal (second * second);      return true;

        case PCodeOp::Adr:
        case PCodeOp::Sbr:
        case PCodeOp::Mpr:
        case PCodeOp::Dvr:
            second           = TakeReal();
            first            = TakeReal();
            m_result.isKnown = m_result.isKnown && (op != PCodeOp::Dvr || second != 0);

            if (m_result.isKnown)
            {
                PushReal ((op == PCodeOp::Adr) ? first + second : (op == PCodeOp::Sbr) ? first - second : (op == PCodeOp::Mpr) ? first * second : first / second);
            }

            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunSet
//
//  A set of no members has no words.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunSet (PCodeOp op)
{
    std::vector<Word>  second;
    std::vector<Word>  first;
    int                last  = 0;
    int                from  = 0;



    switch (op)
    {
        case PCodeOp::Sgs:
        case PCodeOp::Srs:
            last             = (int16_t) Take (Format::Integer);
            from             = (op == PCodeOp::Srs) ? (int16_t) Take (Format::Integer) : last;
            m_result.isKnown = m_result.isKnown && from >= 0 && last < kMaxSetWords * kWordBits;

            if (m_result.isKnown)
            {
                first.resize ((last < from) ? 0 : (size_t) (last / kWordBits + 1));

                for (int member = from; member <= last; member++)
                {
                    first[(size_t) (member / kWordBits)] |= (Word) (1 << (member % kWordBits));
                }

                Push (Format::Set, std::move (first));
            }

            return true;

        case PCodeOp::Inn:
            second = TakeSet();
            from   = (int16_t) Take (Format::Integer);
            PushWord (Format::Boolean, from >= 0 && from < (int) second.size() * kWordBits && ((second[(size_t) (from / kWordBits)] >> (from % kWordBits)) & 1) != 0);
            return true;

        //  The count goes, and the words are as many as the operand.
        case PCodeOp::Adj:
            second = TakeSet();
            second.resize ((size_t) m_line.first);
            Push (Format::Words, std::move (second));
            return true;

        case PCodeOp::Uni:
        case PCodeOp::Int:
        case PCodeOp::Dif:
            second = TakeSet();
            first  = TakeSet();
            first.resize  ((std::max) (first.size(), second.size()));
            second.resize (first.size());

            for (size_t i = 0; i < first.size(); i++)
            {
                first[i] = (op == PCodeOp::Uni) ? (Word) (first[i] | second[i]) : (op == PCodeOp::Int) ? (Word) (first[i] & second[i]) : (Word) (first[i] & ~second[i]);
            }

            Push (Format::Set, std::move (first));
            return true;

        default:
            return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::GetRelation
//
////////////////////////////////////////////////////////////////////////////////

PCodeEffect::Relation PCodeEffect::GetRelation (PCodeOp op)
{
    switch (op)
    {
        case PCodeOp::Equ:  case PCodeOp::Equi:  return Relation::Equal;
        case PCodeOp::Neq:  case PCodeOp::Neqi:  return Relation::NotEqual;
        case PCodeOp::Les:  case PCodeOp::Lesi:  return Relation::Less;
        case PCodeOp::Leq:  case PCodeOp::Leqi:  return Relation::LessOrEqual;
        case PCodeOp::Grt:  case PCodeOp::Grti:  return Relation::Greater;
        default:                                 return Relation::GreaterOrEqual;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::IsTrue
//
//  `order` is below 0 when the first operand is the lesser one.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::IsTrue (Relation relation, int order)
{
    switch (relation)
    {
        case Relation::Equal:        return order == 0;
        case Relation::NotEqual:     return order != 0;
        case Relation::Less:         return order <  0;
        case Relation::LessOrEqual:  return order <= 0;
        case Relation::Greater:      return order >  0;
        default:                     return order >= 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::GetOrder
//
////////////////////////////////////////////////////////////////////////////////

int PCodeEffect::GetOrder (const std::vector<Byte> & first, const std::vector<Byte> & second)
{
    auto  order = first <=> second;



    return (order < 0) ? -1 : (order > 0) ? 1 : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunCompare
//
//  The type compared is the operand: reals, Booleans, and sets are on the stack, and
//  the others are at addresses there.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunCompare (PCodeOp op)
{
    enum Type { Real = 2, String = 4, Boolean = 6, Set = 8, Bytes = 10, Words = 12 };

    bool               isInteger = op == PCodeOp::Equi || op == PCodeOp::Neqi || op == PCodeOp::Lesi || op == PCodeOp::Leqi || op == PCodeOp::Grti || op == PCodeOp::Geqi;
    bool               isTyped   = op == PCodeOp::Equ  || op == PCodeOp::Neq  || op == PCodeOp::Les  || op == PCodeOp::Leq  || op == PCodeOp::Grt  || op == PCodeOp::Geq;
    Relation           relation  = GetRelation (op);
    bool               isString  = isTyped && m_line.first == String;
    int                count     = (m_line.first == Words) ? m_line.second * kWordBytes : m_line.second;
    std::vector<Word>  setOfSecond;
    std::vector<Word>  setOfFirst;
    std::vector<Byte>  bytesOfSecond;
    std::vector<Byte>  bytesOfFirst;
    float              real      = 0;
    Word               second    = 0;
    Word               first     = 0;



    if (!isInteger && !isTyped)
    {
        return false;
    }

    if (isTyped && m_line.first == Real)
    {
        real = TakeReal();
        PushWord (Format::Boolean, IsTrue (relation, [real, other = TakeReal()] { return (other < real) ? -1 : (other > real) ? 1 : 0; }()));
        return true;
    }

    //  A set is less or equal when each of its members is in the other.
    if (isTyped && m_line.first == Set)
    {
        setOfSecond = TakeSet();
        setOfFirst  = TakeSet();
        setOfFirst.resize  ((std::max) (setOfFirst.size(), setOfSecond.size()));
        setOfSecond.resize (setOfFirst.size());

        bool  isIn  = true;
        bool  isAll = true;



        for (size_t i = 0; i < setOfFirst.size(); i++)
        {
            isIn  = isIn  && (setOfFirst[i]  & ~setOfSecond[i]) == 0;
            isAll = isAll && (setOfSecond[i] & ~setOfFirst[i])  == 0;
        }

        PushWord (Format::Boolean, (relation == Relation::Equal)       ? isIn && isAll
                                 : (relation == Relation::NotEqual)    ? !isIn || !isAll
                                 : (relation == Relation::LessOrEqual) ? isIn
                                 :                                       isAll);
        return true;
    }

    if (isInteger || m_line.first == Boolean)
    {
        second = Take (isInteger ? Format::Integer : Format::Boolean);
        first  = Take (isInteger ? Format::Integer : Format::Boolean);
        PushWord (Format::Boolean, IsTrue (relation, isInteger ? (int16_t) first - (int16_t) second : (first & 1) - (second & 1)));
        return true;
    }

    second = Take (Format::Address);
    first  = Take (Format::Address);

    if (!isString && m_line.first != Bytes && m_line.first != Words)
    {
        m_result.isKnown = false;
        return true;
    }

    bytesOfSecond = isString ? ReadString (second) : ReadBytes (second, count);
    bytesOfFirst  = isString ? ReadString (first)  : ReadBytes (first,  count);

    PushWord (Format::Boolean, IsTrue (relation, GetOrder (bytesOfFirst, bytesOfSecond)));
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunJump
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeEffect::RunJump (PCodeOp op)
{
    Word  second  = 0;
    bool  isTaken = true;



    switch (op)
    {
        case PCodeOp::Ujp:
            break;

        case PCodeOp::Fjp:
            isTaken = (Take (Format::Boolean) & 1) == 0;
            break;

        case PCodeOp::Efj:
        case PCodeOp::Nfj:
            second  = Take (Format::Integer);
            isTaken = (Take (Format::Integer) == second) == (op == PCodeOp::Nfj);
            break;

        case PCodeOp::Xjp:
            RunCaseJump();
            return true;

        default:
            return false;
    }

    m_result.isJump  = op != PCodeOp::Ujp;
    m_result.isKnown = m_result.isKnown && m_line.target.has_value();

    if (m_result.isKnown)
    {
        (isTaken ? m_result.target : m_result.passedTarget) = (int) *m_line.target;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunCaseJump
//
//  The table is after the jump that a value with no case goes on to.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::RunCaseJump()
{
    int     value = (int16_t) Take (Format::Integer);
    size_t  row   = m_at + 2 + (size_t) (std::max) (value - m_line.first, 0);



    m_result.isJump = true;

    if (value < m_line.first || value > m_line.second)
    {
        return;
    }

    m_result.isKnown = m_result.isKnown && row < m_lines.size() && m_lines[row].isCase && m_lines[row].target.has_value();

    if (m_result.isKnown)
    {
        m_result.target = (int) *m_lines[row].target;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::RunUnknown
//
//  A call or a standard procedure, with its parameters.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::RunUnknown()
{
    m_result.isKnown = false;

    for (const PCodeTouches::Item & item : m_touches.items)
    {
        if (item.kind == Kind::Stack && (size_t) item.number == m_taken)
        {
            (void) Take (Format::Integer);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::Take
//
////////////////////////////////////////////////////////////////////////////////

Word PCodeEffect::Take (Format format)
{
    return TakeWords (format, 1).front();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::TakeBit
//
//  A packed field's first bit. The interpreter uses the low byte of the word.
//
////////////////////////////////////////////////////////////////////////////////

Word PCodeEffect::TakeBit()
{
    Word  bit = (Word) (Take (Format::Integer) & kBitMask);



    if (m_result.isKnown)
    {
        m_result.inputs.front().words = { bit };
    }

    return bit;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::TakeWords
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> PCodeEffect::TakeWords (Format format, int count)
{
    Value  value = { .kind = Kind::Stack, .number = (int) m_taken, .format = format };



    value.words.resize ((size_t) count);

    if (m_taken + (size_t) count > m_view.stack.size())
    {
        m_result.isKnown = false;
        return value.words;
    }

    for (Word & word : value.words)
    {
        word = m_view.stack[m_taken++].value;
    }

    m_result.inputs.insert (m_result.inputs.begin(), value);
    return value.words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::TakeSet
//
//  A count, and under it as many words.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> PCodeEffect::TakeSet()
{
    int                count = (m_taken < m_view.stack.size()) ? m_view.stack[m_taken].value : 0;
    std::vector<Word>  words;



    if (m_taken + (size_t) count >= m_view.stack.size())
    {
        m_result.isKnown = false;
        return {};
    }

    words = TakeWords (Format::Set, count + 1);
    words.erase (words.begin());
    m_result.inputs.front().words = words;
    return words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::TakeReal
//
////////////////////////////////////////////////////////////////////////////////

float PCodeEffect::TakeReal()
{
    return PascalValueText::GetReal (TakeWords (Format::Real, 2));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::Push
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::Push (Format format, std::vector<Word> words, std::optional<Word> typeAddress)
{
    m_result.results.push_back ({ .kind = Kind::Stack, .format = format, .words = std::move (words), .typeAddress = typeAddress });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::PushReal
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::PushReal (float value)
{
    std::vector<Word>  words (2);



    PascalValueText::SetReal (value, words);
    Push (Format::Real, std::move (words));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::ReadWords
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> PCodeEffect::ReadWords (Word address, int count)
{
    std::vector<Word>  words ((size_t) count);



    for (size_t i = 0; i < words.size(); i++)
    {
        m_result.isKnown = m_readWord ((Word) (address + i * kWordBytes), words[i]) && m_result.isKnown;
    }

    return words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::ReadBytes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> PCodeEffect::ReadBytes (Word address, int count)
{
    std::vector<Byte>  bytes ((size_t) count);
    Word               word = 0;



    for (size_t i = 0; i < bytes.size(); i++)
    {
        m_result.isKnown = m_readWord ((Word) (address + i), word) && m_result.isKnown;
        bytes[i]         = (Byte) word;
    }

    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::ReadString
//
//  The characters, without the length. A string of one character can be that
//  character, in place of its address.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Byte> PCodeEffect::ReadString (Word address)
{
    std::vector<Byte>  bytes;



    if (address < kByteValues)
    {
        return { (Byte) address };
    }

    bytes = ReadBytes (address, ReadBytes (address, 1).front() + 1);
    bytes.erase (bytes.begin());
    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::LoadWords
//
////////////////////////////////////////////////////////////////////////////////

std::vector<Word> PCodeEffect::LoadWords (Kind kind, int number, Word address, int count)
{
    std::vector<Word>  words = ReadWords (address, count);



    if (m_result.isKnown)
    {
        m_result.inputs.push_back ({ .kind = kind, .number = number, .address = address, .format = (count == 1) ? Format::Integer : Format::Words, .words = words, .typeAddress = address });
    }

    return words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::LoadByte
//
////////////////////////////////////////////////////////////////////////////////

Byte PCodeEffect::LoadByte (Word address)
{
    Byte  value = ReadBytes (address, 1).front();



    if (m_result.isKnown)
    {
        m_result.inputs.push_back ({ .kind = Kind::Memory, .address = address, .format = Format::Byte, .words = { value } });
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::Write
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::Write (Kind kind, int number, Word address, Format format, std::vector<Word> words)
{
    m_result.results.push_back ({ .kind = kind, .number = number, .address = address, .format = format, .words = std::move (words),
                                  .typeAddress = (format == Format::Byte) ? std::nullopt : std::optional<Word> (address) });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffect::SetNumbers
//
//  The value pushed last is at the top.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeEffect::SetNumbers()
{
    int  number = 0;



    for (size_t i = m_result.results.size(); i > 0; i--)
    {
        Value & value = m_result.results[i - 1];



        if (value.kind == Kind::Stack)
        {
            value.number = number;
            number      += (int) value.GetStackWords().size();
        }
    }
}
