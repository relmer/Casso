#pragma once

#include "Cc65/Cc65LibraryReader.h"





//  A symbol from the command line.
struct Ld65SymbolValue
{
    std::string  name;
    int32_t      value = 0;
};





//  A reference from the command line, which can bring in a library module.
struct Ld65ForcedImport
{
    std::string  name;
    Byte         addressSize = Cc65Format::kAddressAbsolute;
};





//  One file or group mark of the command line. `index` is into the objects or
//  the libraries.
struct Ld65LinkStep
{
    enum class Kind
    {
        Object,
        Library,
        StartGroup,
        EndGroup,
    };

    Kind    kind  = Kind::Object;
    size_t  index = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65LinkInput
//
//  What one link is made of. The files are added in the order of the command
//  line, which is the order they are linked in.
//
////////////////////////////////////////////////////////////////////////////////

struct Ld65LinkInput
{
    std::vector<Cc65Object>        objects;
    std::vector<Cc65Library>       libraries;
    std::vector<Ld65LinkStep>      steps;
    std::vector<Ld65SymbolValue>   definitions;
    std::vector<Ld65ForcedImport>  forcedImports;
    std::string                    configPath;               // for the map file; empty for a built-in configuration
    bool                           hasMapFile           = false;     // the files to write besides the program
    bool                           hasLabelFile         = false;
    bool                           hasDebugFile         = false;
    bool                           isVerboseMap         = false;     // has empty segments and symbols without a reference
    bool                           allowsDuplicates     = false;     // the first definition of a symbol is used
    bool                           allowsLargeAlignment = false;     // with no warning
    bool                           warnsAlignWaste      = false;     // about the bytes added to align a section

    void  AddObject  (Cc65Object object);
    void  AddLibrary (Cc65Library library);
    void  StartGroup ();
    void  EndGroup   ();
};
