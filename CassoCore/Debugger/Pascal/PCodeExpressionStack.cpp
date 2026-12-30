#include "Pch.h"

#include "Debugger/Pascal/PCodeExpressionStack.h"
#include "Debugger/Pascal/PascalRoutine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::Add
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::Add (Kind kind)
{
    PascalExpression  & expression = m_tree.Add (kind);



    expression.offset = m_offset;
    return &expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddUnary
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AddUnary (PascalOperator op, Class value, PascalExpression * a, int words)
{
    PascalExpression  * expression = Add (Kind::Unary);



    expression->op    = op;
    expression->value = value;
    expression->a     = a;
    expression->words = words;

    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddBinary
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AddBinary (PascalOperator op, Class value, PascalExpression * a, PascalExpression * b, int words)
{
    PascalExpression  * expression = AddUnary (op, value, a, words);



    expression->kind     = Kind::Binary;
    expression->b        = b;
    expression->hasCount = value == Class::Set || value == Class::LongInteger;

    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddCompare
//
//  The words are the size of what is compared; the result is a Boolean.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AddCompare (PascalOperator op, Class value, PascalExpression * a, PascalExpression * b, int words)
{
    PascalExpression  * expression = AddUnary (op, value, a, 1);



    expression->kind = Kind::Compare;
    expression->b    = b;
    expression->low  = words;

    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddRoutine
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AddRoutine (std::string_view identifier, std::vector<PascalExpression *> arguments)
{
    PascalExpression  * expression = Add (Kind::Routine);



    expression->routine   = PascalRoutine::Find (identifier);
    expression->arguments = std::move (arguments);
    expression->value     = expression->routine->result;
    expression->words     = (expression->value == Class::Real) ? kRealWords : 1;

    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddVariable
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AddVariable (int scope, int offset)
{
    PascalExpression  * expression = Add (Kind::Variable);



    expression->cell = { scope, offset };
    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddPart
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AddPart (PascalExpression * place, int words)
{
    PascalExpression  * expression = nullptr;



    if (words == 0)
    {
        return place;
    }

    expression      = Add (Kind::Part);
    expression->a   = place;
    expression->low = words;

    if (place->kind == Kind::Part)
    {
        expression->a    = place->a;
        expression->low += place->low;
    }

    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::FindScope
//
//  The procedure `levels` static links out. Outside the program's outer block
//  is the operating system.
//
////////////////////////////////////////////////////////////////////////////////

int PCodeExpressionStack::FindScope (int levels) const
{
    int  scope = m_procedure;



    for (int i = 0; i < levels && scope >= 0; i++)
    {
        scope = m_tree.procedures[(size_t) scope].parent;
    }

    return (scope >= 0) ? m_tree.GetFrame (scope) : PascalCell::kSystem;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::Pop
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::Pop()
{
    PascalExpression  * top = m_stack.empty() ? nullptr : m_stack.back();



    if (top == nullptr)
    {
        Fail();
        return &m_tree.AddNumber (0);
    }

    m_stack.pop_back();
    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PushAddress
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::PushAddress (PascalExpression * place)
{
    PascalExpression  * expression = nullptr;



    if (place->kind == Kind::Target)
    {
        Push (place->a);
        return;
    }

    expression    = Add (Kind::Address);
    expression->a = place;

    Push (expression);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PushLoad
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::PushLoad (PascalExpression * place, int words)
{
    PascalExpression  * expression = Add (Kind::Load);



    expression->a     = place;
    expression->words = words;

    Push (expression);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::GetPlace
//
//  What is at an address.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::GetPlace (PascalExpression * address)
{
    PascalExpression  * place = nullptr;



    if (address->kind == Kind::Address)
    {
        return address->a;
    }

    if (address->words != 1)
    {
        Fail();
    }

    place    = Add (Kind::Target);
    place->a = address;

    return place;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopPlace
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopPlace()
{
    return GetPlace (Pop());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopConstant
//
////////////////////////////////////////////////////////////////////////////////

int PCodeExpressionStack::PopConstant()
{
    PascalExpression  * top = Pop();



    if (top->kind == Kind::Unary && top->op == PascalOperator::Negate && top->a->IsNumber())
    {
        return -top->a->number;
    }

    if (!top->IsNumber())
    {
        Fail();
    }

    return top->number;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopReal
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopReal()
{
    PascalExpression  * top = Pop();



    if (top->words != kRealWords || top->hasCount)
    {
        Fail();
    }

    if (top->kind == Kind::Words || top->kind == Kind::Load)
    {
        top->value = Class::Real;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopCounted
//
//  A set or a long integer, which is on the stack as its words and their count. A
//  set of one word can be a constant loaded as an integer, and the empty set is a
//  count of 0.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopCounted (Class value)
{
    PascalExpression  * top   = Pop();
    PascalExpression  * words = nullptr;



    if (top->hasCount)
    {
        if (top->value != value)
        {
            Fail();
        }

        return top;
    }

    if (!top->IsNumber())
    {
        Fail();
        return top;
    }

    if (top->number == 0)
    {
        words = Add (Kind::Words);
    }
    else
    {
        words = Pop();

        if (words->kind == Kind::Unary && words->op == PascalOperator::Negate && words->a->IsNumber())
        {
            words = &m_tree.AddNumber (-words->a->number);
        }

        if (words->words != top->number)
        {
            Fail();
        }

        if (words->IsNumber())
        {
            words->kind = Kind::Words;
            words->constant.push_back ((Word) words->number);
        }
    }

    words->value    = value;
    words->words    = top->number;
    words->hasCount = true;

    return words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopSet
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopSet()
{
    return PopCounted (Class::Set);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopLong
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopLong()
{
    return PopCounted (Class::LongInteger);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AsString
//
//  A string is on the stack as its address. The address of a word the compiler
//  added is the function that put a string there. A constant character can be
//  where a string goes.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AsString (PascalExpression * address)
{
    PascalExpression  * load  = nullptr;
    PascalExpression  * place = (address->kind == Kind::Address) ? address->a : nullptr;



    if (place != nullptr && place->kind == Kind::Chars)
    {
        return place;
    }

    if (place != nullptr && place->kind == Kind::Variable && m_strings.contains (place->cell))
    {
        load = m_strings[place->cell];
        m_strings.erase (place->cell);
        return load;
    }

    load        = Add (Kind::Load);
    load->a     = GetPlace (address);
    load->value = Class::String;
    load->words = 0;

    return load;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopString
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopString()
{
    return AsString (Pop());
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::SetIndex
//
//  The code to index an array checks the index's range, and then subtracts the
//  least index when that isn't 0. Without the check, the subtraction can be the
//  compiler's or the program's.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::SetIndex (PascalExpression & ioElement, PascalExpression * index)
{
    bool                isBased = index->kind == Kind::Binary && index->op == PascalOperator::Subtract && index->a->kind == Kind::Check;
    PascalExpression  * check   = isBased ? index->a : index;
    PascalExpression  * base    = isBased ? index->b : nullptr;
    int                 least   = 0;



    ioElement.b = index;

    if (check->kind != Kind::Check)
    {
        return;
    }

    if (base != nullptr)
    {
        least = base->IsNumber() ? base->number : (base->kind == Kind::Unary && base->a->IsNumber()) ? -base->a->number : INT_MIN;
    }

    if (least == check->low)
    {
        ioElement.b         = check->a;
        ioElement.isChecked = true;
        ioElement.low       = check->low;
        ioElement.high      = check->high;
        ioElement.base      = least;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AsBytes
//
//  A variable of any type that a procedure gets as an address and an index of
//  bytes.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::AsBytes (PascalExpression * address, PascalExpression * index)
{
    PascalExpression  * place = address->IsPlace() ? address : GetPlace (address);
    PascalExpression  * bytes = nullptr;



    //  An index of a string has its check already.
    if (index->IsNumber (0) || (address->kind == Kind::Byte && address->b == index))
    {
        return place;
    }

    bytes    = Add (Kind::Byte);
    bytes->a = place;

    SetIndex (*bytes, index);
    return bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddStatement
//
////////////////////////////////////////////////////////////////////////////////

PascalStatement & PCodeExpressionStack::AddStatement (PascalStatement::Kind kind)
{
    PascalStatement  & statement = m_statements.emplace_back();



    if (!m_stack.empty())
    {
        Fail();
    }

    statement.kind  = kind;
    statement.first = m_start;
    statement.code  = (m_code >= 0) ? m_code : m_offset;
    statement.end   = m_next;
    m_start         = m_next;
    m_code          = -1;

    return statement;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddAssign
//
//  A store under a value that is waiting is the compiler's: it empties the string
//  that CONCAT builds.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::AddAssign (PascalExpression * target, PascalExpression * value, int words)
{
    PascalStatement  * statement = nullptr;



    if (!m_stack.empty() && target->kind == Kind::Variable && value->IsNumber (0))
    {
        m_emptied.insert (target->cell);
        return;
    }

    //  A constant of two words, with no count, is a real.
    if (value->kind == Kind::Words && !value->hasCount && value->value == Class::Word && words == kRealWords)
    {
        value->value = Class::Real;
    }

    statement         = &AddStatement (PascalStatement::Kind::Assign);
    statement->target = target;
    statement->value  = value;
    statement->words  = words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddCall
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::AddCall (PascalExpression * call)
{
    AddStatement (PascalStatement::Kind::Call).value = call;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddIo
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::AddIo (PascalExpression * call)
{
    AddCall (call);
    m_statements.back().isIo = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddWrite
//
//  One value of a WRITE and its field widths, or with no value the end of a line.
//  A width of 0 is one the program doesn't have. Packed characters have their
//  count too, which is their width when the program doesn't have one.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::AddWrite (Class type, int fields)
{
    PascalWriteItem     item;
    PascalStatement   * statement = nullptr;
    PascalExpression  * count     = (type == Class::PackedChars) ? Pop() : nullptr;
    PascalExpression  * file      = nullptr;



    item.type   = type;
    item.digits = (fields > 1) ? Pop() : nullptr;
    item.width  = (fields > 0) ? Pop() : nullptr;

    switch (type)
    {
        case Class::None:
            break;

        case Class::Real:
            item.value = PopReal();
            break;

        case Class::String:
            item.value = PopString();
            break;

        case Class::PackedChars:
            item.value = PopPlace();
            break;

        case Class::LongInteger:
            item.value = Pop();
            break;

        default:
            item.value = Pop();
            break;
    }

    if (item.digits != nullptr && item.digits->IsNumber (0))
    {
        item.digits = nullptr;
    }

    if (item.width != nullptr && ((item.width->IsNumber (0) && item.digits == nullptr) || (count != nullptr && count->IsNumber() && item.width->IsNumber (count->number))))
    {
        item.width = nullptr;
    }

    if (count != nullptr && item.value->kind != Kind::Chars)
    {
        item.count = count->number;
    }

    file              = PopPlace();
    statement         = &AddStatement (PascalStatement::Kind::Write);
    statement->target = file;
    statement->isIo   = true;
    statement->isLine = type == Class::None;

    if (type != Class::None)
    {
        statement->items.push_back (item);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::AddRead
//
//  One variable of a READ, or with none the end of a line.
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::AddRead (Class type, int words)
{
    PascalWriteItem     item;
    PascalStatement   * statement = nullptr;
    PascalExpression  * file      = nullptr;
    int                 size      = (words > 0) ? PopConstant() : 0;



    item.type  = type;
    item.value = (type != Class::None) ? PopPlace() : nullptr;

    file              = PopPlace();
    statement         = &AddStatement (PascalStatement::Kind::Read);
    statement->target = file;
    statement->isIo   = true;
    statement->isLine = type == Class::None;
    statement->words  = size;

    if (type != Class::None)
    {
        statement->items.push_back (item);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopBits
//
//  What a packed load or store is of: an element of a packed array, which one
//  instruction puts on the stack, or a field, whose width and first bit are
//  constants.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopBits()
{
    PascalExpression  * top   = Pop();
    PascalExpression  * field = nullptr;



    if (top->kind == Kind::PackedElement)
    {
        return top;
    }

    Push (top);

    field       = Add (Kind::Bits);
    field->high = PopConstant();
    field->low  = PopConstant();
    field->a    = PopPlace();

    return field;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::PopArgument
//
//  A value of one word or more, or the address of one. ioWords is what is left of
//  the parameters.
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression * PCodeExpressionStack::PopArgument (int & ioWords)
{
    PascalExpression  * top = Pop();



    if (top->hasCount || top->words <= 0)
    {
        Fail();
        ioWords = 0;
        return top;
    }

    ioWords -= top->words;

    if (top->kind == Kind::Address && (top->a->kind == Kind::Chars || (top->a->kind == Kind::Variable && m_strings.contains (top->a->cell))))
    {
        top = AsString (top);
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeExpressionStack::NoteTemporary
//
////////////////////////////////////////////////////////////////////////////////

void PCodeExpressionStack::NoteTemporary (const PascalCell & cell)
{
    if (cell.scope == m_procedure && (m_firstTemporary == 0 || cell.offset < m_firstTemporary))
    {
        m_firstTemporary = cell.offset;
    }
}
