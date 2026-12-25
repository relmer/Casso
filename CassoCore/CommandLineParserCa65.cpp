#include "Pch.h"

#include "CommandLineParser.h"
#include "Ca65Features.h"
#include "Ca65Listing.h"
#include "Ca65Processor.h"
#include "Utils.h"



//
//  ca65's long options. A row with a flag does what that short flag does.
//
static constexpr CommandLineParser::Ca65LongOption  s_kCa65LongOptions[] =
{
    { "auto-import",        "U",     "",          "" },
    { "bin-include-dir",    nullptr, "<folder>",  "Add a folder to search for .incbin files" },
    { "color",              nullptr, "<mode>",    "Color the messages: on, off, or auto (default: auto, which is on only in a terminal)" },
    { "cpu",                nullptr, "<cpu>",     "Set the processor: 6502, 6502X, 65SC02 or 65C02" },
    { "create-dep",         nullptr, "<file>",    "Write the object file's source files to <file>, for make" },
    { "create-full-dep",    nullptr, "<file>",    "Same as --create-dep" },
    { "debug",              "d",     "",          "" },
    { "debug-info",         "g",     "",          "" },
    { "expand-macros",      "x",     "",          "" },
    { "feature",            nullptr, "<name>",    "Turn on a feature, as .feature does" },
    { "help",               "h",     "",          "" },
    { "ignore-case",        "i",     "",          "" },
    { "include-dir",        "I",     "<folder>",  "" },
    { "large-alignment",    nullptr, "",          "Accepted, with no effect: there is no warning about a large alignment" },
    { "listing",            "l",     "<file>",    "" },
    { "list-bytes",         nullptr, "<count>",   "List at most this many bytes for a line: 4 to 255, or 0 for all (default: 12)" },
    { "memory-model",       "mm",    "<model>",   "" },
    { "merge-scopes",       nullptr, "",          "Allow a .scope to be opened again" },
    { "no-utf8",            nullptr, "",          "Accepted, with no effect: messages are plain text" },
    { "pagelength",         nullptr, "<lines>",   "Start a new page in the listing after this many lines: 32 to 127, or -1 for one page" },
    { "relax-checks",       nullptr, "",          "Allow an address that may not fit its operand, a branch to another file or segment, and a JMP pointer that crosses a page" },
    { "segment-list",       "S",     "",          "" },
    { "smart",              "s",     "",          "" },
    { "target",             "t",     "<target>",  "" },
    { "verbose",            "v",     "",          "" },
    { "version",            "V",     "",          "" },
    { "warn-align-waste",   nullptr, "",          "Warn about the bytes .align adds" },
    { "warnings-as-errors", nullptr, "",          "Treat warnings as errors" },
};

static constexpr std::string_view  s_kCa65Targets[] = { "none", "apple2", "apple2enh" };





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
//  CommandLineParser::GetCa65Targets
//
////////////////////////////////////////////////////////////////////////////////

std::span<const std::string_view> CommandLineParser::GetCa65Targets()
{
    return std::span<const std::string_view> (s_kCa65Targets);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseCa65Flags
//
//      ca65 <source> [-o <file>] [-D <name>[=<value>]] [-I <folder>] ...
//
//  ca65's rules: one option in each argument, and a value either attached to a
//  short flag or in the next argument.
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

        if (arg[0] != '-' && arg[0] != '/')
        {
            if (options.inputFile.empty())
            {
                options.inputFile = arg;
            }
            else
            {
                Refusal (options) << "Error: too many source files: " << arg << "\n";
                Refusal (options) << "       ca65 assembles one source file, and "
                                  << options.inputFile << " was given first\n";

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
    bool                  stop     = false;
    int                   number   = 0;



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
            RefuseCa65Value ("--cpu", value, "Casso assembles for the 6502, 6502X, 65SC02 and 65C02", options);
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
    else if (name == "color")
    {
        ReadMessageColor (value, options);
    }
    else if (name == "create-dep")
    {
        options.ca65.dependencyFile = value;
    }
    else if (name == "create-full-dep")
    {
        options.ca65.fullDependencyFile = value;
    }
    else if (name == "g")
    {
        options.debugInfo = true;
    }
    else if (name == "x")
    {
        options.ca65.expandMacros++;
    }
    else if (name == "S")
    {
        options.ca65.listsSegments = true;
    }
    else if (name == "relax-checks")
    {
        options.ca65.relaxChecks = true;
    }
    else if (name == "warn-align-waste")
    {
        options.ca65.warnAlignWaste = true;
    }
    else if (name == "W")
    {
        if (TryReadCa65Number (value, 0, std::numeric_limits<int>::max(), number))
        {
            options.ca65.warningLevel = number;
        }
        else
        {
            RefuseCa65Value ("-W", value, "the levels are 0, 1 and 2", options);
        }
    }
    else if (name == "list-bytes")
    {
        if (value == "0" || TryReadCa65Number (value, Ca65Listing::kMinBytes, Ca65Listing::kMaxBytes, number))
        {
            options.ca65.listBytes = (uint32_t) number;
        }
        else
        {
            RefuseCa65Value ("--list-bytes", value, "use 4 to 255, or 0 for all", options);
        }
    }
    else if (name == "pagelength")
    {
        if (value == "-1" || TryReadCa65Number (value, Ca65Listing::kMinPageLength, Ca65Listing::kMaxPageLength, number))
        {
            options.ca65.pageLength = (uint32_t) number;
        }
        else
        {
            RefuseCa65Value ("--pagelength", value, "use 32 to 127, or -1 for one page", options);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ReadMessageColor
//
//  ca65, ld65, and cl65 have the same values.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ReadMessageColor (const std::string & value, CommandLineOptions & options)
{
    if (value == "on" || value == "true")
    {
        options.messageColor = CommandLineOptions::MessageColor::On;
    }
    else if (value == "off" || value == "false")
    {
        options.messageColor = CommandLineOptions::MessageColor::Off;
    }
    else if (value == "auto")
    {
        options.messageColor = CommandLineOptions::MessageColor::Auto;
    }
    else
    {
        RefuseCa65Value ("--color", value, "use on, off, or auto", options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::TryReadCa65Number
//
//  `number` is not changed when the text is not a number in the range.
//
////////////////////////////////////////////////////////////////////////////////

bool CommandLineParser::TryReadCa65Number (const std::string & text, int low, int high, int & number)
{
    const char              * end    = text.data() + text.size();
    int                       value  = 0;
    std::from_chars_result    result = std::from_chars (text.data(), end, value);
    bool                      isRead = result.ec == std::errc() && result.ptr == end && value >= low && value <= high;



    if (isRead)
    {
        number = value;
    }

    return isRead;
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
