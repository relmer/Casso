#pragma once

#include "Ca65Scope.h"





class Ca65Diagnostics;
class Ca65LineInfos;
class Ca65Segments;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable
//
//  Scopes and symbols. A reference creates an undefined symbol in the scope it
//  is in; ResolveReferences connects those to definitions in enclosing scopes
//  once the whole source has been read.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65SymbolTable
{
public:
    Ca65SymbolTable (Ca65Diagnostics & diagnostics, const Ca65Segments & segments, Ca65LineInfos & lineInfos);

    Ca65Scope        & GetRoot    ()    { return *m_root; }
    Ca65Scope        & GetCurrent () { return *m_current; }
    const Ca65Scope  & GetCurrent () const { return *m_current; }

    Ca65Scope   & EnterScope      (const std::string  & name,
                                   Ca65ScopeKind        kind,
                                   Ca65Symbol         * label,
                                   bool                 canMerge,
                                   const Ca65Position & position);
    void          LeaveScope();

    Ca65Scope   * FindScope       (Ca65Scope & parent, const std::string & name);
    Ca65Scope   * FindScopeUpward (Ca65Scope & start, const std::string & name);
    Ca65Scope   & GetOrAddScope   (Ca65Scope & parent, const std::string & name);

    Ca65Symbol  * Find            (Ca65Scope & scope, const std::string & name);
    Ca65Symbol  * FindUpward      (Ca65Scope & start, const std::string & name) const;
    Ca65Symbol  & GetOrAdd        (Ca65Scope & scope, const std::string & name);

    //  Cheap locals are stored on the symbol defined last. Null when nothing
    //  has been defined yet.
    Ca65Symbol  * FindCheapLocal     (const std::string & name);
    Ca65Symbol  * GetOrAddCheapLocal (const std::string & name);

    struct Definition
    {
        Ca65Expr::Ptr    value;
        Ca65AddressSize  addressSize = Ca65AddressSize::Unknown;
        bool             isLabel     = false;
        bool             isVariable  = false;
        Ca65Position     position;
    };

    //  False when the symbol already has a definition.
    bool          TryDefine       (Ca65Symbol & symbol, const Definition & definition);
    void          AddReference    (Ca65Symbol & symbol, const Ca65Position & position);

    //  A size is Unknown when the directive does not have one.
    void          Import          (Ca65Symbol & symbol, Ca65AddressSize size, bool isForced, const Ca65Position & position);
    void          Export          (Ca65Symbol & symbol, Ca65AddressSize size, const Ca65Position & position);
    bool          ExportCondes    (Ca65Symbol & symbol, const Ca65Position & position);
    void          MakeGlobal      (Ca65Symbol & symbol, Ca65AddressSize size, const Ca65Position & position);

    //  Warns when an export is smaller than the symbol. An export without a
    //  size gets the one of the symbol.
    void          CheckExportSize (Ca65Symbol & symbol, const Ca65Position & position);

    void  SetAutoImport     (bool isOn) { m_isAutoImport = isOn; }
    void  ResolveReferences ();

    std::deque<Ca65Symbol>        & GetSymbols()       { return m_symbols; }
    const std::deque<Ca65Symbol>  & GetSymbols() const { return m_symbols; }
    const std::deque<Ca65Scope>   & GetScopes () const { return m_scopes; }

private:
    Ca65Symbol  & AddSymbol        (const std::string & name, Ca65Scope * scope);
    void          ResolveReference (Ca65Symbol & symbol);
    void          ReportOpenScope  (const Ca65Scope & scope);
    void          ReportSize       (const Ca65Symbol & symbol, const Ca65Position & position);
    bool          CanExport        (const Ca65Symbol & symbol, const Ca65Position & position);

    Ca65Diagnostics         & m_diagnostics;
    const Ca65Segments      & m_segments;
    Ca65LineInfos           & m_lineInfos;
    std::deque<Ca65Symbol>    m_symbols;
    std::deque<Ca65Scope>     m_scopes;
    Ca65Scope               * m_root         = nullptr;
    Ca65Scope               * m_current      = nullptr;
    Ca65Symbol              * m_lastDefined  = nullptr;
    bool                      m_isAutoImport = false;
};
