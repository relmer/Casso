#pragma once

#include "Debugger/CDebug/CLocation.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CAddressRange
//
//  Addresses [begin, end).
//
////////////////////////////////////////////////////////////////////////////////

struct CAddressRange
{
    uint32_t  begin = 0;
    uint32_t  end   = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CType
//
//  A C type. Ids are indexes into CDebugInfo::types; -1 is void, for a
//  pointer's target or a function's return type. A wrapper kind (Typedef,
//  Const, Volatile, Pointer) has its target in `target`. An Array has its
//  element type in `target` and a count per dimension, 0 where the count is
//  not given. Unsupported has the DWARF tag, for a raw bytes display.
//
////////////////////////////////////////////////////////////////////////////////

struct CEnumerator
{
    std::string  name;
    int64_t      value = 0;
};



struct CMember
{
    std::string  name;
    int          type      = -1;
    uint32_t     offset    = 0;
    uint32_t     bitOffset = 0;
    uint32_t     bitSize   = 0;
};



enum class CBaseEncoding
{
    None,
    Signed,
    Unsigned,
    SignedChar,
    UnsignedChar,
    Boolean,
    Float,
    Address,
};



struct CType
{
    enum class Kind
    {
        Base,
        Typedef,
        Const,
        Volatile,
        Pointer,
        Function,
        Array,
        Enum,
        Struct,
        Union,
        Unsupported,
    };

    Kind                      kind       = Kind::Unsupported;
    std::string               name;
    uint32_t                  byteSize   = 0;
    CBaseEncoding             encoding   = CBaseEncoding::None;
    int                       target     = -1;
    std::vector<uint32_t>     dimensions;
    std::vector<CEnumerator>  enumerators;
    std::vector<CMember>      members;
    std::vector<int>          parameterTypes;
    bool                      isVariadic = false;
    uint32_t                  dwarfTag   = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CVariable, CBlock, CInlinedCall, CFunction, CCompilationUnit
//
//  The scopes of a program. A function has a top-level block; a block has
//  variables, child blocks, and inlined calls; an inlined call has a block of
//  of the inlined body, so inlined calls nest. File ids are indexes into
//  CDebugInfo::files, -1 when not given.
//
////////////////////////////////////////////////////////////////////////////////

enum class CVariableScope
{
    Parameter,
    Local,
    Global,
    FileStatic,
};



struct CVariable
{
    std::string        name;
    int                type  = -1;
    int                file  = -1;
    uint32_t           line  = 0;
    int                unit  = -1;
    CVariableScope     scope = CVariableScope::Local;
    CVariableLocation  location;
};



struct CBlock
{
    std::vector<CAddressRange>  ranges;
    std::vector<int>            variables;
    std::vector<int>            blocks;
    std::vector<int>            inlinedCalls;
};



struct CInlinedCall
{
    int                         function   = -1;
    std::vector<CAddressRange>  ranges;
    int                         callFile   = -1;
    uint32_t                    callLine   = 0;
    uint32_t                    callColumn = 0;
    std::vector<int>            parameters;
    int                         block      = -1;
};



struct CFunction
{
    std::string                 name;
    int                         unit       = -1;
    int                         file       = -1;
    uint32_t                    line       = 0;
    int                         type       = -1;
    bool                        isExternal = false;
    std::vector<CAddressRange>  ranges;
    CLocationExpression         frameBase;
    std::vector<int>            parameters;
    int                         block      = -1;
};



struct CCompilationUnit
{
    std::string                 name;
    std::string                 directory;
    std::string                 producer;
    int                         file = -1;
    std::vector<CAddressRange>  ranges;
    std::vector<int>            functions;
    std::vector<int>            globals;
    std::vector<int>            types;
};



struct CLineRow
{
    uint32_t  address       = 0;
    int       file          = -1;
    uint32_t  line          = 0;
    uint32_t  column        = 0;
    bool      isStatement   = false;
    bool      isEndSequence = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CDebugInfo
//
//  The C view of one program, built from its DWARF, and the lookups the
//  debugger makes at a stop.
//
////////////////////////////////////////////////////////////////////////////////

class CDebugInfo
{
public:
    std::vector<CCompilationUnit>  units;
    std::vector<std::string>       files;
    std::vector<std::string>       fileMd5s;
    std::vector<CType>             types;
    std::vector<CFunction>         functions;
    std::vector<CBlock>            blocks;
    std::vector<CInlinedCall>      inlinedCalls;
    std::vector<CVariable>         variables;
    std::vector<CLineRow>          lines;
    std::vector<std::string>       skippedItems;
    CRegisterMap                   registerMap;

    //  The soft stack's top: the `__stack` symbol, absent from an image
    //  without it.
    std::optional<Word>            softStackTop;

    //  The function whose code contains the PC, or -1.
    int  FindFunctionAt (uint32_t pc) const;

    //  The inlined calls containing the PC inside a function, outermost first.
    std::vector<int>  GetInlineChainAt (uint32_t pc) const;

    //  The parameters and the locals in scope at the PC in a function's body
    //  (inlinedCall -1) or an inlined call's, parameters first, then locals
    //  from the outermost block in. Locals of nested inlined calls are not
    //  included.
    std::vector<int>  GetVariablesInScopeAt (uint32_t pc, int inlinedCall = -1) const;

    //  A global or file static by name: the first external one, else the first
    //  of any scope. -1 when no variable matches.
    int  FindGlobal (std::string_view name) const;

    //  A global or file static in the unit whose source file is `file`, by its
    //  full path or by the file name alone.
    int  FindGlobal (std::string_view file, std::string_view name) const;

    //  A type by name, optionally of one kind.
    int  FindType (std::string_view name) const;
    int  FindType (std::string_view name, CType::Kind kind) const;

    size_t  GetSkippedCount () const { return skippedItems.size(); }

    static bool  IsInRanges (const std::vector<CAddressRange> & ranges, uint32_t pc);

private:
    void         CollectChain     (const CBlock & block, uint32_t pc, std::vector<int> & chain) const;
    void         CollectVariables (const CBlock & block, uint32_t pc, std::vector<int> & out) const;
    static bool  IsSameFile       (std::string_view path, std::string_view file);
};
