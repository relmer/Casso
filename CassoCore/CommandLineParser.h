#pragma once

#include "CommandLineOptions.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineParser
//
//  Turns an argv into a CommandLineOptions. Pure data-in / data-out: it reads
//  no files, writes nothing, and prints nothing, which is what lets the
//  UnitTest project exercise the whole grammar.
//
//  The one thing the grammar genuinely needs from the filesystem -- does
//  `build` name a real `build.a65`? -- arrives as an injected predicate rather
//  than a direct probe, so a test supplies a synthetic answer and the
//  executable supplies the real check.
//
//  The subcommand table is data, so adding a subcommand is one row plus its
//  own flag parser. It used to be a single `first != "run"` test, which meant
//  every new subcommand reshaped the dispatcher.
//
//  An unrecognized first argument is an ERROR. It used to be taken for a source
//  filename, which is how as65 was invoked, and that guess is what made the
//  dialect something the tool decided rather than something the invocation
//  said. Every dialect is now named by a subcommand of its own.
//
////////////////////////////////////////////////////////////////////////////////

class CommandLineParser
{
public:
    //
    //  One refusal, accumulated into the options rather than printed.
    //
    //  It is written at the point of refusal in the same `<<` chain the code
    //  there already used, and lands in options.refusalMessage when the
    //  statement ends. The executable prints it, AFTER the mode's help, so the
    //  explanation is the last thing on the screen rather than the first thing
    //  a long page scrolled away.
    //
    class Refusal
    {
    public:
        explicit Refusal (CommandLineOptions & options) : m_options (options) {}

        ~Refusal()
        {
            m_options.refusalMessage += m_text.str();
        }

        Refusal (const Refusal &)             = delete;
        Refusal & operator= (const Refusal &) = delete;

        template <typename T>
        Refusal & operator<< (const T & value)
        {
            m_text << value;
            return *this;
        }

    private:
        CommandLineOptions &  m_options;
        std::ostringstream    m_text;
    };

    // Answers "does this path exist?" without the parser touching the disk.
    using FileExistsFn = std::function<bool (const std::string &)>;

    // One row of the subcommand table. Nested rather than declared in the
    // .cpp: a bare struct there has external linkage and no keyword can
    // change that.
    struct SubcommandName
    {
        const char                      *  name;
        CommandLineOptions::Subcommand     token;
    };

    // One row of the disk-command table, nested for the same reason
    // SubcommandName is: a bare struct in the .cpp would have external linkage
    // that no keyword can take away.
    struct DiskCommandName
    {
        const char                                * name;
        CommandLineOptions::DiskOptions::Command    command;
    };

    //  The column width a bare -w selects. Named rather than written twice,
    //  because the usage text quotes the number and a help that quotes a
    //  different one from the parser is worse than one that quotes none.
    static constexpr int  kWideListingColumns = 133;

    //
    //  What each mode's exit statuses mean, STATED UNDER THAT MODE BECAUSE THEY
    //  DIFFER.
    //
    //  One combined block used to stand near the top of the help and claim to
    //  hold for every mode. It did not. An assembly error exits 3 when a source
    //  file is assembled and 1 when `run` assembles the same file, and status 1
    //  means "the output was written anyway" in one mode and "nothing ran" in
    //  the other -- so a script that read the shared block and branched on 1
    //  learned the opposite of the truth in whichever mode it was not thinking
    //  of. Three statements that are each true beat one statement that is true
    //  of nothing.
    //
    //  THE ASSEMBLER'S LIST IS as65'S LIST. 0, 1, 2 and 3 carry the meanings the
    //  as65 manual assigns them, and warnings report 5 because as65 has no
    //  status for them. See As65ExitStatus for why 1 moved.
    //
    //  4 IS LISTED AND IS NEVER RETURNED, which is the one entry here that
    //  documents somebody else's tool. as65 spends it on a failed allocation,
    //  and a script ported from as65 may well still test for it; finding it
    //  absent from this list would leave the reader deciding whether it was
    //  renumbered, quietly merged into another status, or simply forgotten.
    //  Naming it settles that in one line, and the line can afford to be
    //  cheerful about it, because a 6502 assembler exhausting a modern host's
    //  memory to fill 64 KB is not a failure mode anybody needs to plan for.
    //
    //  IT IS A TABLE RATHER THAN PROSE. Four lines of explanation per status
    //  said what each one covered and what a script should conclude, which is
    //  reading for somebody porting a build and noise for everybody looking up a
    //  number they just got back. What the statuses MEAN belongs in the header
    //  that assigns them, and that is where it now lives.
    //
    //  Every line below was measured by running the built binary, not carried
    //  over from the text it replaces.
    //
    //  These live beside the grammar so the test assembly can read them. The
    //  console executable is not linked there, so a claim written next to the
    //  printing code is a claim nothing can check. `disk` keeps its own, beside
    //  the runner that assigns it -- see DiskCommandRunner.
    //
    //  Status 4 is filled in at print time, so BuildAssembleExitCodes below is
    //  what a page prints. This is the rest of it, and what a test reads when
    //  the machine's memory is beside the point.
    static constexpr const char *  kAssembleExitStatusHelpText =
        "    0  Assembled successfully\n"
        "    1  Bad command line\n"
        "    2  Error opening source or output file\n"
        "    3  Error assembling source file\n"
        "    4  Out of memory, according to AS65\n"
        "    5  Assembled with warnings";

    static constexpr const char *  kLibraryExitStatusHelpText =
        "    0  Finished successfully\n"
        "    1  Bad command line\n"
        "    2  Error opening an input file or writing an output file\n"
        "    3  Error in a library, or in an object file or module\n"
        "    5  Finished with warnings";

    static constexpr const char *  kDumpExitStatusHelpText =
        "    0  Finished successfully\n"
        "    1  Bad command line\n"
        "    2  Error opening an input file\n"
        "    3  Error in an object file";

    static constexpr const char *  kLinkExitStatusHelpText =
        "    0  Linked successfully\n"
        "    1  Bad command line\n"
        "    2  Error opening an input file or writing an output file\n"
        "    3  Error linking\n"
        "    5  Linked with warnings";

    //  `cl65`, which can fail in either step.
    static constexpr const char *  kBuildExitStatusHelpText =
        "    0  Built successfully\n"
        "    1  Bad command line\n"
        "    2  Error opening an input file or writing an output file\n"
        "    3  Error assembling or linking\n"
        "    5  Built with warnings";

    //  The same table with 4 told properly, which needs a number this library
    //  will not go and get for itself: the console executable asks the OS and
    //  passes the answer in. Zero means it could not find out, and the line
    //  falls back to saying "your machine" rather than inventing a size.
    //  `withAs65sOutOfMemory` names status 4, which nothing returns and
    //  which belongs to as65 rather than to this tool. The Merlin page
    //  leaves it out: a reader there has no as65 build script to port and
    //  no reason to be told what a status they will never see once meant
    //  in an assembler they are not using.
    static std::string  BuildAssembleExitCodes (unsigned installedGigabytes,
                                                bool     withAs65sOutOfMemory = true);

    //  Installed memory as a person would say it, from what the OS reports.
    //
    //  A machine with 32 GB fitted answers 31 or 34,359,738,368-minus-a-bit
    //  depending on which API is asked and what the firmware reserved, and
    //  "on your 31GB machine" reads like a bug. Rounded UP to the next size
    //  anybody actually buys.
    static unsigned  RoundToInstalledSize (uint64_t bytes);

    //
    //  A listing filename with `.lst` supplied when the reader gave no
    //  extension of their own.
    //
    //  `-lfoo` wrote a file literally called `foo`, which is as65's reading
    //  and is a file a person then has to work out how to open. A name that
    //  already carries an extension is untouched, and one ending in a DOT is
    //  somebody asking for no extension at all: the dot is removed and
    //  nothing is added, so `-lfoo.` is the way to insist on `foo`.
    //
    static std::string  ApplyListingExtension (const std::string & name);

    static constexpr const char *  kRunExitStatusHelpText =
        "    0  Success: execution reached the stop address or cycle limit\n"
        "    1  Error assembling or linking source\n"
        "    2  Error: bad command line or error opening file\n"
        "    3  Error: execution encountered an illegal instruction";

    //  `debug` in batch mode. Status 1 takes precedence over 3 when a command
    //  failed and the last run also ended on its budget.
    static constexpr const char *  kDebugExitStatusHelpText =
        "    0  Every command returned ok or not available\n"
        "    1  At least one command returned error or unknown\n"
        "    2  Usage error, or the machine or a disk could not be loaded\n"
        "    3  The last run the script started ended on its cycle budget";

    //  The status `run` and `disk` both spend on a command line they refused.
    //  Named here rather than written as a 2 at the point of use, so it sits
    //  beside the tables that document it.
    static constexpr int  kNothingStarted = 2;

    //  What a REFUSED command line exits with, which is not one number: the
    //  tables above assign it separately. Public, and in the library, because
    //  the console executable is where the exit code is returned and the test
    //  assembly does not link it -- a status decided there is a decision
    //  nothing can check. See As65ExitStatus for the same argument at length.
    static int  GetExitCodeForRefusal (CommandLineOptions::Subcommand mode);

    //
    //  What KIND of value a flag takes, which decides three things at once: how
    //  the value is read, whether a concatenated group may continue past it, and
    //  how the value appears in help.
    //
    //  THE GROUP RULE IS as65's OWN, and it is derived here rather than written
    //  into each flag: "no other option can follow one that may have a string
    //  parameter. Other options can follow one that has a numeric parameter."
    //  So None and Number let the walk continue at the next character; Filename
    //  and SymbolDefinition consume the rest of the argument, because a name
    //  would otherwise swallow whatever came after it.
    //
    enum class ValueKind
    {
        None,              // the flag is the whole of it
        Number,            // digits, and the group may continue after them
        Filename,          // a path, which takes the rest of the argument
        SymbolDefinition,  // as65's -d: NAME, or NAME=VALUE
    };

    //  Whether a flag's value may be a separate argument, or must be attached.
    //
    //  as65 attaches every value. `-o` is the one exception, and it can be,
    //  because it has no bare form: whatever follows it can only be its
    //  filename. Every other flag here has a bare form, which is what would
    //  leave a separated value ambiguous.
    enum class Attachment
    {
        AttachedOnly,
        AttachedOrSeparate,
    };

    // Which part of the job a flag belongs to, so help can group them. Someone
    // looking for "how do I get a listing" should find the listing flags
    // together rather than scanning one alphabetical run for the four that
    // apply.
    //
    //  WHAT IS ASSEMBLED AND WHAT SHAPE IT IS WRITTEN IN ARE TWO QUESTIONS, and
    //  they were one category until a reader had to pick `-o`, `-x`, `-d`, `-s`,
    //  `-s2`, `-z`, `--flat` and `--dos-bin` out of a single run of eight. The
    //  formats are mutually exclusive with each other and with nothing else in
    //  the list, which is exactly the sort of thing a heading says for free.
    //
    enum class FlagCategory
    {
        AssembledCode,   // what is assembled
        OutputFormat,    // and what shape it is written in -- pick one
        Listing,         // the human-readable listing
        Debug,           // symbol and debug files
        General,         // everything else about the run itself
    };

    // One flag of a dialect's own grammar, as data. The table is what the
    // parser walks AND what the help text is generated from, so the two cannot
    // describe different tools.
    //
    //  THE OPTION IS A STRING, NOT A LETTER, and that is what stops `-s2` from
    //  being a special case. `s` and `s2` are simply two rows, and the walk
    //  takes the LONGEST row that matches at each position -- so `-s2out.hex`
    //  is Intel HEX to out.hex rather than S-records to a file called 2out.hex.
    //
    //  THAT AMBIGUITY IS REAL AND as65 HAS IT TOO: `-s` takes an optional
    //  attached filename, so both readings parse. Longest match settles it, at
    //  the documented cost that `-s` cannot name a file beginning with `2`.
    //  It was settled before by a hand-written peek inside the `s` arm; stating
    //  it once for the whole grammar is the only change.
    //
    //  bareDefault is what the flag means with no value attached, and it is
    //  data because it differs per flag: a bare `-w` is 133 columns, a bare `-d`
    //  defines DEBUG as 1, a bare `-l` lists to stdout. nullptr means a bare
    //  form is refused.
    //
    struct DialectFlag
    {
        const char   *  option;        // "s", "s2", "d" -- longest match wins
        ValueKind       value;
        Attachment      attachment;
        const char   *  bareDefault;   // what a bare flag means, or nullptr
        FlagCategory    category;
        const char   *  valueName;     // how the value appears in help
        const char   *  description;
    };

    // One output FORMAT a dialect's grammar accepts, as data, for the same
    // reason DialectFlag is: the parser walks this table and the help text is
    // generated from it, so a format the tool accepts and one the tool
    // documents cannot come apart.
    //
    // Named as a whole word rather than a letter, because these name a file format
    // rather than an assembler option, and the as65 grammar already writes
    // them that way.
    struct OutputFormatFlag
    {
        const char                    *  option;
        CommandLineOptions::OutputFormat format;
        const char                    *  description;
    };

    // The heading a category prints under, so the wording lives with the enum
    // rather than at whichever call site printed it first.
    static const char *  DescribeCategory (FlagCategory category);

    struct OutputFormatTable
    {
        DialectId                 dialect;
        const OutputFormatFlag  * formats;
        size_t                    count;
    };

    // Which dialect a flag table belongs to. A row rather than a test on the
    // dialect, so a dialect with a grammar of its own is added by stating it
    // and a dialect without one simply has no row.
    struct DialectFlagTable
    {
        DialectId             dialect;
        const DialectFlag  *  flags;
        size_t                count;
    };

    //
    //  The flag a dialect's table matches at `at`, longest row first, with how
    //  many characters it consumed. Null when nothing matches.
    //
    //  PUBLIC BECAUSE LONGEST MATCH IS A RULE, not an implementation detail.
    //  It is what makes `-s2` an option rather than `-s` carrying the filename
    //  `2`, and a rule that decides between two readings of the same argument
    //  is one a test has to be able to state directly.
    //
    static const DialectFlag *  MatchFlag (DialectId dialect,
                                           const std::string & text,
                                           size_t at,
                                           size_t & outLength);

    static CommandLineOptions  Parse (int argc, char * argv[], const FileExistsFn & fileExists);

    //  The emulator GUI's grammar, over the SAME option table mechanism the
    //  tool's own modes use. Starts at argv[0] because a GUI command line has
    //  no subcommand word ahead of its flags. See EmulatorOptions for which
    //  arguments it tolerates, which it reads as a disk, and which it refuses.
    static CommandLineOptions::EmulatorOptions  ParseEmulator (int argc, char * argv[]);

    //  A --saved-state value: keep, replace or ask, in any case.
    static bool  TryParseSavedStateChoice (const std::string & text, SavedStateChoice & choice);

    //  One documented option of the emulator GUI, as data. The usage text is
    //  composed from these, so the program cannot describe an option it does
    //  not take or take one it does not describe.
    struct EmulatorFlag
    {
        const char *  option;
        const char *  valueName;
        const char *  description;
    };

    //  The emulator's documented options, and the long names its parser
    //  canonicalizes a `/` form against. Two tables because they answer
    //  different questions -- one is what a reader is shown, the other is what
    //  `/machine` is rewritten through -- and a sweep holds them together.
    static std::span<const EmulatorFlag>  GetEmulatorFlags       ();
    static std::span<const char * const>  GetEmulatorLongOptions ();

    //  Whether a relaunch after a self-update repeats an emulator option from
    //  the original command line. Repeat is for options that describe how this
    //  process runs (its title, a trace); Drop is for options whose effect is
    //  already saved in the preferences, where repeating them would undo what
    //  the user changed during the session, and for the relaunch's own flags.
    enum class RelaunchRule
    {
        Repeat,
        Drop,
    };

    //  What an emulator option takes after it: nothing, a value, or an
    //  optional size (`--trace 50M`), the way ParseEmulator reads it.
    enum class OptionValue
    {
        None,
        Required,
        OptionalSize,
        OptionalPath,
    };

    //  One entry per name in GetEmulatorLongOptions, each with its decision
    //  made explicitly; a sweep fails when an option has none.
    struct EmulatorRelaunchRule
    {
        const char *  option;
        OptionValue   value;
        RelaunchRule  rule;
    };

    static std::span<const EmulatorRelaunchRule>  GetEmulatorRelaunchRules();

    //  The arguments of an emulator command line that a relaunch repeats, in
    //  their canonical `--name` form, each followed by its value when it has
    //  one. A `--name=value` form stays one argument.
    static std::vector<std::string>  SelectRelaunchArguments (int argc, char * argv[]);

    //  What Windows may put on a GUI program's command line unbidden, without
    //  a prefix and in lower case. Tolerated by name, which is what lets every
    //  other unknown flag be refused.
    static std::span<const char * const>     GetShellSuppliedArguments();

    //  Whether one argument is one of those, under either prefix and in any
    //  case. The shell writes `-Embedding` and `/Embedding` and nothing
    //  promises which.
    static bool  IsShellSuppliedArgument (const std::string & arg);

    //  Whether an argument was WRITTEN as an option -- a prefix and at least
    //  one character after it -- which is what separates a typo worth
    //  reporting from a path worth mounting.
    static bool  IsFlagShaped (const std::string & arg);

    //  A --trace size like "20M", "500000" or "2G" as a ring-entry count.
    //  Suffixes K/M/G multiply by 1e3/1e6/1e9; an unrecognized suffix leaves
    //  the bare number rather than rejecting it, so "20X" is 20 entries and
    //  not an error at startup.
    static size_t  ParseTraceSize (const std::string & text);

    //  A --seed value, decimal or hex after 0x or $. False for anything else,
    //  including a value too large for 64 bits.
    static bool    TryParseSeed   (const std::string & text, uint64_t & seed);

    // Whether one argument is the user asking for usage text, in any form
    // and either prefix. Public because a subcommand's own grammar has to ask
    // the same question the top level does.
    static bool  IsHelpRequest (const std::string & arg);

    // as65's unadorned `?`, which is a request only when it is the ONLY
    // parameter -- so this is handed the whole tail rather than one argument.
    static bool  IsLoneQuestionMark (int argc, char * argv[], int startIndex);

    // Shared with the executable, which needs the same tests when it decides
    // how to treat an input path and which output writer to use, and the same
    // answer about where a path's extension begins when it names an output
    // after an input.
    static bool         IsAssemblySource (const std::string & path);
    static bool         EndsWith         (const std::string & str, const std::string & suffix);
    static std::string  StripExtension   (const std::string & path);

    // Every accepted disk command, aliases included, for the same reason -- and
    // because the help output has to describe all of them.
    static std::span<const DiskCommandName>    GetAllDiskCommands();

    //  The long options each grammar takes, in the order the tables hold them
    //  and without their `--`.
    //
    //  EXPOSED SO A TEST CAN ASK THE GRAMMAR WHAT IT ACCEPTS rather than
    //  restate it. A switch nobody exercised was a switch nobody would notice
    //  breaking, and ten of them had never appeared in a test at all. A
    //  coverage test that reads these can fail when a row is added without
    //  one; a hand-written list of the same names cannot.
    static std::span<const char * const>    GetAs65LongOptions();

    //  One long option of the ca65 grammar. `flag` is the short flag that
    //  does the same, or null.
    struct Ca65LongOption
    {
        const char  * name;          // without the dashes
        const char  * flag;
        const char  * valueName;     // empty when the option has no value
        const char  * description;   // empty when `flag` has it
    };

    static std::span<const Ca65LongOption>  GetCa65LongOptions();

    //  The values of -t.
    static std::span<const std::string_view>  GetCa65Targets();

    //  One option of the `ld65` grammar, without its dashes.
    struct Ld65Option
    {
        const char    * flag;          // empty when it has a long form only
        const char    * name;          // empty when it has a short form only
        const char    * valueName;     // empty when the option has no value
        FlagCategory    category;
        const char    * description;
    };

    static std::span<const Ld65Option>  GetLd65Options();

    //  Which part of `cl65` uses an option. The last two are options of cc65's
    //  cl65 that Casso does not have.
    enum class Cl65Use
    {
        Cl65,
        Assembler,
        Linker,
        Both,
        Nothing,
        Compiler,
        Missing,
    };

    //  One option of the `cl65` grammar. `key` is what ApplyCa65Option,
    //  ApplyLd65Option, or ApplyCl65Option reads.
    struct Cl65Option
    {
        Ld65Option    option;
        Cl65Use       use;
        const char  * key;
    };

    static std::span<const Cl65Option>  GetCl65Options();

    //  One operation of the `ar65` grammar. It is a letter without a dash.
    struct Ar65Operation
    {
        char                                         letter;
        const char                                 * operands;     // empty when it has none
        CommandLineOptions::Ar65Options::Operation   operation;    // None for v and V
        const char                                 * description;
    };

    static std::span<const Ar65Operation>  GetAr65Operations();

    //  One option of the `od65` grammar.
    struct Od65Option
    {
        const char  * flag;            // empty when it has a long form only
        const char  * name;            // with its two dashes
        uint32_t      tables;          // of Cc65ObjectDumper
        const char  * description;
    };

    static std::span<const Od65Option>  GetOd65Options();

    // One option that sends the object onto a disk, as data. The parser walks
    // these and the help is composed from them, so the tool cannot document an
    // option it does not take or take one it does not document.
    struct ImageTargetFlag
    {
        const char *  option;
        const char *  valueName;
        const char *  description;
    };

    // The options that send the object onto a disk. Both assembler grammars
    // take them, because the capability is the assembler's rather than a
    // dialect's.
    static std::span<const ImageTargetFlag>  GetImageTargetFlags();

    // Reads an --on-change value into an intent, answering false for a word
    // that is not one. One function rather than one per grammar: `disk put`
    // and both assembler grammars take the same flag, and three copies of a
    // two-word mapping is three places for them to drift apart.
    static bool         TryReadExternalChangeIntent (const std::string & value, ExternalChangeIntent & outIntent);

    // Refuses the options that describe a placement on a volume when no volume
    // was named. Both assembler grammars ask, the options being the
    // assembler's rather than a dialect's.
    static void                           RefuseImageOptionsWithoutAnImage (CommandLineOptions & options);
    static std::span<const char * const>  GetRunLongOptions                ();
    static std::span<const char * const>  GetDebugLongOptions              ();
    static std::span<const char * const>  GetMcpLongOptions                ();
    static std::span<const char * const>  GetDiskOptionNames               ();

    //  Every option the `disk` grammar takes, comma-separated and in their `--` form,
    //  for the refusal an argument that is none of them earns.
    //
    //  Read from the parser's own table rather than retyped, for the reason
    //  DiskCommandRunner::DescribeAcceptedCommands already gives: a retyped list
    //  is a list that goes stale, and the one place it shows is a suggestion
    //  that omits the option the user was reaching for.
    static std::string  DescribeDiskOptions();

    //  The two questions that decide what a surplus argument is TOLD, and the
    //  two that decide whether an option was unknown or merely starved of its
    //  value. Public for the reason GetAllSubcommands is: the answers reach the
    //  user only as text on the error stream, which the parser writes and does
    //  not keep, so a test can pin the rule here or nowhere.
    //
    //  IsPlainDecimal    -- a word that is only digits: a separated value.
    //  GetTrailingParameterFlag -- the letter a flag group ends on, when that
    //                       letter takes a parameter, and 0 otherwise.
    static bool  IsPlainDecimal           (const std::string & text);
    static char  GetTrailingParameterFlag (const std::string & previous);

    //  Whether an argument is the BACK HALF of one a shell cut in two, with the
    //  argument in front of it as the front half. Public because it is the
    //  predicate the repair below turns on, and a rule that silently rejoins two
    //  arguments is one a test has to be able to state exactly.
    static bool  IsShellSplitFragment (const std::string & previous,
                                       const std::string & arg);

    //
    //  The command line as it was TYPED, with any halves PowerShell cut put back
    //  together.
    //
    //  THE TOOL USED TO REFUSE THIS COMMAND LINE AND EXPLAIN THE SHELL TO THE
    //  USER. The explanation was accurate and the refusal was still the wrong
    //  answer: `CassoCli prog.a65 -oprog.bin` is a correct as65 command line,
    //  the user typed it correctly, and it failed for a reason that had nothing
    //  to do with them. Being told to add quotes every time is a tax on using
    //  this tool from the shell most Windows users have.
    //
    //  REJOINING IS SAFE BECAUSE THE SHAPE IS UNREACHABLE OTHERWISE. Every
    //  command line IsShellSplitFragment accepts is one that could not parse:
    //  the front half is a flag group ending in a flag whose value is a name,
    //  the back half begins with the dot the cut was made at, and the front half
    //  carries neither dot nor colon, which is what proves the cut happened. A
    //  command line of that shape has no reading in which the two halves are
    //  separate arguments -- the assembler takes ONE source file, and the back
    //  half could only ever be a surplus one. So nothing that used to work is
    //  read differently now; only what used to be refused now runs.
    //
    //  IT REPAIRS SILENTLY. A warning would fire on a command line the user
    //  typed correctly, about a thing they cannot prevent from inside the shell,
    //  and there is nothing for them to do about it once it is already fixed.
    //
    static std::vector<std::string>  RejoinShellSplitArguments (int argc, char * argv[]);

    //  Whether an argument is an option that grammar HAS and which takes a
    //  value, so an option that merely ran out of command line is not reported
    //  as one that does not exist.
    static bool  IsDiskOptionNeedingValue  (const std::string & arg);
    static bool  IsRunOptionNeedingValue   (const std::string & arg);
    static bool  IsDebugOptionNeedingValue (const std::string & arg);
    // Every accepted subcommand name, so tests can sweep the whole table
    // instead of a hand-picked sample.
    static std::span<const SubcommandName>  GetAllSubcommands();

    // A dialect's own flags, empty for one whose grammar is not table-driven.
    // Public because the help text is generated from this exact table, which is
    // what keeps help and parser from drifting.
    static std::span<const DialectFlag>     GetFlags (DialectId dialect);

    // The output formats a dialect names on its command line, empty for one
    // that offers no choice. Public for the same reason GetFlags is.
    static std::span<const OutputFormatFlag>      GetOutputFormats (DialectId dialect);

    // A long option written with the prefix this invocation used: `--name` for a
    // dash command line, `/name` for a slash one. Public because the help text
    // and the diagnostics have to agree with the parser about how an option is
    // written -- printing `--dos-bin` at someone who typed `/o` tells them to
    // use a form this parser would then have to accept anyway.
    static std::string  FormatLongOption (const std::string & canonical, char flagPrefix);

    // Records the prefix the user typed, the FIRST time one appears. A command
    // line that mixes the two is answered with the prefix it opened with.
    static void         NoteFlagPrefix  (char prefix, CommandLineOptions & options);

    // Whether `arg` names the long option `canonical` (given as `--name`) in
    // either form, recording the prefix as a side effect.
    static bool         IsLongOption    (const std::string & arg, const std::string & canonical,
                                         CommandLineOptions & options);

    // Records the output format one flag asked for, refusing a second flag that
    // asks for a different one. Public because both grammars select formats and
    // both have to refuse the same way.
    static void         SelectOutputFormat (const std::string & flag,
                                            CommandLineOptions::OutputFormat format,
                                            CommandLineOptions & options);

    // The same, for the `--name=value` / `/name=value` form. `value` is filled
    // only when the option matched with a value attached.
    static bool         IsLongOptionWithValue (const std::string & arg, const std::string & canonical,
                                               std::string & value, CommandLineOptions & options);

    // One long option and its value, taken attached with `=` or as the next
    // argument. Advances the walk past whichever form it found.
    static bool         TryLongOptionValue    (const std::string & arg, const char * canonical,
                                               int argc, char * argv[], int & argIndex,
                                               std::string & value, CommandLineOptions & options);

private:
    //  Whether an argument is a disk image Casso mounts, by its extension.
    static bool  IsDiskImagePath (const std::string & path);

    //  Whether the argument after --serial-log is its file: not an option and
    //  not a disk image, so `--serial-log game.dsk` mounts the disk.
    static bool  IsSerialLogPath (const std::string & arg);
    static constexpr const char *  s_kpszDiskImageExtensions[] = { ".dsk", ".do", ".po", ".woz", ".nib", ".nb2", ".app", ".d13" };

    //  Words the refusal for one emulator argument, and records the verdict.
    //  `canonical` is the argument after `/name` was rewritten, so a value left
    //  off `/disk1` is told apart from a flag nothing has.
    static void  RefuseEmulatorArgument (const std::string & raw,
                                         const std::string & canonical,
                                         CommandLineOptions::EmulatorOptions & parsed);

    //  Records an --hd or --smartport value, or refuses the command line over
    //  a bad one.
    static void  ApplyBlockAttachment    (const std::string & text,
                                          bool                isSmartPort,
                                          CommandLineOptions::EmulatorOptions & parsed);

    //  Records a --seed value, or refuses the command line over a bad one.
    static void  ApplySeed               (const std::string & text,
                                          CommandLineOptions::EmulatorOptions & parsed);

    //  Records a --saved-state choice, or refuses the command line over a bad
    //  one.
    static void  ApplySavedState         (const std::string & text,
                                          CommandLineOptions::EmulatorOptions & parsed);

    //  Records a --cleanup-old process id, or refuses the command line over a
    //  bad one.
    static void  ApplyCleanupPid         (const std::string & text,
                                          CommandLineOptions::EmulatorOptions & parsed);

    static HRESULT  ParseBoundedHex (const char * text, long maxValue, long & outValue);
    static HRESULT  ParseAddress    (const char * text, Word & address);
    static HRESULT  ParseDecimal    (const char * text, uint32_t & value);
    static HRESULT  ParseDecimal    (const char * text, uint64_t & value);

    //  The digits glued to a numeric AS65 flag, and how many characters they
    //  occupied -- which is where the flag ends and the next one in the group
    //  begins.
    static size_t  TakeGluedCount (const std::string & rest, int & value);

    static std::string  TryAutoExtend  (const std::string & path, const FileExistsFn & fileExists);

    static CommandLineOptions::Subcommand  LookUpSubcommand (const std::string & word);

    //  What one matched as65 flag means, given the value its row told the walk
    //  to read. `stop` says the command line ended here, which two refusals do.
    static void  ApplyAs65Flag (const DialectFlag * flag,
                                const std::string & value,
                                CommandLineOptions & options,
                                bool & stop);

    //  as65's `-d`: a name, optionally equated to a value. Refuses a value it
    //  cannot read rather than quietly defining the symbol as 1.
    static void  AddSymbolDefinition (const std::string & definition,
                                      CommandLineOptions & options,
                                      bool & stop);

    static void  ParseDiskOptions   (int argc, char * argv[], int argIndex, CommandLineOptions & options);
    static void  ParseBasicOptions  (int argc, char * argv[], int argIndex, CommandLineOptions & options);
    static void  ParseDisasmOptions (int argc, char * argv[], int argIndex, CommandLineOptions & options);

    //  One option of the `disasm` subcommand whose value is an address, a range
    //  of them, or a label and its address. Each returns why the value can't
    //  be used, or an empty string.
    static std::string  AddDisasmRange (const std::string & value, CommandLineOptions & options);
    static std::string  AddDisasmLabel (const std::string & value, CommandLineOptions & options);

    static CommandLineOptions::DiskOptions::Command  LookUpDiskCommand (const std::string & word);

    //  How many operands a disk command has a use for, and the descriptive word
    //  the help writes it with. An operand past the count is one the command would
    //  otherwise read and discard.
    static int           GetDiskOperandCount (CommandLineOptions::DiskOptions::Command command);
    static const char  * GetDiskCommandWord  (CommandLineOptions::DiskOptions::Command command);

    //  An argument reduced to the `--` form the grammars test for, so
    //  `/out` and `--out` reach the same arm. Only an exact option name from
    //  the supplied table is rewritten -- a ProDOS path starts with a slash and
    //  must stay an operand.
    static std::string  GetCanonicalLongFlag (const std::string             & arg,
                                              std::span<const char * const>   names);

    static std::string  GetCanonicalDiskFlag (const std::string & arg);
    static void         ParseAs65Flags       (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static void         ApplyAs65Defaults    (CommandLineOptions & options, const FileExistsFn & fileExists);
    static void         ParseMerlinFlags     (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static void         ApplyMerlinDefaults  (CommandLineOptions & options, const FileExistsFn & fileExists);
    static void         ParseCa65Flags       (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static bool         TryReadCa65Option    (const std::string & arg, std::string & name, std::string & attached, bool & hasValue);
    static void         ApplyCa65Option      (const std::string & name, const std::string & value, CommandLineOptions & options);
    static bool         TryReadCa65Number    (const std::string & text, int low, int high, int & number);
    static void         CheckColorMode       (const std::string & value, CommandLineOptions & options);
    static void         RefuseCa65Value      (const std::string & name, const std::string & value, const char * advice, CommandLineOptions & options);
    static void         ParseLd65Options     (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static void         ParseCl65Options     (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static void         ParseAr65Options     (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static void         ParseOd65Options     (int argc, char * argv[], int startIndex, CommandLineOptions & options);
    static void         ParseRunOptions      (int argc, char * argv[], int argIndex, CommandLineOptions & options);
    static void         ParseDebugOptions    (int argc, char * argv[], int argIndex, CommandLineOptions & options);
    static void         ParseMcpOptions      (int argc, char * argv[], int argIndex, CommandLineOptions & options);

    static const Ld65Option *  MatchLd65Option        (const std::string & arg, std::string & attached);
    static bool                IsLd65Symbol           (const std::string & text);
    static bool                TryParseLd65Number     (const std::string & text, int32_t & value);
    static void                ApplyLd65Option        (const std::string & name, const std::string & value, CommandLineOptions & options);
    static void                CheckLd65Groups        (CommandLineOptions & options);
    static void                ApplyLd65Config        (bool isTarget, const std::string & value, CommandLineOptions & options);
    static void                ApplyLd65StartAddress  (const std::string & value, CommandLineOptions & options);
    static void                ApplyLd65Define        (const std::string & text, CommandLineOptions & options);
    static void                ApplyLd65ForcedImport  (const std::string & text, CommandLineOptions & options);
    static void                CheckLd65ModuleId      (const std::string & value, CommandLineOptions & options);
    static void                RefuseLd65             (const std::string & problem, const std::string & advice, CommandLineOptions & options);

    static const Cl65Option *  MatchCl65Option        (const std::string & arg, std::string & attached);
    static void                ApplyCl65Option        (const Cl65Option & option, const std::string & arg, const std::string & value, CommandLineOptions & options);
    static void                ApplyCl65AssemblerArgs (const std::string & args, CommandLineOptions & options);
    static void                ApplyCl65LinkerArgs    (const std::string & args, CommandLineOptions & options);
    static void                AddCl65File            (const std::string & path, CommandLineOptions & options);
    static void                ApplyCl65Defaults      (CommandLineOptions & options);
    static void                CheckCl65ObjectOnly    (CommandLineOptions & options);

    static const Ar65Operation *  FindAr65Operation  (const std::string & arg);
    static void                   ApplyAr65Operation (const std::string & arg, CommandLineOptions & options);
    static void                   CheckAr65Operands  (CommandLineOptions & options);
    static void                   ApplyOd65Option    (const std::string & arg, uint32_t & tables, CommandLineOptions & options);

    static std::vector<std::string>  SplitAtCommas (const std::string & text);

    static bool                TryReadRunLinkOption   (int argc, char * argv[], int & argIndex, bool & hasLinkOption, CommandLineOptions & options);
    static void                FinishRunLink          (bool hasLinkOption, CommandLineOptions & options);

    static bool  RefuseCpuFlagWhereSelectedInSource (CommandLineOptions & options);
    static bool  RefuseSourceWithoutDialect         (CommandLineOptions & options);
    static void  RecordUnrecognizedFlag             (const std::string & flag, CommandLineOptions & options);

    static bool  ApplyOutputFormat (const std::string & arg, DialectId dialect, CommandLineOptions & options);


    static bool                 ApplyMerlinFlag (char                 letter,
                                                 const std::string  & value,
                                                 CommandLineOptions & options,
                                                 bool               & stop);
};
