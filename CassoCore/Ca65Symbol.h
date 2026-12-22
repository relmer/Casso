#pragma once

#include "Ca65Expr.h"
#include "Ca65SourceLines.h"





struct Ca65Scope;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Symbol
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Symbol
{
    std::string                         name;
    Ca65Scope                         * scope       = nullptr;  // null for a cheap local
    Ca65Expr::Ptr                       value;                  // null until the symbol is defined
    Ca65Expr::Ptr                       variableValue;          // the latest .set value; `value` is the first
    Ca65AddressSize                     addressSize = Ca65AddressSize::Unknown;
    std::optional<int32_t>              byteSize;               // what .sizeof returns

    bool                                isDefined    = false;
    bool                                isLabel      = false;
    bool                                isVariable   = false;   // defined with .set
    bool                                isImported   = false;
    bool                                isExported   = false;
    bool                                isGlobal     = false;   // .global, before it is known which way
    bool                                isReferenced = false;
    bool                                isFixed      = false;   // written as scope::name, so no other scope applies
    bool                                isBuiltIn    = false;

    Ca65Position                        definedAt;
    std::vector<Ca65Position>           references;
    std::vector<Ca65Position>           absoluteGuesses;        // operands assembled as absolute before the definition

    //  The definition in an enclosing scope that this reference turned out to
    //  mean.
    Ca65Symbol                        * definition = nullptr;

    std::map<std::string, Ca65Symbol *>  cheapLocals;

    const Ca65Symbol  & Resolve() const { return definition != nullptr ? *definition : *this; }
};
