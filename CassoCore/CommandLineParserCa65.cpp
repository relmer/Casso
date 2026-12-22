#include "Pch.h"

#include "CommandLineParser.h"
#include "Ca65Features.h"
#include "Ca65Processor.h"
#include "Utils.h"



//
//  ca65's long options. A row with a flag does what that short flag does. The
//  last row is ld65's option, because Casso also does the linker's work.
//
static constexpr CommandLineParser::Ca65LongOption  s_kCa65LongOptions[] =
{
    { "auto-import",        "U",     "",          "" },
    { "bin-include-dir",    nullptr, "<folder>",  "Add a folder to search for .incbin files" },
    { "color",              nullptr, "<mode>",    "Accepted, with no effect: on, auto or off" },
    { "cpu",                nullptr, "<cpu>",     "Set the processor: 6502, 65SC02 or 65C02" },
    { "debug",              "d",     "",          "" },
    { "debug-info",         "g",     "",          "" },
    { "expand-macros",      "x",     "",          "" },
    { "feature",            nullptr, "<name>",    "Turn on a feature, as .feature does" },
    { "help",               "h",     "",          "" },
    { "ignore-case",        "i",     "",          "" },
    { "include-dir",        "I",     "<folder>",  "" },
    { "large-alignment",    nullptr, "",          "Accepted, with no effect" },
    { "listing",            "l",     "<file>",    "" },
    { "list-bytes",         nullptr, "<count>",   "Accepted, with no effect" },
    { "memory-model",       "mm",    "<model>",   "" },
    { "merge-scopes",       nullptr, "",          "Allow a .scope to be opened again" },
    { "no-utf8",            nullptr, "",          "Accepted, with no effect" },
    { "pagelength",         nullptr, "<lines>",   "Accepted, with no effect" },
    { "relax-checks",       nullptr, "",          "Accepted, with no effect" },
    { "segment-list",       "S",     "",          "" },
    { "smart",              "s",     "",          "" },
    { "target",             "t",     "<target>",  "" },
    { "verbose",            "v",     "",          "" },
    { "version",            "V",     "",          "" },
    { "warn-align-waste",   nullptr, "",          "Accepted, with no effect" },
    { "warnings-as-errors", nullptr, "",          "Treat warnings as errors" },
    { "start-addr",         nullptr, "<address>", "Set the load address for source with no .org (default: $0803). From ld65" },
};

static constexpr std::string_view  s_kCa65Targets[]    = { "none", "apple2", "apple2enh" };
static constexpr std::string_view  s_kCa65ColorModes[] = { "on", "auto", "off" };





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::GetCa65LongOptions
//
////////////////////////////////////////////////////////////////////////////////

std::span<const CommandLineParser::Ca65LongOption> CommandLineParser::GetCa65LongOptions()
{
    return std::span<const Ca65LongOption> (s_kCa65LongOptions);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseCa65Flags
//
//      ca65 <source> [-o <file>] [-D <name>[=<value>]] [-I <folder>] ...
//
//  ca65's rules: one option in each argument, and a value either attached to a
//  short flag or in the next argument. Casso's output formats and disk options
//  are accepted too.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ParseCa65Flags (int argc, char * argv[], int startIndex, CommandLineOptions & options)
{
    int          argIndex = startIndex;
    std::string  name;
    std::string  value;
    bool         hasValue = false;



    options.subcommand       = CommandLineOptions::Subcommand::Ca65;
    options.dialect          = DialectId::Ca65;
    options.dialectSelection = DialectSelection::Stated;
    options.outputFormat     = CommandLineOptions::OutputFormat::Raw;

    while (argIndex < argc && options.parseVerdict != CommandLineOptions::ParseVerdict::Refused && !options.showHelp)
    {
        std::string  arg (argv[argIndex]);

        if (IsHelpRequest (arg) || IsLoneQuestionMark (argc, argv, startIndex))
        {
            NoteFlagPrefix (arg[0] == '/' ? '/' : '-', options);
            ApplyCa65Option ("h", "", options);
            continue;
        }

        if (TryApplyCa65Extra (arg, argc, argv, argIndex, options))
        {
            continue;
        }

        if (arg[0] != '-' && arg[0] != '/')
        {
            if (options.inputFile.empty())
            {
                options.inputFile = arg;
            }
            else
            {
                Refusal (options) << "Error: surplus argument: " << arg << "\n";
                Refusal (options) << "       assembling takes one source file, and "
                                  << options.inputFile << " is already it\n";

                options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
            }

            argIndex++;
            continue;
        }

        NoteFlagPrefix (arg[0], options);

        if (!TryReadCa65Option (arg, name, value, hasValue))
        {
            RecordUnrecognizedFlag (arg, options);
            argIndex++;
            continue;
        }

        if (hasValue && value.empty() && argIndex + 1 < argc)
        {
            value = argv[++argIndex];
        }

        if (hasValue && value.empty())
        {
            Refusal (options) << "Error: " << arg << " needs a value\n";

            options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
        }
        else
        {
            ApplyCa65Option (name, value, options);
        }

        argIndex++;
    }

    RefuseImageOptionsWithoutAnImage (options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::TryApplyCa65Extra
//
//  The options every Casso assembler has: an output format, and where the
//  output goes on a disk image.
//
////////////////////////////////////////////////////////////////////////////////

bool CommandLineParser::TryApplyCa65Extra (
    const std::string  & arg,
    int                  argc,
    char               * argv[],
    int                & argIndex,
    CommandLineOptions & options)
{
    std::string  value;
    bool         isOurs = true;



    if (ApplyOutputFormat (arg, DialectId::Ca65, options))
    {
        argIndex++;
    }
    else if (TryLongOptionValue (arg, "--disk", argc, argv, argIndex, value, options))
    {
        options.imagePath = value;
    }
    else if (TryLongOptionValue (arg, "--as", argc, argv, argIndex, value, options))
    {
        options.onDiskName = value;
    }
    else if (TryLongOptionValue (arg, "--type", argc, argv, argIndex, value, options))
    {
        options.imageTypeName = value;
    }
    else if (IsLongOption (arg, "--startup", options))
    {
        options.setStartupProgram = true;
        argIndex++;
    }
    else if (TryLongOptionValue (arg, "--on-change", argc, argv, argIndex, value, options))
    {
        if (!TryReadExternalChangeIntent (value, options.changeIntent))
        {
            Refusal (options) << "Error: unknown value for "
                              << FormatLongOption ("--on-change", options.flagPrefix) << "\n"
                              << "       expected: reload or reboot\n";

            options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
        }
    }
    else
    {
        isOurs = false;
    }

    return isOurs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::TryReadCa65Option
//
//  `name` is the short flag, or the long name for an option with no short
//  flag. A long option is --name, or /name. `attached` is the text after a
//  short flag.
//
////////////////////////////////////////////////////////////////////////////////

bool CommandLineParser::TryReadCa65Option (const std::string & arg, std::string & name, std::string & attached, bool & hasValue)
{
    bool                 isLong  = arg.starts_with ("--") || arg[0] == '/';
    std::string          word    = arg.substr (arg.starts_with ("--") ? 2 : 1);
    size_t               matched = 0;
    const DialectFlag  * flag    = nullptr;
    bool                 isFound = false;



    attached.clear();

    for (const Ca65LongOption & option : s_kCa65LongOptions)
    {
        if (isLong && !isFound && word == option.name)
        {
            name     = option.flag != nullptr ? option.flag : option.name;
            hasValue = option.valueName[0] != '\0';
            isFound  = true;
        }
    }

    if (!isFound && !arg.starts_with ("--"))
    {
        flag     = MatchFlag (DialectId::Ca65, arg, 1, matched);
        isFound  = flag != nullptr;
        hasValue = isFound && flag->value != ValueKind::None;
        isFound  = isFound && (hasValue || matched + 1 == arg.size());

        if (isFound)
        {
            name     = flag->option;
            attached = arg.substr (matched + 1);
        }
    }

    return isFound;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyCa65Option
//
//  An option that is not here is accepted and has no effect.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyCa65Option (const std::string & name, const std::string & value, CommandLineOptions & options)
{
    Ca65Processor::Model  model    = Ca65Processor::Model::Mos6502;
    Ca65Features          features;
    HRESULT               hr       = S_OK;
    bool                  stop     = false;



    if (name == "o")
    {
        options.outputFile = value;
    }
    else if (name == "D")
    {
        AddSymbolDefinition (value, options, stop);
    }
    else if (name == "I")
    {
        options.includeFolders.push_back (value);
    }
    else if (name == "bin-include-dir")
    {
        options.ca65.binaryIncludeFolders.push_back (value);
    }
    else if (name == "l")
    {
        options.generateListing = true;
        options.listingToStdout = false;
        options.listingFile     = value;
    }
    else if (name == "v")
    {
        options.verbose = true;
    }
    else if (name == "h")
    {
        options.showHelp = true;
        options.helpPage = CommandLineOptions::HelpPage::Ca65;
    }
    else if (name == "V")
    {
        options.subcommand  = CommandLineOptions::Subcommand::Version;
        options.showVersion = true;
    }
    else if (name == "i")
    {
        options.ca65.ignoreCase = true;
    }
    else if (name == "U")
    {
        options.ca65.autoImport = true;
    }
    else if (name == "warnings-as-errors")
    {
        options.ca65.warningsAsErrors = true;
    }
    else if (name == "merge-scopes")
    {
        options.ca65.features.push_back ("merge_scopes");
    }
    else if (name == "feature")
    {
        if (features.TrySet (value, true))
        {
            options.ca65.features.push_back (value);
        }
        else
        {
            RefuseCa65Value ("--feature", value, "see the ca65 documentation for the features", options);
        }
    }
    else if (name == "cpu")
    {
        if (Ca65Processor::TryParse (Utils::ToUpperCase (value), model))
        {
            options.ca65.cpu = value;
        }
        else
        {
            RefuseCa65Value ("--cpu", value, "Casso assembles for the 6502, 65SC02 and 65C02", options);
        }
    }
    else if (name == "t")
    {
        if (std::ranges::find (s_kCa65Targets, std::string_view (value)) != std::end (s_kCa65Targets))
        {
            options.ca65.target = value;
        }
        else
        {
            RefuseCa65Value ("-t", value, "the targets are none, apple2 and apple2enh", options);
        }
    }
    else if (name == "mm" && value != "near")
    {
        RefuseCa65Value ("-mm", value, "the 6502 has the near memory model only", options);
    }
    else if (name == "color" && std::ranges::find (s_kCa65ColorModes, std::string_view (value)) == std::end (s_kCa65ColorModes))
    {
        RefuseCa65Value ("--color", value, "use on, auto or off", options);
    }
    else if (name == "start-addr")
    {
        hr                     = ParseAddress (value.c_str(), options.loadAddress);
        options.hasLoadAddress = SUCCEEDED (hr);

        if (!options.hasLoadAddress)
        {
            RefuseCa65Value ("--start-addr", value, "use an address from $0000 to $FFFF", options);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::RefuseCa65Value
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::RefuseCa65Value (
    const std::string  & name,
    const std::string  & value,
    const char         * advice,
    CommandLineOptions & options)
{
    Refusal (options) << "Error: " << name << " " << value << " is not supported\n";
    Refusal (options) << "       " << advice << "\n";

    options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
}
