#pragma once

#include "Cc65/Cc65Object.h"
#include "Debugger/DebugFile.h"

struct Ld65LinkInput;
struct Ld65Program;
class  Ld65Evaluator;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65DebugFile
//
//  Makes the debug data of a linked program from that of its modules. The ids
//  of a module are after those of the modules before it, as in ld65's file.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65DebugFile
{
public:
    Ld65DebugFile (Ld65Program & program, const Ld65LinkInput & input, Ld65Evaluator & evaluator);

    DebugFile  Build ();

private:
    //  One linked module, and the id of the first record of each kind.
    struct Module
    {
        size_t                                index    = 0;           // into Ld65Program::modules
        const Cc65Object                    * object   = nullptr;
        int                                   lines    = 0;
        int                                   spans    = 0;
        int                                   scopes   = 0;
        int                                   symbols  = 0;
        std::vector<int>                      files;                  // for each file of the object, its id
        std::unordered_map<std::string, int>  exports;                // the id of each exported symbol
    };

    void  AddModules   ();
    void  AddFiles     ();
    void  AddLibraries ();
    void  AddSegments  ();
    void  AddLines     (const Module & module);
    void  AddSpans     (const Module & module);
    void  AddScopes    (const Module & module);
    void  AddSymbols   (const Module & module);
    void  AddCSymbols  (const Module & module);
    int   GetType      (const Cc65Object & object, uint32_t text);
    int   FindExport   (const std::string & name) const;

    std::vector<const Cc65Object *>          GetReadOrder  () const;
    std::unordered_map<std::string, size_t>  GetTextOrder  (const std::vector<const Cc65Object *> & objects) const;

    static std::vector<int>  AddBase             (const std::vector<uint32_t> & indices, int base);
    static std::vector<int>  AddSpanBase         (const std::vector<uint32_t> & indices, int base);
    static const char      * DescribeAddressSize (Byte addressSize);
    static const char      * DescribeScope       (uint32_t type);
    static const char      * DescribeStorage     (uint32_t flags);

    Ld65Program                           & m_program;
    const Ld65LinkInput                   & m_input;
    Ld65Evaluator                         & m_evaluator;
    DebugFile                               m_file;
    std::vector<Module>                     m_modules;                // in link order
    std::unordered_map<size_t, size_t>      m_positions;              // from Ld65Program::modules to m_modules
    std::unordered_map<std::string, int>    m_types;
};
