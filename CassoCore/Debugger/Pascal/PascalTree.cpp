#include "Pch.h"

#include "Debugger/Pascal/PascalTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTree::Add
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression & PascalTree::Add (PascalExpression::Kind kind)
{
    PascalExpression  & expression = m_expressions.emplace_back();



    expression.kind = kind;
    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTree::AddNumber
//
////////////////////////////////////////////////////////////////////////////////

PascalExpression & PascalTree::AddNumber (int number)
{
    PascalExpression  & expression = Add (PascalExpression::Kind::Number);



    expression.number = number;
    return expression;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTree::Find
//
////////////////////////////////////////////////////////////////////////////////

int PascalTree::Find (int segment, int number) const
{
    auto  found = std::ranges::find_if (procedures, [=] (const PascalTreeProcedure & procedure) { return procedure.segment == segment && procedure.number == number; });



    return (found != procedures.end()) ? (int) (found - procedures.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTree::GetBase
//
////////////////////////////////////////////////////////////////////////////////

int PascalTree::GetBase (int procedure) const
{
    int  base = procedure;



    while (procedures[(size_t) base].parent >= 0)
    {
        base = procedures[(size_t) base].parent;
    }

    return GetFrame (base);
}
