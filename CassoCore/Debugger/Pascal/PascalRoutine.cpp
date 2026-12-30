#include "Pch.h"

#include "Debugger/Pascal/PascalRoutine.h"





static constexpr PascalRoutine  s_kRoutines[] =
{
    { "ABS",            PascalValueClass::Word,         { PascalValueClass::Word } },
    { "SQR",            PascalValueClass::Word,         { PascalValueClass::Word } },
    { "TRUNC",          PascalValueClass::Integer,      { PascalValueClass::Real } },
    { "ROUND",          PascalValueClass::Integer,      { PascalValueClass::Real } },
    { "SIN",            PascalValueClass::Real,         { PascalValueClass::Real } },
    { "COS",            PascalValueClass::Real,         { PascalValueClass::Real } },
    { "LOG",            PascalValueClass::Real,         { PascalValueClass::Real } },
    { "ATAN",           PascalValueClass::Real,         { PascalValueClass::Real } },
    { "LN",             PascalValueClass::Real,         { PascalValueClass::Real } },
    { "EXP",            PascalValueClass::Real,         { PascalValueClass::Real } },
    { "SQRT",           PascalValueClass::Real,         { PascalValueClass::Real } },
    { "PWROFTEN",       PascalValueClass::Real,         { PascalValueClass::Integer } },
    { "LENGTH",         PascalValueClass::Integer,      { PascalValueClass::String } },
    { "POS",            PascalValueClass::Integer,      { PascalValueClass::String, PascalValueClass::String } },
    { "COPY",           PascalValueClass::String,       { PascalValueClass::String, PascalValueClass::Integer, PascalValueClass::Integer } },
    { "CONCAT",         PascalValueClass::String,       { PascalValueClass::String } },
    { "DELETE",         PascalValueClass::None,         { PascalValueClass::String, PascalValueClass::Integer, PascalValueClass::Integer } },
    { "INSERT",         PascalValueClass::None,         { PascalValueClass::String, PascalValueClass::String, PascalValueClass::Integer } },
    { "STR",            PascalValueClass::None,         { PascalValueClass::LongInteger, PascalValueClass::String } },
    { "SCAN",           PascalValueClass::Integer,      { PascalValueClass::Integer, PascalValueClass::Char, PascalValueClass::Variable } },
    { "FILLCHAR",       PascalValueClass::None,         { PascalValueClass::Variable, PascalValueClass::Integer, PascalValueClass::Word } },
    { "MOVELEFT",       PascalValueClass::None,         { PascalValueClass::Variable, PascalValueClass::Variable, PascalValueClass::Integer } },
    { "MOVERIGHT",      PascalValueClass::None,         { PascalValueClass::Variable, PascalValueClass::Variable, PascalValueClass::Integer } },
    { "IDSEARCH",       PascalValueClass::None,         { PascalValueClass::Variable, PascalValueClass::Variable } },
    { "TREESEARCH",     PascalValueClass::Integer,      { PascalValueClass::Pointer, PascalValueClass::Variable, PascalValueClass::PackedChars } },
    { "MEMAVAIL",       PascalValueClass::Integer,      { } },
    { "IORESULT",       PascalValueClass::Integer,      { } },
    { "NEW",            PascalValueClass::None,         { PascalValueClass::Pointer } },
    { "MARK",           PascalValueClass::None,         { PascalValueClass::Pointer } },
    { "RELEASE",        PascalValueClass::None,         { PascalValueClass::Pointer } },
    { "HALT",           PascalValueClass::None,         { } },
    { "EXIT",           PascalValueClass::None,         { } },
    { "TIME",           PascalValueClass::None,         { PascalValueClass::Integer, PascalValueClass::Integer } },
    { "GOTOXY",         PascalValueClass::None,         { PascalValueClass::Integer, PascalValueClass::Integer } },
    { "UNITCLEAR",      PascalValueClass::None,         { PascalValueClass::Integer } },
    { "UNITWAIT",       PascalValueClass::None,         { PascalValueClass::Integer } },
    { "UNITBUSY",       PascalValueClass::Boolean,      { PascalValueClass::Integer } },
    { "UNITSTATUS",     PascalValueClass::None,         { PascalValueClass::Integer, PascalValueClass::Variable, PascalValueClass::Integer } },
    { "UNITREAD",       PascalValueClass::None,         { PascalValueClass::Integer, PascalValueClass::Variable, PascalValueClass::Integer, PascalValueClass::Integer, PascalValueClass::Integer } },
    { "UNITWRITE",      PascalValueClass::None,         { PascalValueClass::Integer, PascalValueClass::Variable, PascalValueClass::Integer, PascalValueClass::Integer, PascalValueClass::Integer } },
    { "BLOCKREAD",      PascalValueClass::Integer,      { PascalValueClass::File, PascalValueClass::Variable, PascalValueClass::Integer, PascalValueClass::Integer } },
    { "BLOCKWRITE",     PascalValueClass::Integer,      { PascalValueClass::File, PascalValueClass::Variable, PascalValueClass::Integer, PascalValueClass::Integer } },
    { "RESET",          PascalValueClass::None,         { PascalValueClass::File, PascalValueClass::String } },
    { "REWRITE",        PascalValueClass::None,         { PascalValueClass::File, PascalValueClass::String } },
    { "CLOSE",          PascalValueClass::None,         { PascalValueClass::File } },
    { "SEEK",           PascalValueClass::None,         { PascalValueClass::File, PascalValueClass::Integer } },
    { "GET",            PascalValueClass::None,         { PascalValueClass::File } },
    { "PUT",            PascalValueClass::None,         { PascalValueClass::File } },
    { "PAGE",           PascalValueClass::None,         { PascalValueClass::File } },
    { "EOF",            PascalValueClass::Boolean,      { PascalValueClass::File } },
    { "EOLN",           PascalValueClass::Boolean,      { PascalValueClass::File } },
    { "IOCHECK",        PascalValueClass::None,         { } },
    { "LOADSEGMENT",    PascalValueClass::None,         { PascalValueClass::Integer } },
    { "RELEASESEGMENT", PascalValueClass::None,         { PascalValueClass::Integer } },
    { "FINIT",          PascalValueClass::None,         { PascalValueClass::File, PascalValueClass::Variable, PascalValueClass::Integer } },
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalRoutine::Find
//
////////////////////////////////////////////////////////////////////////////////

const PascalRoutine * PascalRoutine::Find (std::string_view identifier)
{
    const PascalRoutine  * found = std::ranges::find_if (s_kRoutines, [=] (const PascalRoutine & routine) { return identifier == routine.identifier; });



    return (found != std::end (s_kRoutines)) ? found : nullptr;
}
