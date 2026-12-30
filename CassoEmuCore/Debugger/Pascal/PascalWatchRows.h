#pragma once

#include "Debugger/CWatchRow.h"
#include "Debugger/Pascal/PascalWatchContext.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalWatchRows
//
//  The rows of Pascal variables in Locals, Watches, and tips: a variable with its
//  type and value, and under it the fields of a record, of every variant, the
//  elements of an array, the members of a set, what a pointer is to, or a file's
//  state. A row's path is a Pascal expression for it.
//
////////////////////////////////////////////////////////////////////////////////

class PascalWatchRows
{
public:
    explicit PascalWatchRows (const PascalWatchContext & context) : m_context (context) {}

    //  The result, parameters, and locals of the procedure.
    std::vector<CWatchRow>  GetFrameRows    () const;

    //  The variables of the procedure's scope or of one around it.
    std::vector<CWatchRow>  GetScopeRows    (int scope) const;

    //  One variable in scope, or a row with the reason it can't be read.
    std::vector<CWatchRow>  GetVariableRows (const std::string & identifier) const;

    //  The rows of an expression: a variable's, a part's, or one with a value
    //  that nothing can change.
    std::vector<CWatchRow>  GetExpressionRows (const std::string & text) const;

    static CWatchRow        MakeErrorRow    (const std::string & text, const std::string & error, int depth = 0);

    //  Whether the row's value cell takes an edit.
    static bool  IsValueEditable (const CWatchRow & row);

    //  The bytes an edit of a row writes. False with outError for a text that
    //  is not a value of the row's type.
    static bool  TryMakeEdit     (const CWatchRow & row, const std::string & text, std::vector<std::pair<CByteTarget, Byte>> & outWrites, std::string & outError);

private:
    static constexpr int     kMaxDepth    = 3;
    static constexpr int     kMaxElements = 64;
    static constexpr size_t  kMaxRows     = 4096;     // under one variable
    static constexpr int     kWordBytes   = 2;

    using Rows = std::vector<CWatchRow>;

    CWatchRow   MakeRow       (const std::string & path, const std::string & name, const PascalPlace & place, int depth) const;
    void        AddRows       (const std::string & path, const std::string & name, const PascalPlace & place, int depth, Rows & ioRows) const;
    void        AddElements   (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const;
    void        AddMembers    (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const;
    void        AddTarget     (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const;
    void        AddFileState  (const std::string & path, const PascalPlace & place, int depth, Rows & ioRows) const;
    static bool IsExpandable  (const PascalType & type);

    const PascalWatchContext  & m_context;
};
