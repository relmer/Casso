#include "Pch.h"

#include "Debugger/CWatchEvaluator.h"
#include "Debugger/CWatchContext.h"
#include "Debugger/CDebug/CDebugInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::CWatchEvaluator
//
////////////////////////////////////////////////////////////////////////////////

CWatchEvaluator::CWatchEvaluator (std::shared_ptr<const CDebugInfo> info, CWatchContext & context, CTypeFormatter::SymbolLookup lookup) :
    m_info    (std::move (info)),
    m_context (context),
    m_lookup  (std::move (lookup))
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
        Value                    value;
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
//  The path's steps apply first, then its leading `*`s, as C binds them.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CWatchRow> CWatchEvaluator::Evaluate (const std::string & text)
{
    Path                    path;
    Value                   value;
    std::string             error;
    std::string             sofar;
    std::vector<CWatchRow>  rows;
    int                     variable = -1;



    if (!TryParsePath (text, path))
    {
        return { MakeErrorRow (text, std::format ("'{}' isn't a C variable", text)) };
    }

    variable = FindVariable (path);

    if (variable < 0 || !TryReadVariable (variable, value))
    {
        return { MakeErrorRow (text, std::format ("'{}' isn't in scope here", path.name)) };
    }

    sofar = path.name;

    for (const PathStep & step : path.steps)
    {
        if (!TryApplyStep (step, value, error))
        {
            return { MakeErrorRow (text, error.empty() ? std::format ("'{}' has no member '{}'", sofar, step.member) : error) };
        }

        sofar += step.kind == PathStep::Kind::Member ? "." + step.member
               : step.kind == PathStep::Kind::Arrow  ? "->" + step.member
               :                                       std::format ("[{}]", step.index);
    }

    for (int i = 0; i < path.derefs; i++)
    {
        if (!TryDeref (value, error))
        {
            return { MakeErrorRow (text, error) };
        }
    }

    AddRows (text, text, value, 0, rows);
    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::IsCPath
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::IsCPath (const CDebugInfo & info, const std::string & text)
{
    Path  path;



    if (!TryParsePath (text, path))
    {
        return false;
    }

    if (!path.file.empty())
    {
        return info.FindGlobal (path.file, path.name) >= 0;
    }

    return std::ranges::any_of (info.variables, [&path] (const CVariable & variable) { return variable.name == path.name; });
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

        if (value < -((int64_t) 1 << (row.bitSize - 1)) || value >= ((int64_t) 1 << row.bitSize))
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
//  CWatchEvaluator::TryParsePath
//
//  `[*...]name{.member|->member|[n]}`, with `name` optionally `file::name`.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryParsePath (const std::string & text, Path & path)
{
    constexpr std::string_view  kFileChars  = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789_./\\-";
    std::string_view            rest        = text;
    size_t                      separator   = 0;
    auto                        isIdStart   = [] (char ch) { return std::isalpha ((unsigned char) ch) || ch == '_'; };
    auto                        takeId      = [&] (std::string & out)
    {
        size_t  length = 0;

        while (length < rest.size() && (isIdStart (rest[length]) || std::isdigit ((unsigned char) rest[length])))
        {
            length++;
        }

        out = std::string (rest.substr (0, length));
        rest.remove_prefix (length);
        return length > 0 && isIdStart (out[0]);
    };



    path = Path();

    while (!rest.empty() && std::isspace ((unsigned char) rest.front())) { rest.remove_prefix (1); }
    while (!rest.empty() && std::isspace ((unsigned char) rest.back()))  { rest.remove_suffix (1); }

    while (rest.starts_with ("*"))
    {
        path.derefs++;
        rest.remove_prefix (1);
    }

    separator = rest.find ("::");

    if (separator != std::string_view::npos)
    {
        path.file = std::string (rest.substr (0, separator));

        if (path.file.empty() || path.file.find_first_not_of (kFileChars) != std::string::npos)
        {
            return false;
        }

        rest.remove_prefix (separator + 2);
    }

    if (!takeId (path.name))
    {
        return false;
    }

    while (!rest.empty())
    {
        PathStep  step;
        size_t    close = 0;

        if (rest.starts_with ("."))
        {
            step.kind = PathStep::Kind::Member;
            rest.remove_prefix (1);
        }
        else if (rest.starts_with ("->"))
        {
            step.kind = PathStep::Kind::Arrow;
            rest.remove_prefix (2);
        }
        else if (rest.starts_with ("["))
        {
            close = rest.find (']');

            if (close == std::string_view::npos ||
                std::from_chars (rest.data() + 1, rest.data() + close, step.index).ptr != rest.data() + close || close == 1)
            {
                return false;
            }

            step.kind = PathStep::Kind::Index;
            rest.remove_prefix (close + 1);
            path.steps.push_back (step);
            continue;
        }
        else
        {
            return false;
        }

        if (!takeId (step.member))
        {
            return false;
        }

        path.steps.push_back (step);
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

int CWatchEvaluator::FindVariable (const Path & path) const
{
    uint32_t          pc    = m_context.GetFrame().pc;
    std::vector<int>  chain = GetFrameChain();
    std::vector<int>  scopes (chain.rbegin(), chain.rend());



    if (!path.file.empty())
    {
        return m_info->FindGlobal (path.file, path.name);
    }

    scopes.push_back (-1);

    for (int scope : scopes)
    {
        std::vector<int>  variables = m_info->GetVariablesInScopeAt (pc, scope);

        for (auto it = variables.rbegin(); it != variables.rend(); ++it)
        {
            if (m_info->variables[*it].name == path.name)
            {
                return *it;
            }
        }
    }

    return m_info->FindGlobal (path.name);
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

bool CWatchEvaluator::TryReadVariable (int variable, Value & value)
{
    HRESULT            hr   = S_OK;
    const CVariable  & v    = m_info->variables[variable];
    uint32_t           size = CTypeFormatter::GetSize (*m_info, v.type);



    value      = Value();
    value.type = v.type;

    hr = m_context.Read (v.location, size, value.bytes);
    CHR (hr);

    m_context.GetByteTargets (v.location, size, value.targets);

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryApplyStep
//
//  `error` is left empty for a member that doesn't exist, and the caller
//  writes the message with the path that has no such member.
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryApplyStep (const PathStep & step, Value & value, std::string & error)
{
    int            underlying  = -1;
    uint32_t       count       = 0;
    uint32_t       elementSize = 0;
    Word           address     = 0;
    const CType  * type        = nullptr;



    error.clear();

    if (step.kind == PathStep::Kind::Arrow && !TryDeref (value, error))
    {
        return false;
    }

    underlying = CTypeFormatter::GetUnderlyingType (*m_info, value.type);
    type       = underlying >= 0 ? &m_info->types[underlying] : nullptr;

    if (step.kind != PathStep::Kind::Index)
    {
        if (type == nullptr || (type->kind != CType::Kind::Struct && type->kind != CType::Kind::Union))
        {
            return false;
        }

        for (const CMember & member : type->members)
        {
            if (member.name == step.member)
            {
                value = GetMember (value, member);
                return true;
            }
        }

        return false;
    }

    if (type != nullptr && type->kind == CType::Kind::Array && type->dimensions.size() == 1)
    {
        elementSize = CTypeFormatter::GetElementSize (*m_info, underlying, count);

        if (count != 0 && step.index >= count)
        {
            error = std::format ("Index {} is past the end of the array.", step.index);
            return false;
        }

        value = GetElement (value, step.index, elementSize, type->target);
        return true;
    }

    if (type != nullptr && type->kind == CType::Kind::Pointer)
    {
        error = CTypeFormatter::GetMissingText (value.bytes);

        if (!error.empty())
        {
            return false;
        }

        if (value.bytes.bytes.size() < sizeof (Word))
        {
            return false;
        }

        address = (Word) (value.bytes.bytes[0] | (value.bytes.bytes[1] << kBitsPerByte));
        address = (Word) (address + step.index * CTypeFormatter::GetSize (*m_info, type->target));
        return TryReadMemory (address, type->target, value, error);
    }

    error = "Only an array or a pointer can be indexed.";
    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryDeref
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryDeref (Value & value, std::string & error)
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

    return TryReadMemory (address, target, value, error);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CWatchEvaluator::TryReadMemory
//
////////////////////////////////////////////////////////////////////////////////

bool CWatchEvaluator::TryReadMemory (Word address, int type, Value & value, std::string & error)
{
    uint32_t  size = CTypeFormatter::GetSize (*m_info, type);
    Byte      byte = 0;



    value      = Value();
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

CWatchEvaluator::Value CWatchEvaluator::GetMember (const Value & value, const CMember & member) const
{
    uint32_t  size = member.bitSize != 0 ? (member.bitOffset + member.bitSize + kBitsPerByte - 1) / kBitsPerByte
                                         : CTypeFormatter::GetSize (*m_info, member.type);
    Value     part;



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

CWatchEvaluator::Value CWatchEvaluator::GetElement (const Value & value, uint32_t index, uint32_t elementSize, int elementType) const
{
    Value     part;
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
//  CWatchEvaluator::AddRows
//
////////////////////////////////////////////////////////////////////////////////

void CWatchEvaluator::AddRows (const std::string & path, const std::string & name, const Value & value, int depth, std::vector<CWatchRow> & rows)
{
    rows.push_back (MakeRow (path, name, value, depth));

    if (rows.back().isExpandable && depth < kMaxDepth)
    {
        AddChildRows (path, value, depth + 1, rows);
    }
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

void CWatchEvaluator::AddChildRows (const std::string & path, const Value & value, int depth, std::vector<CWatchRow> & rows)
{
    int            underlying  = CTypeFormatter::GetUnderlyingType (*m_info, value.type);
    const CType  & type        = m_info->types[underlying];
    std::string    base        = path.starts_with ("*") ? "(" + path + ")" : path;
    uint32_t       count       = 0;
    uint32_t       elementSize = 0;
    Value          target      = value;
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
            elementSize = CTypeFormatter::GetElementSize (*m_info, underlying, count);

            for (uint32_t i = 0; type.dimensions.size() == 1 && i < count && i < kMaxElements; i++)
            {
                AddRows (std::format ("{}[{}]", base, i), std::format ("[{}]", i), GetElement (value, i, elementSize, type.target), depth, rows);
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
//  CWatchEvaluator::MakeRow
//
//  A scalar whose every byte has a target can be edited; one with a byte
//  missing reads as that byte's state, as an error.
//
////////////////////////////////////////////////////////////////////////////////

CWatchRow CWatchEvaluator::MakeRow (const std::string & path, const std::string & name, const Value & value, int depth) const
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
