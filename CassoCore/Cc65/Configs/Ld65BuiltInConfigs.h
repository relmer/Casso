#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65BuiltInConfigs
//
//  Casso's linker configurations. Each has the title of a cc65 configuration
//  and the same layout, so a link has the same bytes with either one.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65BuiltInConfigs
{
public:
    //  Null when there is no configuration of that title.
    static const std::string *  Find (const std::string & title);

private:
    //  How the configurations for C programs differ.
    struct Layout
    {
        const char *  startFeature;      // the default start address, if any
        const char *  symbols;
        const char *  areas;
        const char *  codeSegments;      // STARTUP to CODE
        const char *  lastSegments;      // after the others
    };

    static std::map<std::string, std::string>  MakeAll    ();
    static std::string                         MakeNone   ();
    static std::string                         MakeAsm    ();
    static std::string                         MakeApple2 (const Layout & layout);
};
