#pragma once

#include "Ca65Token.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Macro
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Macro
{
    std::string               name;
    bool                      isDefine    = false;   // made with .define
    std::vector<std::string>  parameters;
    std::vector<std::string>  locals;
    std::vector<Ca65Token>    tokens;
    Ca65Position              definedAt;
    bool                      isComplete  = false;
    int                       activeCount = 0;   // expansions in progress
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroTable
//
//  Macros and .define macros. The two kinds cannot have the same name.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65MacroTable
{
public:
    using MacroPtr = std::shared_ptr<Ca65Macro>;

    MacroPtr  Find           (const std::string & name) const;
    MacroPtr  Find           (const std::string & name, bool isDefine) const;
    MacroPtr  Add            (const std::string & name, bool isDefine, const Ca65Position & position);
    void      Remove         (const std::string & name) { m_macros.erase (name); }

    //  Reserves numbers for the .local symbols of one expansion.
    int       ReserveLocals  (size_t count);

    void  Enter          (Ca65Macro & macro);
    void  Leave          (Ca65Macro & macro);
    int   GetActiveCount () const { return m_activeCount; }

    //  .exitmacro ends the innermost expansion at its next token.
    void      RequestExit() { m_isExitRequested = true; }
    bool      TryTakeExit();

private:
    std::map<std::string, MacroPtr>  m_macros;
    int                              m_nextLocal       = 0;
    int                              m_activeCount     = 0;
    bool                             m_isExitRequested = false;
};
