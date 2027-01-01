#pragma once

#include "Debugger/Pascal/PCodeEffect.h"
#include "Debugger/Pascal/PascalPlace.h"

class PascalWatchContext;





////////////////////////////////////////////////////////////////////////////////
//
//  PCodeEffectText
//
//  A p-code instruction's inputs and result, as text: a variable by its
//  identifier, and a word of the frame or of the stack by its number, as in the
//  Autos pane. A value from a variable, or for one, is written as the variable's
//  type has it.
//
////////////////////////////////////////////////////////////////////////////////

class PCodeEffectText
{
public:
    static std::string  FormatInputs (const PascalWatchContext & context, const PCodeEffect::Result & effect);
    static std::string  FormatResult (const PascalWatchContext & context, const PCodeEffect::Result & effect);

private:
    //  A call can have more parameters than a row has room for.
    static constexpr size_t  kMaxValues = 6;
    static constexpr size_t  kMaxWords  = 8;

    static std::string  FormatValues (const PascalWatchContext & context, const std::vector<PCodeEffect::Value> & values);
    static std::string  FormatLabel  (const PascalWatchContext & context, const PCodeEffect::Value & value);
    static std::string  FormatWords  (const PascalWatchContext & context, const PCodeEffect::Value & value);
    static std::string  FormatByte   (Word value);

    //  The variable that is at an address and is as many words, if there is one.
    static std::optional<PascalPlace>  FindWhole (const PascalWatchContext & context, Word address, size_t words);
};
