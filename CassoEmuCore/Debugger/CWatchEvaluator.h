#pragma once

#include "Debugger/CDebug/CTypeFormatter.h"
#include "Debugger/CDebug/ICExpressionContext.h"
#include "Debugger/CWatchRow.h"

class CDebugInfo;
class CWatchContext;





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator
//
//  C watches of one frame: the parameters and locals in scope at its PC, and
//  C expressions (`b->x + b->dx`, `digits[2]`, `*p`, `area.c::count`). Each
//  comes back as rows: the value, then its members, elements, or pointer
//  target under it, a few levels down. The frame is the context the
//  expressions are evaluated in.
//
////////////////////////////////////////////////////////////////////////////////

class CWatchEvaluator : public ICExpressionContext
{
public:
    using SymbolResolver = std::function<bool (const std::string & name, Word & address)>;

    static constexpr const char  * kpszConstantEdit = "This value is a constant in the optimized code, so it can't be edited.";

    CWatchEvaluator (std::shared_ptr<const CDebugInfo> info, CWatchContext & context, CTypeFormatter::SymbolLookup lookup, SymbolResolver resolve = nullptr);

    //  The innermost scope's parameters and locals at the frame's PC: an
    //  inlined call's when the PC is in one, else the function's.
    std::vector<CWatchRow>  GetFrameRows ();

    //  The rows of a C expression, or one error row with the reason it
    //  doesn't evaluate.
    std::vector<CWatchRow>  Evaluate     (const std::string & text);

    //  A C expression's value as a number, for a condition.
    HRESULT  EvaluateNumber (const std::string & text, int64_t & number, std::string & error);

    //  Whether a name in the text is a C variable anywhere in the program.
    static bool  IsCExpression (const CDebugInfo & info, const std::string & text);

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

    // ICExpressionContext
    int   FindVariable     (const std::string & file, const std::string & name) const override;
    bool  TryReadVariable  (int variable, CValue & value) override;
    bool  TryReadMemory    (Word address, Byte & value) const override;
    bool  TryGetRegister   (const std::string & name, Word & value) const override;
    bool  TryReadRegister  (const CRegister & reg, uint32_t & value) const override;
    bool  TryResolveSymbol (const std::string & name, Word & address) const override;
    bool  IsInCCode        () const override;

private:
    static constexpr int       kMaxDepth    = 3;
    static constexpr uint32_t  kMaxElements = 64;
    static constexpr uint32_t  kValueBits   = 64;
    static constexpr int       kBitsPerByte = 8;

    bool         TryDeref           (CValue & value, std::string & error);
    bool         TryReadValueAt     (Word address, int type, CValue & value, std::string & error);
    CValue       GetMember          (const CValue & value, const CMember & member) const;
    CValue       GetElement         (const CValue & value, uint32_t index, uint32_t elementSize, int elementType) const;
    void         AddValueRows       (const std::string & text, const CValue & value, std::vector<CWatchRow> & rows);
    void         AddRows            (const std::string & path, const std::string & name, const CValue & value, int depth, std::vector<CWatchRow> & rows);
    void         AddChildRows       (const std::string & path, const CValue & value, int depth, std::vector<CWatchRow> & rows);
    void         AddSubarrayRows    (const std::string & base, const CValue & value, int underlying, int depth, std::vector<CWatchRow> & rows);
    void         AddRestRow         (const std::string & base, uint32_t count, int depth, std::vector<CWatchRow> & rows) const;
    CWatchRow    MakeRow            (const std::string & path, const std::string & name, const CValue & value, int depth) const;
    CWatchRow    MakeErrorRow       (const std::string & text, const std::string & error) const;
    std::string  FormatPartialArray (const CValue & value) const;

    static bool  IsSimplePath    (const std::string & path);

    std::vector<int>  GetFrameChain() const;

    std::shared_ptr<const CDebugInfo>  m_info;
    CWatchContext                    & m_context;
    CTypeFormatter::SymbolLookup       m_lookup;
    SymbolResolver                     m_resolve;
};
