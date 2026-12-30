#include "Pch.h"

#include "Debugger/Pascal/PascalTreeWalker.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker::Walk
//
////////////////////////////////////////////////////////////////////////////////

void PascalTreeWalker::Walk (PascalExpression * expression, PascalExpression * parent, const Visitor & visitor)
{
    if (expression == nullptr)
    {
        return;
    }

    visitor (*expression, parent);

    Walk (expression->a, expression, visitor);
    Walk (expression->b, expression, visitor);

    for (PascalExpression * argument : expression->arguments)
    {
        Walk (argument, expression, visitor);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker::Walk
//
////////////////////////////////////////////////////////////////////////////////

void PascalTreeWalker::Walk (PascalStatement & statement, const Visitor & visitor)
{
    Walk (statement.target, nullptr, visitor);
    Walk (statement.value, nullptr, visitor);
    Walk (statement.limit, nullptr, visitor);

    for (PascalWriteItem & item : statement.items)
    {
        Walk (item.value, nullptr, visitor);
        Walk (item.width, nullptr, visitor);
        Walk (item.digits, nullptr, visitor);
    }

    Walk (statement.body, visitor);
    Walk (statement.otherwise, visitor);

    for (PascalCaseArm & arm : statement.arms)
    {
        Walk (arm.body, visitor);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker::Walk
//
////////////////////////////////////////////////////////////////////////////////

void PascalTreeWalker::Walk (std::vector<PascalStatement> & body, const Visitor & visitor)
{
    for (PascalStatement & statement : body)
    {
        Walk (statement, visitor);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker::GetUsage
//
////////////////////////////////////////////////////////////////////////////////

PascalTreeWalker::Usage PascalTreeWalker::GetUsage (const PascalStatement & statement, const PascalCell & cell)
{
    Usage                                 usage;
    std::set<const PascalExpression *>    targets;
    PascalStatement                     & walked = const_cast<PascalStatement &> (statement);



    Walk (walked, [&] (PascalExpression & expression, PascalExpression * parent)
    {
        bool  isTargetLoad = expression.kind == PascalExpression::Kind::Load && parent != nullptr && parent->kind == PascalExpression::Kind::Target;

        if (isTargetLoad && expression.a->kind == PascalExpression::Kind::Variable && expression.a->cell == cell)
        {
            targets.insert (expression.a);
            usage.isTarget = true;
        }

        if (expression.kind == PascalExpression::Kind::Variable && expression.cell == cell && !targets.contains (&expression))
        {
            //  The target of a statement has no parent.
            if (parent == nullptr)
            {
                usage.isStored = true;
            }
            else
            {
                usage.isLoaded = true;
            }
        }
    });

    return usage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker::ReplaceCell
//
////////////////////////////////////////////////////////////////////////////////

void PascalTreeWalker::ReplaceCell (std::vector<PascalStatement> & ioBody, const PascalCell & cell, const PascalCell & by)
{
    Walk (ioBody, [&] (PascalExpression & expression, PascalExpression *)
    {
        if (expression.kind == PascalExpression::Kind::Variable && expression.cell == cell)
        {
            expression.cell = by;
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker::GetLastStored
//
////////////////////////////////////////////////////////////////////////////////

int PascalTreeWalker::GetLastStored (const PascalStatement & statement, int scope)
{
    bool  isStore = (statement.kind == PascalStatement::Kind::Assign || statement.kind == PascalStatement::Kind::With) && statement.target->kind == PascalExpression::Kind::Variable && statement.target->cell.scope == scope && statement.target->cell.offset < PascalTree::kFirstWith;
    int   last    = isStore ? statement.target->cell.offset : 0;



    if (statement.kind == PascalStatement::Kind::For && statement.temporary.scope == scope)
    {
        last = (std::max) (last, statement.temporary.offset);
    }

    for (const std::vector<PascalStatement> * body : { &statement.body, &statement.otherwise })
    {
        for (const PascalStatement & part : *body)
        {
            last = (std::max) (last, GetLastStored (part, scope));
        }
    }

    for (const PascalCaseArm & arm : statement.arms)
    {
        for (const PascalStatement & part : arm.body)
        {
            last = (std::max) (last, GetLastStored (part, scope));
        }
    }

    return last;
}
