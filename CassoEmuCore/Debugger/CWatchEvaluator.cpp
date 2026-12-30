#include "Pch.h"

#include "Debugger/CWatchEvaluator.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CExpressionEvaluator.h"
#include "Debugger/CDebug/CExpressionParser.h"
#include "Debugger/IDebugExpressionContext.h"
#include "Debugger/Pascal/PascalWatchRows.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::CWatchEvaluator
//
////////////////////////////////////////////////////////////////////////////////

CWatchEvaluator::CWatchEvaluator (
    std::shared_ptr<const CDebugInfo>   info,
    CWatchContext                     & context,
    CTypeFormatter::SymbolLookup        lookup,
    SymbolResolver                      resolve) :
    m_info    (std::move (info)),
    m_context (context),
    m_lookup  (std::move (lookup)),
    m_resolve (std::move (resolve))
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::GetFrameRows
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CWatchEvaluator::GetFrameRows()
{
    uint32_t                pc     = m_context.GetFrame().pc;
    std::vector<int>        chain  = GetFrameChain();
    int                     call   = chain.empty() ? -1 : chain.back();
    std::vector<CWatchRow>  rows;



    if (m_info->FindFunctionAt (pc) < 0)
    {
        return rows;
    }

    for (int variable : m_info->GetVariablesInScopeAt (pc, call))
    {
        CValue                   value;
        const std::string      & name = m_info->variables[variable].name;



        if (!TryReadVariable (variable, value))
        {
            continue;
        }

        AddRows (name, name, value, 0, rows);
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::Evaluate
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CWatchEvaluator::Evaluate (const std::string & text)
{
    CExpression             expression;
    CExpressionEvaluator    evaluator (*m_info, *this);
    CValue                  value;
    std::string             error;
    std::vector<CWatchRow>  rows;
    HRESULT                 hr        = S_OK;



    hr = CExpressionParser::Parse (text, m_info.get(), expression, error);

    if (FAILED (hr) || !evaluator.TryEvaluate (expression, value, error))
    {
        return { MakeErrorRow (text, error) };
    }

    AddValueRows (text, value, rows);
    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::EvaluateNumber
//
//  Returns kNotInScope for a variable that isn't in scope.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CWatchEvaluator::EvaluateNumber (const std::string & text, int64_t & number, std::string & error)
{
    HRESULT                hr          = S_OK;
    CExpression            expression;
    CExpressionEvaluator   evaluator (*m_info, *this);
    CValue                 value;
    bool                   isEvaluated = false;



    number = 0;

    hr = CExpressionParser::Parse (text, m_info.get(), expression, error);
    CHR (hr);

    isEvaluated = evaluator.TryEvaluate (expression, value, error) && evaluator.TryGetNumber (value, number, error);
    CBREx (isEvaluated, evaluator.IsOutOfScope() ? IDebugExpressionContext::kNotInScope : E_FAIL);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::IsCExpression
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::IsCExpression (const CDebugInfo & info, const std::string & text)
{
    return CExpressionParser::HasCVariable (info, text);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::GetGlobalName
//
////////////////////////////////////////////////////////////////////////////////

std::string CWatchEvaluator::GetGlobalName (const CDebugInfo & info, int variable)
{
    const CVariable  & v        = info.variables[variable];
    std::string        file;
    size_t             slash    = 0;
    bool               isShared = false;



    for (size_t i = 0; i < info.variables.size(); i++)
    {
        const CVariable  & other = info.variables[i];

        if ((int) i != variable && other.name == v.name &&
            (other.scope == CVariableScope::Global || other.scope == CVariableScope::FileStatic))
        {
            isShared = true;
        }
    }

    if (!isShared)
    {
        return v.name;
    }

    file  = (v.unit >= 0 && v.unit < (int) info.units.size()) ? info.units[v.unit].name
          : (v.file >= 0 && v.file < (int) info.files.size()) ? info.files[v.file]
          :                                                     std::string();
    slash = file.find_last_of ("/\\");
    file  = (slash == std::string::npos) ? file : file.substr (slash + 1);

    return file.empty() ? v.name : file + "::" + v.name;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::IsValueEditable
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::IsValueEditable (const CWatchRow & row)
{
    int  underlying = row.info != nullptr ? CTypeFormatter::GetUnderlyingType (*row.info, row.type) : -1;



    if (row.declarations != nullptr)
    {
        return PascalWatchRows::IsValueEditable (row);
    }

    if (underlying < 0)
    {
        return false;
    }

    switch (row.info->types[underlying].kind)
    {
        case CType::Kind::Struct:
        case CType::Kind::Union:
        case CType::Kind::Array:
            return false;

        default:
            return true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryMakeEdit
//
//  A bit field's new bits go into its storage as read, so the bits around
//  it are written back as they were.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryMakeEdit (const CWatchRow                             & row,
                                   const std::string                           & text,
                                   std::vector<std::pair<CByteTarget, Byte>>   & writes,
                                   std::string                                 & error)
{
    std::vector<Byte>  bytes;
    int64_t            value      = 0;
    int                underlying = -1;
    CType::Kind        kind       = CType::Kind::Unsupported;



    writes.clear();

    if (row.declarations != nullptr)
    {
        return PascalWatchRows::TryMakeEdit (row, text, writes, error);
    }

    if (row.info == nullptr)
    {
        error = kpszConstantEdit;
        return false;
    }

    underlying = CTypeFormatter::GetUnderlyingType (*row.info, row.type);
    kind       = underlying >= 0 ? row.info->types[underlying].kind : CType::Kind::Unsupported;

    if (kind == CType::Kind::Struct || kind == CType::Kind::Union || kind == CType::Kind::Array)
    {
        return CTypeFormatter::TryParseValue (*row.info, row.type, text, bytes, error);
    }

    if (row.targets.empty())
    {
        error = kpszConstantEdit;
        return false;
    }

    if (row.bitSize != 0)
    {
        if (!CTypeFormatter::TryParseInteger (*row.info, row.type, text, value, error))
        {
            return false;
        }

        //  Every value fits in a field as wide as the value, and a shift by
        //  that width is not defined.
        if (row.bitSize < kValueBits && (value < -((int64_t) 1 << (row.bitSize - 1)) || value >= ((int64_t) 1 << row.bitSize)))
        {
            error = std::format ("{} doesn't fit in {} bits.", value, row.bitSize);
            return false;
        }

        bytes = row.storage;
        CTypeFormatter::SetBits (bytes, row.bitOffset, row.bitSize, (uint64_t) value);
    }
    else if (!CTypeFormatter::TryParseValue (*row.info, row.type, text, bytes, error))
    {
        return false;
    }

    if (bytes.size() != row.targets.size())
    {
        error = kpszConstantEdit;
        return false;
    }

    for (size_t i = 0; i < bytes.size(); i++)
    {
        writes.emplace_back (row.targets[i], bytes[i]);
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::FindVariable
//
//  A name is looked for in the innermost scope at the PC first: the inlined
//  calls from the innermost out, then the function, then the globals and
//  file statics. Within a scope, the innermost block's declaration comes
//  last, so the search runs from the end.
//
////////////////////////////////////////////////////////////////////////////////

int CWatchEvaluator::FindVariable (const std::string & file, const std::string & name) const
{
    uint32_t          pc    = m_context.GetFrame().pc;
    std::vector<int>  chain = GetFrameChain();
    std::vector<int>  scopes (chain.rbegin(), chain.rend());



    if (!file.empty())
    {
        return m_info->FindGlobal (file, name);
    }

    scopes.push_back (-1);

    for (int scope : scopes)
    {
        std::vector<int>  variables = m_info->GetVariablesInScopeAt (pc, scope);

        for (auto it = variables.rbegin(); it != variables.rend(); ++it)
        {
            if (m_info->variables[*it].name == name)
            {
                return *it;
            }
        }
    }

    return m_info->FindGlobal (name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::GetFrameChain
//
//  The inlined calls containing the frame's PC that the frame is inside,
//  outermost first: all of them for the innermost frame, fewer for a frame
//  that an inlined call was made from.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> CWatchEvaluator::GetFrameChain() const
{
    std::vector<int>  chain = m_info->GetInlineChainAt (m_context.GetFrame().pc);
    int               depth = m_context.GetFrame().inlineDepth;



    if (depth >= 0 && depth < (int) chain.size())
    {
        chain.resize ((size_t) depth);
    }

    return chain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryReadVariable
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryReadVariable (int variable, CValue & value)
{
    HRESULT            hr   = S_OK;
    const CVariable  & v    = m_info->variables[variable];
    uint32_t           size = CTypeFormatter::GetSize (*m_info, v.type);



    value      = CValue();
    value.type = v.type;

    hr = m_context.Read (v.location, size, value.bytes);
    CHR (hr);

    m_context.GetByteTargets (v.location, size, value.targets);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryReadMemory
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryReadMemory (Word address, Byte & value) const
{
    return m_context.TryReadMemory (address, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryGetRegister
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryGetRegister (const std::string & name, Word & value) const
{
    return m_context.TryGetCpuRegister (name, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryReadRegister
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryReadRegister (const CRegister & reg, uint32_t & value) const
{
    return m_context.TryReadRegister (reg, value);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryResolveSymbol
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryResolveSymbol (const std::string & name, Word & address) const
{
    return m_resolve != nullptr && m_resolve (name, address);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::IsInCCode
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::IsInCCode() const
{
    return m_info->FindFunctionAt (m_context.GetFrame().pc) >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryDeref
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryDeref (CValue & value, std::string & error)
{
    int       underlying = CTypeFormatter::GetUnderlyingType (*m_info, value.type);
    int       target     = -1;
    Word      address    = 0;



    if (underlying < 0 || m_info->types[underlying].kind != CType::Kind::Pointer || value.bytes.bytes.size() < sizeof (Word))
    {
        error = "Only a pointer can be dereferenced.";
        return false;
    }

    error = CTypeFormatter::GetMissingText (value.bytes);

    if (!error.empty())
    {
        return false;
    }

    target  = m_info->types[underlying].target;
    address = (Word) (value.bytes.bytes[0] | (value.bytes.bytes[1] << kBitsPerByte));

    if (CTypeFormatter::GetSize (*m_info, target) == 0)
    {
        error = std::format ("A {} can't be dereferenced.", CTypeFormatter::GetTypeName (*m_info, value.type));
        return false;
    }

    return TryReadValueAt (address, target, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryReadValueAt
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryReadValueAt (Word address, int type, CValue & value, std::string & error)
{
    uint32_t  size = CTypeFormatter::GetSize (*m_info, type);
    Byte      byte = 0;



    value      = CValue();
    value.type = type;

    for (uint32_t i = 0; i < size; i++)
    {
        Word  at = (Word) (address + i);

        if (!m_context.TryReadMemory (at, byte))
        {
            error = std::format ("can't read memory at ${:04X}", at);
            return false;
        }

        value.bytes.bytes.push_back (byte);
        value.bytes.states.push_back (CByteState::Available);
        value.targets.push_back (CByteTarget { .address = at });
    }

    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::GetMember
//
//  A bit field is the bytes its bits are in.
//
////////////////////////////////////////////////////////////////////////////////

CValue CWatchEvaluator::GetMember (const CValue & value, const CMember & member) const
{
    uint32_t  size = member.bitSize != 0 ? (member.bitOffset + member.bitSize + kBitsPerByte - 1) / kBitsPerByte
                                         : CTypeFormatter::GetSize (*m_info, member.type);
    CValue    part;



    part.type      = member.type;
    part.bitOffset = member.bitOffset;
    part.bitSize   = member.bitSize;

    for (uint32_t i = member.offset; i < member.offset + size; i++)
    {
        bool  isIn = i < value.bytes.bytes.size();

        part.bytes.bytes.push_back (isIn ? value.bytes.bytes[i] : 0);
        part.bytes.states.push_back (isIn ? value.bytes.states[i] : CByteState::NotAvailable);
        part.targets.push_back (i < value.targets.size() ? value.targets[i] : std::nullopt);
    }

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::GetElement
//
////////////////////////////////////////////////////////////////////////////////

CValue CWatchEvaluator::GetElement (const CValue & value, uint32_t index, uint32_t elementSize, int elementType) const
{
    CValue    part;
    uint32_t  first = index * elementSize;



    part.type = elementType;

    for (uint32_t i = first; i < first + elementSize; i++)
    {
        bool  isIn = i < value.bytes.bytes.size();

        part.bytes.bytes.push_back (isIn ? value.bytes.bytes[i] : 0);
        part.bytes.states.push_back (isIn ? value.bytes.states[i] : CByteState::NotAvailable);
        part.targets.push_back (i < value.targets.size() ? value.targets[i] : std::nullopt);
    }

    return part;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::AddValueRows
//
//  A typed value has its members, elements, or target under it. A computed
//  pointer does too when the program has a pointer type to its target. A
//  computed number, and an array indexed in some of its dimensions, are one
//  row.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchEvaluator::AddValueRows (const std::string & text, const CValue & value, std::vector<CWatchRow> & rows)
{
    CExpressionEvaluator  evaluator (*m_info, *this);
    CValue                typed;
    CWatchRow             row;



    if (value.kind == CValue::Kind::Typed && value.skippedDimensions == 0)
    {
        AddRows (text, text, value, 0, rows);
        return;
    }

    if (value.kind == CValue::Kind::Pointer)
    {
        for (size_t i = 0; i < m_info->types.size(); i++)
        {
            if (m_info->types[i].kind != CType::Kind::Pointer || m_info->types[i].target != value.type)
            {
                continue;
            }

            typed.type         = (int) i;
            typed.bytes.bytes  = { (Byte) value.number, (Byte) (value.number >> kBitsPerByte) };
            typed.bytes.states = { CByteState::Available, CByteState::Available };
            AddRows (text, text, typed, 0, rows);
            return;
        }
    }

    row.path     = text;
    row.name     = text;
    row.typeName = evaluator.GetTypeName (value);
    row.value    = value.kind == CValue::Kind::Integer ? std::to_string (value.number)
                 : value.kind == CValue::Kind::Pointer ? std::format ("${:04X}", (Word) value.number)
                 :                                       FormatPartialArray (value);
    rows.push_back (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::FormatPartialArray
//
//  An array indexed in some of its dimensions: its elements in braces, a
//  few of them, each formatted by its type when no dimension is left.
//
////////////////////////////////////////////////////////////////////////////////

std::string CWatchEvaluator::FormatPartialArray (const CValue & value) const
{
    constexpr uint32_t   kMaxItems   = 8;
    int                  underlying  = CTypeFormatter::GetUnderlyingType (*m_info, value.type);
    const CType        & type        = m_info->types[underlying];
    uint32_t             count       = type.dimensions[value.skippedDimensions];
    uint32_t             elementSize = CTypeFormatter::GetSize (*m_info, type.target);
    bool                 isLast      = value.skippedDimensions + 1 == type.dimensions.size();
    std::string          text        = "{";



    for (size_t i = value.skippedDimensions + 1; i < type.dimensions.size(); i++)
    {
        elementSize *= type.dimensions[i];
    }

    for (uint32_t i = 0; i < count && i < kMaxItems; i++)
    {
        CValue  element = GetElement (value, i, elementSize, type.target);

        text += (i == 0 ? "" : ", ") + (isLast ? CTypeFormatter::FormatValue (*m_info, type.target, element.bytes, m_lookup) : std::string ("{...}"));
    }

    return text + (count > kMaxItems ? ", ...}" : "}");
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::IsSimplePath
//
//  A path a member or index can follow without parentheses: names,
//  members, arrows, and indexes.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::IsSimplePath (const std::string & path)
{
    std::string  rest = path;
    size_t       at   = 0;



    while ((at = rest.find ("->")) != std::string::npos)
    {
        rest.erase (at, 2);
    }

    return !rest.empty() && rest.find_first_not_of ("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_.[]:$") == std::string::npos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::AddRows
//
//  A struct, union or array with a row for every member or element, each
//  optimized out or not live, is one row with that value and nothing under it.
//  A row at the deepest level listed has nothing under it either, so it is
//  not expandable; a watch of its path lists what it contains.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchEvaluator::AddRows (const std::string & path, const std::string & name, const CValue & value, int depth, std::vector<CWatchRow> & rows)
{
    size_t       first        = rows.size();
    bool         isAllMissing = false;
    std::string  text         = {};



    rows.push_back (MakeRow (path, name, value, depth));

    if (depth >= kMaxDepth)
    {
        rows.back().isExpandable = false;
    }

    if (!rows.back().isExpandable)
    {
        return;
    }

    AddChildRows (path, value, depth + 1, rows);

    isAllMissing = rows.size() > first + 1 &&
               std::ranges::all_of (rows.begin() + (std::ptrdiff_t) first + 1, rows.end(), [depth] (const CWatchRow & row)
               {
                   return row.depth > depth && (row.depth != depth + 1 || row.isMissing);
               });

    if (!isAllMissing || m_info->types[CTypeFormatter::GetUnderlyingType (*m_info, value.type)].kind == CType::Kind::Pointer)
    {
        return;
    }

    text = rows[first + 1].value;

    for (size_t i = first + 2; i < rows.size(); i++)
    {
        text = (rows[i].depth == depth + 1 && rows[i].value != text) ? CTypeFormatter::kpszOptimizedOut : text;
    }

    rows.resize (first + 1);
    rows[first].value        = text;
    rows[first].isMissing    = true;
    rows[first].isExpandable = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::AddChildRows
//
//  A struct's or union's members, an array's elements, and a pointer's
//  target: the members of a struct or union it points to, as `b->x`, or
//  else the one value as `*p`.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchEvaluator::AddChildRows (const std::string & path, const CValue & value, int depth, std::vector<CWatchRow> & rows)
{
    int            underlying  = CTypeFormatter::GetUnderlyingType (*m_info, value.type);
    const CType  & type        = m_info->types[underlying];
    std::string    base        = IsSimplePath (path) ? path : "(" + path + ")";
    uint32_t       count       = 0;
    uint32_t       elementSize = 0;
    CValue         target      = value;
    std::string    error;
    int            targetType  = -1;



    switch (type.kind)
    {
        case CType::Kind::Struct:
        case CType::Kind::Union:
            for (const CMember & member : type.members)
            {
                AddRows (base + "." + member.name, member.name, GetMember (value, member), depth, rows);
            }

            break;

        case CType::Kind::Array:
            if (type.dimensions.size() > 1)
            {
                AddSubarrayRows (base, value, underlying, depth, rows);
                break;
            }

            elementSize = CTypeFormatter::GetElementSize (*m_info, underlying, count);

            for (uint32_t i = 0; type.dimensions.size() == 1 && i < count && i < kMaxElements; i++)
            {
                AddRows (std::format ("{}[{}]", base, i), std::format ("[{}]", i), GetElement (value, i, elementSize, type.target), depth, rows);
            }

            if (type.dimensions.size() == 1)
            {
                AddRestRow (base, count, depth, rows);
            }

            break;

        case CType::Kind::Pointer:
            if (!TryDeref (target, error))
            {
                rows.push_back (MakeErrorRow ("*" + base, error));
                rows.back().depth = depth;
                break;
            }

            targetType = CTypeFormatter::GetUnderlyingType (*m_info, target.type);

            if (targetType >= 0 && (m_info->types[targetType].kind == CType::Kind::Struct || m_info->types[targetType].kind == CType::Kind::Union))
            {
                for (const CMember & member : m_info->types[targetType].members)
                {
                    AddRows (base + "->" + member.name, member.name, GetMember (target, member), depth, rows);
                }

                break;
            }

            AddRows ("*" + base, "*" + base, target, depth, rows);
            break;

        default:
            break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::AddRestRow
//
//  An array of more than kMaxElements has a last row for the elements not
//  listed, so the list does not look like the whole array.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchEvaluator::AddRestRow (const std::string & base, uint32_t count, int depth, std::vector<CWatchRow> & rows) const
{
    CWatchRow  row;



    if (count <= kMaxElements)
    {
        return;
    }

    row.path  = std::format ("{}[{}..{}]", base, kMaxElements, count - 1);
    row.name  = std::format ("[{}..{}]", kMaxElements, count - 1);
    row.value = std::format ("{} more elements. Watch one by its index, as {}[{}].", count - kMaxElements, base, kMaxElements);
    row.depth = depth;
    rows.push_back (row);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::AddSubarrayRows
//
//  The elements of an array of more than one dimension, indexed in the
//  dimensions `value` skips: a row for each subarray, as `[0]`, with its
//  elements under it, down to the elements of the last dimension.
//
////////////////////////////////////////////////////////////////////////////////

void CWatchEvaluator::AddSubarrayRows (const std::string & base, const CValue & value, int underlying, int depth, std::vector<CWatchRow> & rows)
{
    const CType           & type        = m_info->types[underlying];
    CExpressionEvaluator    evaluator (*m_info, *this);
    uint32_t                count       = type.dimensions[value.skippedDimensions];
    uint32_t                elementSize = CTypeFormatter::GetSize (*m_info, type.target);
    bool                    isLast      = value.skippedDimensions + 1 == type.dimensions.size();



    for (size_t i = value.skippedDimensions + 1; i < type.dimensions.size(); i++)
    {
        elementSize *= type.dimensions[i];
    }

    for (uint32_t i = 0; i < count && i < kMaxElements; i++)
    {
        std::string  path = std::format ("{}[{}]", base, i);
        CValue       part = GetElement (value, i, elementSize, isLast ? type.target : value.type);
        CWatchRow    row;



        if (isLast)
        {
            AddRows (path, std::format ("[{}]", i), part, depth, rows);
            continue;
        }

        part.skippedDimensions = value.skippedDimensions + 1;
        row.path               = path;
        row.name               = std::format ("[{}]", i);
        row.depth              = depth;
        row.typeName           = evaluator.GetTypeName (part);
        row.value              = FormatPartialArray (part);
        row.isExpandable       = depth < kMaxDepth;
        row.info               = m_info;
        row.type               = part.type;
        rows.push_back (row);

        if (depth < kMaxDepth)
        {
            AddSubarrayRows (path, part, underlying, depth + 1, rows);
        }
    }

    AddRestRow (base, count, depth, rows);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::MakeRow
//
//  A scalar whose every byte has a target can be edited; one with a byte
//  missing reads as that byte's state, as an error.
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow CWatchEvaluator::MakeRow (const std::string & path, const std::string & name, const CValue & value, int depth) const
{
    CWatchRow  row;
    CMember    bits       = { .type = value.type, .bitOffset = value.bitOffset, .bitSize = value.bitSize };
    bool       isScalar   = !CTypeFormatter::IsExpandable (*m_info, value.type) ||
                            m_info->types[CTypeFormatter::GetUnderlyingType (*m_info, value.type)].kind == CType::Kind::Pointer;
    bool       isTargeted = !value.targets.empty() &&
                            std::ranges::all_of (value.targets, [] (const std::optional<CByteTarget> & target) { return target.has_value(); });



    row.path         = path;
    row.name         = name;
    row.depth        = depth;
    row.typeName     = CTypeFormatter::GetTypeName (*m_info, value.type);
    row.value        = value.bitSize != 0 ? CTypeFormatter::FormatBitField (*m_info, bits, value.bytes)
                                          : CTypeFormatter::FormatValue (*m_info, value.type, value.bytes, m_lookup);
    row.isError      = isScalar && !CTypeFormatter::GetMissingText (value.bytes).empty();
    row.isMissing    = row.isError;
    row.detail       = CTypeFormatter::GetMissingDetail (value.bytes);
    row.isExpandable = CTypeFormatter::IsExpandable (*m_info, value.type) && !row.isError;
    row.info         = m_info;
    row.type         = value.type;
    row.bitOffset    = value.bitOffset;
    row.bitSize      = value.bitSize;

    if (isScalar && isTargeted && !row.isError)
    {
        for (const std::optional<CByteTarget> & target : value.targets)
        {
            row.targets.push_back (*target);
        }

        row.storage = value.bitSize != 0 ? value.bytes.bytes : std::vector<Byte>();
    }

    return row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::MakeErrorRow
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow CWatchEvaluator::MakeErrorRow (const std::string & text, const std::string & error) const
{
    CWatchRow  row;



    row.path    = text;
    row.name    = text;
    row.value   = error;
    row.isError = true;
    return row;
}
