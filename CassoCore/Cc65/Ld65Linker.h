#pragma once

#include "Cc65/Ld65Outputs.h"
#include "Cc65/Ld65Program.h"

struct Ld65Config;
struct Ld65LinkInput;
class  Ld65Evaluator;
class  Ld65Report;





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
    void  CheckAssertions     (Ld65Evaluator & evaluator);
    void  CheckAddressSizes   ();
    void  ReportDuplicates    ();
    void  ReportUnresolved    ();
    bool  HasOutput           () const;

    static const char *  DescribeAddressSize (Byte size);

    const Ld65LinkInput  & m_input;
    const Ld65Config     & m_config;
    Ld65Report           & m_report;
    Ld65Program            m_program;
};
