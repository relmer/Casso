#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65MacroPackages
//
//  The macros .macpack adds, as ca65 source.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65MacroPackages
{
public:
    //  Null when there is no such package.
    static const std::string  * Find (const std::string & name);

private:
    static std::string  MakeGeneric    ();
    static std::string  MakeLongBranch ();
    static std::string  MakeApple2     ();
};
