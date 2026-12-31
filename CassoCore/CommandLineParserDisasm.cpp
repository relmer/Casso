#include "Pch.h"

#include "CommandLineParser.h"





static constexpr const char *  s_kpszAddressRule = "       An address is hexadecimal, up to FFFF, with or without a leading $.\n";





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::ParseDisasmOptions
//
//      disasm <binary> [--org <addr>] [--out <file>] [--as65 | --merlin | --ca65] [-x]
//             [--entry <addr>] [--data <first>-<last>] [--label <name>=<addr>]
//             [--trace <file>]
//
//  --entry, --data and --label can be repeated.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLineParser::ParseDisasmOptions (
    int                   argc,
    char               *  argv[],
    int                   argIndex,
    CommandLineOptions &  options)
{
    std::string  problem;
    int          i       = argIndex;



    options.disasm.isHelp = IsLoneQuestionMark (argc, argv, argIndex);

    for (int probe = argIndex; probe < argc; probe++)
    {
        if (IsHelpRequest (argv[probe]))
        {
            options.disasm.isHelp = true;
            options.flagPrefix    = (argv[probe][0] == '/') ? '/' : options.flagPrefix;
        }
    }

    if (options.disasm.isHelp)
    {
        return;
    }

    while (i < argc && problem.empty())
    {
        const std::string  arg = argv[i];
        std::string        value;

        if (arg == "-x" || arg == "/x")
        {
            NoteFlagPrefix (arg[0], options);
            options.disasm.isCmos = true;
            i++;
        }
        else if (IsLongOption (arg, "--as65", options))
        {
            options.disasm.dialect = DialectId::As65;
            i++;
        }
        else if (IsLongOption (arg, "--merlin", options))
        {
            options.disasm.dialect = DialectId::Merlin;
            i++;
        }
        else if (IsLongOption (arg, "--ca65", options))
        {
            options.disasm.dialect = DialectId::Ca65;
            i++;
        }
        else if (TryLongOptionValue (arg, "--org", argc, argv, i, value, options))
        {
            HRESULT  hrOrigin = ParseAddress (value.c_str(), options.disasm.origin);

            options.disasm.hasOrigin = SUCCEEDED (hrOrigin);
            problem                  = options.disasm.hasOrigin ? "" : "Error: illegal " + FormatLongOption ("--org", options.flagPrefix) + " value\n" + s_kpszAddressRule;
        }
        else if (TryLongOptionValue (arg, "--entry", argc, argv, i, value, options))
        {
            Word     entry   = 0;
            HRESULT  hrEntry = ParseAddress (value.c_str(), entry);

            options.disasm.entryPoints.push_back (entry);
            problem = SUCCEEDED (hrEntry) ? "" : "Error: illegal " + FormatLongOption ("--entry", options.flagPrefix) + " value\n" + s_kpszAddressRule;
        }
        else if (TryLongOptionValue (arg, "--data", argc, argv, i, value, options))
        {
            problem = AddDisasmRange (value, options);
        }
        else if (TryLongOptionValue (arg, "--label", argc, argv, i, value, options))
        {
            problem = AddDisasmLabel (value, options);
        }
        else if (TryLongOptionValue (arg, "--out", argc, argv, i, options.disasm.outputFile, options))
        {
            problem = !options.disasm.outputFile.empty() ? "" : "Error: " + FormatLongOption ("--out", options.flagPrefix) + " requires a file name\n";
        }
        else if (TryLongOptionValue (arg, "--trace", argc, argv, i, options.disasm.traceFile, options))
        {
            problem = !options.disasm.traceFile.empty() ? "" : "Error: " + FormatLongOption ("--trace", options.flagPrefix) + " requires a file name\n";
        }
        else if (arg.size() > 1 && arg[0] == '-')
        {
            problem = "Error: unknown option '" + arg + "'\n";
        }
        else if (!options.disasm.inputFile.empty())
        {
            problem = "Error: unexpected argument '" + arg + "'\n";
        }
        else
        {
            options.disasm.inputFile = arg;
            i++;
        }
    }

    if (problem.empty() && options.disasm.inputFile.empty())
    {
        problem = "Error: required parameter <binary> missing\n";
    }

    if (!problem.empty())
    {
        Refusal (options) << problem;

        options.parseVerdict = CommandLineOptions::ParseVerdict::Refused;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::AddDisasmRange
//
//  `6100-61FF`, both ends included, or one address.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineParser::AddDisasmRange (const std::string & value, CommandLineOptions & options)
{
    size_t       dash    = value.find ('-');
    std::string  first   = value.substr (0, dash);
    std::string  last    = (dash == std::string::npos) ? first : value.substr (dash + 1);
    Word         low     = 0;
    Word         high    = 0;
    HRESULT      hrLow   = ParseAddress (first.c_str(), low);
    HRESULT      hrHigh  = ParseAddress (last.c_str(), high);



    if (FAILED (hrLow) || FAILED (hrHigh) || low > high)
    {
        return "Error: illegal " + FormatLongOption ("--data", options.flagPrefix) + " value\n"
               "       A range is its first and last address with a dash between them, such as 6100-61FF.\n" + s_kpszAddressRule;
    }

    options.disasm.dataRanges.emplace_back (low, high);
    return "";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser::AddDisasmLabel
//
//  `COUT=FDED`. Whether the label is one the assembler accepts is checked
//  later, where the instruction set is available.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLineParser::AddDisasmLabel (const std::string & value, CommandLineOptions & options)
{
    size_t       equals    = value.find ('=');
    std::string  label     = value.substr (0, equals);
    std::string  text      = (equals == std::string::npos) ? "" : value.substr (equals + 1);
    Word         address   = 0;
    HRESULT      hrAddress = ParseAddress (text.c_str(), address);



    if (label.empty() || FAILED (hrAddress))
    {
        return "Error: illegal " + FormatLongOption ("--label", options.flagPrefix) + " value\n"
               "       A label is followed by = and its address, such as COUT=FDED.\n" + s_kpszAddressRule;
    }

    for (const auto & [usedAddress, usedLabel] : options.disasm.labels)
    {
        if (usedAddress == address || usedLabel == label)
        {
            return "Error: duplicate " + FormatLongOption ("--label", options.flagPrefix) + " value '" + value + "'\n"
                   "       Each address has one label, and each label has one address.\n";
        }
    }

    options.disasm.labels.emplace (address, label);
    return "";
}
