#pragma once

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalPlace.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IPascalExpressionContext
//
//  What an expression reads: the declarations of an active procedure, where its
//  variables are, and memory.
//
////////////////////////////////////////////////////////////////////////////////

class IPascalExpressionContext
{
public:
    virtual ~IPascalExpressionContext() = default;

    //  Null for a procedure that no listing has. The scope is then -1.
    virtual const std::shared_ptr<const PascalDeclarations>  & GetDeclarations () const = 0;
    virtual int                                                GetScope        () const = 0;

    //  A variable by its identifier, as a statement of the procedure finds it.
    //  False with outError for one that isn't declared or can't be read.
    virtual bool  TryFindVariable (const std::string & identifier, PascalPlace & outPlace, std::string & outError) const = 0;

    //  What a pointer is to. False with outError for NIL and for an address
    //  that nothing is at.
    virtual bool  TryDeref        (const PascalPlace & pointer, PascalPlace & outPlace, std::string & outError) const = 0;

    //  The words of a value. That of a packed part is its word, whole.
    virtual bool  TryRead         (const PascalPlace & place, std::vector<Word> & outWords) const = 0;
};
