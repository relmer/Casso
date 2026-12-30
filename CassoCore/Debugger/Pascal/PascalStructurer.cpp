#include "Pch.h"

#include "Debugger/Pascal/PascalStructurer.h"
#include "Debugger/Pascal/PascalType.h"

#include "Debugger/Pascal/PascalRoutine.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::Fail
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::Fail (int offset)
{
    m_failedOffset = m_isGood ? offset : m_failedOffset;
    m_isGood       = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsRoutine
//
//  Whether a statement is a call to a predeclared procedure.
//
////////////////////////////////////////////////////////////////////////////////

static bool IsRoutine (const PascalStatement & statement, std::string_view identifier)
{
    return statement.kind == PascalStatement::Kind::Call && statement.value->kind == PascalExpression::Kind::Routine && identifier == statement.value->routine->identifier;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::IsSame
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::IsSame (const PascalExpression & a, const PascalExpression & b)
{
    if (a.kind != b.kind || a.cell != b.cell || a.low != b.low || a.number != b.number || a.op != b.op || (a.a == nullptr) != (b.a == nullptr) || (a.b == nullptr) != (b.b == nullptr))
    {
        return false;
    }

    return (a.a == nullptr || IsSame (*a.a, *b.a)) && (a.b == nullptr || IsSame (*a.b, *b.b));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::IsLoadOf
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::IsLoadOf (const PascalExpression * expression, const PascalExpression & place)
{
    return expression->kind == PascalExpression::Kind::Load && expression->words == 1 && IsSame (*expression->a, place);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::IsStep
//
//  The last statement of a FOR: the variable plus or minus 1.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::IsStep (const PascalStatement & statement, const PascalExpression & place, PascalOperator op)
{
    const PascalExpression  * value = statement.value;



    if (statement.kind != Kind::Assign || !IsSame (*statement.target, place))
    {
        return false;
    }

    value = (value->kind == PascalExpression::Kind::Check) ? value->a : value;

    return value->kind == PascalExpression::Kind::Binary && value->op == op && IsLoadOf (value->a, place) && value->b->IsNumber (1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::TrimSegments
//
//  A program that uses units or segments jumps first to code at its end, which
//  loads them and jumps back, and before it returns it releases them. The jump is
//  the first statement, or in 1.0 the first after the ones that open its files.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::TrimSegments()
{
    size_t  head  = 0;
    size_t  tail  = 0;
    size_t  last  = 0;
    int     start = 0;



    while (head < m_flat.size() && IsRoutine (m_flat[head], "FINIT"))
    {
        head++;
    }

    if (head + 1 >= m_flat.size() || m_flat[head].kind != Kind::Jump)
    {
        return;
    }

    start = m_flat[head].end;
    last  = m_flat.size() - 1;

    while (tail < m_flat.size() && m_flat[tail].first != m_flat[head].jump)
    {
        tail++;
    }

    if (tail <= head || tail >= last || m_flat[last].kind != Kind::Jump || m_flat[last].jump != start)
    {
        return;
    }

    for (size_t i = tail; i < last; i++)
    {
        if (IsRoutine (m_flat[i], "LOADSEGMENT") && m_flat[i].value->arguments[0]->IsNumber())
        {
            m_procedure.loadedSegments.push_back (m_flat[i].value->arguments[0]->number);
        }
        else if (m_flat[i].kind == Kind::Call && m_flat[i].value->kind == PascalExpression::Kind::Call)
        {
            m_procedure.startedUnits.push_back (m_flat[i].value->segment);
        }
        else
        {
            return;
        }
    }

    m_flat.erase (m_flat.begin() + (ptrdiff_t) tail, m_flat.end());

    if (m_flat.size() > 1 && m_flat.back().kind == Kind::Jump && m_flat.back().jump == m_end)
    {
        m_end = m_flat.back().first;
        m_flat.pop_back();
    }

    while (m_flat.size() > 1 && IsRoutine (m_flat.back(), "RELEASESEGMENT"))
    {
        m_end = m_flat.back().first;
        m_flat.pop_back();
    }

    m_flat.erase (m_flat.begin() + (ptrdiff_t) head);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::TrimUnits
//
//  A program starts with a call of the body of each unit it uses.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::TrimUnits()
{
    size_t  count = 0;



    while (count < m_flat.size() && m_flat[count].kind == Kind::Call && m_flat[count].value->kind == PascalExpression::Kind::Call && m_flat[count].value->procedure == 1 && m_flat[count].value->arguments.empty())
    {
        int   segment = m_flat[count].value->segment;
        int   body    = m_tree.Find (segment, 1);
        bool  isUnit  = body < 0 || m_tree.procedures[(size_t) body].unit == body;

        if (!isUnit)
        {
            break;
        }

        m_procedure.startedUnits.push_back (segment);
        count++;
    }

    m_flat.erase (m_flat.begin(), m_flat.begin() + (ptrdiff_t) count);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::TrimFiles
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::TrimFiles()
{
    size_t  count = 0;



    while (count < m_flat.size() && IsRoutine (m_flat[count], "FINIT"))
    {
        const PascalExpression  & call  = *m_flat[count].value;
        const PascalExpression  & size  = *call.arguments[2];
        int                       words = size.IsNumber() ? size.number : (size.kind == PascalExpression::Kind::Unary) ? -size.a->number : 0;

        if (call.arguments[0]->kind != PascalExpression::Kind::Variable)
        {
            break;
        }

        //  The third version of Apple's compiler for the Apple /// marks its files
        //  as version 1.3 for the Apple II does, so the two differ only in the size.
        if (call.arguments[1]->kind == PascalExpression::Kind::Variable && call.arguments[1]->cell.offset - call.arguments[0]->cell.offset == PascalTypes::kApple3FileBufferStart)
        {
            m_tree.isApple3 = true;
        }

        m_procedure.files.push_back ({ call.arguments[0]->cell.offset, words });
        count++;
    }

    m_flat.erase (m_flat.begin(), m_flat.begin() + (ptrdiff_t) count);

    for (size_t i = 0; i < count && !m_flat.empty(); i++)
    {
        const PascalStatement  & last = m_flat.back();

        if (!IsRoutine (last, "CLOSE") || last.isChecked || !last.value->text.empty() || last.value->arguments[0]->kind != PascalExpression::Kind::Variable)
        {
            break;
        }

        m_end = last.first;
        m_flat.pop_back();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::TrimCopies
//
//  The copies are in the words after the parameters, in the order of the
//  parameters' words.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::TrimCopies()
{
    size_t  count     = 0;
    int     next      = m_procedure.parameterWords + 1;
    size_t  used      = 0;
    int     parameter = 0;



    for (count = 0; count < m_flat.size(); count++)
    {
        const PascalStatement  & statement = m_flat[count];
        const PascalExpression * source    = statement.value;
        bool                     isString  = statement.words == 0;

        if (statement.kind != Kind::Assign || statement.target->kind != PascalExpression::Kind::Variable || statement.target->cell.scope != m_index || source->kind != PascalExpression::Kind::Load || source->a->kind != PascalExpression::Kind::Target)
        {
            break;
        }

        source = source->a->a;

        if ((!isString && statement.value->value != PascalValueClass::Structure) || source->kind != PascalExpression::Kind::Load || source->a->kind != PascalExpression::Kind::Variable || source->a->cell.scope != m_index || source->a->cell.offset > m_procedure.parameterWords)
        {
            break;
        }

        m_procedure.copies.push_back ({ source->a->cell.offset, statement.target->cell.offset, isString ? statement.low / 2 + 1 : statement.words, isString ? statement.low : 0 });
    }

    //  The ones the compiler made fill the words from the first after the
    //  parameters. Any after them are from the source.
    std::ranges::sort (m_procedure.copies, {}, &PascalCopy::offset);

    while (used < m_procedure.copies.size() && m_procedure.copies[used].offset == next && m_procedure.copies[used].parameter > parameter)
    {
        next      += m_procedure.copies[used].words;
        parameter  = m_procedure.copies[used].parameter;
        used++;
    }

    m_procedure.copies.resize (used);

    for (count = 0; count < used; count++)
    {
        int  offset = m_flat[count].target->cell.offset;

        if (offset >= next)
        {
            Fail (m_flat[count].first);
        }
    }

    m_flat.erase (m_flat.begin(), m_flat.begin() + (ptrdiff_t) used);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::MapOffsets
//
//  A statement can start with a NOP, so its first instruction is its start too.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::MapOffsets()
{
    for (size_t i = 0; i < m_flat.size(); i++)
    {
        m_indexes.try_emplace (m_flat[i].first, i);
        m_indexes.try_emplace (m_flat[i].code, i);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::FindIndex
//
//  The statement at an offset, when it is from `from` up to `to`, or `to` for the
//  offset the code after them is at.
//
////////////////////////////////////////////////////////////////////////////////

int PascalStructurer::FindIndex (int offset, size_t from, size_t to, int end) const
{
    auto  found = m_indexes.find (offset);



    if (offset == end || (to < m_flat.size() && offset == m_flat[to].code))
    {
        return (int) to;
    }

    return (found != m_indexes.end() && found->second >= from && found->second < to) ? (int) found->second : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::IsWhole
//
//  Whether the statements from `from` up to `to` can be the ELSE of an IF: no
//  condition or CASE in them jumps past their end. When one does, the jump to
//  their end is a GOTO into another statement.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::IsWhole (size_t from, size_t to, int end) const
{
    for (size_t i = from; i < to; i++)
    {
        bool  isPart = m_flat[i].kind == Kind::Branch || m_flat[i].kind == Kind::Select;

        if (isPart && FindIndex (m_flat[i].jump, 0, to, end) < 0)
        {
            return false;
        }
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::TryParseFor
//
//      variable := first; limit := last; variable <= limit; a jump out; the
//      body; variable := variable + 1; a jump to the comparison
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::TryParseFor (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody)
{
    size_t                    at      = ioAt;
    int                       after   = -1;
    const PascalStatement   * branch  = nullptr;
    const PascalExpression  * compare = nullptr;
    bool                      isDown  = false;
    PascalStatement           loop;



    if (at + 4 >= to || m_flat[at].kind != Kind::Assign || m_flat[at + 1].kind != Kind::Assign || m_flat[at + 2].kind != Kind::Branch)
    {
        return false;
    }

    branch  = &m_flat[at + 2];
    compare = branch->value;
    after   = FindIndex (branch->jump, at + 3, to, end);

    if (after < (int) at + 5 || compare->kind != PascalExpression::Kind::Compare || (compare->op != PascalOperator::LessEqual && compare->op != PascalOperator::GreaterEqual))
    {
        return false;
    }

    isDown = compare->op == PascalOperator::GreaterEqual;

    if (!IsLoadOf (compare->a, *m_flat[at].target) || !IsLoadOf (compare->b, *m_flat[at + 1].target) || m_flat[at + 1].target->kind != PascalExpression::Kind::Variable ||
        m_flat[(size_t) after - 1].kind != Kind::Jump || m_flat[(size_t) after - 1].jump != branch->first ||
        !IsStep (m_flat[(size_t) after - 2], *m_flat[at].target, isDown ? PascalOperator::Subtract : PascalOperator::Add))
    {
        return false;
    }

    loop.kind      = Kind::For;
    loop.isDown    = isDown;
    loop.first     = m_flat[at].first;
    loop.code      = m_flat[at].code;
    loop.end       = branch->end;
    loop.target    = m_flat[at].target;
    loop.value     = m_flat[at].value;
    loop.limit     = m_flat[at + 1].value;
    loop.temporary = m_flat[at + 1].target->cell;
    loop.tail      = m_flat[(size_t) after - 2].first;
    loop.tailEnd   = m_flat[(size_t) after - 1].end;

    if (loop.temporary.scope == m_index && (m_procedure.firstTemporary == 0 || loop.temporary.offset < m_procedure.firstTemporary))
    {
        m_procedure.firstTemporary = loop.temporary.offset;
    }

    Parse (at + 3, (size_t) after - 2, loop.tail, loop.body);
    outBody.push_back (std::move (loop));
    ioAt = (size_t) after;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::TryParseLoop
//
//  The last jump back to a statement ends the outermost loop there. A REPEAT ends
//  with a jump that depends on its condition, and a WHILE starts with one and ends
//  with a jump back to it.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::TryParseLoop (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody)
{
    size_t           at   = ioAt;
    size_t           last = to;
    PascalStatement  loop;



    for (size_t i = to; i > at && last == to; i--)
    {
        bool  isBack = (m_flat[i - 1].kind == Kind::Jump || m_flat[i - 1].kind == Kind::Branch) && FindIndex (m_flat[i - 1].jump, at, at + 1, -1) == (int) at;
        bool  isLoop = m_flat[i - 1].kind == Kind::Branch || (m_flat[at].kind == Kind::Branch && FindIndex (m_flat[at].jump, at, to, end) == (int) i);

        last = (isBack && isLoop) ? i - 1 : last;
    }

    if (last == to)
    {
        return false;
    }

    loop.first   = m_flat[at].first;
    loop.code    = m_flat[at].code;
    loop.tail    = m_flat[last].first;
    loop.tailEnd = m_flat[last].end;

    if (m_flat[last].kind == Kind::Branch)
    {
        loop.kind  = Kind::Repeat;
        loop.end   = loop.first;
        loop.value = m_flat[last].value;
        Parse (at, last, loop.tail, loop.body);
    }
    else
    {
        loop.kind  = Kind::While;
        loop.end   = m_flat[at].end;
        loop.value = m_flat[at].value;
        Parse (at + 1, last, loop.tail, loop.body);
    }

    outBody.push_back (std::move (loop));
    ioAt = last + 1;

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::ParseIf
//
//  A jump out of the statements the IF is in isn't one the compiler writes for an
//  IF, but its meaning is clear.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::ParseIf (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody)
{
    size_t           at     = ioAt;
    int              after  = FindIndex (m_flat[at].jump, at + 1, to, end);
    int              ending = -1;
    PascalStatement  statement;



    statement.kind  = Kind::If;
    statement.first = m_flat[at].first;
    statement.code  = m_flat[at].code;
    statement.end   = m_flat[at].end;
    statement.value = m_flat[at].value;

    if (after < 0)
    {
        PascalStatement      jump;
        PascalExpression  *  negated = &m_tree.Add (PascalExpression::Kind::Unary);

        negated->op     = PascalOperator::Not;
        negated->value  = PascalValueClass::Boolean;
        negated->a      = statement.value;
        statement.value = negated;
        jump.kind       = Kind::Goto;
        jump.first      = statement.end;
        jump.code       = statement.end;
        jump.end        = statement.end;
        jump.jump       = m_flat[at].jump;

        statement.body.push_back (jump);
        outBody.push_back (std::move (statement));
        ioAt = at + 1;
        return;
    }

    if (after > (int) at + 1 && m_flat[(size_t) after - 1].kind == Kind::Jump)
    {
        ending = FindIndex (m_flat[(size_t) after - 1].jump, (size_t) after, to, end);
        ending = (ending >= 0 && IsWhole ((size_t) after, (size_t) ending, m_flat[(size_t) after - 1].jump)) ? ending : -1;
    }

    if (ending >= 0)
    {
        const PascalStatement  & over = m_flat[(size_t) after - 1];

        Parse (at + 1, (size_t) after - 1, over.first, statement.body);
        Parse ((size_t) after, (size_t) ending, over.jump, statement.otherwise);

        statement.isLine  = true;
        statement.tail    = over.first;
        statement.tailEnd = over.end;
        ioAt              = (size_t) ending;
    }
    else
    {
        Parse (at + 1, (size_t) after, m_flat[at].jump, statement.body);
        ioAt = (size_t) after;
    }

    outBody.push_back (std::move (statement));
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::ParseCase
//
//  The arms are between the jump to the table and the table, each with a jump past
//  the table at its end. Apple Pascal 1.2 and later have an OTHERWISE, whose
//  statements are after the table.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::ParseCase (size_t & ioAt, size_t to, int end, std::vector<PascalStatement> & outBody)
{
    size_t                            at    = ioAt;
    int                               table = FindIndex (m_flat[at].jump, at + 1, to, end);
    int                               after = 0;
    int                               last  = 0;
    std::map<size_t, PascalCaseArm>   arms;
    PascalStatement                   statement;



    if (table < 0 || (size_t) table >= to || m_flat[(size_t) table].kind != Kind::Table)
    {
        Fail (m_flat[at].first);
        ioAt = to;
        return;
    }

    after             = (m_flat[(size_t) table - 1].kind == Kind::Jump) ? m_flat[(size_t) table - 1].jump : -1;
    last              = FindIndex (after, (size_t) table + 1, to, end);
    statement.kind    = Kind::Case;
    statement.first   = m_flat[at].first;
    statement.code    = m_flat[at].code;
    statement.end     = m_flat[at].end;
    statement.value   = m_flat[at].value;
    statement.tail    = m_flat[(size_t) table].first;
    statement.tailEnd = m_flat[(size_t) table].end;

    for (size_t i = 0; i < m_flat[(size_t) table].targets.size(); i++)
    {
        int  target = m_flat[(size_t) table].targets[i];
        int  arm    = (target >= 0) ? FindIndex (target, at + 1, (size_t) table, -1) : -1;

        if (target >= 0 && arm < 0)
        {
            Fail (statement.tail);
            ioAt = to;
            return;
        }

        if (arm >= 0)
        {
            arms[(size_t) arm].labels.push_back (m_flat[(size_t) table].low + (int) i);
        }
    }

    for (auto arm = arms.begin(); arm != arms.end(); ++arm)
    {
        auto    next = std::next (arm);
        size_t  over = ((next != arms.end()) ? next->first : (size_t) table) - 1;

        if (over < arm->first || m_flat[over].kind != Kind::Jump || m_flat[over].jump != after)
        {
            Fail (m_flat[arm->first].first);
            ioAt = to;
            return;
        }

        Parse (arm->first, over, m_flat[over].first, arm->second.body);
        statement.arms.push_back (std::move (arm->second));
    }

    if (last < 0 || m_flat[(size_t) table].jump != statement.tailEnd || arms.empty() || arms.begin()->first != at + 1)
    {
        Fail (statement.tail);
        ioAt = to;
        return;
    }

    if (after != statement.tailEnd)
    {
        statement.isLine = true;
        Parse ((size_t) table + 1, (size_t) last, after, statement.otherwise);
    }

    outBody.push_back (std::move (statement));
    ioAt = (size_t) last;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::Parse
//
//  The statements from `from` up to `to`, with an empty one after them for a label
//  there. `end` is the offset of the code after them.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::Parse (size_t from, size_t to, int end, std::vector<PascalStatement> & outBody)
{
    size_t           at = from;
    PascalStatement  last;



    while (at < to && m_isGood)
    {
        if (TryParseFor (at, to, end, outBody) || TryParseLoop (at, to, end, outBody))
        {
            continue;
        }

        switch (m_flat[at].kind)
        {
            case Kind::Branch:
                ParseIf (at, to, end, outBody);
                break;

            case Kind::Select:
                ParseCase (at, to, end, outBody);
                break;

            case Kind::Table:
            case Kind::Return:
                Fail (m_flat[at].first);
                break;

            default:
                outBody.push_back (m_flat[at]);
                outBody.back().kind = (m_flat[at].kind == Kind::Jump) ? Kind::Goto : m_flat[at].kind;
                at++;
                break;
        }
    }

    last.kind  = Kind::Empty;
    last.first = end;
    last.code  = end;
    last.end   = end;

    outBody.push_back (last);
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::FindGotos
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::FindGotos (const std::vector<PascalStatement> & body, std::set<int> & outTargets)
{
    for (const PascalStatement & statement : body)
    {
        if (statement.kind == Kind::Goto)
        {
            outTargets.insert (statement.jump);
        }

        FindGotos (statement.body, outTargets);
        FindGotos (statement.otherwise, outTargets);

        for (const PascalCaseArm & arm : statement.arms)
        {
            FindGotos (arm.body, outTargets);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::PlaceLabels
//
//  A label goes on the outermost statement at its offset, or in a second pass at
//  the end of the statements with nothing after them there.
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::PlaceLabels (std::vector<PascalStatement> & ioBody, std::set<int> & ioTargets, bool isForEnds)
{
    for (PascalStatement & statement : ioBody)
    {
        for (int offset : { statement.first, statement.code })
        {
            if ((statement.kind == Kind::Empty) == isForEnds && ioTargets.contains (offset))
            {
                statement.hasLabel = true;
                statement.label    = offset;
                ioTargets.erase (offset);
            }
        }

        PlaceLabels (statement.body, ioTargets, isForEnds);
        PlaceLabels (statement.otherwise, ioTargets, isForEnds);

        for (PascalCaseArm & arm : statement.arms)
        {
            PlaceLabels (arm.body, ioTargets, isForEnds);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::RemoveEmpties
//
////////////////////////////////////////////////////////////////////////////////

void PascalStructurer::RemoveEmpties (std::vector<PascalStatement> & ioBody)
{
    std::erase_if (ioBody, [] (const PascalStatement & statement) { return statement.kind == Kind::Empty && !statement.hasLabel; });

    for (PascalStatement & statement : ioBody)
    {
        RemoveEmpties (statement.body);
        RemoveEmpties (statement.otherwise);

        for (PascalCaseArm & arm : statement.arms)
        {
            RemoveEmpties (arm.body);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalStructurer::Run
//
////////////////////////////////////////////////////////////////////////////////

bool PascalStructurer::Run (std::vector<PascalStatement> statements)
{
    std::set<int>  targets;



    m_flat = std::move (statements);

    if (m_flat.empty() || m_flat.back().kind != Kind::Return)
    {
        Fail (0);
        return false;
    }

    m_end = m_flat.back().first;
    m_flat.pop_back();

    TrimSegments();
    TrimUnits();
    TrimFiles();
    TrimCopies();
    MapOffsets();

    Parse (0, m_flat.size(), m_end, m_procedure.statements);

    FindGotos   (m_procedure.statements, targets);
    PlaceLabels (m_procedure.statements, targets, false);
    PlaceLabels (m_procedure.statements, targets, true);

    if (!targets.empty())
    {
        Fail (*targets.begin());
    }

    RemoveEmpties (m_procedure.statements);
    return m_isGood;
}
