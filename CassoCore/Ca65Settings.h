#pragma once





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Settings
//
//  What ca65's command line sets before the source is read. The command line
//  parser has checked every value.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Settings
{
    std::string               cpu;                    // --cpu; empty for the target's processor
    std::string               target;                 // -t; empty for none
    std::vector<std::string>  features;               // --feature
    std::vector<std::string>  binaryIncludeFolders;   // --bin-include-dir
    bool                      ignoreCase       = false;   // -i
    bool                      autoImport       = false;   // -U
    bool                      warningsAsErrors = false;   // --warnings-as-errors
    bool                      writeObject      = false;   // the output is an object file for the linker
    std::string               sourceName;                 // the main source's file name, for the object file
    uint32_t                  sourceTime       = 0;       // its modification time, in seconds since 1970
    uint32_t                  sourceSize       = 0;       // its size in bytes
    uint32_t                  assemblyTime     = 0;       // when the object is written; 0 for no time
};
