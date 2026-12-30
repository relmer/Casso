#include "Pch.h"

#include "Debugger/Pascal/PascalDeclarations.h"
#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalScope::FindVariable
//
//  By the characters of the identifier that the compiler reads. A variable with the
//  user's label is found by the decompiler's identifier too, so a watch goes on
//  after a label is added.
//
////////////////////////////////////////////////////////////////////////////////

const PascalVariable * PascalScope::FindVariable (std::string_view wanted) const
{
    std::string  significant = PascalTokenizer::GetSignificant (wanted);
    auto         found       = std::ranges::find_if (variables, [&significant] (const PascalVariable & each) { return PascalTokenizer::GetSignificant (each.identifier) == significant; });



    if (found == variables.end())
    {
        found = std::ranges::find_if (variables, [&significant] (const PascalVariable & each) { return !each.generated.empty() && PascalTokenizer::GetSignificant (each.generated) == significant; });
    }

    return (found != variables.end()) ? &*found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarations::GetChain
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> PascalDeclarations::GetChain (int scope) const
{
    std::vector<int>  chain;



    //  A parent has a lower index than its procedures.
    while (scope >= 0 && scope < (int) scopes.size())
    {
        chain.push_back (scope);
        scope = scopes[(size_t) scope].parent;
    }

    chain.insert (chain.end(), extraScopes.begin(), extraScopes.end());
    return chain;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarations::FindScope
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarations::FindScope (int segment, int procedure) const
{
    auto  found = std::ranges::find_if (scopes, [=] (const PascalScope & each) { return each.segment == segment && each.procedure == procedure; });



    return (found != scopes.end()) ? (int) (found - scopes.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarations::FindVariable
//
//  A function's identifier is its result only in the function itself. The scope
//  that finds it is the function's, so a nested procedure finds it too, as the
//  compiler does for an assignment.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<PascalDeclarations::Found> PascalDeclarations::FindVariable (int scope, std::string_view identifier) const
{
    std::string  significant = PascalTokenizer::GetSignificant (identifier);



    for (int each : GetChain (scope))
    {
        const PascalScope     & in       = scopes[(size_t) each];
        const PascalVariable  * variable = in.FindVariable (identifier);



        if (variable != nullptr)
        {
            return Found { &in, variable };
        }

        if (in.constants.contains (significant) || in.types.contains (significant))
        {
            break;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarations::FindConstant
//
////////////////////////////////////////////////////////////////////////////////

const PascalConstant * PascalDeclarations::FindConstant (int scope, std::string_view identifier) const
{
    static const std::map<std::string, PascalConstant, std::less<>>  kPredeclared =
    {
        { "FALSE",  { PascalConstant::Kind::Ordinal, PascalTypes::kBoolean, 0 } },
        { "TRUE",   { PascalConstant::Kind::Ordinal, PascalTypes::kBoolean, 1 } },
        { "MAXINT", { PascalConstant::Kind::Ordinal, PascalTypes::kInteger, INT16_MAX } },
    };
    std::string  significant = PascalTokenizer::GetSignificant (identifier);
    auto         predeclared = kPredeclared.find (significant);



    for (int each : GetChain (scope))
    {
        auto  found = scopes[(size_t) each].constants.find (significant);



        if (found != scopes[(size_t) each].constants.end())
        {
            return &found->second;
        }
    }

    return (predeclared != kPredeclared.end()) ? &predeclared->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarations::FindType
//
////////////////////////////////////////////////////////////////////////////////

int PascalDeclarations::FindType (int scope, std::string_view identifier) const
{
    static constexpr int  kPredeclared[] = { PascalTypes::kInteger, PascalTypes::kReal, PascalTypes::kBoolean, PascalTypes::kChar,
                                             PascalTypes::kString,  PascalTypes::kText, PascalTypes::kInteractive };
    std::string           significant    = PascalTokenizer::GetSignificant (identifier);



    for (int each : GetChain (scope))
    {
        auto  found = scopes[(size_t) each].types.find (significant);



        if (found != scopes[(size_t) each].types.end())
        {
            return found->second;
        }
    }

    for (int type : kPredeclared)
    {
        if (PascalTokenizer::GetSignificant (types.Get (type).identifier) == significant)
        {
            return type;
        }
    }

    return -1;
}
