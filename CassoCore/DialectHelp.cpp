#include "Pch.h"

#include "DialectHelp.h"

#include "DialectProfile.h"
#include "DialectRegistry.h"



//  The order categories print in, which is the order someone reads them in:
//  what comes out first, then what to look at, then what to debug with, then
//  the rest. Fixed here rather than taken from the flag table, so a row added
//  in the middle of a table does not reshuffle the help.
static constexpr CommandLineParser::FlagCategory  s_kCategoryOrder[] =
{
    CommandLineParser::FlagCategory::AssembledCode,
    CommandLineParser::FlagCategory::OutputFormat,
    CommandLineParser::FlagCategory::Listing,
    CommandLineParser::FlagCategory::Debug,
    CommandLineParser::FlagCategory::General,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::GetAllDialects
//
//  Every dialect the command line can select, swept from the registry rather
//  than listed here.
//
//  A dialect added to the registry documents itself. Listing them by hand is
//  how a tool ends up supporting something its help has never heard of -- and
//  the whole point of naming the dialect on the command line is lost if the
//  reader cannot find out which names there are.
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::GetAllDialects (char flagPrefix)
{
    std::string  text = "\nDialects (the assembler the source is written for, which must be given explicitly):\n";



    for (const DialectRegistry::Entry & entry : DialectRegistry::GetAllDialects())
    {
        text += GetDialect (*entry.profile, flagPrefix);
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::GetDialect
//
//  One dialect: how it is selected, and its own flags.
//
//  Each part is absent when the profile has nothing to say, rather than printed
//  empty. A dialect with no flags of its own reduces to its selection line,
//  which is the honest description of it.
//
//  WHERE A SUBSET ENDS IS NOT HERE. The Merlin boundary is six paragraphs of
//  why, and a reader who typed --help wanted the flags. It lives in
//  docs/Assembler.md, where there is room to explain what widens each one.
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::GetDialect (const DialectProfile & profile, char flagPrefix)
{
    std::string  text;



    text  = std::string ("\n  ") + profile.GetName() + " <source> [flags]\n";
    text += GetDialectFlags (profile, flagPrefix);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::GetDialectFlags
//
//  The flag lines alone, for a caller that prints its own heading.
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::GetDialectFlags (const DialectProfile & profile, char flagPrefix)
{
    return ComposeFlagLines (profile.GetId(), flagPrefix);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeFlagLines
//
//  A dialect's own flags, from the same table its parser walks.
//
//  BOTH DIALECTS FEED THIS NOW. AS65's grammar resisted a table only while a
//  row was a single character -- `-s2` is not `-s` followed by `2` -- and an
//  option matched as a STRING, longest first, settled that. An empty span is
//  still a legitimate answer, for a dialect that adds no flags of its own.
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeFlagLines (DialectId dialect, char flagPrefix)
{
    //  Wide enough for the longest rendered flag plus a real gutter. as65's
    //  `-d[<name>[=<value>]]` is 20 characters at an indent of 4, and a row
    //  that reaches the description column with one space left has no gutter
    //  for the wrapper to find -- so its continuation fell back to the left
    //  margin instead of lining up under the text it continues.
    constexpr size_t                                      kDescriptionColumn = 27;
    std::span<const CommandLineParser::DialectFlag>       flags              = CommandLineParser::GetFlags (dialect);
    std::span<const CommandLineParser::OutputFormatFlag>  formats            = CommandLineParser::GetOutputFormats (dialect);
    std::string                                           text;
    std::string                                           rendered;



    // Grouped by what the reader is trying to do, in a fixed order rather than
    // the table's. A category with no rows prints no heading, so a dialect that
    // writes no debug file is not offered an empty section.
    for (CommandLineParser::FlagCategory category : s_kCategoryOrder)
    {
        std::string  group;

        for (const CommandLineParser::DialectFlag & flag : flags)
        {
            if (flag.category != category)
            {
                continue;
            }

            rendered = std::string ("    ") + flagPrefix + flag.option;

            // Three shapes, and each one is read off the row rather than chosen
            // here. A value that may be SEPARATED is written with the space,
            // because that form parses; writing `-l <file>` would document a
            // form the parser reads as a filename called `<file>` and a source
            // that has gone missing. An attached value is joined, and it is
            // bracketed only when the flag HAS a bare form -- brackets mean
            // optional, and `-h[<lines>]` promised a bare `-h` that is refused.
            if (flag.valueName[0] != '\0')
            {
                bool  separable = flag.attachment == CommandLineParser::Attachment::AttachedOrSeparate;
                bool  optional  = flag.bareDefault != nullptr;

                if (separable)
                {
                    rendered += std::string (" ") + flag.valueName;
                }
                else
                {
                    rendered += optional ? std::string ("[") + flag.valueName + "]"
                                         : std::string (flag.valueName);
                }
            }

            group += PadTo (rendered, kDescriptionColumn) + flag.description + "\n";
        }

        // The long-option formats print under the same heading as `-s` and
        // `-s2`, because they answer the same question and only one of the
        // four can be asked. They used to sit with the assembled-code flags,
        // which left a reader picking the formats out of a run of eight.
        //  Where the object goes when it goes onto a disk. Under the
        //  assembled-code heading rather than the format one: these decide
        //  WHERE the object lands and what it is called there, which is the
        //  same question the output name answers, while a format decides what
        //  shape the bytes take inside it.
        //
        //  Both dialects get them, because sending the object onto a disk is
        //  the assembler's capability rather than one dialect's. The ca65
        //  command is the exception: an object file has to be linked first.
        if (category == CommandLineParser::FlagCategory::AssembledCode && dialect != DialectId::Ca65)
        {
            for (const CommandLineParser::ImageTargetFlag & target : CommandLineParser::GetImageTargetFlags())
            {
                group += PadTo (std::string ("    ") + CommandLineParser::FormatLongOption (target.option, flagPrefix)
                                    + target.valueName,
                                kDescriptionColumn)
                       + target.description + "\n";
            }
        }

        if (category == CommandLineParser::FlagCategory::OutputFormat)
        {
            for (const CommandLineParser::OutputFormatFlag & format : formats)
            {
                group += PadTo (std::string ("    ") + CommandLineParser::FormatLongOption (format.option, flagPrefix),
                                kDescriptionColumn)
                       + format.description + "\n";
            }
        }

        if (!group.empty())
        {
            text += std::string ("\n  ") + CommandLineParser::DescribeCategory (category) + "\n" + group;
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeCa65LongOptionLines
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeCa65LongOptionLines (char flagPrefix)
{
    constexpr size_t  kDescriptionColumn = 33;
    std::string       text               = "\n  Long options:\n";
    std::string       rendered;



    for (const CommandLineParser::Ca65LongOption & option : CommandLineParser::GetCa65LongOptions())
    {
        rendered = "    " + CommandLineParser::FormatLongOption (std::string ("--") + option.name, flagPrefix);

        if (option.valueName[0] != '\0')
        {
            rendered += std::string (" ") + option.valueName;
        }

        text += PadTo (rendered, kDescriptionColumn)
              + (option.flag != nullptr ? std::string ("Same as ") + flagPrefix + option.flag : std::string (option.description))
              + "\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeLd65OptionLines
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeLd65OptionLines (char flagPrefix)
{
    constexpr size_t  kDescriptionColumn = 27;
    constexpr size_t  kLongColumn        = 33;



    return ComposeLinkOptionLines (CommandLineParser::GetLd65Options(), flagPrefix, kDescriptionColumn, kLongColumn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeCl65OptionLines
//
//  Without the options that are errors.
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeCl65OptionLines (char flagPrefix)
{
    constexpr size_t                            kDescriptionColumn = 34;
    constexpr size_t                            kLongColumn        = 37;
    std::vector<CommandLineParser::Ld65Option>  options;



    for (const CommandLineParser::Cl65Option & each : CommandLineParser::GetCl65Options())
    {
        if (each.use != CommandLineParser::Cl65Use::Compiler && each.use != CommandLineParser::Cl65Use::Missing)
        {
            options.push_back (each.option);
        }
    }

    return ComposeLinkOptionLines (options, flagPrefix, kDescriptionColumn, kLongColumn);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeAr65OperationLines
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeAr65OperationLines()
{
    constexpr size_t  kDescriptionColumn = 28;
    std::string       text;



    for (const CommandLineParser::Ar65Operation & each : CommandLineParser::GetAr65Operations())
    {
        text += PadTo (std::format ("    {} {}", each.letter, each.operands), kDescriptionColumn) + each.description + "\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeOd65OptionLines
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeOd65OptionLines (char flagPrefix)
{
    constexpr size_t  kNameColumn        = 8;
    constexpr size_t  kDescriptionColumn = 28;
    std::string       text;
    std::string       name;



    for (const CommandLineParser::Od65Option & each : CommandLineParser::GetOd65Options())
    {
        name  = PadTo (each.flag[0] != '\0' ? std::format ("    {}{}", flagPrefix, each.flag) : "", kNameColumn);
        text += PadTo (name + CommandLineParser::FormatLongOption (each.name, flagPrefix), kDescriptionColumn) + each.description + "\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::ComposeLinkOptionLines
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::ComposeLinkOptionLines (
    std::span<const CommandLineParser::Ld65Option> options,
    char                                           flagPrefix,
    size_t                                         descriptionColumn,
    size_t                                         longColumn)
{
    std::string  text;
    std::string  longLines = "\n  Long options:\n";
    std::string  written;
    std::string  value;



    for (CommandLineParser::FlagCategory category : s_kCategoryOrder)
    {
        std::string  group;

        for (const CommandLineParser::Ld65Option & option : options)
        {
            if (option.category != category)
            {
                continue;
            }

            value   = option.valueName[0] != '\0' ? std::string (" ") + option.valueName : std::string();
            written = option.flag[0] != '\0' ? std::string (1, flagPrefix) + option.flag
                                             : CommandLineParser::FormatLongOption (std::string ("--") + option.name, flagPrefix);
            group  += PadTo ("    " + written + value, descriptionColumn) + option.description + "\n";

            if (option.flag[0] != '\0' && option.name[0] != '\0')
            {
                longLines += PadTo ("    " + CommandLineParser::FormatLongOption (std::string ("--") + option.name, flagPrefix) + value, longColumn)
                           + "Same as " + flagPrefix + option.flag + "\n";
            }
        }

        if (!group.empty())
        {
            text += std::string ("\n  ") + (category == CommandLineParser::FlagCategory::AssembledCode ? "Linked program:" : CommandLineParser::DescribeCategory (category))
                  + "\n" + group;
        }
    }

    return text + longLines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DialectHelp::PadTo
//
//  Right-pads to a column, leaving a single space where the text is already
//  that wide, so a long flag name pushes its description along instead of
//  running into it.
//
////////////////////////////////////////////////////////////////////////////////

std::string DialectHelp::PadTo (const std::string & text, size_t width)
{
    std::string  padded = text;
    bool         fits   = text.size() < width;



    padded += fits ? std::string (width - text.size(), ' ') : std::string (" ");

    return padded;
}
