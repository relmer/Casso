#pragma once

#include "Ca65Symbol.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65ScopeKind
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65ScopeKind
{
    Undefined,      // mentioned as a prefix, and not opened yet
    Global,
    Scope,          // .scope and .proc
    Struct,
    Enum,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Scope
//
////////////////////////////////////////////////////////////////////////////////

//  What a scope added to one segment.
struct Ca65ScopeSpan
{
    int       segment = 0;
    uint32_t  offset  = 0;
    uint32_t  size    = 0;
};





struct Ca65Scope
{
    std::string                          name;
    Ca65Scope                          * parent       = nullptr;
    Ca65ScopeKind                        kind         = Ca65ScopeKind::Undefined;
    Ca65Symbol                         * label        = nullptr;    // the symbol of a .proc
    bool                                 isOpen       = false;
    Ca65Position                         openedAt;
    int                                  startSegment = 0;
    uint32_t                             startOffset  = 0;
    std::optional<int32_t>               byteSize;
    std::vector<uint32_t>                openSizes;                 // the size of each segment when the scope opened
    std::vector<Ca65ScopeSpan>           spans;                     // filled when the scope closes

    std::map<std::string, Ca65Symbol *>  symbols;
    std::map<std::string, Ca65Scope *>   children;
};
