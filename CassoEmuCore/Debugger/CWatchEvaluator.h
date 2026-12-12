#pragma once

#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CWatchRow.h"

class CDebugInfo;
class CWatchContext;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator
//
//  C watches of one frame: the parameters and locals in scope at its PC, and
//  a typed variable path (`b`, `b->x`, `digits[2]`, `*p`, `area.c::count`).
//  Each comes back as rows: the value, then its members, elements, or
//  pointer target under it, a few levels down.
//
////////////////////////////////////////////////////////////////////////////////

class CWatchEvaluator
{
public:
    static constexpr const char  * kpszConstantEdit = "This value is a constant in the optimized code, so it can't be edited.";

    CWatchEvaluator (std::shared_ptr<const CDebugInfo> info, CWatchContext & context, CTypeFormatter::SymbolLookup lookup);

    //  The innermost scope's parameters and locals at the frame's PC: an
    //  inlined call's when the PC is in one, else the function's.
    std::vector<CWatchRow>  GetFrameRows ();

    //  The rows of a typed path, or one error row for a name that isn't in
    //  scope or a member that doesn't exist.
    std::vector<CWatchRow>  Evaluate     (const std::string & text);

    //  Whether the text is a path whose variable is a C variable anywhere in
    //  the program.
    static bool  IsCPath (const CDebugInfo & info, const std::string & text);

    //  A global's or file static's name, as `file.c::name` when another
    //  global or file static has the same name.
    static std::string  GetGlobalName (const CDebugInfo & info, int variable);

    //  Whether a row's value cell takes an edit: a value that isn't a
    //  struct, union, or array. An edit of one with nowhere to write to
    //  fails with the reason.
    static bool  IsValueEditable (const CWatchRow & row);

    //  The writes an edit of a row makes, one per byte of its value.
    static bool  TryMakeEdit (const CWatchRow                                & row,
                              const std::string                              & text,
                              std::vector<std::pair<CByteTarget, Byte>>      & writes,
                              std::string                                    & error);

private:
    //  A value being evaluated: its type, bytes, a target for each byte
    //  that has one, and the bits of a bit field within the bytes.
    struct Value
    {
        int                                       type      = -1;
        CValueBytes                               bytes;
        std::vector<std::optional<CByteTarget>>   targets;
        uint32_t                                  bitOffset = 0;
        uint32_t                                  bitSize   = 0;
    };

    //  One step of a path after its variable.
    struct PathStep
    {
        enum class Kind { Member, Arrow, Index };

        Kind         kind  = Kind::Member;
        std::string  member;
        uint32_t     index = 0;
    };

    struct Path
    {
        int                    derefs = 0;
        std::string            file;
        std::string            name;
        std::vector<PathStep>  steps;
    };

    static constexpr int       kMaxDepth    = 3;
    static constexpr uint32_t  kMaxElements = 64;
    static constexpr int       kBitsPerByte = 8;

    static bool  TryParsePath    (const std::string & text, Path & path);
    int          FindVariable    (const Path & path) const;
    bool         TryReadVariable (int variable, Value & value);
    bool         TryApplyStep    (const PathStep & step, Value & value, std::string & error);
    bool         TryDeref        (Value & value, std::string & error);
    bool         TryReadMemory   (Word address, int type, Value & value, std::string & error);
    Value        GetMember       (const Value & value, const CMember & member) const;
    Value        GetElement      (const Value & value, uint32_t index, uint32_t elementSize, int elementType) const;
    void         AddRows         (const std::string & path, const std::string & name, const Value & value, int depth, std::vector<CWatchRow> & rows);
    void         AddChildRows    (const std::string & path, const Value & value, int depth, std::vector<CWatchRow> & rows);
    CWatchRow    MakeRow         (const std::string & path, const std::string & name, const Value & value, int depth) const;
    CWatchRow    MakeErrorRow    (const std::string & text, const std::string & error) const;

    std::vector<int>  GetFrameChain() const;

    std::shared_ptr<const CDebugInfo>  m_info;
    CWatchContext                    & m_context;
    CTypeFormatter::SymbolLookup       m_lookup;
};
