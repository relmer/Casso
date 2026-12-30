#pragma once

#include "Debugger/Pascal/PascalType.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalConstant
//
////////////////////////////////////////////////////////////////////////////////

struct PascalConstant
{
    enum class Kind
    {
        Ordinal,         // `ordinal` of `type`
        Real,
        String,
        LongInteger,     // `text` has its sign and digits
    };

    Kind         kind    = Kind::Ordinal;
    int          type    = PascalTypes::kUnknown;
    int          ordinal = 0;
    double       real    = 0;
    std::string  text;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalVariable
//
//  A variable and the word of its procedure's frame it starts at. The words are
//  counted from 1, parameters first, as in a listing. A structured value
//  parameter is an address, which the procedure's first instructions copy the
//  value from: `source` is the word with the address, and `offset` is the copy.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalVariable
{
    std::string  identifier;
    int          type          = PascalTypes::kUnknown;
    int          offset        = 0;
    int          source        = 0;         // 0 for one that isn't copied
    bool         isParameter   = false;
    bool         isByReference = false;     // a VAR parameter: the word has the address of the variable
    bool         isResult      = false;     // a function's result, with the function's identifier
    bool         isPlaced      = true;      // false for one of a unit, when where the program has it isn't known
    std::string  generated;                 // for one with the user's label, the decompiler's identifier

    bool  operator== (const PascalVariable & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalScope
//
//  The declarations of a procedure, a program, or a unit's interface. A constant
//  or a type is by the characters of its identifier that the compiler reads.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalScope
{
    int                                    segment        = 0;
    int                                    procedure      = 0;
    int                                    parent         = -1;   // the scope it is declared in, or -1
    bool                                   isGlobal       = false;   // the variables are words from BASE
    std::string                            identifier;
    std::vector<PascalVariable>            variables;   // a result, the parameters in order, and then the locals
    std::map<std::string, PascalConstant>  constants;
    std::map<std::string, int>             types;
    int                                    parameterSize  = 0;   // in words
    int                                    dataSize       = 0;   // the words after the parameters
    size_t                                 interfaceCount = 0;   // of a unit: how many of the variables are before IMPLEMENTATION

    const PascalVariable *  FindVariable (std::string_view identifier) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDeclarations
//
//  The variables, types, and constants of a program or a unit. A lookup by
//  identifier goes from a procedure's scope out to the program's.
//
////////////////////////////////////////////////////////////////////////////////

class PascalDeclarations
{
public:

    struct Found
    {
        const PascalScope     * scope    = nullptr;
        const PascalVariable  * variable = nullptr;
    };

    PascalTypes               types;
    std::vector<PascalScope>  scopes;
    std::vector<int>          extraScopes;     // the interfaces of the units a program uses
    std::vector<std::string>  problems;        // what a declaration has that Casso doesn't read, with its line

    bool                    IsEmpty       () const { return scopes.empty(); }
    int                     FindScope     (int segment, int procedure) const;     // -1 for none
    std::optional<Found>    FindVariable  (int scope, std::string_view identifier) const;
    const PascalConstant *  FindConstant  (int scope, std::string_view identifier) const;
    int                     FindType      (int scope, std::string_view identifier) const;     // -1 for none

private:

    //  The scopes to look in, the innermost first.
    std::vector<int>  GetChain (int scope) const;
};
