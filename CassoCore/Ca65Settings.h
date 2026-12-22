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
};
