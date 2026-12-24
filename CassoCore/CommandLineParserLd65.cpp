#include "Pch.h"

#include "CommandLineParser.h"
#include "Cc65/Ld65ConfigParser.h"



//
//  The ld65 grammar's options, with ld65's letters and words, and then Casso's
//  output options.
//
static constexpr CommandLineParser::Ld65Option  s_kLd65Options[] =
{
    { "o",     "",             "<file>",           CommandLineParser::FlagCategory::AssembledCode, "Set the output file (default: a.out)" },
    { "t",     "target",       "<target>",         CommandLineParser::FlagCategory::AssembledCode, "Use the target's configuration: none, apple2 or apple2enh" },
    { "C",     "config",       "<file>",           CommandLineParser::FlagCategory::AssembledCode, "Use this linker configuration" },
    { "S",     "start-addr",   "<address>",        CommandLineParser::FlagCategory::AssembledCode, "Set the start address, in place of the configuration's default" },
    { "D",     "define",       "<symbol>=<value>", CommandLineParser::FlagCategory::AssembledCode, "Define a symbol" },
    { "u",     "force-import", "<symbol>",         CommandLineParser::FlagCategory::AssembledCode, "Import a symbol, so it must be defined" },
    { "",      "disk",         "<image>",          CommandLineParser::FlagCategory::AssembledCode, "Write the program into this disk image instead of a host file" },
    { "",      "as",           "<name>",           CommandLineParser::FlagCategory::AssembledCode, "What the program is called on the volume" },
    { "",      "type",         "<type>",           CommandLineParser::FlagCategory::AssembledCode, "The filesystem type: T, I, A, B or R on DOS 3.3, TXT, BIN, BAS or SYS on ProDOS" },
    { "",      "startup",      "",                 CommandLineParser::FlagCategory::AssembledCode, "Make the program the one the volume runs when it boots" },
    { "",      "on-change",    "<action>",         CommandLineParser::FlagCategory::AssembledCode, "What to do when a mounted disk file changes: reload inserts the changed disk, and reboot also restarts the machine" },
    { "",      "dos-bin",      "",                 CommandLineParser::FlagCategory::OutputFormat,  "Write the bytes behind a 4-byte DOS 3.3 header (load address + length), ready to BLOAD" },
    { "",      "flat",         "",                 CommandLineParser::FlagCategory::OutputFormat,  "Write a full 64KB image, with the program at its load address, padded with $FF" },
    { "m",     "mapfile",      "<file>",           CommandLineParser::FlagCategory::Debug,         "Write a map of the modules, segments, and symbols" },
    { "vm",    "",             "",                 CommandLineParser::FlagCategory::Debug,         "Include empty segments and unused symbols in the map" },
    { "Ln",    "",             "<file>",           CommandLineParser::FlagCategory::Debug,         "Write a label file for the VICE emulator" },
    { "",      "dbgfile",      "<file>",           CommandLineParser::FlagCategory::Debug,         "Write a debug file. Assemble with -g to include source lines and symbols" },
    { "L",     "lib-path",     "<folder>",         CommandLineParser::FlagCategory::General,       "Add a folder to search for libraries" },
    { "",      "lib",          "<file>",           CommandLineParser::FlagCategory::General,       "Link this library" },
    { "(",     "start-group",  "",                 CommandLineParser::FlagCategory::General,       "Start a group of libraries that use each other's symbols" },
    { ")",     "end-group",    "",                 CommandLineParser::FlagCategory::General,       "End the group" },
    { "",      "obj",          "<file>",           CommandLineParser::FlagCategory::General,       "Link this object file" },
    { "",      "obj-path",     "<folder>",         CommandLineParser::FlagCategory::General,       "Add a folder to search for object files" },
    { "",      "cfg-path",     "<folder>",         CommandLineParser::FlagCategory::General,       "Add a folder to search for linker configurations" },
    { "",      "allow-multiple-definition", "",    CommandLineParser::FlagCategory::General,       "Use the first definition of a symbol that is defined more than once" },
    { "",      "large-alignment", "",              CommandLineParser::FlagCategory::General,       "Do not warn about a segment with a large alignment" },
    { "",      "warn-align-waste", "",             CommandLineParser::FlagCategory::General,       "Warn about the bytes added to align a module's part of a segment" },
    { "",      "warnings-as-errors", "",           CommandLineParser::FlagCategory::General,       "Treat warnings as errors" },
    { "",      "color",        "<mode>",           CommandLineParser::FlagCategory::General,       "Color the messages: on, off, or auto (default: auto, which is on only in a terminal)" },
    { "",      "module-id",    "<number>",         CommandLineParser::FlagCategory::General,       "Accepted, with no effect: it is for o65 files" },
    { "",      "no-utf8",      "",                 CommandLineParser::FlagCategory::General,       "Accepted, with no effect: messages are plain text" },
    { "v",     "",             "",                 CommandLineParser::FlagCategory::General,       "Verbose: a link summary on stderr" },
    { "h",     "help",         "",                 CommandLineParser::FlagCategory::General,       "Show this help" },
    { "V",     "version",      "",                 CommandLineParser::FlagCategory::General,       "Print the version" },
};


static constexpr std::string_view  s_kLd65Targets[] = { "none", "apple2", "apple2enh" };





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::GetLd65Options
//
////////////////////////////////////////////////////////////////////////////////

std::span<const CommandLineParser::Ld65Option> CommandLineParser::GetLd65Options()
{
    return std::span<const Ld65Option> (s_kLd65Options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseLd65Options
//
//      ld65 -t <target> [-o <file>] [options] <objects>
//
//  ld65's rules: one option in each argument, and a value either attached to a
//  short flag or in the next argument.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ParseLd65Options (int argc, char * argv[], int startIndex, CommandLineOptions & options)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    int           argIndex  = startIndex;
    bool          hasConfig = false;
    std::string   value;



    options.subcommand   = CommandLineOptions::Subcommand::Ld65;
    options.outputFormat = CommandLineOptions::OutputFormat::Raw;

    while (argIndex < argc && options.parseVerdict != CommandLineOptions::ParseVerdict::Refused && !options.showHelp)
    {
        std::string          arg (argv[argIndex]);
        const Ld65Option   * option = nullptr;

        argIndex++;

        if (IsHelpRequest (arg) || IsLoneQuestionMark (argc, argv, startIndex))
        {
            NoteFlagPrefix (arg[0] == '/' ? '/' : '-', options);
            ApplyLd65Option ("help", "", options);
        }
        else if (arg.empty() || (arg[0] != '-' && arg[0] != '/'))
        {
            options.ld65.inputs.push_back ({ Kind::File, arg });
        }
        else
        {
            NoteFlagPrefix (arg[0], options);
            option = MatchLd65Option (arg, value);

            if (option == nullptr)
            {
                RecordUnrecognizedFlag (arg, options);
            }
            else if (option->valueName[0] != '\0' && value.empty() && argIndex >= argc)
            {
                Refusal (options) << "Error: " << arg << " needs a value\n";

                options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
            }
            else
            {
                if (option->valueName[0] != '\0' && value.empty())
                {
                    value = argv[argIndex++];
                }

                ApplyLd65Option (option->name[0] != '\0' ? option->name : option->flag, value, options);
            }
        }
    }

    hasConfig = !options.ld65.configFile.empty() || !options.ld65.target.empty();

    for (const CommandLineOptions::Ld65Input & input : options.ld65.inputs)
    {
        if (options.inputFile.empty())
        {
            options.inputFile = input.path;
        }
    }

    if (options.parseVerdict != CommandLineOptions::ParseVerdict::Refused && !options.showHelp && !options.showVersion)
    {
        CheckLd65Groups (options);

        if (!hasConfig && !options.inputFile.empty())
        {
            RefuseLd65 ("no linker configuration", "Use -t <target> for a target's configuration, or -C <file>.", options);
        }

        RefuseImageOptionsWithoutAnImage (options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::MatchLd65Option
//
//  `attached` is the text after a short flag. A long option is --name, or
//  /name. -Lnfile is -Ln, and not -L.
//
////////////////////////////////////////////////////////////////////////////////

const CommandLineParser::Ld65Option * CommandLineParser::MatchLd65Option (const std::string & arg, std::string & attached)
{
    bool                 isLong = arg.starts_with ("--") || arg[0] == '/';
    std::string          word   = arg.substr (arg.starts_with ("--") ? 2 : 1);
    const Ld65Option   * found  = nullptr;



    attached.clear();

    for (const Ld65Option & option : s_kLd65Options)
    {
        if (isLong && !word.empty() && word == option.name)
        {
            found = &option;
        }
    }

    if (found == nullptr && !arg.starts_with ("--"))
    {
        for (const Ld65Option & option : s_kLd65Options)
        {
            bool  hasValue = option.valueName[0] != '\0';
            bool  isMatch  = option.flag[0] != '\0' && (hasValue ? word.starts_with (option.flag) : word == option.flag);

            if (isMatch && (found == nullptr || strlen (option.flag) > strlen (found->flag)))
            {
                found    = &option;
                attached = word.substr (strlen (option.flag));
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyLd65Option
//
//  `name` is the long name, or the flag of an option without one. An option
//  that is not here is accepted and has no effect.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyLd65Option (const std::string & name, const std::string & value, CommandLineOptions & options)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    CommandLineOptions::Ld65Options & ld65 = options.ld65;



    if (name == "o")
    {
        options.outputFile = value;
    }
    else if (name == "target" || name == "config")
    {
        ApplyLd65Config (name == "target", value, options);
    }
    else if (name == "start-addr")
    {
        ApplyLd65StartAddress (value, options);
    }
    else if (name == "define")
    {
        ApplyLd65Define (value, options);
    }
    else if (name == "force-import")
    {
        ApplyLd65ForcedImport (value, options);
    }
    else if (name == "obj")
    {
        ld65.inputs.push_back ({ Kind::Object, value });
    }
    else if (name == "lib")
    {
        ld65.inputs.push_back ({ Kind::Library, value });
    }
    else if (name == "start-group" || name == "end-group")
    {
        ld65.inputs.push_back ({ name == "start-group" ? Kind::StartGroup : Kind::EndGroup, "" });
    }
    else if (name == "lib-path")
    {
        ld65.libraryFolders.push_back (value);
    }
    else if (name == "mapfile")
    {
        ld65.mapFile = value;
    }
    else if (name == "vm")
    {
        ld65.isVerboseMap = true;
    }
    else if (name == "Ln")
    {
        ld65.labelFile = value;
    }
    else if (name == "dbgfile")
    {
        ld65.debugFile = value;
    }
    else if (name == "obj-path")
    {
        ld65.objectFolders.push_back (value);
    }
    else if (name == "cfg-path")
    {
        ld65.configFolders.push_back (value);
    }
    else if (name == "allow-multiple-definition")
    {
        ld65.allowsDuplicates = true;
    }
    else if (name == "large-alignment")
    {
        ld65.allowsLargeAlignment = true;
    }
    else if (name == "warn-align-waste")
    {
        ld65.warnsAlignWaste = true;
    }
    else if (name == "warnings-as-errors")
    {
        ld65.warningsAsErrors = true;
    }
    else if (name == "color")
    {
        ReadMessageColor (value, options);
    }
    else if (name == "module-id")
    {
        CheckLd65ModuleId (value, options);
    }
    else if (name == "dos-bin")
    {
        SelectOutputFormat (FormatLongOption ("--dos-bin", options.flagPrefix), CommandLineOptions::OutputFormat::DosBinary, options);
    }
    else if (name == "flat")
    {
        SelectOutputFormat (FormatLongOption ("--flat", options.flagPrefix), CommandLineOptions::OutputFormat::Binary, options);
    }
    else if (name == "disk")
    {
        options.imagePath = value;
    }
    else if (name == "as")
    {
        options.onDiskName = value;
    }
    else if (name == "type")
    {
        options.imageTypeName = value;
    }
    else if (name == "startup")
    {
        options.setStartupProgram = true;
    }
    else if (name == "on-change")
    {
        if (!TryReadExternalChangeIntent (value, options.changeIntent))
        {
            RefuseLd65 ("unknown value for " + FormatLongOption ("--on-change", options.flagPrefix), "Expected: reload or reboot.", options);
        }
    }
    else if (name == "v")
    {
        options.verbose = true;
    }
    else if (name == "help")
    {
        options.showHelp = true;
        options.helpPage = CommandLineOptions::HelpPage::Ld65;
    }
    else if (name == "version")
    {
        options.subcommand  = CommandLineOptions::Subcommand::Version;
        options.showVersion = true;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::CheckLd65Groups
//
//  A group can't be inside another.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::CheckLd65Groups (CommandLineOptions & options)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    std::string  start     = FormatLongOption ("--start-group", options.flagPrefix);
    std::string  end       = FormatLongOption ("--end-group",   options.flagPrefix);
    bool         isInGroup = false;
    bool         isNested  = false;
    bool         isExtra   = false;



    for (const CommandLineOptions::Ld65Input & input : options.ld65.inputs)
    {
        isNested  = isNested || (input.kind == Kind::StartGroup && isInGroup);
        isExtra   = isExtra  || (input.kind == Kind::EndGroup && !isInGroup);
        isInGroup = input.kind == Kind::StartGroup || (isInGroup && input.kind != Kind::EndGroup);
    }

    if (isNested)
    {
        RefuseLd65 ("Groups can't be nested", "End each group before the next one starts.", options);
    }
    else if (isExtra)
    {
        RefuseLd65 (std::format ("{} has no {}", end, start), "", options);
    }
    else if (isInGroup)
    {
        RefuseLd65 (std::format ("{} has no {}", start, end), "", options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyLd65Config
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyLd65Config (bool isTarget, const std::string & value, CommandLineOptions & options)
{
    CommandLineOptions::Ld65Options  & ld65    = options.ld65;
    bool                               isKnown = std::ranges::find (s_kLd65Targets, std::string_view (value)) != std::end (s_kLd65Targets);



    if (!ld65.target.empty() || !ld65.configFile.empty())
    {
        RefuseLd65 ("the linker configuration is set twice", "Use one -t or one -C.", options);
    }
    else if (isTarget && !isKnown)
    {
        RefuseLd65 ("-t " + value + " is not supported", "The targets are none, apple2 and apple2enh.", options);
    }
    else if (isTarget)
    {
        ld65.target = value;
    }
    else
    {
        ld65.configFile = value;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyLd65StartAddress
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyLd65StartAddress (const std::string & value, CommandLineOptions & options)
{
    constexpr int32_t  kMaxAddress = 0xFFFFFF;
    int32_t            address     = 0;



    if (!TryParseLd65Number (value, address) || address < 0 || address > kMaxAddress)
    {
        RefuseLd65 ("-S " + value + " is not an address", "Use a decimal number, or a hexadecimal one after $ or 0x.", options);
    }
    else
    {
        options.ld65.hasStartAddress = true;
        options.ld65.startAddress    = (uint32_t) address;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::CheckLd65ModuleId
//
//  The number is for an o65 file, which Casso does not write.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::CheckLd65ModuleId (const std::string & value, CommandLineOptions & options)
{
    constexpr int32_t  kMaxModuleId = 0xFFFF;
    int32_t            id           = 0;



    if (!TryParseLd65Number (value, id) || id < 0 || id > kMaxModuleId)
    {
        RefuseLd65 (std::format ("{} {} is not a module ID", FormatLongOption ("--module-id", options.flagPrefix), value), "Use a number from 0 to 65535.", options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyLd65Define
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyLd65Define (const std::string & text, CommandLineOptions & options)
{
    size_t       equals = text.find ('=');
    std::string  name   = text.substr (0, equals);
    int32_t      value  = 0;



    if (!IsLd65Symbol (name) || equals == std::string::npos)
    {
        RefuseLd65 ("-D " + text + " does not define a symbol", "Use -D <symbol>=<value>.", options);
    }
    else if (!TryParseLd65Number (text.substr (equals + 1), value))
    {
        RefuseLd65 ("-D " + text + " has a value that is not a number", "Use a decimal number, or a hexadecimal one after $ or 0x.", options);
    }
    else
    {
        options.ld65.definitions.push_back ({ name, value });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyLd65ForcedImport
//
//  <symbol>, or <symbol>:<address size>.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyLd65ForcedImport (const std::string & text, CommandLineOptions & options)
{
    size_t       colon = text.find (':');
    std::string  name  = text.substr (0, colon);
    Byte         size  = Cc65Format::kAddressAbsolute;



    if (!IsLd65Symbol (name))
    {
        RefuseLd65 ("-u " + text + " is not a symbol", "Use -u <symbol>.", options);
    }
    else if (colon != std::string::npos && !Ld65ConfigParser::TryParseAddressSize (text.substr (colon + 1), size))
    {
        RefuseLd65 ("-u " + text + " has an unknown address size", "The address sizes are zeropage, absolute, far and long.", options);
    }
    else
    {
        options.ld65.forcedImports.push_back ({ name, size });
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::IsLd65Symbol
//
////////////////////////////////////////////////////////////////////////////////

bool CommandLineParser::IsLd65Symbol (const std::string & text)
{
    bool  isValid = !text.empty() && !isdigit ((unsigned char) text[0]);



    return isValid && std::ranges::all_of (text, [] (char c) { return isalnum ((unsigned char) c) || c == '_'; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::TryParseLd65Number
//
//  32 bits, as ld65 reads them: hexadecimal after $ or 0x, octal after 0, and
//  decimal otherwise.
//
////////////////////////////////////////////////////////////////////////////////

bool CommandLineParser::TryParseLd65Number (const std::string & text, int32_t & value)
{
    constexpr int           kHex       = 16;
    constexpr int           kOctal     = 8;
    constexpr int           kDecimal   = 10;
    bool                    isNegative = text.starts_with ('-');
    std::string             digits     = text.substr (isNegative ? 1 : 0);
    int                     base       = kDecimal;
    uint32_t                magnitude  = 0;
    std::from_chars_result  read;



    if (digits.starts_with ('$'))
    {
        base = kHex;
        digits.erase (0, 1);
    }
    else if (digits.starts_with ("0x") || digits.starts_with ("0X"))
    {
        base = kHex;
        digits.erase (0, 2);
    }
    else if (digits.starts_with ('0'))
    {
        base = kOctal;
    }

    read  = std::from_chars (digits.data(), digits.data() + digits.size(), magnitude, base);
    value = (int32_t) (isNegative ? 0 - magnitude : magnitude);

    return !digits.empty() && read.ec == std::errc() && read.ptr == digits.data() + digits.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::RefuseLd65
//
//  An empty `advice` adds no second line.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::RefuseLd65 (const std::string & problem, const std::string & advice, CommandLineOptions & options)
{
    Refusal (options) << "Error: " << problem << "\n";

    if (!advice.empty())
    {
        Refusal (options) << "       " << advice << "\n";
    }

    options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
}
