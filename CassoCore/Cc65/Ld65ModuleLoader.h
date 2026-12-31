#pragma once

#include "Cc65/Cc65LibraryReader.h"

struct Ld65LinkInput;
struct Ld65Program;
class  Ld65CondesTables;
class  Ld65Report;
class  Ld65SectionList;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ModuleLoader
//
//  Adds the modules of a link to the program: every object file, and each
//  library module that defines a symbol the modules before it need.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65ModuleLoader
{
public:
    Ld65ModuleLoader (Ld65Program & program, Ld65SectionList & sections, Ld65CondesTables & condes, Ld65Report & report);

    void  Load (const Ld65LinkInput & input);

private:
    //  A library that is searched for modules. An entry of `modules` is an index
    //  into Ld65Program::modules, or kNotAdded.
    struct OpenLibrary
    {
        const Cc65Library    * library = nullptr;
        std::vector<size_t>    modules;
    };

    static constexpr size_t  kNotAdded = SIZE_MAX;

    void    ResolveLibraries  ();
    size_t  AddNeededModules  (OpenLibrary & open);
    bool    IsNeeded          (const Cc65Object & object) const;
    size_t  AddSymbols        (const Cc65Object & object, const Cc65Library * library);
    void    AddExport         (size_t module, const Cc65Symbol & symbol);
    void    AddSections       (size_t module);

    static bool  IsObjectValid (const Cc65Object & object);

    Ld65Program               & m_program;
    Ld65SectionList           & m_sections;
    Ld65CondesTables          & m_condes;
    Ld65Report                & m_report;
    std::vector<OpenLibrary>    m_open;
};
