#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IsInRanges
//
////////////////////////////////////////////////////////////////////////////////

bool CDebugInfo::IsInRanges (const std::vector<CAddressRange> & ranges, uint32_t pc)
{
    return std::any_of (ranges.begin(), ranges.end(), [pc] (const CAddressRange & r) { return pc >= r.begin && pc < r.end; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindFunctionAt
//
////////////////////////////////////////////////////////////////////////////////

int CDebugInfo::FindFunctionAt (uint32_t pc) const
{
    for (size_t i = 0; i < functions.size(); i++)
    {
        if (IsInRanges (functions[i].ranges, pc))
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetInlineChainAt
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> CDebugInfo::GetInlineChainAt (uint32_t pc) const
{
    std::vector<int>  chain;
    int               function = FindFunctionAt (pc);



    if (function >= 0 && functions[function].block >= 0)
    {
        CollectChain (blocks[functions[function].block], pc, chain);
    }

    return chain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CollectChain
//
//  The inlined calls on the path to the PC through a block and its children.
//
////////////////////////////////////////////////////////////////////////////////

void CDebugInfo::CollectChain (const CBlock & block, uint32_t pc, std::vector<int> & chain) const
{
    for (int call : block.inlinedCalls)
    {
        if (IsInRanges (inlinedCalls[call].ranges, pc))
        {
            chain.push_back (call);

            if (inlinedCalls[call].block >= 0)
            {
                CollectChain (blocks[inlinedCalls[call].block], pc, chain);
            }

            return;
        }
    }

    for (int child : block.blocks)
    {
        if (blocks[child].ranges.empty() || IsInRanges (blocks[child].ranges, pc))
        {
            CollectChain (blocks[child], pc, chain);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetVariablesInScopeAt
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> CDebugInfo::GetVariablesInScopeAt (uint32_t pc, int inlinedCall) const
{
    std::vector<int>  out;
    int               block    = -1;
    int               function = -1;



    if (inlinedCall >= 0 && inlinedCall < (int) inlinedCalls.size())
    {
        out   = inlinedCalls[inlinedCall].parameters;
        block = inlinedCalls[inlinedCall].block;
    }
    else if (inlinedCall < 0)
    {
        function = FindFunctionAt (pc);

        if (function >= 0)
        {
            out   = functions[function].parameters;
            block = functions[function].block;
        }
    }

    if (block >= 0)
    {
        CollectVariables (blocks[block], pc, out);
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CollectVariables
//
//  A block's variables, then those of each child block containing the PC. A
//  block without ranges is in scope wherever its parent is.
//
////////////////////////////////////////////////////////////////////////////////

void CDebugInfo::CollectVariables (const CBlock & block, uint32_t pc, std::vector<int> & out) const
{
    out.insert (out.end(), block.variables.begin(), block.variables.end());

    for (int child : block.blocks)
    {
        if (blocks[child].ranges.empty() || IsInRanges (blocks[child].ranges, pc))
        {
            CollectVariables (blocks[child], pc, out);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindGlobal
//
////////////////////////////////////////////////////////////////////////////////

int CDebugInfo::FindGlobal (std::string_view name) const
{
    int  fallback = -1;



    for (size_t i = 0; i < variables.size(); i++)
    {
        const CVariable  & v = variables[i];

        if (v.name != name || (v.scope != CVariableScope::Global && v.scope != CVariableScope::FileStatic))
        {
            continue;
        }

        if (v.scope == CVariableScope::Global)
        {
            return (int) i;
        }

        if (fallback < 0)
        {
            fallback = (int) i;
        }
    }

    return fallback;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindGlobal
//
////////////////////////////////////////////////////////////////////////////////

int CDebugInfo::FindGlobal (std::string_view file, std::string_view name) const
{
    for (const CCompilationUnit & unit : units)
    {
        if (!IsSameFile (unit.name, file))
        {
            continue;
        }

        for (int global : unit.globals)
        {
            if (variables[global].name == name)
            {
                return global;
            }
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSameFile
//
//  Whether a unit's path is `file`, compared without case, or ends in it after
//  a path separator.
//
////////////////////////////////////////////////////////////////////////////////

bool CDebugInfo::IsSameFile (std::string_view path, std::string_view file)
{
    auto  equalNoCase = [] (char a, char b) { return std::tolower ((unsigned char) a) == std::tolower ((unsigned char) b); };
    bool  isEndMatch  = false;
    char  before      = 0;



    if (file.empty() || path.size() < file.size())
    {
        return false;
    }

    isEndMatch = std::equal (file.rbegin(), file.rend(), path.rbegin(), equalNoCase);

    if (!isEndMatch)
    {
        return false;
    }

    if (path.size() == file.size())
    {
        return true;
    }

    before = path[path.size() - file.size() - 1];
    return before == '/' || before == '\\';
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindType
//
////////////////////////////////////////////////////////////////////////////////

int CDebugInfo::FindType (std::string_view name) const
{
    for (size_t i = 0; i < types.size(); i++)
    {
        if (types[i].name == name)
        {
            return (int) i;
        }
    }

    return -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FindType
//
////////////////////////////////////////////////////////////////////////////////

int CDebugInfo::FindType (std::string_view name, CType::Kind kind) const
{
    for (size_t i = 0; i < types.size(); i++)
    {
        if (types[i].name == name && types[i].kind == kind)
        {
            return (int) i;
        }
    }

    return -1;
}
