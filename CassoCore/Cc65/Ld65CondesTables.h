#pragma once

#include "Cc65/Cc65Object.h"

struct Ld65Config;
struct Ld65Program;
class  Ld65SectionList;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65CondesTables
//
//  The tables of constructors, destructors and interruptors. A table has the
//  address of each routine, by priority and then by symbol.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65CondesTables
{
public:
    Ld65CondesTables (Ld65Program & program, const Ld65Config & config, Ld65SectionList & sections);

    //  The entries of one export.
    void  AddEntries (size_t module, const Cc65Symbol & symbol);

    //  Adds each table that a module refers to.
    void  Create     ();

private:
    struct Entry
    {
        Byte         priority = 0;
        std::string  symbol;
    };

    void  CreateTable (size_t type);

    Ld65Program                                               & m_program;
    const Ld65Config                                          & m_config;
    Ld65SectionList                                           & m_sections;
    std::array<std::vector<Entry>, Cc65Format::kCondesTypes>    m_entries;
};
