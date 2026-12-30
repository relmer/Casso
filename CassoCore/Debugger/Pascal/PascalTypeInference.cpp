#include "Pch.h"

#include "Debugger/Pascal/PascalTypeInference.h"

#include "Debugger/Pascal/PascalLibrary.h"
#include "Debugger/Pascal/PascalRoutine.h"
#include "Debugger/Pascal/PascalTreeWalker.h"
#include "Debugger/Pascal/PascalType.h"





static constexpr int  s_kRealWords = 2;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::GetCell
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeInference::GetCell (const PascalCell & cell)
{
    auto  found = m_cells.find (cell);



    if (found == m_cells.end())
    {
        found = m_cells.emplace (cell, m_graph.Add()).first;
    }

    return found->second;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::IsOnlyWith
//
//  Whether all the code uses a word for is an address it stores there, as it does the
//  word of a WITH.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypeInference::IsOnlyWith (int procedure, const PascalCell & cell)
{
    bool  isStored = false;
    bool  isTarget = false;
    bool  isOther  = false;



    for (size_t i = 0; i < m_tree.procedures.size() && !isOther; i++)
    {
        for (const Statement & statement : m_tree.procedures[i].statements)
        {
            PascalTreeWalker::Usage  usage = PascalTreeWalker::GetUsage (statement, cell);

            isStored = isStored || usage.isStored;
            isTarget = isTarget || usage.isTarget;
            isOther  = isOther || usage.isLoaded || ((int) i != procedure && (usage.isStored || usage.isTarget));
        }
    }

    return isStored && isTarget && !isOther;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::FindFirstTemporary
//
//  The words the compiler adds are after the procedure's variables. Where nothing in
//  the code uses one, the last words of the frame are a WITH's when they are used as
//  only that.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::FindFirstTemporary (int procedure)
{
    const PascalTreeProcedure  & owner = m_tree.procedures[(size_t) procedure];
    int                          first = (owner.firstTemporary > 0) ? owner.firstTemporary : owner.parameterWords + owner.dataWords + 1;



    while (first - 1 > owner.parameterWords && owner.frame == procedure && IsOnlyWith (procedure, { owner.frame, first - 1 }))
    {
        first--;
    }

    m_firstTemporaries.push_back (first);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::CheckFirstTemporary
//
//  A word that some code uses in another way than a WITH does is a variable.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::CheckFirstTemporary (int procedure)
{
    const PascalTreeProcedure  & owner = m_tree.procedures[(size_t) procedure];
    int                        & first = m_firstTemporaries[(size_t) procedure];
    int                          end   = (owner.firstTemporary > 0) ? owner.firstTemporary : owner.parameterWords + owner.dataWords + 1;



    for (int word = end - 1; word >= first; word--)
    {
        for (const Statement & statement : owner.statements)
        {
            if (PascalTreeWalker::GetUsage (statement, { owner.frame, word }).isStored)
            {
                first = word + 1;
                return;
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::IsWith
//
//  Whether an assignment is the start of a WITH: it puts an address in a word of
//  the frame. An address is a value only there, but a pointer is one anywhere, so
//  a pointer's word has to be one the compiler added: the code uses it only as an
//  address until it gets another, and it is with the compiler's other words.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypeInference::IsWith (int procedure, const std::vector<Statement> & body, size_t at) const
{
    const Statement            & statement = body[at];
    const PascalTreeProcedure  & owner     = m_tree.procedures[(size_t) procedure];
    PascalCell                   cell;
    bool                         isUsed    = false;



    if (statement.kind != Statement::Kind::Assign || statement.words != 1 || statement.target->kind != Kind::Variable || statement.target->cell.scope != owner.frame)
    {
        return false;
    }

    cell = statement.target->cell;

    if (statement.value->kind == Kind::Address)
    {
        return true;
    }

    if (cell.offset <= owner.parameterWords || cell.offset < GetFirstTemporary (procedure) || (
        statement.value->kind != Kind::Load && statement.value->kind != Kind::Call) || statement.value->words != 1)
    {
        return false;
    }

    for (size_t i = at + 1; i < body.size(); i++)
    {
        PascalTreeWalker::Usage  usage = PascalTreeWalker::GetUsage (body[i], cell);

        if (usage.isStored && !usage.isTarget && !usage.isLoaded)
        {
            break;
        }

        if (usage.isLoaded)
        {
            return false;
        }

        isUsed = isUsed || usage.isTarget;
    }

    return isUsed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::FindWiths
//
//  A WITH's statements are the ones after it, up to the last that uses its word or
//  a word the compiler added after it. Each has a separate cell, since the
//  compiler uses the word again for the next one.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::FindWiths (int procedure, std::vector<Statement> & ioBody)
{
    for (size_t at = 0; at < ioBody.size(); at++)
    {
        size_t      last    = at;
        int         highest = 0;
        PascalCell  cell;
        PascalCell  own;

        if (!IsWith (procedure, ioBody, at))
        {
            continue;
        }

        cell = ioBody[at].target->cell;
        own  = { cell.scope, PascalTree::kFirstWith + m_withs++ };

        for (size_t i = at + 1; i < ioBody.size(); i++)
        {
            PascalTreeWalker::Usage  usage = PascalTreeWalker::GetUsage (ioBody[i], cell);

            if (ioBody[i].kind == Statement::Kind::Assign && ioBody[i].target->kind == Kind::Variable && ioBody[i].target->cell == cell)
            {
                break;
            }

            if (ioBody[i].kind == Statement::Kind::For && ioBody[i].temporary == cell)
            {
                break;
            }

            if (usage.isTarget || usage.isLoaded || PascalTreeWalker::GetLastStored (ioBody[i], cell.scope) > cell.offset)
            {
                last = i;
            }

            //  A WITH inside this one goes on to the last that uses its word.
            for (int word = cell.offset + 1; word <= highest && last != i; word++)
            {
                last = PascalTreeWalker::GetUsage (ioBody[i], { cell.scope, word }).isTarget ? i : last;
            }

            highest = (last == i) ? (std::max) (highest, PascalTreeWalker::GetLastStored (ioBody[i], cell.scope)) : highest;
        }

        ioBody[at].kind      = Statement::Kind::With;
        ioBody[at].temporary = own;
        ioBody[at].body.assign (std::make_move_iterator (ioBody.begin() + (ptrdiff_t) at + 1), std::make_move_iterator (ioBody.begin() + (ptrdiff_t) last + 1));
        ioBody.erase (ioBody.begin() + (ptrdiff_t) at + 1, ioBody.begin() + (ptrdiff_t) last + 1);
        ioBody[at].target->cell = own;

        PascalTreeWalker::ReplaceCell (ioBody[at].body, cell, own);
    }

    for (Statement & statement : ioBody)
    {
        FindWiths (procedure, statement.body);
        FindWiths (procedure, statement.otherwise);

        for (PascalCaseArm & arm : statement.arms)
        {
            FindWiths (procedure, arm.body);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::NoteFiles
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::NoteFiles (int procedure)
{
    const PascalTreeProcedure  & owner  = m_tree.procedures[(size_t) procedure];
    int                          buffer = m_tree.isApple3 ? PascalTypes::kApple3FileBufferStart : PascalTypes::kFileBufferStart;



    for (const PascalFileOpening & file : owner.files)
    {
        int  node      = m_graph.Need (GetCell ({ owner.frame, file.offset }), PascalTypeGraph::Kind::File);
        int  component = m_graph.GetTarget (node);

        m_graph.Get (node).length = file.words;

        if (file.words > 0)
        {
            m_graph.SetWords (component, file.words);
            m_graph.Get (node).words = buffer + file.words;
        }
        else if (file.words == PascalFileOpening::kUntyped)
        {
            m_graph.Get (node).words = m_tree.isApple3 ? buffer : PascalTypes::kFileStateSize;
        }
        else
        {
            m_graph.NeedWord (component, Node::kChar);
            m_graph.Get (node).words = buffer + 1;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::NoteCopies
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::NoteCopies (int procedure)
{
    const PascalTreeProcedure  & owner = m_tree.procedures[(size_t) procedure];



    for (const PascalCopy & copy : owner.copies)
    {
        int  node = GetCell ({ owner.frame, copy.offset });

        if (copy.length > 0)
        {
            node                      = m_graph.Need (node, PascalTypeGraph::Kind::String);
            m_graph.Get (node).length = copy.length;
        }
        else
        {
            m_graph.SetWords (node, copy.words);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::SetRange
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::SetRange (int word, int low, int high)
{
    Node  & type = m_graph.Get (word);



    type.low      = type.hasRange ? (std::min) (type.low, low) : low;
    type.high     = type.hasRange ? (std::max) (type.high, high) : high;
    type.hasRange = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::GetValueWord
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeInference::GetValueWord (const PascalExpression & value)
{
    int  procedure = 0;



    if (value.kind == Kind::Check)
    {
        return GetValueWord (*value.a);
    }

    if (value.kind == Kind::Load && value.words == 1 && value.value == Class::Word)
    {
        return m_graph.NeedWord (VisitPlace (*value.a));
    }

    if (value.kind == Kind::Call && value.words == 1)
    {
        procedure = m_tree.Find (value.segment, value.procedure);
        return (procedure >= 0) ? m_graph.NeedWord (GetCell ({ m_tree.GetFrame (procedure), 1 })) : -1;
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::GetValueUses
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeInference::GetValueUses (const PascalExpression & value) const
{
    Class                         type    = Class::Word;
    const PascalLibraryRoutine  * routine = nullptr;



    switch (value.kind)
    {
        case Kind::Number:
            return (value.number == 0 || value.number == 1) ? Node::kFlag : Node::kNumber;

        case Kind::Check:
            return GetValueUses (*value.a);

        case Kind::Compare:
            return Node::kBoolean;

        case Kind::Nil:
            return Node::kPointer;

        case Kind::Unary:
        case Kind::Binary:
            type = value.value;

            if (value.op == PascalOperator::Add || value.op == PascalOperator::Subtract)
            {
                return (type == Class::Integer) ? Node::kSoft : 0;
            }

            break;

        case Kind::Routine:
            type = value.value;
            break;

        case Kind::Call:
            routine = PascalLibraryRoutine::Find (value.segment, value.procedure);
            type    = (routine != nullptr) ? routine->result : Class::Word;
            break;

        default:
            break;
    }

    return (type == Class::Integer) ? Node::kInteger : (type == Class::Boolean) ? Node::kBoolean : (type == Class::Char) ? Node::kChar : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::Flow
//
//  A value that goes to a word, and two values that are compared.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::Flow (const PascalExpression & value, int word)
{
    int  from = GetValueWord (value);



    if (from >= 0)
    {
        m_flows.push_back ({ from, word });
    }
    else
    {
        m_graph.Get (word).uses   |= GetValueUses (value);
        m_graph.Get (word).stored |= GetValueUses (value);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::Flow
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::Flow (const PascalExpression & a, const PascalExpression & b)
{
    int  first  = GetValueWord (a);
    int  second = GetValueWord (b);



    if (first >= 0)
    {
        Flow (b, first);
    }
    else if (second >= 0)
    {
        Flow (a, second);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitIndex
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitIndex (int array, const PascalExpression & place)
{
    const PascalExpression  & index      = *place.b;
    bool                      isBased    = !place.isChecked && index.kind == Kind::Binary && index.op == PascalOperator::Subtract && index.value == Class::Integer;
    const PascalExpression  * base       = isBased ? index.b : nullptr;
    bool                      isNegative = base != nullptr && base->kind == Kind::Unary && base->a->IsNumber();
    int                       least      = (base == nullptr) ? 0 : base->IsNumber() ? base->number : isNegative ? -base->a->number : 0;
    int                       word       = 0;



    if (m_graph.Get (array).index < 0)
    {
        word                       = m_graph.Add (PascalTypeGraph::Kind::Word);
        m_graph.Get (array).index  = word;
    }

    if (place.isChecked && place.value != Class::String)
    {
        Node  & type = m_graph.Get (array);

        type.low      = type.hasRange ? (std::min) (type.low, place.low) : place.low;
        type.high     = type.hasRange ? (std::max) (type.high, place.high) : place.high;
        type.hasRange = true;
    }
    else if (!place.isChecked)
    {
        m_graph.Get (array).bases.insert (least);
    }

    if (index.IsNumber())
    {
        m_graph.Get (array).largest = (std::max) (m_graph.Get (array).largest, index.number);
    }

    //  The compiler makes a Boolean 0 or 1 before it uses it as an index.
    if (index.IsOrdinalBoolean())
    {
        m_graph.Get (m_graph.Get (array).index).uses |= Node::kBoolean;
        return;
    }

    Flow (index, m_graph.Get (array).index);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitPlace
//
//  The node of a place, with those of the places it is in.
//
////////////////////////////////////////////////////////////////////////////////

int PascalTypeInference::VisitPlace (const PascalExpression & place)
{
    int  node    = 0;
    int  pointer = 0;



    switch (place.kind)
    {
        case Kind::Variable:
            return GetCell (place.cell);

        case Kind::Target:
            if (place.a->kind == Kind::Load && place.a->words == 1)
            {
                node = VisitPlace (*place.a->a);

                if (m_graph.Get (node).kind == PascalTypeGraph::Kind::File)
                {
                    return m_graph.GetTarget (node);
                }
            }

            pointer = GetValueWord (*place.a);

            if (pointer < 0)
            {
                return m_graph.Add();
            }

            m_graph.Get (pointer).uses |= Node::kPointer;
            return m_graph.GetTarget (pointer);

        case Kind::Part:
            return m_graph.GetField (VisitPlace (*place.a), place.low);

        case Kind::Element:
            node = m_graph.GetElement (VisitPlace (*place.a), place.words);
            VisitIndex (node, place);
            return m_graph.Get (node).element;

        case Kind::PackedElement:
            node = m_graph.GetPacked (VisitPlace (*place.a), place.number, place.offset);
            VisitIndex (node, place);
            return m_graph.Get (node).element;

        case Kind::Byte:
            node = VisitPlace (*place.a);

            if (place.value == Class::String)
            {
                node = m_graph.Need (node, PascalTypeGraph::Kind::String);
            }

            node = m_graph.GetByte (node);
            VisitIndex (node, place);
            return m_graph.Get (node).element;

        case Kind::Bits:
            node = VisitPlace ((place.a->kind == Kind::Part) ? *place.a->a : *place.a);
            return m_graph.GetBits (node, (place.a->kind == Kind::Part) ? place.a->low : 0, place.high, place.low);

        default:
            return m_graph.Add();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitFile
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitFile (const PascalExpression & place)
{
    if (place.kind != Kind::Chars)
    {
        m_graph.GetTarget (m_graph.Need (VisitPlace (place), PascalTypeGraph::Kind::File));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitClass
//
//  A value the code uses as of a class.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitClass (const PascalExpression & value, Class type)
{
    static constexpr std::pair<Class, int>  s_kUses[] = { { Class::Integer, Node::kInteger }, { Class::Boolean, Node::kBoolean }, { Class::Char, Node::kChar }, { Class::Pointer, Node::kPointer }, { Class::Color, Node::kColor } };
    auto                                    found     = std::ranges::find (s_kUses, type, &std::pair<Class, int>::first);
    int                                     word      = 0;



    if (found != std::end (s_kUses))
    {
        word = GetValueWord (value);

        if (word >= 0)
        {
            m_graph.Get (word).uses |= found->second;
        }

        return;
    }

    if (value.kind != Kind::Load && !value.IsPlace())
    {
        return;
    }

    const PascalExpression  & place = (value.kind == Kind::Load) ? *value.a : value;

    switch (type)
    {
        case Class::Real:
            m_graph.Need (VisitPlace (place), PascalTypeGraph::Kind::Real, s_kRealWords);
            break;

        case Class::String:
            m_graph.Need (VisitPlace (place), PascalTypeGraph::Kind::String);
            break;

        case Class::PackedChars:
            m_graph.Need (VisitPlace (place), PascalTypeGraph::Kind::Bytes);
            break;

        case Class::LongInteger:
            m_graph.Need (VisitPlace (place), PascalTypeGraph::Kind::LongInteger, value.words);
            break;

        case Class::Set:
            m_graph.Need (VisitPlace (place), PascalTypeGraph::Kind::Set, value.words);
            break;

        case Class::File:
            VisitFile (place);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitArgument
//
//  An address is of the variable a VAR parameter gets, or of a structured value the
//  procedure copies.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitArgument (int procedure, int offset, const PascalExpression & argument)
{
    const PascalTreeProcedure  & callee    = m_tree.procedures[(size_t) procedure];
    PascalCell                   cell      = { callee.frame, offset };
    auto                         copy      = std::ranges::find (callee.copies, offset, &PascalCopy::parameter);
    bool                         isCopied  = copy != callee.copies.end();
    bool                         isAddress = argument.kind == Kind::Address;
    const PascalExpression     * place     = isAddress ? argument.a : (argument.kind == Kind::Load && argument.words != 1) ? argument.a : nullptr;
    int                          node      = 0;



    m_parameters[cell] = (std::max) (1, argument.words);

    //  INPUT, OUTPUT, and KEYBOARD.
    if (argument.kind == Kind::Load && argument.words == 1 && argument.a->kind == Kind::Variable && argument.a->cell.scope == PascalCell::kSystem && argument.a->cell.offset <= PascalCell::kLastFile)
    {
        m_references.insert (cell);
        node                      = m_graph.Need (m_graph.GetTarget (m_graph.NeedWord (GetCell (cell), Node::kPointer)), PascalTypeGraph::Kind::File);
        m_graph.Get (node).length = PascalFileOpening::kInteractive;
        return;
    }

    if (isCopied)
    {
        node = GetCell ({ callee.frame, copy->offset });

        if (isAddress)
        {
            m_graph.Unify (node, VisitPlace (*argument.a));
        }
        else if (argument.kind == Kind::Load && argument.words == 1)
        {
            int  pointer = GetValueWord (argument);

            m_graph.Get (pointer).uses |= Node::kPointer;
            m_graph.Unify (node, m_graph.GetTarget (pointer));
        }

        return;
    }

    if (isAddress)
    {
        m_references.insert (cell);
        node = m_graph.NeedWord (GetCell (cell), Node::kPointer);
        m_graph.Unify (m_graph.GetTarget (node), VisitPlace (*place));
        return;
    }

    if (argument.words > 1)
    {
        node = GetCell (cell);

        switch (argument.value)
        {
            case Class::Real:         m_graph.Need (node, PascalTypeGraph::Kind::Real, s_kRealWords);           break;
            case Class::Set:          m_graph.Need (node, PascalTypeGraph::Kind::Set, argument.words);          break;
            case Class::LongInteger:  m_graph.Need (node, PascalTypeGraph::Kind::LongInteger, argument.words);  break;
            default:                                                                                            break;
        }

        if (argument.kind == Kind::Load)
        {
            m_graph.SetWords (node, argument.words);
            m_graph.Unify (node, VisitPlace (*argument.a));
        }

        m_graph.SetWords (node, argument.words);
        return;
    }

    node = m_graph.NeedWord (GetCell (cell));

    if (argument.kind == Kind::Check)
    {
        SetRange (node, argument.low, argument.high);
    }
    else if (!argument.IsNumber())
    {
        m_graph.Get (node).isUnchecked = true;
    }

    if (argument.kind == Kind::Load && argument.a->kind == Kind::Variable)
    {
        m_passed.push_back ({ argument.a->cell, cell });
    }

    Flow (argument, node);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitCall
//
//  The last argument is in the lowest words of the callee's frame, after a
//  function's result.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitCall (const PascalExpression & call)
{
    int                           procedure = m_tree.Find (call.segment, call.procedure);
    const PascalLibraryRoutine  * routine   = (procedure < 0) ? PascalLibraryRoutine::Find (call.segment, call.procedure) : nullptr;
    int                           offset    = (call.words > 0) ? PascalTreeProcedure::kResultWords + 1 : 1;



    for (const PascalExpression * argument : call.arguments)
    {
        Visit (*argument);
    }

    if (routine != nullptr)
    {
        for (size_t i = 0; i < call.arguments.size() && i < routine->parameters.size(); i++)
        {
            VisitClass ((call.arguments[i]->kind == Kind::Address) ? *call.arguments[i]->a : *call.arguments[i], routine->parameters[i]);
        }
    }

    if (procedure < 0)
    {
        return;
    }

    for (size_t i = call.arguments.size(); i > 0; i--)
    {
        VisitArgument (procedure, offset, *call.arguments[i - 1]);
        offset += (std::max) (1, call.arguments[i - 1]->words);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitRoutine
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitRoutine (const PascalExpression & call)
{
    std::string_view  identifier = call.routine->identifier;
    int               node       = 0;



    for (size_t i = 0; i < call.arguments.size(); i++)
    {
        const PascalExpression  & argument = *call.arguments[i];
        size_t                    which    = (std::min) (i, call.routine->parameters.size() - 1);
        Class                     type     = (identifier == "CONCAT") ? Class::String : call.routine->parameters[which];

        if (argument.IsPlace())
        {
            VisitPlace (argument);
        }
        else
        {
            Visit (argument);
        }

        if (argument.IsPlace() && (type == Class::Integer || type == Class::Pointer))
        {
            node = m_graph.NeedWord (VisitPlace (argument), (type == Class::Integer) ? Node::kInteger : Node::kPointer);

            if (identifier == "NEW")
            {
                m_graph.SetWords (m_graph.GetTarget (node), call.low);
            }
        }
        else if (type == Class::LongInteger || type != Class::Word)
        {
            VisitClass (argument, type);
        }

        if (type == Class::String && argument.IsPlace() && call.low > 0)
        {
            m_graph.Get (m_graph.Need (VisitPlace (argument), PascalTypeGraph::Kind::String)).length = call.low;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::Visit
//
//  The type a value's code is for.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::Visit (const PascalExpression & value)
{
    int  node = 0;



    if (value.IsPlace())
    {
        VisitPlace (value);
        return;
    }

    if (value.kind == Kind::Call)
    {
        VisitCall (value);
        return;
    }

    if (value.kind == Kind::Routine)
    {
        VisitRoutine (value);
        return;
    }

    for (const PascalExpression * part : { value.a, value.b })
    {
        if (part != nullptr)
        {
            Visit (*part);
        }
    }

    switch (value.kind)
    {
        case Kind::Load:
            if (value.value != Class::Word)
            {
                VisitClass (value, value.value);
            }

            if (value.value == Class::Structure || value.value == Class::PackedChars)
            {
                m_graph.SetWords (VisitPlace (*value.a), (value.value == Class::Structure) ? value.words : 0);
            }

            break;

        case Kind::Float:
        case Kind::Lengthen:
            VisitClass (*value.a, Class::Integer);
            break;

        case Kind::Unary:
            VisitClass (*value.a, value.value);
            break;

        case Kind::Binary:
            if (value.op == PascalOperator::In)
            {
                VisitElement (*value.a, *value.b);
            }
            else if (value.value == Class::Integer && (value.op == PascalOperator::Add || value.op == PascalOperator::Subtract))
            {
                node = GetValueWord (*value.a);

                if (node >= 0)
                {
                    m_graph.Get (node).uses |= Node::kSoft;
                }

                VisitClass (*value.b, Class::Integer);
            }
            else if (value.value == Class::Integer || value.value == Class::Boolean)
            {
                VisitClass (*value.a, value.value);
                VisitClass (*value.b, value.value);
            }

            break;

        case Kind::Compare:
            VisitCompare (value);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitElement
//
//  A value, and the set it can be in. A set's constant is of numbers.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitElement (const PascalExpression & value, const PascalExpression & set)
{
    int  node = 0;



    if (set.kind == Kind::Load)
    {
        node = m_graph.Need (VisitPlace (*set.a), PascalTypeGraph::Kind::Set, set.words);

        if (m_graph.Get (node).element < 0)
        {
            int  element = m_graph.Add (PascalTypeGraph::Kind::Word);

            m_graph.Get (node).element = element;
        }

        Flow (value, m_graph.Get (node).element);
        return;
    }

    if (set.kind == Kind::SetOne || set.kind == Kind::SetRange)
    {
        Flow (value, *set.a);
        return;
    }

    for (const PascalExpression * part : { set.a, set.b })
    {
        if (part != nullptr)
        {
            VisitElement (value, *part);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitCompare
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitCompare (const PascalExpression & value)
{
    switch (value.value)
    {
        case Class::Word:
            Flow (*value.a, *value.b);
            break;

        case Class::Boolean:
            VisitClass (*value.a, Class::Boolean);
            VisitClass (*value.b, Class::Boolean);
            break;

        case Class::Structure:
        case Class::PackedChars:
            for (const PascalExpression * part : { value.a, value.b })
            {
                if (value.value == Class::PackedChars && part->kind == Kind::Load)
                {
                    int  node = m_graph.Need (VisitPlace (*part->a), PascalTypeGraph::Kind::Bytes);

                    m_graph.Get (node).length = (std::max) (m_graph.Get (node).length, value.low);
                }
            }

            if (value.a->kind == Kind::Load && value.b->kind == Kind::Load)
            {
                m_graph.Unify (VisitPlace (*value.a->a), VisitPlace (*value.b->a));
            }

            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitSet
//
//  The elements of a set that is assigned.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitSet (int node, const PascalExpression & value)
{
    int  element = m_graph.Get (node).element;



    if (element < 0)
    {
        element                    = m_graph.Add (PascalTypeGraph::Kind::Word);
        m_graph.Get (node).element = element;
    }

    switch (value.kind)
    {
        case Kind::SetOne:
        case Kind::SetRange:
            Flow (*value.a, element);
            break;

        case Kind::Load:
        {
            int  other = m_graph.Need (VisitPlace (*value.a), PascalTypeGraph::Kind::Set, value.words);

            if (m_graph.Get (other).element < 0)
            {
                m_graph.Get (other).element = element;
            }
            else
            {
                m_flows.push_back ({ element, m_graph.Get (other).element });
            }

            break;
        }

        default:
            for (const PascalExpression * part : { value.a, value.b })
            {
                if (part != nullptr)
                {
                    VisitSet (node, *part);
                }
            }

            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitAssign
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitAssign (const Statement & statement)
{
    const PascalExpression  & value = *statement.value;
    int                       node  = VisitPlace (*statement.target);



    Visit (value);

    //  A string.
    if (statement.words == 0)
    {
        node                      = m_graph.Need (node, PascalTypeGraph::Kind::String);
        m_graph.Get (node).length = statement.low;
        return;
    }

    if (value.kind == Kind::Chars)
    {
        node                      = m_graph.Need (node, PascalTypeGraph::Kind::Bytes);
        m_graph.Get (node).length = (std::max) (m_graph.Get (node).length, (int) value.text.size());
        m_graph.Get (node).words  = (std::max) (m_graph.Get (node).words, statement.words);
        return;
    }

    switch (value.GetClass())
    {
        case Class::Real:
            m_graph.Need (node, PascalTypeGraph::Kind::Real, s_kRealWords);
            return;

        case Class::LongInteger:
            m_graph.Need (node, PascalTypeGraph::Kind::LongInteger, statement.words);
            return;

        case Class::Set:
            VisitSet (m_graph.Need (node, PascalTypeGraph::Kind::Set, statement.words), value);
            return;

        case Class::Structure:
            m_moves.push_back ({ node, VisitPlace (*value.a), statement.words });
            return;

        default:
            break;
    }

    if (statement.words > 1)
    {
        m_moves.push_back ({ node, (value.kind == Kind::Load) ? VisitPlace (*value.a) : -1, statement.words });
        return;
    }

    node = m_graph.NeedWord (node);

    if (value.kind == Kind::Check)
    {
        SetRange (node, value.low, value.high);
    }
    else if (!value.IsNumber())
    {
        m_graph.Get (node).isUnchecked = true;
    }

    if (value.kind == Kind::Address)
    {
        m_graph.Get (node).uses |= Node::kPointer;
        m_graph.Unify (m_graph.GetTarget (node), VisitPlace (*value.a));
        return;
    }

    Flow (value, node);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitItems
//
//  The values of a WRITE, or the variables of a READ.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitItems (const Statement & statement)
{
    VisitFile (*statement.target);

    for (const PascalWriteItem & item : statement.items)
    {
        for (const PascalExpression * part : { item.value, item.width, item.digits })
        {
            if (part != nullptr)
            {
                Visit (*part);
            }
        }

        if (item.value->IsPlace() && item.type != Class::PackedChars)
        {
            PascalExpression  load;

            load.kind  = Kind::Load;
            load.a     = item.value;
            load.words = (item.type == Class::LongInteger) ? statement.words : 1;

            VisitClass (load, item.type);

            if (item.type == Class::String)
            {
                m_graph.Get (m_graph.Need (VisitPlace (*item.value), PascalTypeGraph::Kind::String)).length = statement.words;
            }
        }
        else
        {
            VisitClass (*item.value, item.type);
        }

        if (item.type == Class::PackedChars && item.value->kind != Kind::Chars)
        {
            int  node = m_graph.Need (VisitPlace (*item.value), PascalTypeGraph::Kind::Bytes);

            m_graph.Get (node).length = (std::max) (m_graph.Get (node).length, item.count);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitWith
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitWith (const Statement & statement)
{
    const PascalExpression  & value   = *statement.value;
    int                       pointer = GetValueWord (value);
    int                       record  = 0;



    for (int node : { m_graph.GetTarget (m_graph.NeedWord (GetCell (statement.temporary))), (value.kind == Kind::Address) ? VisitPlace (*value.a) : -1, (pointer >= 0) ? m_graph.GetTarget (pointer) : -1 })
    {
        if (node >= 0)
        {
            record                       = m_graph.Need (node, PascalTypeGraph::Kind::Record);
            m_graph.Get (record).isWhole = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitStatement
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitStatement (const Statement & statement)
{
    switch (statement.kind)
    {
        case Statement::Kind::Assign:
            VisitAssign (statement);
            break;

        case Statement::Kind::With:
            VisitWith (statement);
            VisitAssign (statement);
            break;

        case Statement::Kind::Write:
        case Statement::Kind::Read:
            VisitItems (statement);
            break;

        case Statement::Kind::For:
        {
            int  node = m_graph.NeedWord (VisitPlace (*statement.target));

            Visit (*statement.value);
            Visit (*statement.limit);
            Flow (*statement.value, node);
            Flow (*statement.limit, node);
            break;
        }

        case Statement::Kind::If:
        case Statement::Kind::While:
        case Statement::Kind::Repeat:
            Visit (*statement.value);
            VisitClass (*statement.value, Class::Boolean);
            break;

        case Statement::Kind::Case:
        case Statement::Kind::Call:
            Visit (*statement.value);
            break;

        default:
            break;
    }

    VisitBody (statement.body);
    VisitBody (statement.otherwise);

    for (const PascalCaseArm & arm : statement.arms)
    {
        VisitBody (arm.body);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::VisitBody
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::VisitBody (const std::vector<Statement> & body)
{
    for (const Statement & statement : body)
    {
        VisitStatement (statement);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::FindReferences
//
//  A VAR parameter that a procedure passes on is a VAR parameter there too.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::FindReferences()
{
    size_t  before = 0;



    do
    {
        before = m_references.size();

        for (const auto & [from, to] : m_passed)
        {
            if (m_references.contains (from))
            {
                m_references.insert (to);
            }
        }
    }
    while (m_references.size() != before);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::GuessReferences
//
//  A parameter of a procedure with no caller in the file is a VAR parameter when the
//  code uses it only as an address.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::GuessReferences()
{
    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        const PascalTreeProcedure  & owner = m_tree.procedures[i];

        for (int word = owner.IsFunction() ? PascalTreeProcedure::kResultWords + 1 : 1; word <= owner.parameterWords; word++)
        {
            PascalCell               cell     = { owner.frame, word };
            PascalTreeWalker::Usage  all;
            bool                     isCopied = std::ranges::find (owner.copies, word, &PascalCopy::parameter) != owner.copies.end();

            if (m_parameters.contains (cell) || !m_cells.contains (cell) || isCopied)
            {
                continue;
            }

            for (const PascalStatement & statement : owner.statements)
            {
                PascalTreeWalker::Usage  usage = PascalTreeWalker::GetUsage (statement, cell);

                all.isStored = all.isStored || usage.isStored;
                all.isTarget = all.isTarget || usage.isTarget;
                all.isLoaded = all.isLoaded || usage.isLoaded;
            }

            if (all.isTarget && !all.isStored && !all.isLoaded)
            {
                m_references.insert (cell);
                m_graph.NeedWord (GetCell (cell), Node::kPointer);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::FlowMoves
//
//  Whether the words of a copy are a whole record or its first field depends on what
//  else the code uses of the record, so this is after everything else is visited.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::FlowMoves()
{
    for (const Move & move : m_moves)
    {
        m_graph.SetWords (move.target, move.words);

        if (move.source >= 0)
        {
            m_graph.SetWords (move.source, move.words);
            m_graph.Unify    (move.target, move.source);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::FlowPointers
//
//  A pointer's value goes to pointers of its type.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::FlowPointers()
{
    bool  isChanged = true;



    while (isChanged)
    {
        isChanged = false;

        for (const auto & [a, b] : m_flows)
        {
            bool  isFirst  = (m_graph.Get (a).uses & Node::kPointer) != 0;
            bool  isSecond = (m_graph.Get (b).uses & Node::kPointer) != 0;

            if (!isFirst && !isSecond)
            {
                continue;
            }

            for (int node : { a, b })
            {
                constexpr int  kNumbers = Node::kInteger | Node::kBoolean | Node::kChar | Node::kSoft | Node::kNumber | Node::kFlag;
                bool           isNew    = (m_graph.Get (node).uses & (kNumbers | Node::kPointer)) == 0;

                m_graph.Get (node).uses |= isNew ? Node::kPointer : 0;
                isChanged                = isChanged || isNew;
            }

            if ((m_graph.Get (a).uses & m_graph.Get (b).uses & Node::kPointer) != 0)
            {
                int  first  = m_graph.GetTarget (a);
                int  second = m_graph.GetTarget (b);

                m_graph.Unify (first, second);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::FlowUses
//
//  A word that nothing else uses has the use of the words its values come from and
//  go to.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::FlowUses()
{
    constexpr int  kOwn      = Node::kInteger | Node::kBoolean | Node::kChar | Node::kPointer | Node::kColor;
    bool           isChanged = true;



    while (isChanged)
    {
        std::map<int, int>  added;

        isChanged = false;

        for (const auto & [a, b] : m_flows)
        {
            for (auto [from, to] : { std::pair (a, b), std::pair (b, a) })
            {
                int  uses = m_graph.Get (from).uses & kOwn;

                if ((m_graph.Get (to).uses & kOwn) == 0 && uses != 0)
                {
                    added[m_graph.Find (to)] |= uses;
                }
            }
        }

        for (const auto & [node, uses] : added)
        {
            m_graph.Get (node).uses |= uses;
            isChanged                = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::HasMore
//
//  Whether a record has to have more words than the code uses.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalTypeInference::HasMore (int node) const
{
    const Node  & type = m_graph.Get (node);
    auto          last = type.bitFields.rbegin();



    return type.kind == PascalTypeGraph::Kind::Record && last != type.bitFields.rend() && std::get<0> (last->first) + 1 == m_graph.GetWords (node) && PascalTypeGraph::IsWidened (last->first, m_graph.Get (last->second));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::JoinCells
//
//  A variable the code uses at a word inside another one is a part of it, as a
//  record's field is.
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::JoinCells()
{
    bool  isChanged = true;



    while (isChanged)
    {
        isChanged = false;

        for (auto cell = m_cells.begin(); cell != m_cells.end() && !isChanged; ++cell)
        {
            auto  next = std::next (cell);
            int   end  = cell->first.offset + m_graph.GetWords (cell->second);

            end += HasMore (cell->second) ? 1 : 0;

            if (next == m_cells.end() || next->first.scope != cell->first.scope || next->first.offset >= end || cell->first.offset < 0 || next->first.offset >= PascalTree::kFirstWith)
            {
                continue;
            }

            m_graph.Unify (m_graph.GetField (cell->second, next->first.offset - cell->first.offset), next->second);
            m_joined[next->first] = cell->first;
            m_cells.erase (next);
            isChanged = true;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::GetParameters
//
//  The parameters in the order of their words, from the calls to the procedure and
//  from its code. A word that neither uses is an integer.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<PascalInferredParameter> PascalTypeInference::GetParameters (int procedure) const
{
    const PascalTreeProcedure             & owner  = m_tree.procedures[(size_t) procedure];
    int                                     offset = owner.IsFunction() ? PascalTreeProcedure::kResultWords + 1 : 1;
    std::vector<PascalInferredParameter>    parameters;



    while (offset <= owner.parameterWords)
    {
        PascalCell               cell  = { owner.frame, offset };
        auto                     known = m_parameters.find (cell);
        auto                     used  = m_cells.find (cell);
        PascalInferredParameter  parameter;

        parameter.offset        = offset;
        parameter.words         = (known != m_parameters.end()) ? known->second : (used != m_cells.end()) ? (std::max) (1, m_graph.GetWords (used->second)) : 1;
        parameter.isByReference = m_references.contains (cell);
        offset                 += parameter.words;
        parameters.push_back (parameter);
    }

    return parameters;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeInference::Run
//
////////////////////////////////////////////////////////////////////////////////

void PascalTypeInference::Run()
{
    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        FindFirstTemporary ((int) i);
    }

    for (size_t i = 0; i < m_tree.procedures.size(); i++)
    {
        FindWiths  ((int) i, m_tree.procedures[i].statements);
        CheckFirstTemporary ((int) i);
        NoteFiles  ((int) i);
        NoteCopies ((int) i);
    }

    for (const PascalTreeProcedure & procedure : m_tree.procedures)
    {
        VisitBody (procedure.statements);
    }

    GuessReferences();
    FindReferences();
    FlowPointers();
    JoinCells();
    FlowMoves();
    FlowPointers();
    JoinCells();
    FlowPointers();
    JoinCells();
    FlowUses();
}
