#pragma once

#include "Debugger/Pascal/PascalTree.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTreeWalker
//
//  What a statement, with the statements in it, does with a word of a frame.
//
////////////////////////////////////////////////////////////////////////////////

class PascalTreeWalker
{
public:
    struct Usage
    {
        bool  isStored = false;
        bool  isTarget = false;     // the address in it is used
        bool  isLoaded = false;     // its value is used in any other way
    };

    using Visitor = std::function<void (PascalExpression & expression, PascalExpression * parent)>;

    //  Every expression of a statement, the outermost first.
    static void   Walk          (PascalStatement & statement, const Visitor & visitor);
    static void   Walk          (std::vector<PascalStatement> & body, const Visitor & visitor);

    static Usage  GetUsage      (const PascalStatement & statement, const PascalCell & cell);
    static void   ReplaceCell   (std::vector<PascalStatement> & ioBody, const PascalCell & cell, const PascalCell & by);

    //  The last word of a procedure's frame that a statement or a FOR in it
    //  stores to, or 0.
    static int    GetLastStored (const PascalStatement & statement, int scope);

private:
    static void   Walk          (PascalExpression * expression, PascalExpression * parent, const Visitor & visitor);
};
