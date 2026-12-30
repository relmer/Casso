#include "Pch.h"

#include "Debugger/Pascal/PascalUnitPlacer.h"

#include "Debugger/Pascal/PascalCodeImage.h"
#include "Debugger/Pascal/PascalTokenizer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer::IsSameCode
//
//  Every byte but those of the words the Linker changes.
//
////////////////////////////////////////////////////////////////////////////////

bool PascalUnitPlacer::IsSameCode (const PascalCodeSegment & linked, const PascalCodeSegment & unit)
{
    std::vector<Byte>  bytes = linked.bytes;



    if (unit.variables.empty() || linked.bytes.size() != unit.bytes.size())
    {
        return false;
    }

    for (const PascalCodeSegment::Variable & variable : unit.variables)
    {
        for (size_t at : variable.operands)
        {
            bytes[at]     = unit.bytes[at];
            bytes[at + 1] = unit.bytes[at + 1];
        }
    }

    //  The Linker can change the segment's number, in the word at the end.
    bytes[bytes.size() - 2] = unit.bytes[unit.bytes.size() - 2];

    return bytes == unit.bytes;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer::ReadWord
//
//  The operand of two bytes, which every reference to a variable of a unit has.
//
////////////////////////////////////////////////////////////////////////////////

int PascalUnitPlacer::ReadWord (const PascalCodeSegment & segment, size_t at)
{
    constexpr int  kHighBits = 0x7F;
    constexpr int  kHighByte = 0x100;



    return (segment.bytes[at] & kHighBits) * kHighByte + segment.bytes[at + 1];
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer::ReadWords
//
//  The unit's code has the distance from the variable's first word, as for a field.
//
////////////////////////////////////////////////////////////////////////////////

PascalUnitPlacer::Words PascalUnitPlacer::ReadWords (const PascalCodeSegment & linked, const PascalCodeSegment & unit)
{
    Words  words;



    for (const PascalCodeSegment::Variable & variable : unit.variables)
    {
        if (!variable.operands.empty())
        {
            words[PascalTokenizer::GetSignificant (variable.identifier)] = ReadWord (linked, variable.operands.front()) - ReadWord (unit, variable.operands.front());
        }
    }

    return words;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer::FindShift
//
//  How far the interface's variables were moved, from one of them that the code uses.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> PascalUnitPlacer::FindShift (const PascalScope & scope, const Words & words)
{
    for (size_t i = 0; i < scope.interfaceCount; i++)
    {
        auto  found = words.find (PascalTokenizer::GetSignificant (scope.variables[i].identifier));

        if (found != words.end())
        {
            return found->second - scope.variables[i].offset;
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer::FindShift
//
//  From the copy of the interface in the listing of the program that uses it.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> PascalUnitPlacer::FindShift (const PascalScope & scope, const PascalDeclarations & program, int segment)
{
    for (int each : program.extraScopes)
    {
        const PascalScope  & copy = program.scopes[(size_t) each];

        for (size_t i = 0; copy.segment == segment && i < scope.interfaceCount; i++)
        {
            const PascalVariable  * variable = copy.FindVariable (scope.variables[i].identifier);

            if (variable != nullptr && variable->isPlaced)
            {
                return variable->offset - scope.variables[i].offset;
            }
        }
    }

    return std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalUnitPlacer::Place
//
////////////////////////////////////////////////////////////////////////////////

PascalDeclarations PascalUnitPlacer::Place (
    const PascalDeclarations   & declarations,
    int                          segment,
    const PascalCodeSegment    & linked,
    const PascalCodeSegment    * unit,
    const PascalDeclarations   * program)
{
    PascalDeclarations  placed = declarations;
    int                 at     = placed.FindScope (segment, 1);
    Words               words;
    std::optional<int>  shift;



    if (at < 0)
    {
        return placed;
    }

    PascalScope  & scope = placed.scopes[(size_t) at];

    if (unit != nullptr)
    {
        words = ReadWords (linked, *unit);
        shift = FindShift (scope, words);
    }

    if (!shift.has_value() && program != nullptr)
    {
        shift = FindShift (scope, *program, linked.number);
    }

    for (size_t i = 0; i < scope.variables.size(); i++)
    {
        PascalVariable  & variable = scope.variables[i];
        auto              found    = words.find (PascalTokenizer::GetSignificant (variable.identifier));

        if (i < scope.interfaceCount)
        {
            variable.isPlaced = shift.has_value();
            variable.offset  += shift.value_or (0);
        }
        else
        {
            variable.isPlaced = found != words.end();
            variable.offset   = variable.isPlaced ? found->second : variable.offset;
        }
    }

    return placed;
}
