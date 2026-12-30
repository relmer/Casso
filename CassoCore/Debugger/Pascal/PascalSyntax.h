#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalOperator.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalSyntax
//
//  A part of an expression the user typed, with the parts it is made from:
//
//      Index     the array, and the ordinal
//      Field     the record; `identifier` is the field
//      Deref     the pointer or the file
//      Call      the arguments; `identifier` is the function
//      Set       the members, each a value or a Range
//      Unary     the operand of `op`
//      Binary    the left and right operands of `op`
//
//  column is that of its first token, or of the operator, from 0.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalSyntax
{
    enum class Kind
    {
        Constant,
        Nil,
        Identifier,
        Index,
        Field,
        Deref,
        Call,
        Set,
        Range,
        Unary,
        Binary,
    };

    Kind                       kind   = Kind::Nil;
    PascalOperator             op     = PascalOperator::None;
    std::string                identifier;
    PascalConstant             constant;
    size_t                     column = 0;
    std::vector<PascalSyntax>  parts;

    //  Whether it is a variable or a part of one.
    bool  IsVariable     () const;

    //  Every identifier but a field's.
    void  AddIdentifiers (std::vector<std::string> & ioIdentifiers) const;
};
