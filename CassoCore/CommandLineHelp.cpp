#include "Pch.h"

#include "CommandLineHelp.h"

#include "CommandLineParser.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::GetLongPrefix / GetShortPrefix
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::GetLongPrefix (char flagPrefix)
{
    return (flagPrefix == '/') ? std::string ("/") : std::string ("--");
}


std::string CommandLineHelp::GetShortPrefix (char flagPrefix)
{
    return (flagPrefix == '/') ? std::string ("/") : std::string ("-");
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::GetRequiredOperands
//
//  The operands a grammar line shows as required, in order.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> CommandLineHelp::GetRequiredOperands (const std::string & grammar)
{
    std::vector<std::string>  required;
    std::string               previousWord;
    std::string               word;
    size_t                    i     = 0;
    int                       depth = 0;



    for (i = 0; i < grammar.size(); i++)
    {
        char  c = grammar[i];

        if (c == '[')
        {
            depth++;
            previousWord.clear();
            continue;
        }

        if (c == ']')
        {
            depth--;
            previousWord.clear();
            continue;
        }

        if (c == '<')
        {
            size_t  close = grammar.find ('>', i);
            bool    isOptionValue = !previousWord.empty()
                                 && (previousWord[0] == '-' || previousWord[0] == '/'
                                  || previousWord[0] == '%');

            if (close == std::string::npos)
            {
                break;
            }

            if (depth == 0 && !isOptionValue)
            {
                required.push_back (grammar.substr (i, close - i + 1));
            }

            previousWord.clear();
            i = close;
            continue;
        }

        //  Whatever word last stood before an operand, so the option that
        //  owns a value can be recognized.
        if (c == ' ' || c == '\t')
        {
            if (!word.empty())
            {
                previousWord = word;
                word.clear();
            }
        }
        else
        {
            word += c;
        }
    }

    return required;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::GetUsageLine
//
//  One line per mode: the shape of the command line, then what it does.
//
//  THE SAME LINE HEADS THE MODE'S OWN PAGE, which is why it is a function
//  rather than three literals on the general page. A reader who typed
//  `CassoCli run --help` because the general page told them to has to meet the
//  same sentence there, and two copies of it are two sentences that can end up
//  describing different grammars.
//
//  A mode with no row gets the AS65 row. Those are Subcommand::None and
//  Subcommand::Help, which is what a help request resolves to before any
//  grammar has been chosen, and Subcommand::Version.
//
//  The description column is computed from the longest command line, so every
//  row's description starts in the same column.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::GetUsageLine (CommandLineOptions::Subcommand mode)
{
    constexpr size_t            kGutter = 3;
    std::span<const UsageRow>   rows    = GetUsageRows();
    const UsageRow            * row     = &rows.front();
    size_t                      column  = 0;



    for (const UsageRow & each : rows)
    {
        column = std::max (column, strlen (each.commandLine) + kGutter);

        if (each.mode == mode)
        {
            row = &each;
        }
    }

    return std::format ("  {:<{}}{}", row->commandLine, column, row->description);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::GetUsageRows
//
//  Every mode's command line and description, in the order the general page
//  lists them. AS65 is first because it is the fallback row.
//
////////////////////////////////////////////////////////////////////////////////

std::span<const CommandLineHelp::UsageRow> CommandLineHelp::GetUsageRows()
{
    static constexpr UsageRow  kRows[] =
    {
        { CommandLineOptions::Subcommand::As65,   "CassoCli as65 <source> [options]",          "Assemble AS65 source"                                        },
        { CommandLineOptions::Subcommand::Merlin, "CassoCli merlin <source> [options]",        "Assemble Merlin source"                                      },
        { CommandLineOptions::Subcommand::Ca65,   "CassoCli ca65 <source> [options]",         "Assemble ca65 source to an object file"                      },
        { CommandLineOptions::Subcommand::Ld65,   "CassoCli ld65 <files> [options]",          "Link cc65 object files and libraries"                        },
        { CommandLineOptions::Subcommand::Cl65,   "CassoCli cl65 <files> [options]",          "Assemble ca65 source and link it"                            },
        { CommandLineOptions::Subcommand::Ar65,   "CassoCli ar65 <operation> <library> [...]", "Create and edit cc65 libraries"                              },
        { CommandLineOptions::Subcommand::Od65,   "CassoCli od65 <options> <files>",          "Print the contents of cc65 object files"                     },
        { CommandLineOptions::Subcommand::Run,    "CassoCli run <binary | source> [options]",  "Load or assemble, then execute"                              },
        { CommandLineOptions::Subcommand::Disk,   "CassoCli disk <command> <image> [...]",     "Read and write disk images"                                  },
        { CommandLineOptions::Subcommand::Debug,  "CassoCli debug --machine <name> [options]", "Run debugger commands on a headless machine"                 },
        { CommandLineOptions::Subcommand::Mcp,    "CassoCli mcp [options]",                    "Serve Casso's debugger to an MCP client on stdin and stdout" },
        { CommandLineOptions::Subcommand::Basic,  "CassoCli basic <command> <file> [...]",     "Tokenize, list, renumber BASIC"                              },
        { CommandLineOptions::Subcommand::Disasm, "CassoCli disasm <binary> [options]",        "Disassemble a program to source"                             },
    };



    return kRows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::BuildExampleCommands
//
//  The loop end to end: create the disk, assemble, place the program, place a
//  greeting that runs it, set the greeting.
//
//  THE COMMANDS ARE SEPARATE FROM THE PROSE THAT EXPLAINS THEM because two
//  pages want different amounts of it. The general page is a table of contents
//  and shows the loop; the disk page, where every flag in it is described,
//  shows the loop and then says why two of its steps look the way they do.
//  Splitting the block is what lets both have it without either owning a copy.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::BuildExampleCommands (char flagPrefix)
{
    std::string  lp = GetLongPrefix (flagPrefix);
    std::string  sp = GetShortPrefix (flagPrefix);



    return std::string (kExampleHeading) + "\n"
        + std::string (strlen (kExampleHeading), '-') + "\n"
        + kExampleLeadIn + "\n"
        "  CassoCli disk create mydisk.dsk " + lp + "bootable\n"
        "  CassoCli as65 prog.a65 " + sp + "oprog.bin\n"
        "  CassoCli disk put mydisk.dsk prog.bin " + lp + "as PROG "
                 + lp + "type B " + lp + "load $6000\n"
        "  CassoCli disk put mydisk.dsk greet.bas " + lp + "as STARTUP " + lp + "basic\n"
        "  CassoCli disk boot mydisk.dsk STARTUP\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::BuildGeneralHelp
//
//  What the tool is, what each mode is for, where each mode's own help lives,
//  and the loop the whole thing exists to run. Nothing else.
//
//  IT IS ONE SCREEN, AND THAT IS THE POINT OF IT. The single page it replaces
//  was four screens: every flag of three grammars, three blocks of exit
//  statuses, and the example at the bottom where a reader who had scrolled past
//  the flags never reached it. A reader arrives knowing which of the three
//  things they want to do, so the page they land on says what the three things
//  are and how to ask about one -- and the detail waits behind that request
//  instead of arriving unasked.
//
//  NO EXIT STATUSES HERE. They differ per mode -- an assembly error is 3 under
//  the assembler and 1 under `run`, and status 1 means "written anyway" in one
//  mode and "nothing ran" in another -- so each mode states its own under
//  itself, and a general page could only state them wrongly or at four times
//  this length.
//
//  A LONE `?` OPENS THIS PAGE TOO. It is as65's own convention -- a question
//  mark on its own is how that assembler is asked for its usage -- and at the
//  top level it names no grammar, so it asks the same question `--help` does.
//  Every route below is written with the prefix the reader typed.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::BuildGeneralHelp (const std::string & banner, char flagPrefix)
{
    //  Route, then what waits at the end of it. Padded to a fixed description
    //  column below rather than written into each literal, because `/help` is
    //  three characters narrower than `--help` and a table spaced for one
    //  prefix comes out ragged in the other. Wide enough for the longest route
    //  plus a real gutter: `CassoCli merlin --help` reaches 24, and a column at
    //  25 left that one row with a single space while every other row had four.
    const size_t       kDescriptionColumn = 27;
    const std::string  lp                 = GetLongPrefix (flagPrefix);



    const std::string  routes[][2]        =
    {
        { "as65 "   + lp + "help", "AS65 options and listings" },
        { "merlin " + lp + "help", "Merlin options and listings" },
        { "ca65 "   + lp + "help", "ca65 options and listings" },
        { "ld65 "   + lp + "help", "ld65 options and linker configurations" },
        { "cl65 "   + lp + "help", "cl65 options" },
        { "ar65 "   + lp + "help", "ar65 operations" },
        { "od65 "   + lp + "help", "od65 options" },
        { "run "    + lp + "help", "Run options: load address, entry point, limits" },
        { "disk "   + lp + "help", "Disk commands, their options, and a worked example" },
        { "debug "  + lp + "help", "Debug options: the machine, its disks, the script, the budget" },
        { "mcp "    + lp + "help", "MCP options: the folders a client can use" },
        { "basic "  + lp + "help", "BASIC commands and their options" },
        { "disasm " + lp + "help", "Disassembler options and examples" },
        { lp + "version",          "Version information" },
    };

    std::string        text               = banner;



    text += "\nUsage:\n";

    for (const UsageRow & row : GetUsageRows())
    {
        text += GetUsageLine (row.mode) + "\n";
    }

    text += "\nHelp:\n";

    for (const auto & route : routes)
    {
        std::string  line = "  CassoCli " + route[0];

        //  At least one space even for a route wider than the column, so a
        //  future mode with a long name pushes its description along rather
        //  than running into it.
        do
        {
            line += " ";
        }
        while (line.size() < kDescriptionColumn);

        text += line + route[1] + "\n";
    }

    text += "\n";
    text += BuildExampleCommands (flagPrefix);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::WrapToColumns
//
//  Greedy word wrap. A word wider than the budget takes a line to itself
//  rather than being cut, because every long word in this text is a path or a
//  flag and half of either is worse than a line that runs on.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::WrapToColumns (const std::string & text,
                                            const std::string & indent,
                                            size_t              columns)
{
    std::istringstream  words (text);
    std::string         wrapped;
    std::string         line;
    std::string         word;



    while (words >> word)
    {
        if (line.empty())
        {
            line = indent + word;
            continue;
        }

        if (line.size() + 1 + word.size() > columns)
        {
            wrapped += line + "\n";
            line     = indent + word;
            continue;
        }

        line += " " + word;
    }

    if (!line.empty())
    {
        wrapped += line + "\n";
    }

    return wrapped;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::BuildEmulatorHelp
//
//  What Casso.exe takes on its command line, for the box it shows when it was
//  handed something it could not read, or was asked outright.
//
//  COMPOSED FROM THE PARSER'S TABLE rather than written beside it, for the
//  reason every other page here is: a page written by hand describes the
//  options somebody remembered, and the one that goes missing is the one added
//  last. The flag column is not padded to a description column the way the
//  console pages are -- this text is read in a proportional font, where a
//  column built from spaces does not line up -- so each description sits
//  indented under its flag instead.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::BuildEmulatorHelp (char flagPrefix)
{
    const std::string  indent = "      ";
    std::string        text;



    text  = "Usage:\n";
    text += std::string ("  ") + kEmulatorUsage + "\n";
    text += "\n";
    text += "Options:\n";

    for (const CommandLineHelpRow & row : GetEmulatorRows (flagPrefix))
    {
        text += "  " + row.option + "\n";
        text += WrapToColumns (row.description, indent, kEmulatorLineColumns);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::GetEmulatorRows
//
//  The emulator's option table as rows, for the help dialog's two columns.
//  Composed from the parser's table, as BuildEmulatorHelp is.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<CommandLineHelpRow> CommandLineHelp::GetEmulatorRows (char flagPrefix)
{
    std::vector<CommandLineHelpRow>  rows;



    for (const CommandLineParser::EmulatorFlag & flag : CommandLineParser::GetEmulatorFlags())
    {
        rows.push_back ({ CommandLineParser::FormatLongOption (flag.option, flagPrefix) + flag.valueName,
                          flag.description });
    }

    return rows;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::BuildBasicHelp
//
//  The page of the `basic` subcommand: the usage line, the commands and the
//  options, each option written with the prefix the reader typed.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::BuildBasicHelp (const std::string & banner, char flagPrefix)
{
    const std::string  lp   = GetLongPrefix (flagPrefix);
    std::string        text = banner;



    text += "\nUsage:\n";
    text += GetUsageLine (CommandLineOptions::Subcommand::Basic) + "\n";

    text += "\nBASIC commands:\n";
    text += "  tokenize <listing> <program> " + lp + "applesoft | " + lp + "integer\n";
    text += "                               Write the tokenized program of a text listing\n";
    text += "  list <program> <listing>     Write the text listing of a tokenized program\n";
    text += "  renumber <program> <output>  Renumber the lines and every reference to them\n";
    text += "  xref <program>               Print the variables, the line references and the\n";
    text += "                               CALL, PEEK and POKE addresses\n";

    text += "\nOptions:\n";
    text += "  " + lp + "applesoft                  tokenize: the listing is Applesoft BASIC\n";
    text += "  " + lp + "integer                    tokenize: the listing is Integer BASIC\n";
    text += "  " + lp + "start <n>                  renumber: the first line number (default 10)\n";
    text += "  " + lp + "step <n>                   renumber: the distance between lines (default 10)\n";

    text += "\nA tokenized program is the file as `disk get` writes it without " + lp + "basic.\n";
    text += "The dialect of a tokenized program is detected from its bytes.\n";

    text += "\nExit status:\n";
    text += "  0  The command completed\n";
    text += "  2  Nothing was written\n";

    return text;
}
