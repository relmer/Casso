#include "Pch.h"

#include "CommandLineParser.h"



using Cl65Use  = CommandLineParser::Cl65Use;
using Category = CommandLineParser::FlagCategory;

//
//  The cl65 grammar's options, with cl65's letters and words, then Casso's
//  output options, and then the options of cc65's cl65 that Casso does not
//  have.
//
static constexpr CommandLineParser::Cl65Option  s_kCl65Options[] =
{
    { { "o",   "",                    "<file>",           Category::AssembledCode, "Set the output file (default: the first file, with no extension)" },       Cl65Use::Linker,    "o"               },
    { { "c",   "",                    "",                 Category::AssembledCode, "Assemble only, to <source>.o" },                                           Cl65Use::Cl65,      "c"               },
    { { "t",   "target",              "<target>",         Category::AssembledCode, "Set the target system: none, apple2 or apple2enh" },                       Cl65Use::Assembler, "t"               },
    { { "C",   "config",              "<file>",           Category::AssembledCode, "Use this linker configuration" },                                          Cl65Use::Linker,    "config"          },
    { { "",    "start-addr",          "<address>",        Category::AssembledCode, "Set the start address, in place of the configuration's default" },         Cl65Use::Linker,    "start-addr"      },
    { { "D",   "asm-define",          "<name>[=<value>]", Category::AssembledCode, "Define a symbol (the value defaults to 1)" },                              Cl65Use::Assembler, "D"               },
    { { "I",   "asm-include-dir",     "<folder>",         Category::AssembledCode, "Add a folder to search for included files" },                              Cl65Use::Assembler, "I"               },
    { { "",    "include-dir",         "<folder>",         Category::AssembledCode, "Same as -I" },                                                              Cl65Use::Assembler, "I"               },
    { { "",    "bin-include-dir",     "<folder>",         Category::AssembledCode, "Add a folder to search for .incbin files" },                               Cl65Use::Assembler, "bin-include-dir" },
    { { "",    "cpu",                 "<cpu>",            Category::AssembledCode, "Set the processor: 6502, 6502X, 65SC02 or 65C02" },                        Cl65Use::Assembler, "cpu"             },
    { { "",    "feature",             "<name>",           Category::AssembledCode, "Turn on a feature, as .feature does" },                                    Cl65Use::Assembler, "feature"         },
    { { "mm",  "memory-model",        "<model>",          Category::AssembledCode, "Set the memory model. Only near is supported" },                           Cl65Use::Assembler, "mm"              },
    { { "U",   "auto-import",         "",                 Category::AssembledCode, "Mark unresolved symbols as imports" },                                     Cl65Use::Assembler, "U"               },
    { { "u",   "force-import",        "<symbol>",         Category::AssembledCode, "Import a symbol, so it must be defined" },                                 Cl65Use::Linker,    "force-import"    },
    { { "",    "disk",                "<image>",          Category::AssembledCode, "Write the program into this disk image instead of a host file" },          Cl65Use::Linker,    "disk"            },
    { { "",    "as",                  "<name>",           Category::AssembledCode, "What the program is called on the volume" },                               Cl65Use::Linker,    "as"              },
    { { "",    "type",                "<type>",           Category::AssembledCode, "The filesystem type: T, I, A, B or R on DOS 3.3, TXT, BIN, BAS or SYS on ProDOS" }, Cl65Use::Linker, "type"     },
    { { "",    "startup",             "",                 Category::AssembledCode, "Make the program the one the volume runs when it boots" },                 Cl65Use::Linker,    "startup"         },
    { { "",    "on-change",           "<action>",         Category::AssembledCode, "What to do when a mounted disk file changes: reload inserts the changed disk, and reboot also restarts the machine" }, Cl65Use::Linker, "on-change" },
    { { "",    "dos-bin",             "",                 Category::OutputFormat,  "Write the bytes behind a 4-byte DOS 3.3 header (load address + length), ready to BLOAD" }, Cl65Use::Linker, "dos-bin" },
    { { "",    "flat",                "",                 Category::OutputFormat,  "Write a full 64KB image, with the program at its load address, padded with $FF" }, Cl65Use::Linker, "flat" },
    { { "l",   "listing",             "<file>",           Category::Listing,       "Write a listing to <file>" },                                              Cl65Use::Assembler, "l"               },
    { { "",    "list-bytes",          "<count>",          Category::Listing,       "List at most this many bytes for a line: 4 to 255, or 0 for all (default: 12)" }, Cl65Use::Assembler, "list-bytes" },
    { { "g",   "debug-info",          "",                 Category::Debug,         "Add debug info to the object files" },                                     Cl65Use::Assembler, "g"               },
    { { "m",   "mapfile",             "<file>",           Category::Debug,         "Write a map of the modules, segments, and symbols" },                      Cl65Use::Linker,    "mapfile"         },
    { { "vm",  "",                    "",                 Category::Debug,         "Include empty segments and unused symbols in the map" },                   Cl65Use::Linker,    "vm"              },
    { { "Ln",  "",                    "<file>",           Category::Debug,         "Write a label file for the VICE emulator" },                               Cl65Use::Linker,    "Ln"              },
    { { "",    "dbgfile",             "<file>",           Category::Debug,         "Write a debug file. Use -g to include source lines and symbols" },         Cl65Use::Linker,    "dbgfile"         },
    { { "L",   "lib-path",            "<folder>",         Category::General,       "Add a folder to search for libraries" },                                   Cl65Use::Linker,    "lib-path"        },
    { { "",    "no-target-lib",       "",                 Category::General,       "Do not link the target's library, such as apple2.lib" },                   Cl65Use::Cl65,      "no-target-lib"   },
    { { "",    "obj",                 "<file>",           Category::General,       "Link this object file, before the other files" },                          Cl65Use::Linker,    "obj"             },
    { { "",    "obj-path",            "<folder>",         Category::General,       "Add a folder to search for object files" },                                Cl65Use::Linker,    "obj-path"        },
    { { "",    "cfg-path",            "<folder>",         Category::General,       "Add a folder to search for linker configurations" },                       Cl65Use::Linker,    "cfg-path"        },
    { { "Wa",  "asm-args",            "<options>",        Category::General,       "Options for the assembler, with commas between them" },                    Cl65Use::Cl65,      "asm-args"        },
    { { "Wl",  "ld-args",             "<options>",        Category::General,       "Options for the linker, with commas between them" },                       Cl65Use::Cl65,      "ld-args"         },
    { { "",    "create-dep",          "<file>",           Category::General,       "Write each object file's source files to <file>, for make" }, Cl65Use::Assembler, "create-dep" },
    { { "",    "create-full-dep",     "<file>",           Category::General,       "Same as --create-dep" }, Cl65Use::Assembler, "create-full-dep" },
    { { "",    "warn-align-waste",    "",                 Category::General,       "Warn about the bytes added for an alignment" }, Cl65Use::Both, "warn-align-waste" },
    { { "",    "warnings-as-errors",  "",                 Category::General,       "Treat warnings as errors" }, Cl65Use::Both, "warnings-as-errors" },
    { { "",    "list-targets",        "",                 Category::General,       "Print the targets" }, Cl65Use::Cl65, "list-targets" },
    { { "",    "print-target-path",   "",                 Category::General,       "Print the target folder of the cc65 installation" }, Cl65Use::Cl65, "print-target-path" },
    { { "",    "color",               "<mode>",           Category::General,       "Color the messages: on, off, or auto (default: auto, which is on only in a terminal)" }, Cl65Use::Assembler, "color" },
    { { "",    "no-utf8",             "",                 Category::General,       "Accepted, with no effect: messages are plain text" }, Cl65Use::Nothing, "" },
    { { "d",   "debug",               "",                 Category::General,       "Accepted, with no effect: cl65 prints the commands it runs" }, Cl65Use::Nothing, "" },
    { { "",    "module-id",           "<number>",         Category::General,       "Accepted, with no effect: it is for o65 files" }, Cl65Use::Linker, "module-id" },
    { { "",    "o65-model",           "<model>",          Category::General,       "Accepted, with no effect: it is for o65 files" }, Cl65Use::Nothing, "" },
    { { "",    "bss-label",           "<name>",           Category::General,       "Accepted, with no effect: it is for o65 files" }, Cl65Use::Nothing, "" },
    { { "",    "code-label",          "<name>",           Category::General,       "Accepted, with no effect: it is for o65 files" }, Cl65Use::Nothing, "" },
    { { "",    "data-label",          "<name>",           Category::General,       "Accepted, with no effect: it is for o65 files" }, Cl65Use::Nothing, "" },
    { { "",    "zeropage-label",      "<name>",           Category::General,       "Accepted, with no effect: it is for o65 files" }, Cl65Use::Nothing, "" },
    { { "v",   "verbose",             "",                 Category::General,       "Verbose: a link summary on stderr" },                                      Cl65Use::Linker,    "v"               },
    { { "h",   "help",                "",                 Category::General,       "Show this help" },                                                         Cl65Use::Cl65,      "help"            },
    { { "V",   "version",             "",                 Category::General,       "Print the version" },                                                      Cl65Use::Linker,    "version"         },

    { { "O",   "",                    "<options>",        Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "Cl",  "static-locals",       "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "E",   "",                    "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "S",   "",                    "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "T",   "add-source",          "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "W",   "",                    "<list>",           Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "Wc",  "cc-args",             "<options>",        Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "j",   "signed-chars",        "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "r",   "register-vars",       "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "all-cdecl",           "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "bss-name",            "<segment>",        Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "check-stack",         "",                 Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "code-name",           "<segment>",        Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "codesize",            "<number>",         Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "data-name",           "<segment>",        Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "register-space",      "<bytes>",          Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "rodata-name",         "<segment>",        Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "standard",            "<standard>",       Category::General,       "" }, Cl65Use::Compiler, "" },
    { { "",    "zeropage-name",       "<segment>",        Category::General,       "" }, Cl65Use::Compiler, "" },

    { { "",    "module",              "",                 Category::General,       "" }, Cl65Use::Missing, "" },
};


//
//  The extensions cl65 selects a program by, for the programs Casso does not
//  have.
//
struct Cl65ForeignExtension
{
    const char  * extension;
    const char  * problem;
    const char  * advice;
};

static constexpr Cl65ForeignExtension  s_kForeignExtensions[] =
{
    { ".c",   "is a C source, and Casso has no C compiler", "Compile it with cc65 and add the assembly source or the object file." },
    { ".grc", "is a resource file",                         "Convert it with cc65's grc65 and add the assembly source." },
    { ".emd", "is a cc65 driver",                           "Convert it with cc65's co65 and add the assembly source." },
    { ".joy", "is a cc65 driver",                           "Convert it with cc65's co65 and add the assembly source." },
    { ".mou", "is a cc65 driver",                           "Convert it with cc65's co65 and add the assembly source." },
    { ".o65", "is an o65 file",                             "Convert it with cc65's co65 and add the assembly source." },
    { ".ser", "is a cc65 driver",                           "Convert it with cc65's co65 and add the assembly source." },
    { ".tgi", "is a cc65 driver",                           "Convert it with cc65's co65 and add the assembly source." },
};

static constexpr const char *  s_kSourceExtensions[] = { ".s", ".asm", ".a65" };
static constexpr const char *  s_kObjectExtensions[] = { ".o", ".obj", ".a", ".lib" };

static constexpr const char *  s_kpszDefaultTarget   = "apple2";
static constexpr const char *  s_kpszDefaultConfig   = "apple2-asm.cfg";





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::GetCl65Options
//
////////////////////////////////////////////////////////////////////////////////

std::span<const CommandLineParser::Cl65Option> CommandLineParser::GetCl65Options()
{
    return std::span<const Cl65Option> (s_kCl65Options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseCl65Options
//
//      cl65 [options] <sources, objects, libraries>
//
//  The order of an option and a file does not matter. An object of --obj or
//  -Wl is linked before the other files, as cc65's cl65 does.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ParseCl65Options (int argc, char * argv[], int startIndex, CommandLineOptions & options)
{
    using Kind  = CommandLineOptions::Ld65Input::Kind;
    using Query = CommandLineOptions::Cl65Options::Query;

    int          argIndex = startIndex;
    std::string  value;



    options.subcommand       = CommandLineOptions::Subcommand::Cl65;
    options.dialect          = DialectId::Ca65;
    options.dialectSelection = DialectSelection::Stated;
    options.outputFormat     = CommandLineOptions::OutputFormat::Raw;

    while (argIndex < argc && options.parseVerdict != CommandLineOptions::ParseVerdict::Refused && !options.showHelp && options.cl65.query == Query::None)
    {
        std::string          arg (argv[argIndex]);
        const Cl65Option   * option   = nullptr;
        bool                 hasValue = false;

        argIndex++;

        if (IsHelpRequest (arg) || IsLoneQuestionMark (argc, argv, startIndex))
        {
            NoteFlagPrefix (arg[0] == '/' ? '/' : '-', options);

            options.showHelp = true;
            options.helpPage = CommandLineOptions::HelpPage::Cl65;
        }
        else if (arg.empty() || (arg[0] != '-' && arg[0] != '/'))
        {
            AddCl65File (arg, options);
        }
        else
        {
            NoteFlagPrefix (arg[0], options);
            option   = MatchCl65Option (arg, value);
            hasValue = option != nullptr && option->option.valueName[0] != '\0';

            if (option == nullptr)
            {
                RecordUnrecognizedFlag (arg, options);
            }
            else if (hasValue && value.empty() && argIndex >= argc && option->use != Cl65Use::Compiler && option->use != Cl65Use::Missing)
            {
                Refusal (options) << "Error: " << arg << " needs a value\n";

                options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
            }
            else
            {
                if (hasValue && value.empty() && argIndex < argc)
                {
                    value = argv[argIndex++];
                }

                ApplyCl65Option (*option, arg, value, options);
            }
        }
    }

    if (options.parseVerdict == CommandLineOptions::ParseVerdict::Refused || options.showHelp || options.showVersion || options.cl65.query != Query::None)
    {
        return;
    }

    std::ranges::stable_partition (options.ld65.inputs, [] (const CommandLineOptions::Ld65Input & input)
    {
        return input.kind != Kind::File && input.kind != Kind::Source;
    });

    if (options.inputFile.empty() && !options.ld65.inputs.empty())
    {
        options.inputFile = options.ld65.inputs.front().path;
    }

    ApplyCl65Defaults                (options);
    CheckLd65Groups                  (options);
    CheckCl65ObjectOnly              (options);
    RefuseImageOptionsWithoutAnImage (options);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::MatchCl65Option
//
//  `attached` is the text after a short flag. The longest short flag that
//  matches is used, so -Lnfile is -Ln, and not -L.
//
////////////////////////////////////////////////////////////////////////////////

const CommandLineParser::Cl65Option * CommandLineParser::MatchCl65Option (const std::string & arg, std::string & attached)
{
    bool                 isLong = arg.starts_with ("--") || arg[0] == '/';
    std::string          word   = arg.substr (arg.starts_with ("--") ? 2 : 1);
    const Cl65Option   * found  = nullptr;



    attached.clear();

    for (const Cl65Option & each : s_kCl65Options)
    {
        if (isLong && !word.empty() && word == each.option.name)
        {
            found = &each;
        }
    }

    if (found == nullptr && !arg.starts_with ("--"))
    {
        for (const Cl65Option & each : s_kCl65Options)
        {
            std::string_view  flag     = each.option.flag;
            bool              hasValue = each.option.valueName[0] != '\0';
            bool              isMatch  = !flag.empty() && (hasValue ? word.starts_with (flag) : word == flag);

            if (isMatch && (found == nullptr || flag.size() > strlen (found->option.flag)))
            {
                found    = &each;
                attached = word.substr (flag.size());
            }
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyCl65Option
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyCl65Option (const Cl65Option & option, const std::string & arg, const std::string & value, CommandLineOptions & options)
{
    std::string  key = option.key;



    if (option.use == Cl65Use::Assembler)
    {
        ApplyCa65Option (key, value, options);
    }
    else if (option.use == Cl65Use::Linker)
    {
        ApplyLd65Option (key, value, options);
    }
    else if (option.use == Cl65Use::Both)
    {
        ApplyCa65Option (key, value, options);
        ApplyLd65Option (key, value, options);
    }
    else if (option.use == Cl65Use::Compiler)
    {
        RefuseLd65 (arg + " is not supported", "This is an option of the C compiler, and Casso has no C compiler.", options);
    }
    else if (option.use == Cl65Use::Missing)
    {
        RefuseLd65 (arg + " is not supported", "", options);
    }
    else if (key == "c")
    {
        options.cl65.isObjectOnly = true;
    }
    else if (key == "no-target-lib")
    {
        options.cl65.hasTargetLibrary = false;
    }
    else if (key == "list-targets")
    {
        options.cl65.query = CommandLineOptions::Cl65Options::Query::Targets;
    }
    else if (key == "print-target-path")
    {
        options.cl65.query = CommandLineOptions::Cl65Options::Query::TargetFolder;
    }
    else if (key == "asm-args")
    {
        ApplyCl65AssemblerArgs (value, options);
    }
    else if (key == "ld-args")
    {
        ApplyCl65LinkerArgs (value, options);
    }
    else if (key == "help")
    {
        options.showHelp = true;
        options.helpPage = CommandLineOptions::HelpPage::Cl65;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyCl65AssemblerArgs
//
//  The options are ca65's. cl65 selects the source and the object file.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyCl65AssemblerArgs (const std::string & args, CommandLineOptions & options)
{
    std::vector<std::string>  words    = SplitAtCommas (args);
    std::string               name;
    std::string               value;
    bool                      hasValue = false;
    bool                      isRead   = false;
    size_t                    i        = 0;



    for (i = 0; i < words.size() && options.parseVerdict != CommandLineOptions::ParseVerdict::Refused; i++)
    {
        const std::string & word = words[i];

        isRead = (word[0] == '-' || word[0] == '/') && TryReadCa65Option (word, name, value, hasValue);

        if (!isRead || name == "o" || name == "h" || name == "V")
        {
            RefuseLd65 (word + " is not an assembler option for cl65", "See the ca65 page for the options.", options);
        }
        else if (hasValue && value.empty() && i + 1 >= words.size())
        {
            RefuseLd65 (word + " needs a value", "Put a comma between the option and the value.", options);
        }
        else
        {
            if (hasValue && value.empty())
            {
                value = words[++i];
            }

            ApplyCa65Option (name, value, options);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyCl65LinkerArgs
//
//  The options are ld65's, and a word that is not an option is a file.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyCl65LinkerArgs (const std::string & args, CommandLineOptions & options)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    std::vector<std::string>  words    = SplitAtCommas (args);
    const Ld65Option        * option   = nullptr;
    std::string               value;
    std::string               key;
    bool                      hasValue = false;
    size_t                    i        = 0;



    for (i = 0; i < words.size() && options.parseVerdict != CommandLineOptions::ParseVerdict::Refused; i++)
    {
        const std::string & word = words[i];

        option = MatchLd65Option (word, value);

        if (word[0] != '-' && (word[0] != '/' || option == nullptr))
        {
            options.ld65.inputs.push_back ({ Kind::File, word });
            continue;
        }

        key      = option == nullptr ? "" : option->name[0] != '\0' ? option->name : option->flag;
        hasValue = option != nullptr && option->valueName[0] != '\0';

        if (option == nullptr || key == "help" || key == "version")
        {
            RefuseLd65 (word + " is not a linker option for cl65", "See the ld65 page for the options.", options);
        }
        else if (hasValue && value.empty() && i + 1 >= words.size())
        {
            RefuseLd65 (word + " needs a value", "Put a comma between the option and the value.", options);
        }
        else
        {
            if (hasValue && value.empty())
            {
                value = words[++i];
            }

            ApplyLd65Option (key, value, options);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::AddCl65File
//
//  The extension selects what is done with the file.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::AddCl65File (const std::string & path, CommandLineOptions & options)
{
    using Kind = CommandLineOptions::Ld65Input::Kind;

    std::string                   extension = path.substr (StripExtension (path).size());
    auto                          isSame    = [&extension] (const char * other) { return _stricmp (extension.c_str(), other) == 0; };
    bool                          isSource  = std::ranges::any_of (s_kSourceExtensions, isSame);
    bool                          isObject  = std::ranges::any_of (s_kObjectExtensions, isSame);
    const Cl65ForeignExtension  * foreign   = std::ranges::find_if (s_kForeignExtensions, isSame, &Cl65ForeignExtension::extension);



    if (options.inputFile.empty())
    {
        options.inputFile = path;
    }

    if (isSource || isObject)
    {
        options.ld65.inputs.push_back ({ isSource ? Kind::Source : Kind::File, path });
    }
    else if (foreign != std::end (s_kForeignExtensions))
    {
        RefuseLd65 (std::format ("\"{}\" {}", path, foreign->problem), foreign->advice, options);
    }
    else
    {
        RefuseLd65 (std::format ("\"{}\" has an unknown file type", path), "Use .s, .asm or .a65 for a source, .o or .obj for an object file, and .a or .lib for a library.", options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ApplyCl65Defaults
//
//  With no target and no configuration, the program is an assembly program for
//  the Apple II. The target's library is last, so every module before it can
//  use the library.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ApplyCl65Defaults (CommandLineOptions & options)
{
    CommandLineOptions::Ld65Options  & ld65      = options.ld65;
    bool                               hasTarget = !options.ca65.target.empty();
    bool                               hasConfig = !ld65.configFile.empty() || !ld65.target.empty();



    if (!hasTarget)
    {
        options.ca65.target = !ld65.target.empty() ? ld65.target : s_kpszDefaultTarget;
    }

    if (!hasConfig && hasTarget)
    {
        ld65.target = options.ca65.target;
    }
    else if (!hasConfig)
    {
        ld65.configFile = s_kpszDefaultConfig;
    }

    if (options.cl65.hasTargetLibrary)
    {
        ld65.targetLibrary = options.ca65.target + ".lib";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::CheckCl65ObjectOnly
//
//  Casso's output options are for the linked program, and -c does not link.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::CheckCl65ObjectOnly (CommandLineOptions & options)
{
    bool  isProgram = !options.imagePath.empty() || options.outputFormat != CommandLineOptions::OutputFormat::Raw;



    if (options.cl65.isObjectOnly && isProgram)
    {
        RefuseLd65 (std::format ("{}c stops before linking, so {}, {} and {} can't be used with it", options.flagPrefix,
                                 FormatLongOption ("--disk",    options.flagPrefix),
                                 FormatLongOption ("--dos-bin", options.flagPrefix),
                                 FormatLongOption ("--flat",    options.flagPrefix)), "", options);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::SplitAtCommas
//
//  Empty parts are left out.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> CommandLineParser::SplitAtCommas (const std::string & text)
{
    std::vector<std::string>  words;
    std::istringstream        stream (text);
    std::string               word;



    while (std::getline (stream, word, ','))
    {
        if (!word.empty())
        {
            words.push_back (word);
        }
    }

    return words;
}
