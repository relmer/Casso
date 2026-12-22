#pragma once

#include "Cc65/Cc65Object.h"
#include "Cc65/Ld65Outputs.h"
#include "Cc65/Ld65Program.h"

struct Ld65Config;
class  Ld65CondesTables;
class  Ld65Evaluator;
class  Ld65Report;
class  Ld65SectionList;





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





struct Ld65LinkInput
{
    std::vector<Cc65Object>        objects;            // in the order of the command line
    std::vector<Ld65SymbolValue>   definitions;
    std::vector<Ld65ForcedImport>  forcedImports;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Linker
//
//  Links cc65 object modules into the output files of a configuration, with
//  the bytes that cc65's ld65 writes.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65Linker
{
public:
    //  False when the report has an error. `files` is empty then.
    static bool  TryLink (const Ld65LinkInput & input, const Ld65Config & config, std::vector<Ld65OutputFile> & files, Ld65Report & report);

private:
    //  An assertion's action, as it is in the object.
    enum Action : uint32_t
    {
        kWarning,
        kError,
        kLinkWarning,
        kLinkError,
    };

    Ld65Linker (const Ld65LinkInput & input, const Ld65Config & config, Ld65Report & report);

    bool  TryLink             (std::vector<Ld65OutputFile> & files);
    void  AddCommandLine      ();
    void  AddConfigSymbols    (bool isWeak);
    void  AddObject           (const Cc65Object & object, Ld65SectionList & sections, Ld65CondesTables & condes);
    void  AddExport           (size_t module, const Cc65Symbol & symbol);
    void  CheckAssertions     (Ld65Evaluator & evaluator);
    void  CheckAddressSizes   ();
    void  ReportDuplicates    ();
    void  ReportUnresolved    ();
    bool  HasOutput           () const;

    static bool          IsObjectValid       (const Cc65Object & object);
    static const char *  DescribeAddressSize (Byte size);

    const Ld65LinkInput  & m_input;
    const Ld65Config     & m_config;
    Ld65Report           & m_report;
    Ld65Program            m_program;
};
