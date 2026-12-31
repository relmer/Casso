#include "Pch.h"

#include "CommandLineHelp.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineHelp::BuildDisasmHelp
//
//  The page of the `disasm` subcommand, each option written with the prefix the
//  reader typed.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineHelp::BuildDisasmHelp (const std::string & banner, char flagPrefix)
{
    constexpr size_t   kOptionColumn = 24;
    const std::string  lp            = GetLongPrefix (flagPrefix);
    std::string        text          = banner;
    const std::string  rows[][2]     =
    {
        { lp + "org <addr>",                 "The address the file loads at. Not needed for a file with a DOS 3.3 header" },
        { lp + "out <file>",                 "Write the source to a file instead of standard output" },
        { lp + "as65",                       "Write as65 source. This is the default" },
        { lp + "merlin",                     "Write Merlin source" },
        { lp + "ca65",                       "Write ca65 source" },
        { GetShortPrefix (flagPrefix) + "x", "Disassemble 65C02 code" },
        { lp + "entry <addr>",               "Another address where code starts" },
        { lp + "data <first>-<last>",        "Addresses that are data, both ends included" },
        { lp + "label <name>=<addr>",        "The label for an address, in the program or outside it" },
        { lp + "trace <file>",               "A CPU trace file from Casso. The instructions in it are code" },
    };



    text += "\nUsage:\n";
    text += GetUsageLine (CommandLineOptions::Subcommand::Disasm) + "\n";

    text += "\n  <binary>   A 6502 program, such as a file written by `disk get`.\n";

    text += "\nCode is followed from the first byte, and every other byte is data.\n";
    text += "The source assembles to the same bytes with `CassoCli as65`, or with\n";
    text += "`CassoCli merlin` for Merlin source and `CassoCli cl65` for ca65 source.\n";

    text += "\nOptions:\n";

    for (const auto & row : rows)
    {
        text += std::format ("  {:<{}} {}\n", row[0], kOptionColumn, row[1]);
    }

    text += "\nAddresses are hexadecimal, with or without a leading $.\n";
    text += lp + "entry, " + lp + "data and " + lp + "label can be repeated.\n";

    text += "\nA jump through a pointer or to an address the program pushed can't be followed.\n";
    text += "Each one is listed at the top of the source. Add its destinations with " + lp + "entry,\n";
    text += "or start Casso with " + lp + "trace, run the program, choose Debug > Save CPU trace,\n";
    text += "and pass that file with " + lp + "trace.\n";

    text += "\nExamples:\n";
    text += "  CassoCli disk get mydisk.dsk PROG " + lp + "out prog.bin\n";
    text += "  CassoCli disasm prog.bin " + lp + "org 6000 " + lp + "out prog.a65\n";
    text += "  CassoCli disasm prog.bin " + lp + "org 6000 " + lp + "entry 6040 " + lp + "label COUT=FDED\n";
    text += "  CassoCli disasm prog.bin " + lp + "org 6000 " + lp + "ca65 " + lp + "out prog.s\n";

    text += "\nExit status:\n";
    text += "  0  The source was written\n";
    text += "  2  Nothing was written\n";

    return text;
}
