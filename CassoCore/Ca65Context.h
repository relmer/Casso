#pragma once

#include "Ca65ConditionStack.h"
#include "Ca65Diagnostics.h"
#include "Ca65ExprAnalyzer.h"
#include "Ca65Features.h"
#include "Ca65LineInfos.h"
#include "Ca65Listing.h"
#include "Ca65MacroTable.h"
#include "Ca65Processor.h"
#include "Ca65Segments.h"
#include "Ca65SubsetBoundary.h"
#include "Ca65SymbolTable.h"
#include "Ca65TokenStream.h"
#include "Ca65UnnamedLabels.h"





struct AssemblerOptions;
class  InstructionSetProvider;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Context
//
//  Everything one assembly reads and writes. Each part of the engine has a
//  reference to it.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Context
{
    struct Assertion
    {
        Ca65Expr::Ptr  expr;
        std::string    message;                 // what Casso prints
        std::string    linkerMessage;           // what the object file has; the linker adds its prefix
        bool           isError      = false;
        bool           isLinkerOnly = false;    // ldwarning and lderror: the linker checks it, even a constant one
        Ca65Position   position;
    };

    Ca65Context (const InstructionSetProvider & instructionSets, const AssemblerOptions & options);

    const AssemblerOptions  & options;
    Ca65Features              features;
    Ca65SourceLines           lines;
    Ca65Diagnostics           diagnostics;
    Ca65Processor             processor;
    Ca65Segments              segments;
    Ca65LineInfos             lineInfos;
    Ca65Listing               listing;
    Ca65SymbolTable           symbols;
    Ca65UnnamedLabels         labels;
    Ca65ExprAnalyzer          analyzer;
    //  A string for the object file, such as its author. `type` is cc65's
    //  number for the option.
    struct FileOption
    {
        Byte         type = 0;
        std::string  text;
    };

    //  A file the source includes, as text or as bytes.
    struct IncludedFile
    {
        std::string  name;
        uint32_t     size     = 0;
        uint32_t     modified = 0;      // seconds since the start of 1970
    };

    Ca65ConditionStack        conditions;
    Ca65MacroTable            macros;
    std::array<Byte, 256>     characters     = {};      // .charmap
    std::vector<Assertion>    assertions;
    std::vector<FileOption>   fileOptions;              // .fileopt
    std::vector<IncludedFile> files;
    std::vector<std::string>  messages;                 // .out
    bool                      hasDebugInfo   = false;   // -g or .debuginfo
    int                       openTokenLists = 0;       // the Ca65TokenList expansions in progress

    //  The expansions in the stream access the members above when they end.
    Ca65TokenStream           tokens;

    //  Defines a symbol. When `size` is Unknown, the address size is the one the
    //  expression has at this point in the source.
    void  Define (Ca65Symbol            & symbol,
                  const Ca65Expr::Ptr   & value,
                  Ca65AddressSize         size,
                  bool                    isLabel,
                  bool                    isVariable,
                  const Ca65Position    & position);

    void  AddAssertion (Assertion assertion);

    Byte  Translate (char c) const { return characters[(Byte) c]; }

    //  Reports the construct at the current token as unsupported.
    void  Refuse (Ca65Construct construct, const std::string & subject);
};
