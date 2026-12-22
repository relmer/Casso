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
    //  False when the report has an error. `output` is empty then, except for
    //  the map of a program that is too large for a memory area.
    static bool  TryLink (const Ld65LinkInput & input, const Ld65Config & config, Ld65LinkOutput & output, Ld65Report & report);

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

    bool  TryLink             (Ld65LinkOutput & output);
    void  AddCommandLine      ();
    void  AddConfigSymbols    (bool isWeak);
    void  CheckAssertions     (Ld65Evaluator & evaluator);
    void  CheckAddressSizes   ();
    void  ReportDuplicates    ();
    void  ReportUnresolved    ();
    void  CheckExportValues   (Ld65Evaluator & evaluator);
    bool  HasOutput           () const;
    void  WriteTexts          (Ld65Evaluator & evaluator, Ld65LinkOutput & output);
    bool  IsOnlyTooLarge      ();

    static const char *  DescribeAddressSize (Byte size);

    const Ld65LinkInput  & m_input;
    const Ld65Config     & m_config;
    Ld65Report           & m_report;
    Ld65Program            m_program;
};
