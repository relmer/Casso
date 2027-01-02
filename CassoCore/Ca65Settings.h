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
    std::string               dependencyFile;         // --create-dep
    std::string               fullDependencyFile;     // --create-full-dep
    bool                      ignoreCase       = false;   // -i
    bool                      autoImport       = false;   // -U
    bool                      warningsAsErrors = false;   // --warnings-as-errors
    int                       warningLevel     = 1;       // -W
    bool                      relaxChecks      = false;   // --relax-checks
    bool                      warnAlignWaste   = false;   // --warn-align-waste
    int                       expandMacros     = 0;       // -x: 1 lists the lines with bytes, and 2 lists all
    bool                      listsSegments    = false;   // -S
    uint32_t                  listBytes        = 12;      // --list-bytes; 0 for all
    uint32_t                  pageLength       = 0;       // --pagelength; 0 for one page
    std::string               sourceName;                 // the main source's file name, for the object file
    uint32_t                  sourceTime       = 0;       // its modification time, in seconds since 1970
    uint32_t                  sourceSize       = 0;       // its size in bytes
    uint32_t                  assemblyTime     = 0;       // when the object is written; 0 for no time

    //  A limit on the tokens from all macros and .repeat blocks, so that one
    //  with no end is an error. ca65 has no limit. The largest real programs
    //  need a small part of this one, and no option sets it.
    size_t                    maxExpandedTokens = 300'000'000;

    //  A limit on the bytes of memory for the expansions in progress.
    size_t                    maxExpansionSize  = 0x10000000;
};
