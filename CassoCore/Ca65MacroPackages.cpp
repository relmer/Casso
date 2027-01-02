#include "Pch.h"

#include "Ca65MacroPackages.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::Find
//
//  The other packages of ca65 are for machines that Casso does not have.
//
////////////////////////////////////////////////////////////////////////////////

const std::string * Ca65MacroPackages::Find (const std::string & name)
{
    static const std::map<std::string, std::string>  s_kPackages =
    {
        { "apple2",     MakeApple2()     },
        { "cpu",        MakeCpu()        },
        { "generic",    MakeGeneric()    },
        { "longbranch", MakeLongBranch() },
        { "module",     MakeModule()     },
    };
    std::map<std::string, std::string>::const_iterator  found = s_kPackages.find (name);



    return found != s_kPackages.end() ? &found->second : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::MakeCpu
//
//  The constants of this package are always defined.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65MacroPackages::MakeCpu()
{
    return ".warning \"The cpu package is not needed. Its constants are always defined\"\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::MakeGeneric
//
//  Each macro is on the same lines and at the same columns as in ca65's file, so
//  the debug info is the same.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65MacroPackages::MakeGeneric()
{
    return R"(
; A = A + the operand
.macro add value, index
        clc
        .ifnblank index
                adc value, index
        .else
                adc value
        .endif
.endmacro

; A = A - the operand
.macro sub value, index
        sec
        .ifnblank index
                sbc value, index
        .else
                sbc value
        .endif
.endmacro

; Unsigned: A >= the operand
.macro bge target
        bcs target
.endmacro

; Unsigned: A < the operand
.macro blt target
        bcc target
.endmacro

; Unsigned: A > the operand
.macro bgt target
        beq * + 4
        bcs target
.endmacro

; Unsigned: A <= the operand
.macro ble target
        beq target
        bcc target
.endmacro

; The result is not zero
.macro bnz target
        bne target
.endmacro

; The result is zero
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
//  reversed branch over a JMP otherwise. Each macro is on the same lines and
//  at the same columns as in ca65's file.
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
        text += std::format (R"(.macro j{0} target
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





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages::MakeModule
//
//  For the header of a cc65 driver. The driver is loaded at run time, so its
//  header has a segment. With DYN_DRV = 0 the driver is linked in, and its
//  header is a label in DATA.
//
////////////////////////////////////////////////////////////////////////////////

std::string Ca65MacroPackages::MakeModule()
{
    return R"(.ifndef DYN_DRV
DYN_DRV = 1
.endif

.macro module_header label
    .if DYN_DRV
        .segment "HEADER"
    .else
        .data
        .export label
        label:
    .endif
.endmacro
)";
}
