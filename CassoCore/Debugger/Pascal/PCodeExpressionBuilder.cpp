#include "Pch.h"

#include "Debugger/Pascal/PCodeExpressionBuilder.h"
#include "Debugger/Pascal/PascalRoutine.h"
#include "Debugger/Pascal/PCodeCalleeTable.h"
#include "Debugger/Pascal/PCodeFlowGraph.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunLoad
//
//  An instruction that puts a word, several words, or an address on the stack.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunLoad (const PCodeLine & line, PCodeOp op)
{
    PascalExpression  * expression = nullptr;
    Byte                opcode     = line.opcode;
    int                 self       = m_procedure;
    int                 base       = m_tree.GetBase (m_procedure);



    if (opcode < (Byte) PCodeOp::Abi)
    {
        Push (&m_tree.AddNumber (opcode));
        return true;
    }

    if (opcode >= (Byte) PCodeOp::Sind)
    {
        PushLoad (AddPart (PopPlace(), opcode - (Byte) PCodeOp::Sind), 1);
        return true;
    }

    if (opcode >= (Byte) PCodeOp::Sldo)
    {
        PushLoad (AddVariable (base, opcode - (Byte) PCodeOp::Sldo + 1), 1);
        return true;
    }

    if (opcode >= (Byte) PCodeOp::Sldl)
    {
        PushLoad (AddVariable (self, opcode - (Byte) PCodeOp::Sldl + 1), 1);
        return true;
    }

    switch (op)
    {
        case PCodeOp::Ldci:
            expression         = &m_tree.AddNumber (line.first);
            expression->isLong = true;
            Push (expression);
            break;

        case PCodeOp::Ldcn:
            Push (Add (Kind::Nil));
            break;

        case PCodeOp::Ldc:
            expression           = Add (Kind::Words);
            expression->constant = { line.words.rbegin(), line.words.rend() };
            expression->words    = (int) line.words.size();
            Push (expression);
            break;

        case PCodeOp::Lsa:
        case PCodeOp::Lpa:
            expression           = Add (Kind::Chars);
            expression->text     = line.chars;
            expression->isPacked = op == PCodeOp::Lpa;
            PushAddress (expression);
            break;

        case PCodeOp::Ldl:
            PushLoad (AddVariable (self, line.first), 1);
            break;

        case PCodeOp::Ldo:
            PushLoad (AddVariable (base, line.first), 1);
            break;

        case PCodeOp::Lod:
            PushLoad (AddVariable (FindScope (line.first), line.second), 1);
            break;

        case PCodeOp::Lde:
            PushLoad (AddVariable (PascalCell::kUnit - line.first, line.second), 1);
            break;

        case PCodeOp::Lla:
            PushAddress (AddVariable (self, line.first));
            break;

        case PCodeOp::Lao:
            PushAddress (AddVariable (base, line.first));
            break;

        case PCodeOp::Lda:
            PushAddress (AddVariable (FindScope (line.first), line.second));
            break;

        case PCodeOp::Lae:
            PushAddress (AddVariable (PascalCell::kUnit - line.first, line.second));
            break;

        case PCodeOp::Ind:
            PushLoad (AddPart (PopPlace(), line.first), 1);
            break;

        case PCodeOp::Ldm:
            PushLoad (PopPlace(), line.first);
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunStore
//
//  A set or a long integer is stored without its count, once it has the size of
//  the variable.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunStore (const PCodeLine & line, PCodeOp op)
{
    PascalExpression  * value = nullptr;
    PascalExpression  * place = nullptr;



    switch (op)
    {
        case PCodeOp::Stl:
            value = Pop();
            AddAssign (AddVariable (m_procedure, line.first), value, 1);
            break;

        case PCodeOp::Sro:
            value = Pop();
            AddAssign (AddVariable (m_tree.GetBase (m_procedure), line.first), value, 1);
            break;

        case PCodeOp::Str:
            value = Pop();
            AddAssign (AddVariable (FindScope (line.first), line.second), value, 1);
            break;

        case PCodeOp::Ste:
            value = Pop();
            AddAssign (AddVariable (PascalCell::kUnit - line.first, line.second), value, 1);
            break;

        case PCodeOp::Sto:
            value = Pop();
            place = PopPlace();
            AddAssign (place, value, 1);
            break;

        case PCodeOp::Stm:
            value = Pop();
            place = PopPlace();

            if (value->words != line.first || value->hasCount)
            {
                Fail();
            }

            AddAssign (place, value, line.first);
            break;

        case PCodeOp::Mov:
            value = Pop();
            place = PopPlace();

            if (value->kind == Kind::Address && value->a->kind == Kind::Chars)
            {
                value = value->a;
            }
            else
            {
                PushLoad (GetPlace (value), line.first);
                value        = Pop();
                value->value = Class::Structure;
            }

            AddAssign (place, value, line.first);
            break;

        //  The value is a character, or the address of a string.
        case PCodeOp::Sas:
            value = Pop();
            place = PopPlace();
            value = value->IsNumber() ? value : AsString (value);
            AddAssign (place, value, 0);
            m_statements.back().value->low = value->low;
            m_statements.back().low        = line.first;
            break;

        case PCodeOp::Stb:
        {
            PascalExpression  * bytes = Add (Kind::Byte);
            PascalExpression  * index = nullptr;

            value    = Pop();
            index    = Pop();
            place    = Pop();
            bytes->a = (place->kind == Kind::Byte) ? place->a : GetPlace (place);

            if (place->kind == Kind::Byte)
            {
                *bytes = *place;
            }
            else
            {
                SetIndex (*bytes, index);
            }

            AddAssign (bytes, value, 1);
            break;
        }

        case PCodeOp::Stp:
            value = Pop();
            place = PopBits();
            AddAssign (place, value, 1);
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunPlace
//
//  An instruction that goes from the address of a variable to a part of it.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunPlace (const PCodeLine & line, PCodeOp op)
{
    PascalExpression  * index = nullptr;
    PascalExpression  * place = nullptr;



    switch (op)
    {
        case PCodeOp::Inc:
            PushAddress (AddPart (PopPlace(), line.first));
            break;

        case PCodeOp::Ixa:
            index        = Pop();
            place        = Add (Kind::Element);
            place->a     = PopPlace();
            place->words = line.first;
            SetIndex (*place, index);
            PushAddress (place);
            break;

        case PCodeOp::Ixp:
            index         = Pop();
            place         = Add (Kind::PackedElement);
            place->a      = PopPlace();
            place->number = line.first;
            place->words  = 0;
            SetIndex (*place, index);
            place->offset = line.second;
            Push (place);
            break;

        //  A string's address and an index stay on the stack once the index is
        //  checked, for the load or the store of a character.
        case PCodeOp::Ixs:
            index            = Pop();
            place            = Add (Kind::Byte);
            place->a         = PopPlace();
            place->b         = index;
            place->isChecked = true;
            place->value     = Class::String;
            Push (place);
            Push (index);
            break;

        case PCodeOp::Ldb:
            index = Pop();
            place = Pop();

            if (place->kind != Kind::Byte)
            {
                PascalExpression  * bytes = Add (Kind::Byte);

                bytes->a = GetPlace (place);
                SetIndex (*bytes, index);
                place = bytes;
            }

            PushLoad (place, 1);
            break;

        case PCodeOp::Ldp:
            PushLoad (PopBits(), 1);
            break;

        case PCodeOp::Chk:
        {
            PascalExpression  * check = Add (Kind::Check);

            check->high = PopConstant();
            check->low  = PopConstant();
            check->a    = Pop();
            Push (check);
            break;
        }

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunInteger
//
//  An operation on words.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunInteger (PCodeOp op)
{
    static constexpr std::pair<PCodeOp, PascalOperator>  s_kBinary[] =
    {
        { PCodeOp::Adi,  PascalOperator::Add },      { PCodeOp::Sbi,  PascalOperator::Subtract },     { PCodeOp::Mpi,  PascalOperator::Multiply },
        { PCodeOp::Dvi,  PascalOperator::Div },      { PCodeOp::Modi, PascalOperator::Mod },          { PCodeOp::Land, PascalOperator::And },
        { PCodeOp::Lor,  PascalOperator::Or },       { PCodeOp::Equi, PascalOperator::Equal },        { PCodeOp::Neqi, PascalOperator::NotEqual },
        { PCodeOp::Lesi, PascalOperator::Less },     { PCodeOp::Leqi, PascalOperator::LessEqual },    { PCodeOp::Grti, PascalOperator::Greater },
        { PCodeOp::Geqi, PascalOperator::GreaterEqual },
    };
    auto                found = std::ranges::find (s_kBinary, op, &std::pair<PCodeOp, PascalOperator>::first);
    PascalExpression  * a     = nullptr;
    PascalExpression  * b     = nullptr;



    if (found != std::end (s_kBinary))
    {
        b = Pop();
        a = Pop();

        if (a->words != 1 || b->words != 1)
        {
            Fail();
        }

        Push ((found->second >= PascalOperator::Equal) ? AddCompare (found->second, Class::Word, a, b, 1) :
              (found->second >= PascalOperator::And)   ? AddBinary  (found->second, Class::Boolean, a, b, 1) :
                                                         AddBinary  (found->second, Class::Integer, a, b, 1));
        return true;
    }

    switch (op)
    {
        case PCodeOp::Ngi:
            Push (AddUnary (PascalOperator::Negate, Class::Integer, Pop(), 1));
            break;

        case PCodeOp::Lnot:
            Push (AddUnary (PascalOperator::Not, Class::Boolean, Pop(), 1));
            break;

        case PCodeOp::Abi:
        case PCodeOp::Sqi:
            a        = AddRoutine ((op == PCodeOp::Abi) ? "ABS" : "SQR", { Pop() });
            a->value = Class::Integer;
            Push (a);
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunReal
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunReal (PCodeOp op)
{
    static constexpr std::pair<PCodeOp, PascalOperator>  s_kBinary[] =
    {
        { PCodeOp::Adr, PascalOperator::Add },      { PCodeOp::Sbr, PascalOperator::Subtract },
        { PCodeOp::Mpr, PascalOperator::Multiply }, { PCodeOp::Dvr, PascalOperator::Divide },
    };
    auto                found = std::ranges::find (s_kBinary, op, &std::pair<PCodeOp, PascalOperator>::first);
    PascalExpression  * a     = nullptr;
    PascalExpression  * b     = nullptr;



    if (found != std::end (s_kBinary))
    {
        b = PopReal();
        a = PopReal();
        Push (AddBinary (found->second, Class::Real, a, b, kRealWords));
        return true;
    }

    switch (op)
    {
        case PCodeOp::Flt:
        case PCodeOp::Flo:
            b = (op == PCodeOp::Flo) ? Pop() : nullptr;
            a = Add (Kind::Float);

            a->a     = Pop();
            a->value = Class::Real;
            a->words = kRealWords;
            Push (a);

            if (b != nullptr)
            {
                Push (b);
            }

            break;

        case PCodeOp::Ngr:
            Push (AddUnary (PascalOperator::Negate, Class::Real, PopReal(), kRealWords));
            break;

        case PCodeOp::Abr:
        case PCodeOp::Sqr:
            a        = AddRoutine ((op == PCodeOp::Abr) ? "ABS" : "SQR", { PopReal() });
            a->value = Class::Real;
            a->words = kRealWords;
            Push (a);
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunSet
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunSet (const PCodeLine & line, PCodeOp op)
{
    PascalExpression  * a = nullptr;
    PascalExpression  * b = nullptr;



    switch (op)
    {
        case PCodeOp::Uni:
        case PCodeOp::Int:
        case PCodeOp::Dif:
            b = PopSet();
            a = PopSet();
            Push (AddBinary ((op == PCodeOp::Uni) ? PascalOperator::Add : (op == PCodeOp::Int) ? PascalOperator::Multiply : PascalOperator::Subtract, Class::Set, a, b, 0));
            break;

        case PCodeOp::Inn:
            b        = PopSet();
            a        = AddBinary (PascalOperator::In, Class::Boolean, Pop(), b, 1);
            Push (a);
            break;

        case PCodeOp::Sgs:
        case PCodeOp::Srs:
            b           = Add ((op == PCodeOp::Sgs) ? Kind::SetOne : Kind::SetRange);
            b->b        = (op == PCodeOp::Srs) ? Pop() : nullptr;
            b->a        = Pop();
            b->value    = Class::Set;
            b->hasCount = true;
            b->words    = 0;
            Push (b);
            break;

        case PCodeOp::Adj:
            b        = Add (Kind::Adjust);
            b->a     = PopSet();
            b->value = Class::Set;
            b->words = line.first;
            Push (b);
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunCompare
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::RunCompare (const PCodeLine & line, PCodeOp op)
{
    enum
    {
        kReal    = 2,
        kString  = 4,
        kBoolean = 6,
        kSet     = 8,
        kBytes   = 10,
        kWords   = 12,
    };

    PascalOperator      compare = PascalOperator::Equal;
    PascalExpression  * a       = nullptr;
    PascalExpression  * b       = nullptr;



    switch (op)
    {
        case PCodeOp::Neq: compare = PascalOperator::NotEqual;     break;
        case PCodeOp::Les: compare = PascalOperator::Less;         break;
        case PCodeOp::Leq: compare = PascalOperator::LessEqual;    break;
        case PCodeOp::Grt: compare = PascalOperator::Greater;      break;
        case PCodeOp::Geq: compare = PascalOperator::GreaterEqual; break;
        default:                                                   break;
    }

    switch (line.first)
    {
        case kReal:
            b = PopReal();
            a = PopReal();
            Push (AddCompare (compare, Class::Real, a, b, kRealWords));
            break;

        case kString:
            b = Pop();
            b = b->IsNumber() ? b : AsString (b);
            a = Pop();
            a = a->IsNumber() ? a : AsString (a);
            Push (AddCompare (compare, Class::String, a, b, 0));
            break;

        case kSet:
            b = PopSet();
            a = PopSet();
            Push (AddCompare (compare, Class::Set, a, b, 0));
            break;

        case kBytes:
        case kWords:
            for (PascalExpression ** operand : { &b, &a })
            {
                PascalExpression  * address = Pop();

                *operand = GetPlace (address);

                if ((*operand)->kind != Kind::Chars)
                {
                    PushLoad (*operand, line.second);
                    *operand          = Pop();
                    (*operand)->value = (line.first == kBytes) ? Class::PackedChars : Class::Structure;
                }
            }

            Push (AddCompare (compare, (line.first == kBytes) ? Class::PackedChars : Class::Structure, a, b, line.second));
            break;

        case kBoolean:
            b = Pop();
            a = Pop();
            Push (AddCompare (compare, Class::Boolean, a, b, 1));
            break;

        default:
            Fail();
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::AddTable
//
//  The case table: XJP, the jump that runs for a value outside it, and a word for
//  each value. A word with the address of that jump is a value with no arm.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::AddTable (const std::vector<PCodeLine> & lines, size_t & ioIndex)
{
    const PCodeLine  & line  = lines[ioIndex];
    size_t             index = ioIndex + 1;
    std::vector<int>   targets;
    int                other = 0;



    if (index >= lines.size() || (PCodeOp) lines[index].opcode != PCodeOp::Ujp || lines[index].isCase)
    {
        Fail();
        return;
    }

    other = (int) lines[index].offset;

    for (index++; index < lines.size() && lines[index].isCase; index++)
    {
        int  target = (int) lines[index].target.value_or (0);

        targets.push_back ((target == other) ? -1 : target);
        m_next = (int) (lines[index].offset + lines[index].bytes.size());
    }

    PascalStatement  & statement = AddStatement (PascalStatement::Kind::Table);

    statement.low     = line.first;
    statement.jump    = (int) lines[ioIndex + 1].target.value_or (0);
    statement.targets = std::move (targets);
    ioIndex           = index - 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunJump
//
//  A jump with a value on the stack is the one from a CASE's selector to its
//  table.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunJump (const PCodeLine & line, PCodeOp op, const PCodeFlowGraph & graph)
{
    PascalStatement   * statement = nullptr;
    PascalExpression  * a         = nullptr;
    PascalExpression  * b         = nullptr;
    int                 target    = (int) line.target.value_or (0);



    switch (op)
    {
        case PCodeOp::Ujp:
            a                = m_stack.empty() ? nullptr : Pop();
            statement        = &AddStatement ((a != nullptr) ? PascalStatement::Kind::Select : PascalStatement::Kind::Jump);
            statement->value = a;
            break;

        case PCodeOp::Fjp:
            a                = Pop();
            statement        = &AddStatement (PascalStatement::Kind::Branch);
            statement->value = a;
            break;

        case PCodeOp::Efj:
        case PCodeOp::Nfj:
            b                = Pop();
            a                = Pop();
            a                = AddCompare ((op == PCodeOp::Efj) ? PascalOperator::Equal : PascalOperator::NotEqual, Class::Word, a, b, 1);
            statement        = &AddStatement (PascalStatement::Kind::Branch);
            statement->value = a;
            break;

        case PCodeOp::Rnp:
        case PCodeOp::Rbp:
        case PCodeOp::Xit:
            AddStatement (PascalStatement::Kind::Return);

            if (m_offset != graph.GetReturn())
            {
                Fail();
            }

            return true;

        default:
            return false;
    }

    statement->jump = target;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::CallProcedure
//
//  The caller pushes two words for a function's result after the arguments.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::CallProcedure (int segment, int procedure)
{
    std::optional<PCodeCallee>  callee = m_callees.Find (segment, procedure);
    PascalExpression          * call   = nullptr;
    int                         words  = 0;



    if (!callee.has_value())
    {
        Fail();
        return;
    }

    call            = Add (Kind::Call);
    call->segment   = segment;
    call->procedure = procedure;
    call->words     = callee->resultWords;
    words           = callee->parameterWords;

    if (callee->resultWords > 0)
    {
        for (int i = 0; i < PascalTreeProcedure::kResultWords; i++)
        {
            if (!Pop()->IsNumber (0))
            {
                Fail();
            }
        }

        words -= PascalTreeProcedure::kResultWords;
    }

    while (words > 0 && m_isGood)
    {
        call->arguments.insert (call->arguments.begin(), PopArgument (words));
    }

    if (words != 0)
    {
        Fail();
    }

    if (callee->resultWords > 0)
    {
        Push (call);
    }
    else
    {
        AddCall (call);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunCall
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunCall (const PCodeLine & line, PCodeOp op)
{
    int  segment = m_tree.procedures[(size_t) m_procedure].segment;



    switch (op)
    {
        case PCodeOp::Clp:
        case PCodeOp::Cgp:
        case PCodeOp::Cip:
        case PCodeOp::Cbp:
            CallProcedure (segment, line.first);
            break;

        case PCodeOp::Cxp:
            if (line.first == PCodeCalleeTable::kLongIntegerSegment && line.second == PCodeCalleeTable::kLongIntegerProcedure)
            {
                RunLong();
            }
            else if (PCodeSystemCall::Find (line.first, line.second) != nullptr)
            {
                RunSystem (line.first, line.second);
            }
            else
            {
                CallProcedure (line.first, line.second);
            }

            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunLong
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::RunLong()
{
    static constexpr std::pair<int, PascalOperator>  s_kCompares[] =
    {
        {  8, PascalOperator::Less },          {  9, PascalOperator::LessEqual }, { 10, PascalOperator::GreaterEqual },
        { 11, PascalOperator::Greater },       { 12, PascalOperator::NotEqual },  { 13, PascalOperator::Equal },
    };
    LongOperation       operation = (LongOperation) PopConstant();
    PascalExpression  * a         = nullptr;
    PascalExpression  * b         = nullptr;
    PascalExpression  * result    = nullptr;
    int                 number    = 0;



    switch (operation)
    {
        case LongOperation::Adjust:
            number        = PopConstant();
            result        = Add (Kind::Adjust);
            result->a     = PopLong();
            result->value = Class::LongInteger;
            result->words = number;
            Push (result);
            break;

        case LongOperation::Add:
        case LongOperation::Subtract:
        case LongOperation::Multiply:
        case LongOperation::Divide:
            b = PopLong();
            a = PopLong();
            Push (AddBinary ((operation == LongOperation::Add)      ? PascalOperator::Add :
                             (operation == LongOperation::Subtract) ? PascalOperator::Subtract :
                             (operation == LongOperation::Multiply) ? PascalOperator::Multiply : PascalOperator::Div, Class::LongInteger, a, b, 0));
            break;

        case LongOperation::Negate:
            result           = AddUnary (PascalOperator::Negate, Class::LongInteger, PopLong(), 0);
            result->hasCount = true;
            Push (result);
            break;

        case LongOperation::ToString:
            number = PopConstant();
            b      = PopPlace();
            a      = PopLong();
            result = AddRoutine ("STR", { a, b });
            result->low = number;
            AddCall (result);
            break;

        case LongOperation::Compare:
        {
            auto  found = std::ranges::find (s_kCompares, PopConstant(), &std::pair<int, PascalOperator>::first);

            if (found == std::end (s_kCompares))
            {
                Fail();
                return;
            }

            b = PopLong();
            a = PopLong();
            Push (AddCompare (found->second, Class::LongInteger, a, b, 0));
            break;
        }

        case LongOperation::LengthenA:
        case LongOperation::FromInteger:
            b                = (operation == LongOperation::LengthenA) ? PopLong() : nullptr;
            result           = Add (Kind::Lengthen);
            result->a        = Pop();
            result->value    = Class::LongInteger;
            result->hasCount = true;
            result->words    = 0;
            Push (result);

            if (b != nullptr)
            {
                Push (b);
            }

            break;

        case LongOperation::Truncate:
            Push (AddRoutine ("TRUNC", { PopLong() }));
            break;

        default:
            Fail();
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunConcat
//
//  CONCAT is a call for each of its strings, which adds the string to a word the
//  compiler emptied.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::RunConcat()
{
    int                 length = PopConstant();
    PascalExpression  * piece  = PopString();
    PascalExpression  * place  = PopPlace();
    bool                isLast = false;



    if (place->kind != Kind::Variable || length <= 0)
    {
        Fail();
        return;
    }

    if (!m_strings.contains (place->cell))
    {
        isLast = !m_statements.empty() && m_statements.back().kind == PascalStatement::Kind::Assign && m_statements.back().target->kind == Kind::Variable && m_statements.back().target->cell == place->cell;

        if (!m_emptied.contains (place->cell))
        {
            if (!isLast)
            {
                Fail();
                return;
            }

            m_start = m_statements.back().first;
            m_code  = m_statements.back().code;
            m_statements.pop_back();
        }

        m_emptied.erase (place->cell);
        m_strings[place->cell] = AddRoutine ("CONCAT", {});
        NoteTemporary (place->cell);
    }

    m_strings[place->cell]->arguments.push_back (piece);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunFile
//
//  Input and output. False for another call.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::RunFile (int segment, int procedure)
{
    static constexpr const char  * s_kCloseModes[] = { "", "LOCK", "PURGE", "CRUNCH" };
    PascalExpression             * a               = nullptr;
    PascalExpression             * b               = nullptr;
    PascalExpression             * c               = nullptr;
    PascalExpression             * d               = nullptr;
    int                            mode            = 0;



    switch (segment * kSegmentScale + procedure)
    {
        case 3:
            c = Pop();
            b = PopPlace();
            a = PopPlace();
            AddCall (AddRoutine ("FINIT", { a, b, c }));
            break;

        case 4:
            AddIo (AddRoutine ("RESET", { PopPlace() }));
            break;

        case 5:
            Pop();
            mode = PopConstant();
            b    = PopString();
            a    = PopPlace();
            AddIo (AddRoutine ((mode != 0) ? "RESET" : "REWRITE", { a, b }));
            break;

        case 6:
            mode = PopConstant();
            a    = AddRoutine ("CLOSE", { PopPlace() });

            if (mode < 0 || mode >= (int) std::size (s_kCloseModes))
            {
                Fail();
                return true;
            }

            a->text = s_kCloseModes[mode];
            AddIo (a);
            break;

        case 7:
            AddIo (AddRoutine ("GET", { PopPlace() }));
            break;

        case 8:
            AddIo (AddRoutine ("PUT", { PopPlace() }));
            break;

        case 10:
        case 11:
            Pop();
            Pop();
            Push (AddRoutine ((procedure == 10) ? "EOF" : "EOLN", { PopPlace() }));
            break;

        case 12: AddRead  (Class::Integer, 0);     break;
        case 13: AddWrite (Class::Integer, 1);     break;
        case 16: AddRead  (Class::Char, 0);        break;
        case 17: AddWrite (Class::Char, 1);        break;
        case 18: AddRead  (Class::String, 1);      break;
        case 19: AddWrite (Class::String, 1);      break;
        case 20: AddWrite (Class::PackedChars, 1); break;
        case 21: AddRead  (Class::None, 0);        break;
        case 22: AddWrite (Class::None, 0);        break;

        //  A block number of -1 is one the program doesn't have.
        case 28:
            Pop();
            Pop();
            mode = PopConstant();
            d    = Pop();
            c    = Pop();
            b    = Pop();
            b    = AsBytes (Pop(), b);
            a    = PopPlace();
            a    = AddRoutine ((mode != 0) ? "BLOCKREAD" : "BLOCKWRITE", { a, b, c, d });

            if (d->kind == Kind::Unary && d->a->IsNumber (1) && d->a->isLong)
            {
                a->arguments.pop_back();
            }

            Push (a);
            break;

        case 30 * kSegmentScale + 2:
            AddRead (Class::LongInteger, 1);
            break;

        case 30 * kSegmentScale + 3:
            AddWrite (Class::LongInteger, 1);
            break;

        case 31 * kSegmentScale + 2:
            b = Pop();
            a = PopPlace();
            AddIo (AddRoutine ("SEEK", { a, b }));
            break;

        case 31 * kSegmentScale + 3:
            AddRead (Class::Real, 0);
            break;

        case 31 * kSegmentScale + 4:
            AddWrite (Class::Real, 2);
            break;

        default:
            return false;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunSystem
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::RunSystem (int segment, int procedure)
{
    PascalExpression  * a = nullptr;
    PascalExpression  * b = nullptr;
    PascalExpression  * c = nullptr;
    PascalExpression  * d = nullptr;



    if (RunFile (segment, procedure))
    {
        return;
    }

    switch (procedure)
    {
        case 23:
            RunConcat();
            break;

        case 24:
            d      = Pop();
            Pop();
            b      = PopPlace();
            a      = PopString();
            AddCall (AddRoutine ("INSERT", { a, b, d }));
            break;

        case 25:
            d = Pop();
            c = Pop();
            b = PopPlace();
            a = PopString();

            if (b->kind != Kind::Variable)
            {
                Fail();
                break;
            }

            m_strings[b->cell] = AddRoutine ("COPY", { a, c, d });
            NoteTemporary (b->cell);
            break;

        case 26:
            c = Pop();
            b = Pop();
            a = PopPlace();
            AddCall (AddRoutine ("DELETE", { a, b, c }));
            break;

        case 27:
            Pop();
            Pop();
            b = PopString();
            a = PopString();
            Push (AddRoutine ("POS", { a, b }));
            break;

        case 29:
            b = Pop();
            a = Pop();
            AddCall (AddRoutine ("GOTOXY", { a, b }));
            break;

        default:
            Fail();
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunIoCheck
//
//  The check after input or output, that stops the program on an error. A block
//  read or write is a function, so its result is on the stack.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::RunIoCheck()
{
    if (!m_stack.empty())
    {
        m_stack.back()->isChecked = true;
        return;
    }

    if (m_statements.empty() || m_statements.back().kind == PascalStatement::Kind::Assign)
    {
        Fail();
        return;
    }

    m_statements.back().isChecked = true;
    m_statements.back().end       = m_next;
    m_start                       = m_next;
    m_code                        = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::RunStandard
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::RunStandard (PCodeStandard procedure)
{
    static constexpr std::pair<PCodeStandard, const char *>  s_kReals[] =
    {
        { PCodeStandard::Trunc, "TRUNC" }, { PCodeStandard::Round, "ROUND" }, { PCodeStandard::Sin, "SIN" },   { PCodeStandard::Cos, "COS" },
        { PCodeStandard::Log, "LOG" },     { PCodeStandard::Atan, "ATAN" },   { PCodeStandard::Ln, "LN" },     { PCodeStandard::Exp, "EXP" },
        { PCodeStandard::Sqrt, "SQRT" },
    };
    static constexpr std::pair<PCodeStandard, const char *>  s_kWords[] =
    {
        { PCodeStandard::IoResult, "IORESULT" },   { PCodeStandard::MemAvail, "MEMAVAIL" },     { PCodeStandard::Halt, "HALT" },
        { PCodeStandard::UnitBusy, "UNITBUSY" },   { PCodeStandard::PowerOfTen, "PWROFTEN" },   { PCodeStandard::UnitWait, "UNITWAIT" },
        { PCodeStandard::UnitClear, "UNITCLEAR" }, { PCodeStandard::LoadSegment, "LOADSEGMENT" }, { PCodeStandard::ReleaseSegment, "RELEASESEGMENT" },
    };
    auto                real  = std::ranges::find (s_kReals, procedure, &std::pair<PCodeStandard, const char *>::first);
    auto                words = std::ranges::find (s_kWords, procedure, &std::pair<PCodeStandard, const char *>::first);
    PascalExpression  * a     = nullptr;
    PascalExpression  * b     = nullptr;
    PascalExpression  * c     = nullptr;
    PascalExpression  * d     = nullptr;
    PascalExpression  * e     = nullptr;
    int                 mode  = 0;



    if (real != std::end (s_kReals))
    {
        Push (AddRoutine (real->second, { PopReal() }));
        return;
    }

    if (words != std::end (s_kWords))
    {
        a = AddRoutine (words->second, {});

        if (a->routine->parameters[0] != Class::None)
        {
            a->arguments.push_back (Pop());
        }

        if (a->routine->result != Class::None)
        {
            Push (a);
        }
        else
        {
            AddCall (a);
        }

        return;
    }

    switch (procedure)
    {
        case PCodeStandard::Ioc:
            RunIoCheck();
            break;

        case PCodeStandard::New:
            mode   = PopConstant();
            a      = AddRoutine ("NEW", { PopPlace() });
            a->low = mode;
            AddCall (a);
            break;

        case PCodeStandard::Mark:
        case PCodeStandard::Release:
            AddCall (AddRoutine ((procedure == PCodeStandard::Mark) ? "MARK" : "RELEASE", { PopPlace() }));
            break;

        case PCodeStandard::MoveLeft:
        case PCodeStandard::MoveRight:
            c = Pop();
            b = Pop();
            b = AsBytes (Pop(), b);
            a = Pop();
            a = AsBytes (Pop(), a);
            AddCall (AddRoutine ((procedure == PCodeStandard::MoveLeft) ? "MOVELEFT" : "MOVERIGHT", { a, b, c }));
            break;

        case PCodeStandard::Exit:
            mode         = PopConstant();
            a            = AddRoutine ("EXIT", {});
            a->procedure = mode;
            a->segment   = PopConstant();
            AddCall (a);
            break;

        case PCodeStandard::UnitRead:
        case PCodeStandard::UnitWrite:
            e = Pop();
            d = Pop();
            c = Pop();
            b = Pop();
            b = AsBytes (Pop(), b);
            a = Pop();
            AddCall (AddRoutine ((procedure == PCodeStandard::UnitRead) ? "UNITREAD" : "UNITWRITE", { a, b, c, d, e }));
            break;

        case PCodeStandard::UnitStatus:
            c = Pop();
            b = Pop();
            b = AsBytes (Pop(), b);
            a = Pop();
            AddCall (AddRoutine ("UNITSTATUS", { a, b, c }));
            break;

        case PCodeStandard::IdSearch:
            b = PopPlace();
            a = PopPlace();
            AddCall (AddRoutine ("IDSEARCH", { a, b }));
            break;

        case PCodeStandard::TreeSearch:
            c = PopPlace();
            b = PopPlace();
            a = Pop();
            Push (AddRoutine ("TREESEARCH", { a, b, c }));
            break;

        case PCodeStandard::Time:
            b = PopPlace();
            a = PopPlace();
            AddCall (AddRoutine ("TIME", { a, b }));
            break;

        case PCodeStandard::FillChar:
            c = Pop();
            b = Pop();
            a = Pop();
            a = AsBytes (Pop(), a);
            AddCall (AddRoutine ("FILLCHAR", { a, b, c }));
            break;

        //  The words before the character are the count and whether to scan
        //  for another character than it, and the last is always 0.
        case PCodeStandard::Scan:
            Pop();
            d    = Pop();
            d    = AsBytes (Pop(), d);
            c    = Pop();
            mode = PopConstant();
            a    = Pop();
            a    = AddRoutine ("SCAN", { a, c, d });
            a->low = mode;
            Push (a);
            break;

        default:
            Fail();
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::Run
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::Run (const PCodeLine & line, const PCodeFlowGraph & graph)
{
    PCodeOp  op = (PCodeOp) line.opcode;



    //  A BPT is what the compiler's debugging option adds to a statement.
    if (op == PCodeOp::Nop || op == PCodeOp::Bpt)
    {
        return;
    }

    if (m_code < 0)
    {
        m_code = m_offset;
    }

    //  A jump to the middle of a statement isn't from any the compiler writes.
    if (!m_stack.empty() && graph.IsTarget (m_offset))
    {
        Fail();
        return;
    }

    if (RunLoad (line, op) || RunStore (line, op) || RunPlace (line, op) || RunInteger (op) || RunReal (op) || RunSet (line, op) || RunJump (line, op, graph) || RunCall (line, op))
    {
        return;
    }

    switch (op)
    {
        case PCodeOp::Equ:
        case PCodeOp::Neq:
        case PCodeOp::Les:
        case PCodeOp::Leq:
        case PCodeOp::Grt:
        case PCodeOp::Geq:
            RunCompare (line, op);
            break;

        case PCodeOp::Csp:
            RunStandard ((PCodeStandard) line.first);
            break;

        default:
            Fail();
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::MergeIo
//
//  The compiler makes a call for each value of a WRITE or a READ, and one for the
//  end of the line. The calls in a row for one file are put in one statement. A
//  form feed in a statement by itself is PAGE.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionBuilder::MergeIo (const PCodeFlowGraph & graph)
{
    constexpr int                 kFormFeed = 12;
    std::vector<PascalStatement>  merged;
    bool                          isPage    = false;



    for (PascalStatement & statement : m_statements)
    {
        bool               isIo    = statement.kind == PascalStatement::Kind::Write || statement.kind == PascalStatement::Kind::Read;
        PascalStatement  * last    = merged.empty() ? nullptr : &merged.back();
        bool               wasPage = isPage;

        isPage = statement.kind == PascalStatement::Kind::Write && statement.items.size() == 1 && statement.items[0].type == Class::Char && statement.items[0].value->IsNumber (kFormFeed) && statement.items[0].width == nullptr;

        if (isPage)
        {
            statement.kind  = PascalStatement::Kind::Call;
            statement.value = AddRoutine ("PAGE", { statement.target });
            statement.items.clear();
        }

        if (isIo && !isPage && !wasPage && last != nullptr && last->kind == statement.kind && !last->isLine && last->isChecked == statement.isChecked && !graph.IsTarget (statement.first) && !graph.IsTarget (statement.code) && IsSamePlace (*last->target, *statement.target))
        {
            last->items.insert (last->items.end(), statement.items.begin(), statement.items.end());
            last->isLine = statement.isLine;
            last->end    = statement.end;
            last->words  = (std::max) (last->words, statement.words);
            continue;
        }

        merged.push_back (std::move (statement));
    }

    m_statements = std::move (merged);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::IsSamePlace
//
//  Whether two files are the same, which for the code of one statement is that
//  they have the same expression.
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::IsSamePlace (const PascalExpression & a, const PascalExpression & b)
{
    if (a.kind != b.kind || a.cell != b.cell || a.low != b.low || a.number != b.number || (a.a == nullptr) != (b.a == nullptr) || (a.b == nullptr) != (b.b == nullptr))
    {
        return false;
    }

    return (a.a == nullptr || IsSamePlace (*a.a, *b.a)) && (a.b == nullptr || IsSamePlace (*a.b, *b.b));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionBuilder::Build
//
////////////////////////////////////////////////////////////////////////////////

bool PCodeExpressionBuilder::Build (const std::vector<PCodeLine> & lines, const PCodeFlowGraph & graph)
{
    for (size_t i = 0; i < lines.size() && (int) lines[i].offset <= graph.GetReturn(); i++)
    {
        const PCodeLine  & line = lines[i];

        m_offset = (int) line.offset;
        m_next   = (int) (line.offset + line.bytes.size());

        if ((PCodeOp) line.opcode == PCodeOp::Xjp && !line.isCase)
        {
            AddTable (lines, i);
        }
        else
        {
            Run (line, graph);
        }

        if (!m_isGood)
        {
            m_failedOffset = m_offset;
            return false;
        }
    }

    MergeIo (graph);
    return true;
}
