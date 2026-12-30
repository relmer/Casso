#include "Pch.h"

#include "Debugger/Pascal/PascalLibrary.h"





using Class = PascalValueClass;





static constexpr PascalLibraryRoutine  s_kRoutines[] =
{
    { 20,  2, "TURTLEGRAPHICS",    "INITTURTLE",  Class::None,    { } },
    { 20,  3, "TURTLEGRAPHICS",    "TURN",        Class::None,    { Class::Integer } },
    { 20,  4, "TURTLEGRAPHICS",    "TURNTO",      Class::None,    { Class::Integer } },
    { 20,  5, "TURTLEGRAPHICS",    "MOVE",        Class::None,    { Class::Integer } },
    { 20,  6, "TURTLEGRAPHICS",    "MOVETO",      Class::None,    { Class::Integer, Class::Integer } },
    { 20,  7, "TURTLEGRAPHICS",    "PENCOLOR",    Class::None,    { Class::Color } },
    { 20,  8, "TURTLEGRAPHICS",    "TEXTMODE",    Class::None,    { } },
    { 20,  9, "TURTLEGRAPHICS",    "GRAFMODE",    Class::None,    { } },
    { 20, 10, "TURTLEGRAPHICS",    "FILLSCREEN",  Class::None,    { Class::Color } },
    { 20, 11, "TURTLEGRAPHICS",    "VIEWPORT",    Class::None,    { Class::Integer, Class::Integer, Class::Integer, Class::Integer } },
    { 20, 12, "TURTLEGRAPHICS",    "TURTLEX",     Class::Integer, { } },
    { 20, 13, "TURTLEGRAPHICS",    "TURTLEY",     Class::Integer, { } },
    { 20, 14, "TURTLEGRAPHICS",    "TURTLEANG",   Class::Integer, { } },
    { 20, 15, "TURTLEGRAPHICS",    "SCREENBIT",   Class::Boolean, { Class::Integer, Class::Integer } },
    { 20, 16, "TURTLEGRAPHICS",    "DRAWBLOCK",   Class::None,    { Class::Variable, Class::Integer, Class::Integer, Class::Integer, Class::Integer, Class::Integer, Class::Integer, Class::Integer, Class::Integer } },
    { 20, 17, "TURTLEGRAPHICS",    "WCHAR",       Class::None,    { Class::Char } },
    { 20, 18, "TURTLEGRAPHICS",    "WSTRING",     Class::None,    { Class::String } },
    { 20, 19, "TURTLEGRAPHICS",    "CHARTYPE",    Class::None,    { Class::Integer } },
    { 22,  2, "APPLESTUFF",        "PADDLE",      Class::Integer, { Class::Integer } },
    { 22,  3, "APPLESTUFF",        "BUTTON",      Class::Boolean, { Class::Integer } },
    { 22,  4, "APPLESTUFF",        "TTLOUT",      Class::None,    { Class::Integer, Class::Boolean } },
    { 22,  5, "APPLESTUFF",        "KEYPRESS",    Class::Boolean, { } },
    { 22,  6, "APPLESTUFF",        "RANDOM",      Class::Integer, { } },
    { 22,  7, "APPLESTUFF",        "RANDOMIZE",   Class::None,    { } },
    { 22,  8, "APPLESTUFF",        "NOTE",        Class::None,    { Class::Integer, Class::Integer } },
    { 28,  2, "CHAINSTUFF",        "SETCHAIN",    Class::None,    { Class::String } },
    { 28,  3, "CHAINSTUFF",        "SETCVAL",     Class::None,    { Class::String } },
    { 28,  4, "CHAINSTUFF",        "GETCVAL",     Class::None,    { Class::String }, true },
    { 28,  5, "CHAINSTUFF",        "SWAPON",      Class::None,    { } },
    { 28,  6, "CHAINSTUFF",        "SWAPOFF",     Class::None,    { } },
    { 29,  2, "TRANSCEND",         "SIN",         Class::Real,    { Class::Real } },
    { 29,  3, "TRANSCEND",         "COS",         Class::Real,    { Class::Real } },
    { 29,  4, "TRANSCEND",         "EXP",         Class::Real,    { Class::Real } },
    { 29,  5, "TRANSCEND",         "ATAN",        Class::Real,    { Class::Real } },
    { 29,  6, "TRANSCEND",         "LN",          Class::Real,    { Class::Real } },
    { 29,  7, "TRANSCEND",         "LOG",         Class::Real,    { Class::Real } },
    { 29,  8, "TRANSCEND",         "SQRT",        Class::Real,    { Class::Real } },
};


static constexpr const char  * s_kColors[] =
{
    "NONE", "WHITE", "BLACK", "REVERSE", "RADAR", "BLACK1", "GREEN", "VIOLET", "WHITE1", "BLACK2", "ORANGE", "BLUE", "WHITE2",
};





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLibraryRoutine::GetCallee
//
//  A function's two result words are among its parameters' words.
//
////////////////////////////////////////////////////////////////////////////////

PCodeCallee PascalLibraryRoutine::GetCallee() const
{
    constexpr int  kRealWords = 2;
    int            count      = (result != Class::None) ? PascalTreeProcedure::kResultWords : 0;



    for (Class parameter : parameters)
    {
        count += (parameter == Class::None) ? 0 : (parameter == Class::Real) ? kRealWords : 1;
    }

    return { count, (result == Class::None) ? 0 : (result == Class::Real) ? kRealWords : 1 };
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLibraryRoutine::Find
//
////////////////////////////////////////////////////////////////////////////////

const PascalLibraryRoutine * PascalLibraryRoutine::Find (int segment, int procedure)
{
    const PascalLibraryRoutine  * found = std::ranges::find_if (s_kRoutines, [=] (const PascalLibraryRoutine & routine) { return routine.segment == segment && routine.procedure == procedure; });



    return (found != std::end (s_kRoutines)) ? found : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLibraryRoutine::FindUnit
//
////////////////////////////////////////////////////////////////////////////////

const char * PascalLibraryRoutine::FindUnit (int segment)
{
    const PascalLibraryRoutine  * found = std::ranges::find (s_kRoutines, segment, &PascalLibraryRoutine::segment);



    return (found != std::end (s_kRoutines)) ? found->unit : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PascalLibraryRoutine::FindColor
//
////////////////////////////////////////////////////////////////////////////////

const char * PascalLibraryRoutine::FindColor (int color)
{
    return (color >= 0 && color < (int) std::size (s_kColors)) ? s_kColors[color] : nullptr;
}
