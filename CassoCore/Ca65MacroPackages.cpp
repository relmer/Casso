#include "Pch.h"

#include "Ca65MacroPackages.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::Find
//
//  cpu is empty: its constants are always defined.
//
////////////////////////////////////////////////////////////////////////////////

const std::string * Ca65MacroPackages::Find (const std::string & name)
{
    static const std::map<std::string, std::string>  s_kPackages =
    {
        { "apple2",     MakeApple2()     },
        { "cpu",        {}               },
        { "generic",    MakeGeneric()    },
        { "longbranch", MakeLongBranch() },
    };
    std::map<std::string, std::string>::const_iterator  found = s_kPackages.find (name);



    return found != s_kPackages.end() ? &found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::MakeGeneric
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65MacroPackages::MakeGeneric()
{
    return R"(
.macro add value, index
    clc
    .ifblank index
        adc value
    .else
        adc value, index
    .endif
.endmacro

.macro sub value, index
    sec
    .ifblank index
        sbc value
    .else
        sbc value, index
    .endif
.endmacro

.macro bge target
    bcs target
.endmacro

.macro blt target
    bcc target
.endmacro

.macro bgt target
    beq * + 4
    bcs target
.endmacro

.macro ble target
    beq target
    bcc target
.endmacro

.macro bnz target
    bne target
.endmacro

.macro bze target
    beq target
.endmacro
)";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::MakeLongBranch
//
//  Each macro is a branch when the target is behind it and in range, and a
//  reversed branch over a JMP otherwise.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65MacroPackages::MakeLongBranch()
{
    struct Pair
    {
        const char  * condition;
        const char  * opposite;
    };

    static constexpr Pair  s_kPairs[] =
    {
        { "eq", "ne" }, { "ne", "eq" }, { "mi", "pl" }, { "pl", "mi" },
        { "cs", "cc" }, { "cc", "cs" }, { "vs", "vc" }, { "vc", "vs" },
    };

    std::string  text;



    for (const Pair & pair : s_kPairs)
    {
        text += std::format (R"(
.macro j{0} target
    .if .match (target, 0)
        b{1} * + 5
        jmp target
    .elseif .defined (target) .and .const ((* - 2) - (target)) .and ((* + 2) - (target) <= 127)
        b{0} target
    .else
        b{1} * + 5
        jmp target
    .endif
.endmacro
)", pair.condition, pair.opposite);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::MakeApple2
//
//  scrcode emits strings and characters as normal text for the Apple II screen,
//  which has the high bit set.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65MacroPackages::MakeApple2()
{
    return R"(
.macro _scrcode code
    .if code < 256
        .byte code + 128
    .else
        .error "scrcode: the character is out of range"
    .endif
.endmacro

.macro scrcode first, a2, a3, a4, a5, a6, a7, a8, a9
    .ifblank first
        .exitmacro
    .endif

    .if .match ({first}, "")
        .repeat .strlen (first), position
            _scrcode {.strat (first, position)}
        .endrepeat
    .else
        _scrcode first
    .endif

    scrcode a2, a3, a4, a5, a6, a7, a8, a9
.endmacro
)";
}
