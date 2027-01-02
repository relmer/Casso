#include "Pch.h"

#include "Ca65SymbolTable.h"
#include "Ca65Diagnostics.h"
#include "Ca65LineInfos.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::Ca65SymbolTable
//
////////////////////////////////////////////////////////////////////////////////

Ca65SymbolTable::Ca65SymbolTable (Ca65Diagnostics & diagnostics, const Ca65Segments & segments, Ca65LineInfos & lineInfos) :
    m_diagnostics (diagnostics),
    m_segments    (segments),
    m_lineInfos   (lineInfos)
{
    m_scopes.emplace_back();

    m_root         = &m_scopes.back();
    m_current      = m_root;
    m_root->kind   = Ca65ScopeKind::Global;
    m_root->isOpen = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::EnterScope
//
//  A scope mentioned before it is opened exists already, so opening it fills in
//  the entry. With the merge_scopes feature a .scope can be opened again.
//
////////////////////////////////////////////////////////////////////////////////

Ca65Scope & Ca65SymbolTable::EnterScope (
    const std::string  & name,
    Ca65ScopeKind        kind,
    Ca65Symbol         * label,
    bool                 canMerge,
    const Ca65Position & position)
{
    Ca65Scope  & scope   = GetOrAddScope (*m_current, name);
    bool         isMerge = canMerge && kind == Ca65ScopeKind::Scope && label == nullptr &&
                           scope.kind == Ca65ScopeKind::Scope && scope.label == nullptr;



    if (scope.kind != Ca65ScopeKind::Undefined && !isMerge)
    {
        m_diagnostics.AddError (position, "Scope is already defined: " + name);
    }

    scope.kind     = kind;
    scope.label    = label;
    scope.isOpen   = true;
    scope.openedAt = position;
    m_current      = &scope;

    return scope;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::LeaveScope
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::LeaveScope()
{
    if (m_current->parent != nullptr)
    {
        m_current->isOpen = false;
        m_current         = m_current->parent;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::FindScope
//
////////////////////////////////////////////////////////////////////////////////

Ca65Scope * Ca65SymbolTable::FindScope (Ca65Scope & parent, const std::string & name)
{
    std::map<std::string, Ca65Scope *>::iterator  found = parent.children.find (name);



    return found != parent.children.end() ? found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::FindScopeUpward
//
////////////////////////////////////////////////////////////////////////////////

Ca65Scope * Ca65SymbolTable::FindScopeUpward (Ca65Scope & start, const std::string & name)
{
    Ca65Scope  * found = nullptr;



    for (Ca65Scope * walk = &start; walk != nullptr && found == nullptr; walk = walk->parent)
    {
        found = FindScope (*walk, name);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::GetOrAddScope
//
////////////////////////////////////////////////////////////////////////////////

Ca65Scope & Ca65SymbolTable::GetOrAddScope (Ca65Scope & parent, const std::string & name)
{
    Ca65Scope  * scope = FindScope (parent, name);



    if (scope == nullptr)
    {
        m_scopes.emplace_back();

        scope                 = &m_scopes.back();
        scope->name           = name;
        scope->parent         = &parent;
        parent.children[name] = scope;
    }

    return *scope;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::Find
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol * Ca65SymbolTable::Find (Ca65Scope & scope, const std::string & name)
{
    std::map<std::string, Ca65Symbol *>::iterator  found  = scope.symbols.find (name);
    Ca65Symbol                                   * symbol = nullptr;



    if (found != scope.symbols.end())
    {
        symbol          = found->second;
        symbol->isFixed = symbol->isFixed || !scope.isOpen;
    }

    return symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::FindUpward
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol * Ca65SymbolTable::FindUpward (Ca65Scope & start, const std::string & name) const
{
    Ca65Symbol  * symbol = nullptr;



    for (Ca65Scope * walk = &start; walk != nullptr && symbol == nullptr; walk = walk->parent)
    {
        std::map<std::string, Ca65Symbol *>::iterator  found = walk->symbols.find (name);

        symbol = found != walk->symbols.end() ? found->second : nullptr;
    }

    return symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::GetOrAdd
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol & Ca65SymbolTable::GetOrAdd (Ca65Scope & scope, const std::string & name)
{
    Ca65Symbol  * symbol = Find (scope, name);



    if (symbol == nullptr)
    {
        symbol              = &AddSymbol (name, &scope);
        symbol->isFixed     = !scope.isOpen;
        scope.symbols[name] = symbol;
    }

    return *symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::AddSymbol
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol & Ca65SymbolTable::AddSymbol (const std::string & name, Ca65Scope * scope)
{
    m_symbols.emplace_back();

    m_symbols.back().name  = name;
    m_symbols.back().scope = scope;

    return m_symbols.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::FindCheapLocal
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol * Ca65SymbolTable::FindCheapLocal (const std::string & name)
{
    Ca65Symbol  * symbol = nullptr;



    if (m_lastDefined != nullptr)
    {
        std::map<std::string, Ca65Symbol *>::iterator  found = m_lastDefined->cheapLocals.find (name);

        symbol = found != m_lastDefined->cheapLocals.end() ? found->second : nullptr;
    }

    return symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::GetOrAddCheapLocal
//
////////////////////////////////////////////////////////////////////////////////

Ca65Symbol * Ca65SymbolTable::GetOrAddCheapLocal (const std::string & name)
{
    Ca65Symbol  * symbol = FindCheapLocal (name);



    if (symbol == nullptr && m_lastDefined != nullptr)
    {
        symbol                           = &AddSymbol (name, nullptr);
        symbol->isFixed                  = true;
        m_lastDefined->cheapLocals[name] = symbol;
    }

    return symbol;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::TryDefine
//
//  A reference written before the first .set means the first value, so `value`
//  does not change after that. Later references read variableValue.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65SymbolTable::TryDefine (Ca65Symbol & symbol, const Definition & definition)
{
    std::string  problem;
    bool         isRedefinition = symbol.isDefined;



    if (symbol.isImported)
    {
        problem = "Symbol is imported and cannot be defined here: ";
    }
    else if (definition.isVariable && (symbol.isExported || symbol.isGlobal))
    {
        problem = "A symbol set with .set cannot be exported: ";
    }
    else if (isRedefinition && !symbol.isVariable)
    {
        problem = "Symbol is already defined: ";
    }
    else if (isRedefinition && !definition.isVariable)
    {
        problem = "Symbol is already defined with .set: ";
    }

    if (!problem.empty())
    {
        m_diagnostics.AddError (definition.position, problem + symbol.name);
        return false;
    }

    if (!isRedefinition)
    {
        symbol.value = definition.value;
    }

    if (symbol.isGlobal)
    {
        symbol.definitionLines.clear();
    }

    symbol.variableValue = definition.isVariable ? definition.value : nullptr;
    symbol.addressSize   = definition.addressSize;
    symbol.isDefined     = true;
    symbol.isLabel       = definition.isLabel;
    symbol.isVariable    = definition.isVariable;
    symbol.isExported    = symbol.isExported || symbol.isGlobal;
    symbol.isGlobal      = false;
    symbol.definedAt     = definition.position;
    symbol.definitionLines.push_back (m_lineInfos.GetActiveSet());

    symbol.definedAt.lineSet = symbol.definitionLines.back();

    CheckExportSize (symbol, definition.position);

    if (symbol.scope != nullptr && !isRedefinition)
    {
        m_lastDefined = &symbol;
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::AddReference
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::AddReference (Ca65Symbol & symbol, const Ca65Position & position)
{
    symbol.isReferenced = true;
    symbol.references.push_back (position);
    symbol.references.back().lineSet = m_lineInfos.GetFileLineSet();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::Import
//
//  Without a size, an import has the address size of the current segment. The
//  lines of more than one .import or .global add up, as in ca65.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::Import (Ca65Symbol & symbol, Ca65AddressSize size, bool isForced, const Ca65Position & position)
{
    Ca65AddressSize  used = size != Ca65AddressSize::Unknown ? size : m_segments.GetActive().addressSize;



    if (symbol.isDefined || symbol.isExported)
    {
        m_diagnostics.AddError (position, "Symbol is defined or exported here and cannot be imported: " + symbol.name);
        return;
    }

    if (symbol.isImported && symbol.isForced != isForced)
    {
        m_diagnostics.AddError (position, std::format ("Symbol was imported {} .forceimport: {}", symbol.isForced ? "with" : "without", symbol.name));
    }

    if ((symbol.isImported || symbol.isGlobal) && symbol.addressSize != used)
    {
        ReportSize (symbol, position);
    }

    symbol.isImported  = true;
    symbol.isForced    = symbol.isForced || isForced;
    symbol.isGlobal    = false;
    symbol.addressSize = used;
    symbol.definedAt   = position;
    symbol.definitionLines.push_back (m_lineInfos.GetActiveSet());

    symbol.definedAt.lineSet = symbol.definitionLines.back();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::ReportSize
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::ReportSize (const Ca65Symbol & symbol, const Ca65Position & position)
{
    m_diagnostics.AddError (position, "Symbol was declared with another address size: " + symbol.name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::Export
//
//  A second .export before the definition needs the same size, and no size is
//  not the same as the size of the symbol. After the definition, the last
//  .export sets the size.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::Export (Ca65Symbol & symbol, Ca65AddressSize size, const Ca65Position & position)
{
    bool  isDeclared = symbol.isGlobal || (symbol.isExported && !symbol.isDefined);



    if (!CanExport (symbol, position))
    {
        return;
    }

    if (isDeclared && symbol.exportSize != size)
    {
        ReportSize (symbol, position);
    }

    if (symbol.isGlobal)
    {
        symbol.definitionLines.clear();
    }

    symbol.exportSize = size;
    symbol.isExported = true;
    symbol.isGlobal   = false;

    CheckExportSize (symbol, position);
    AddReference    (symbol, position);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::ExportCondes
//
//  The export .condes adds. It has the size of the symbol, and an .export of
//  the same symbol cannot have another size.
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65SymbolTable::ExportCondes (Ca65Symbol & symbol, const Ca65Position & position)
{
    Ca65AddressSize  size       = symbol.isDefined ? symbol.addressSize : Ca65AddressSize::Unknown;
    bool             canExport  = CanExport (symbol, position);



    if (canExport)
    {
        if ((symbol.isExported || symbol.isGlobal) && symbol.exportSize != size)
        {
            ReportSize (symbol, position);
        }

        symbol.exportSize = size;
        symbol.isExported = true;
        symbol.isGlobal   = false;
        AddReference (symbol, position);
    }

    return canExport;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::CanExport
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65SymbolTable::CanExport (const Ca65Symbol & symbol, const Ca65Position & position)
{
    if (symbol.isImported)
    {
        m_diagnostics.AddError (position, "Symbol is imported and cannot be exported: " + symbol.name);
    }
    else if (symbol.isVariable)
    {
        m_diagnostics.AddError (position, "A symbol set with .set cannot be exported: " + symbol.name);
    }

    return !symbol.isImported && !symbol.isVariable;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::CheckExportSize
//
//  Without a size, an export has the size of the symbol. A symbol whose size is
//  not known yet is checked at the end of the assembly.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::CheckExportSize (Ca65Symbol & symbol, const Ca65Position & position)
{
    if (!symbol.isExported || !symbol.isDefined)
    {
        return;
    }

    if (symbol.exportSize == Ca65AddressSize::Unknown)
    {
        symbol.exportSize = symbol.addressSize;
    }
    else if (symbol.addressSize > symbol.exportSize)
    {
        m_diagnostics.AddWarning (position, std::format ("Symbol is {} but is exported as {}: {}",
                                                         Ca65Expr::DescribeSize (symbol.addressSize),
                                                         Ca65Expr::DescribeSize (symbol.exportSize), symbol.name), 1);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::MakeGlobal
//
//  .global is an export when the source defines the symbol and an import when it
//  does not. An import has the size of the current segment when none is given.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::MakeGlobal (Ca65Symbol & symbol, Ca65AddressSize size, const Ca65Position & position)
{
    Ca65AddressSize  importSize = size != Ca65AddressSize::Unknown ? size : m_segments.GetActive().addressSize;
    bool             isGiven    = size != Ca65AddressSize::Unknown;



    if (symbol.isVariable)
    {
        m_diagnostics.AddError (position, "A symbol set with .set cannot be exported: " + symbol.name);
    }
    else if (symbol.isImported)
    {
        if (symbol.addressSize != importSize)
        {
            ReportSize (symbol, position);
        }
    }
    else if (symbol.isExported || symbol.isGlobal)
    {
        if ((isGiven || !symbol.isDefined) && symbol.exportSize != size)
        {
            ReportSize (symbol, position);
        }
    }
    else if (symbol.isDefined)
    {
        symbol.exportSize = size;
        symbol.isExported = true;
        CheckExportSize (symbol, position);
    }
    else
    {
        symbol.isGlobal    = true;
        symbol.addressSize = importSize;
        symbol.exportSize  = size;
        symbol.definedAt   = position;
        symbol.definitionLines.push_back (m_lineInfos.GetActiveSet());
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::ReportOpenScope
//
//  The internal name of an unnamed scope is its directive and a number, such
//  as ".scope 1". An unnamed .proc ends with .endscope.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::ReportOpenScope (const Ca65Scope & scope)
{
    bool         isUnnamed = scope.name.starts_with ('.');
    bool         isProc    = scope.label != nullptr;
    std::string  start     = isProc ? ".proc " + scope.name : ".scope " + scope.name;



    if (isUnnamed)
    {
        start = "This " + scope.name.substr (0, scope.name.find (' '));
    }

    m_diagnostics.AddError (scope.openedAt, start + " has no " + (isProc ? ".endproc" : ".endscope"));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::ResolveReferences
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::ResolveReferences()
{
    for (Ca65Scope * open = m_current; open->parent != nullptr; open = open->parent)
    {
        ReportOpenScope (*open);
    }

    for (Ca65Symbol & symbol : m_symbols)
    {
        if (symbol.isGlobal)
        {
            symbol.isGlobal   = false;
            symbol.isImported = true;
        }
    }

    for (Ca65Symbol & symbol : m_symbols)
    {
        if (symbol.isReferenced && !symbol.isDefined && !symbol.isImported)
        {
            ResolveReference (symbol);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65SymbolTable::ResolveReference
//
////////////////////////////////////////////////////////////////////////////////

void Ca65SymbolTable::ResolveReference (Ca65Symbol & symbol)
{
    Ca65Scope   * walk  = symbol.isFixed ? nullptr : symbol.scope->parent;
    Ca65Symbol  * found = nullptr;



    for (; walk != nullptr && found == nullptr; walk = walk->parent)
    {
        std::map<std::string, Ca65Symbol *>::iterator  entry = walk->symbols.find (symbol.name);

        if (entry != walk->symbols.end() && (entry->second->isDefined || entry->second->isImported))
        {
            found = entry->second;
        }
    }

    if (found != nullptr)
    {
        symbol.definition = found;
        found->isReferenced = true;
        found->references.insert (found->references.end(), symbol.references.begin(), symbol.references.end());

        if (symbol.isExported && found->isImported)
        {
            m_diagnostics.AddError (symbol.references.front(), "Symbol is imported and cannot be exported: " + symbol.name);
        }
        else if (symbol.isExported && !found->isExported)
        {
            found->isExported = true;
            found->exportSize = symbol.exportSize;
            CheckExportSize (*found, found->definedAt);
        }
    }
    else if (symbol.isExported)
    {
        m_diagnostics.AddError (symbol.references.front(), "Exported symbol is not defined: " + symbol.name);
    }
    else if (m_isAutoImport)
    {
        symbol.isImported  = true;
        symbol.addressSize = Ca65AddressSize::Absolute;
        symbol.definitionLines.push_back (m_lineInfos.GetActiveSet());
    }
    else
    {
        for (const Ca65Position & reference : symbol.references)
        {
            m_diagnostics.AddError (reference, "Symbol is not defined: " + symbol.name);
        }
    }
}
