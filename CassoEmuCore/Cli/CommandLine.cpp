#include "Pch.h"

#include "CommandLine.h"
#include "CliOutput.h"
#include "HostFile.h"
#include "UsageText.h"
#include "As65ExitStatus.h"
#include "CommandLineHelp.h"
#include "DialectHelp.h"
#include "DialectRegistry.h"
#include "Devices/Disk/DiskCommandRunner.h"
#include "Version.h"



#if defined(_M_X64) || defined(__x86_64__)
    static const char * s_arch = "x64";
#elif defined(_M_ARM64) || defined(__aarch64__)
    static const char * s_arch = "ARM64";
#else
    static const char * s_arch = "Unknown";
#endif



//  The run options, as format strings over {0} the long prefix and {1} the pad
//  that keeps a `/` page in the same columns as a `--` one. File scope rather
//  than a local, because the loop that prints them wants the flag variables of
//  its own function and a declaration block cannot hold both.
static const char *  s_kRunOptionLines[] =
{
    "  {0}load <addr>{1}          Load address (default: $8000, or the configuration's for ca65 source)",
    "  {0}exec <addr>{1}          Where execution starts. Defaults to the load address",
    "  {0}reset-vector{1}         Use reset vector at $FFFC/$FFFD",
    "  {0}stop <addr>{1}          Stop when PC reaches address",
    "  {0}max-cycles <n>{1}       Maximum cycles before stopping",
};



//  The debug options, in the same shape.
static const char *  s_kDebugOptionLines[] =
{
    "  {0}machine <name>{1}       The machine to build: Apple2, Apple2Plus, Apple2e, Apple2eEnhanced, Apple2c, Apple2cPlus, Apple3 or Apple3Plus",
    "  {0}disk1 <image>{1}        A disk image for drive 1; {0}disk2 for drive 2",
    "  {0}tape <file>{1}          A WAV, AIFF or FLAC recording in the cassette recorder, stopped at its start",
    "  {0}script <path>{1}        A file of command lines, one per line; - reads standard input",
    "  {0}command <line>{1}       One command line; repeatable, run after the script",
    "  {0}mode <mode>{1}          The starting command mode: applewin (default), monitor, or gssquared",
    "  {0}output <format>{1}      The starting output format, applewin, monitor, or gssquared; default: the mode's own",
    "  {0}json{1}                 Print one JSON Lines record per reply and notification instead of text",
    "  {0}max-cycles <n>{1}       The cycle budget for every run the script starts (default: 100000000)",
    "  {0}seed <n>{1}             The DRAM power-on pattern seed (default: 0xCA550001), so two runs match",
    "  {0}write-disks{1}          Persist guest disk writes; without it they go to an in-memory overlay",
    "  {0}list{1}                 List the running Casso instances with a debug channel open: pid, title, machine and disks",
    "  {0}attach <pid>{1}         Run the script against that running Casso instead of building a machine",
    "  {0}timeout <seconds>{1}    With {0}attach, how long to wait for a run to stop before pausing it (default: 120)",
};


//  The mcp options, in the same layout.
static const char *  s_kMcpOptionLines[] =
{
    "  {0}allow-path <folder>{1}  A folder the client's commands may also read and write; repeatable",
};





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::Parse
//
//  Thin adapter over the core parser: supplies the one thing the grammar needs
//  from the platform -- whether a candidate source file exists -- and lets
//  CassoCore own every parsing decision.
//
//  The parser is deliberately unable to reach the filesystem itself, which is
//  what lets the UnitTest project exercise the whole grammar. This is the only
//  place that gap is closed.
//
////////////////////////////////////////////////////////////////////////////////

CommandLineOptions CommandLine::Parse (int argc, char * argv[])
{
    return CommandLineParser::Parse (argc, argv, HostFile::Exists);
}





//  Where usage text goes. stdout normally; the error stream while a
//  UsageOnErrorStream is alive, so a refused command line's page and its
//  reason arrive in the order they were written.
static std::FILE *  s_pUsageStream = stdout;


//  Which stream this invocation actually said something on, or null if it
//  said nothing a person reads. Recorded so the closing blank line can join
//  it rather than pick a stream of its own.
static std::FILE *  s_pSpokenOn = nullptr;





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::GetUsageStream
//
//  Where usage is going right now.
//
////////////////////////////////////////////////////////////////////////////////

std::FILE * CommandLine::GetUsageStream()
{
    return s_pUsageStream;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintTrailingBlankLine
//
//  One blank line between what the tool said and the shell prompt, on the
//  stream it said it on.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintTrailingBlankLine()
{
    //  Nothing a person read means nothing to separate, and stdout may be
    //  holding a binary this must not touch.
    std::FILE *  to = (s_pSpokenOn != nullptr) ? s_pSpokenOn : stderr;



    CliOutput::PrintLine (to);
    std::fflush (to);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::UsageOnErrorStream::UsageOnErrorStream
//
//  Points usage at the error stream for as long as this is alive.
//
////////////////////////////////////////////////////////////////////////////////

CommandLine::UsageOnErrorStream::UsageOnErrorStream()
{
    s_pUsageStream = stderr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::UsageOnErrorStream::~UsageOnErrorStream
//
//  Puts it back, and flushes on the way out so the reason the caller is
//  about to write through std::cerr cannot overtake the page.
//
////////////////////////////////////////////////////////////////////////////////

CommandLine::UsageOnErrorStream::~UsageOnErrorStream()
{
    std::fflush (stderr);

    s_pUsageStream = stdout;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::FlushOutput
//
//  Empties every buffer the tool writes usage through.
//
//  BOTH OF THEM. std::println writes to the C stdout FILE* and std::cout is a
//  separate C++ stream over the same descriptor, so flushing one leaves the
//  other holding a page. See the header for what that looked like.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::FlushOutput()
{
    std::cout.flush();
    fflush (stdout);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::GetUsageWidth
//
//  How wide the reader's terminal is, or 80 when there is no terminal to ask.
//
//  A redirected stream has no width, and guessing a wide one there would put
//  long lines into a file someone will read in an editor at 80. The last column
//  is left unused: writing INTO it makes a console wrap on its own, which
//  produces a blank line between every row on some terminals.
//
////////////////////////////////////////////////////////////////////////////////

size_t CommandLine::GetUsageWidth()
{
    CONSOLE_SCREEN_BUFFER_INFO  info       = {};
    HANDLE                      out        = GetStdHandle (STD_OUTPUT_HANDLE);
    HANDLE                      console    = INVALID_HANDLE_VALUE;
    bool                        hasConsole = false;
    int                         columns    = 0;



    //  THE PLATFORM CALL IS ALL THIS DOES. What the numbers MEAN is decided in
    //  the library, where a test can reach it -- see UsageText::ResolveWidth. This
    //  used to hold both, so "is the help folding to my terminal?" could only be
    //  answered by a person looking at one.
    //
    //  A FILE IS THE ONLY THING WITH NO WIDTH TO ASK ABOUT. It will be opened in
    //  an editor, where 200-column lines are the wrong answer, so a redirect to
    //  disk keeps the 80 fallback and asks nothing.
    bool  toFile = GetFileType (out) == FILE_TYPE_DISK;

    hasConsole = !toFile && out != nullptr && out != INVALID_HANDLE_VALUE
              && GetConsoleScreenBufferInfo (out, &info);

    //  CONOUT$ WHEN THE HANDLE ITSELF WILL NOT ANSWER, which is most of the
    //  time and was the whole bug.
    //
    //  GetConsoleScreenBufferInfo needs a READABLE console handle. A stdout that
    //  has been through a shell -- piped, or handed on by a host that sits
    //  between the terminal and the process -- is write-only or is a pipe, and
    //  the call fails on it however wide the window behind it is. Measured:
    //  under `> CON`, `| findstr` and a plain redirect alike, the stdout handle
    //  answers nothing and CONOUT$ answers 112.
    //
    //  So the terminal is asked directly. CONOUT$ opens the process's OWN
    //  console, so a tool with no console at all still gets nothing and still
    //  falls back to 80 -- and a pipe into a pager now folds to the terminal
    //  the pager is about to draw on, which is the answer that was wanted.
    if (!hasConsole && !toFile)
    {
        console = CreateFileW (L"CONOUT$", GENERIC_READ | GENERIC_WRITE,
                               FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
                               OPEN_EXISTING, 0, nullptr);

        if (console != INVALID_HANDLE_VALUE)
        {
            hasConsole = GetConsoleScreenBufferInfo (console, &info) != FALSE;
            CloseHandle (console);
        }
    }

    if (hasConsole)
    {
        columns = info.srWindow.Right - info.srWindow.Left + 1;

        //  The window is the right question and the buffer is the fallback: a
        //  host that leaves srWindow empty still fills dwSize, and a zero from
        //  the first would otherwise read as a terminal too narrow to fold to.
        if (columns <= (int) UsageText::kNarrowestTerminal)
        {
            columns = info.dwSize.X;
        }
    }

    //  _dupenv_s rather than getenv, which the CRT deprecates here. The buffer
    //  is ours to free, so the width is taken before it goes.
    char   *  columnsEnv = nullptr;
    size_t    envSize    = 0;
    size_t    width      = 0;

    _dupenv_s (&columnsEnv, &envSize, "COLUMNS");
    width = UsageText::ResolveWidth (columnsEnv, hasConsole, columns);
    free (columnsEnv);

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintUsageLine
//
//  One logical line of usage, folded to the terminal. Every line of help goes
//  through here, so none of them is hand-wrapped to a width the reader may not
//  have.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintUsageLine (const std::string & line)
{
    s_pSpokenOn = s_pUsageStream;

    for (const std::string & row : UsageText::Wrap (line, GetUsageWidth()))
    {
        CliOutput::PrintLine (s_pUsageStream, "{}", row);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintUsageBlock
//
//  A block of usage composed elsewhere -- core builds the dialect flag lines --
//  folded row by row. Split here rather than in core so the composing code stays
//  free of the terminal.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintUsageBlock (const std::string & block)
{
    size_t  start = 0;



    while (start <= block.size())
    {
        size_t  end = block.find ('\n', start);

        if (end == std::string::npos)
        {
            end = block.size();
        }

        // A block conventionally ends in a newline, which would otherwise print
        // as a trailing blank row that was never in the text.
        if (end == start && end == block.size())
        {
            break;
        }

        PrintUsageLine (block.substr (start, end - start));
        start = end + 1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintSectionHeading
//
//  A top-level heading, underlined to its own width. Written once so the four
//  sections cannot drift into three styles.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintSectionHeading (const std::string & name)
{
    CliOutput::PrintLine (s_pUsageStream);
    CliOutput::PrintLine (s_pUsageStream);
    CliOutput::PrintLine (s_pUsageStream, "{}", name);
    CliOutput::PrintLine (s_pUsageStream, "{}", std::string (name.size(), '-'));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintPageBanner
//
//  What the tool is and which build this is, above every page.
//
//  A mode's page is reached DIRECTLY -- `CassoCli as65 --help` -- so a reader
//  can meet the whole of the help without ever passing the general page. The
//  version and the architecture are exactly what a bug report needs, and a page
//  that omits them makes the reader go and ask a second question.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintPageBanner (CommandLineOptions::Subcommand mode)
{
    CliOutput::Print (s_pUsageStream, "{}", BuildBanner());
    CliOutput::PrintLine (s_pUsageStream);
    CliOutput::PrintLine (s_pUsageStream, "Usage:");
    PrintUsageLine (CommandLineHelp::GetUsageLine (mode));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintDialectFlags
//
//  One dialect's flags, GENERATED from the table its parser walks.
//
//  Nothing here writes a flag's letter, its value or its description: those are
//  columns of s_kAs65Flags and s_kMerlinFlags, and DialectHelp reads the same
//  rows the walk does. That is the whole reason the tables exist. The help this
//  replaced was hand-written and had drifted in five places at once -- it
//  offered a withdrawn `--raw`, called the default a padded 64KB image after
//  the default became the assembled bytes, called `-h` unimplemented after it
//  was implemented, gave `-g` a filename it does not take, and wrote `-d` with
//  a space that this grammar does not accept.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintDialectFlags (DialectId dialect, char prefix)
{
    PrintUsageBlock (DialectHelp::ComposeFlagLines (dialect, prefix));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintExitCodes
//
//  One mode's exit codes, at the end of that mode's own page.
//
//  THEY DIFFER, WHICH IS WHY EACH PAGE CARRIES ITS OWN. An assembly error exits
//  3 under the assembler and 1 under `run`, and a shared block near the top
//  could only state one of those. The wording lives in the library beside the
//  code that assigns it, so a status changed in one place is a status whose
//  description is right there to change with it.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintExitCodes (const std::string & codes)
{
    PrintSectionHeading ("Exit codes");
    PrintUsageBlock (codes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::GetInstalledGigabytes
//
//  How much memory is fitted, for the one help line that mentions it.
//
//  GetPhysicallyInstalledSystemMemory READS THE FIRMWARE'S OWN TABLES, so it
//  answers 32 on a machine with 32 GB in it. GlobalMemoryStatusEx answers what
//  the kernel is allowed to hand out, which is always less: the firmware
//  reserved a slice before Windows counted. Both are rounded on the way out,
//  because neither lands on the number printed on the module.
//
//  Zero when the OS declines to answer, and the sentence says "your machine"
//  instead of inventing a size.
//
////////////////////////////////////////////////////////////////////////////////

unsigned CommandLine::GetInstalledGigabytes()
{
    ULONGLONG        kilobytes = 0;
    MEMORYSTATUSEX   status    = { sizeof (MEMORYSTATUSEX) };
    unsigned         answer    = 0;



    if (GetPhysicallyInstalledSystemMemory (&kilobytes))
    {
        answer = CommandLineParser::RoundToInstalledSize (kilobytes * 1024ull);
    }
    else if (GlobalMemoryStatusEx (&status))
    {
        answer = CommandLineParser::RoundToInstalledSize (status.ullTotalPhys);
    }

    return answer;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintAssemblePage
//
//  Everything that applies while AS65 source is being assembled.
//
//  IT OPENS WITH THE COMPATIBILITY PROMISE, because that is what a reader
//  arriving from as65 needs before any individual flag makes sense, and because
//  the grammar rules below it are properties of every command line on the page
//  rather than caveats about the flags they used to sit under.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintAssemblePage (char prefix)
{
    const char *  sp = (prefix == '/') ? "/" : "-";



    PrintPageBanner (CommandLineOptions::Subcommand::As65);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <source>   An assembly source file. Given no extension, .a65, .asm and .s are tried in that order.");

    PrintSectionHeading ("AS65 compatibility");
    PrintUsageLine ("  This assembler is an implementation of AS65 and keeps 100% compatibility with AS65's command-line patterns, so any AS65 command line assembles here unchanged behind the `as65` word.");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  Single-letter switches chain into one argument, so {0}tlfile means {0}t {0}lfile. A switch taking a NUMBER can be followed inside the group, so {0}h80t means {0}h80 {0}t. One taking a NAME cannot, because the name would swallow whatever came after it.", sp));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  A switch value attaches directly to its switch, with no space before it: {0}dDEBUG rather than {0}d DEBUG, {0}w133 rather than {0}w 133.", sp));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  {0}o is the one switch where the space before its value is optional: {0}o prog.bin is taken as readily as {0}oprog.bin.", sp));
    CliOutput::PrintLine (s_pUsageStream);
    //  The longest-match rule that makes `-s2` one switch is deliberately NOT
    //  here. It only matters to a reader who thinks `-2` might be a switch of
    //  its own, and nothing in this page has given them that idea -- so stating
    //  it plants the question it then answers.
    PrintUsageLine ("  A question mark with no switch character in front of it prints this page, which is AS65's own usage request. It has to be the only thing after `as65`: with anything beside it, ? is an ordinary argument.");

    PrintSectionHeading ("AS65 options");
    PrintDialectFlags (DialectId::As65, prefix);

    PrintSectionHeading ("Examples");
    PrintUsageLine (std::format ("  CassoCli as65 prog.a65 {0}x {0}dFAST=1", sp));
    PrintUsageLine ("      Assembles prog.a65 with the 65C02 opcodes available and the symbol FAST defined as 1, then writes the assembled bytes to prog.bin beside the source.");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  CassoCli as65 rom.a65 {0}orom.bin {1}flat {0}z", sp, (prefix == '/') ? "/" : "--"));
    PrintUsageLine ("      Writes rom.bin as a full 64KB image, with every byte the source did not fill set to $00 instead of $FF. That is what a ROM burner takes, and what a byte-for-byte comparison against a reference image needs.");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  CassoCli as65 prog.a65 {0}lprog.lst {0}c {0}t", sp));
    PrintUsageLine ("      Writes prog.lst alongside prog.bin: each source line with the bytes it generated and the cycles it costs, then the symbol table at the end.");

    PrintExitCodes (CommandLineParser::BuildAssembleExitCodes (GetInstalledGigabytes()));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintMerlinPage
//
//  Merlin's own page. Its flags are few because its SOURCE answers most of what
//  as65 answers with a switch -- the object's name, the CPU -- so what remains
//  on the command line is what only the invocation can say.
//
//  WHAT IS COMPATIBLE HERE IS THE SOURCE LANGUAGE, not the command line. Glen
//  Bredon's Merlin is an Apple II program with an interactive editor and no host
//  command line to match, so the switches below are Casso's own and the page
//  says which subset of the LANGUAGE is supported instead.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintMerlinPage (char prefix)
{
    const char *  sp = (prefix == '/') ? "/" : "-";



    PrintPageBanner (CommandLineOptions::Subcommand::Merlin);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <source>   A Merlin assembly source file. Given no extension, .a65, .asm and .s are tried in that order.");

    PrintSectionHeading ("Merlin directives");
    PrintUsageLine ("  Merlin uses source directives instead of cmdline switches for many options. Some important ones are:");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("    XC       Select the 65C02.");
    PrintUsageLine (std::format ("    DSK      Sets the output file. {0}o overrides it.", sp));
    PrintUsageLine ("    ORG      Set the origin.");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  For more details, see docs\\Assembler.md and the Merlin documentation.");

    PrintSectionHeading ("Merlin options");
    PrintDialectFlags (DialectId::Merlin, prefix);

    PrintSectionHeading ("Supported subset");
    PrintUsageLine ("  Casso assembles the Merlin sources that produce a finished binary. Anything outside that is reported as an error, with what it would take to support it. See docs\\Assembler.md.");

    PrintExitCodes (CommandLineParser::BuildAssembleExitCodes (GetInstalledGigabytes(), false));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintCa65Page
//
//  The options match ca65's.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintCa65Page (char prefix)
{
    PrintPageBanner (CommandLineOptions::Subcommand::Ca65);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <source>   A ca65 assembly source file. Given no extension, .a65, .asm and .s are tried in that order.");

    PrintSectionHeading ("ca65 directives");
    PrintUsageLine ("  The source sets the processor and the origin:");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("    .setcpu  Select \"6502\", \"6502X\", \"65SC02\" or \"65C02\". .p02, .p02x, .psc02 and .pc02 do the same.");
    PrintUsageLine ("    .org     Set an absolute origin. Without it, the linker sets the addresses.");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  For more details, see docs\\Assembler.md and the ca65 documentation.");

    PrintSectionHeading ("Object files");
    PrintUsageLine ("  The output is an object file in cc65's format. Link it with CassoCli ld65, or use CassoCli cl65 to assemble and link in one step.");

    PrintSectionHeading ("ca65 options");
    PrintDialectFlags (DialectId::Ca65, prefix);
    PrintUsageBlock   (DialectHelp::ComposeCa65LongOptionLines (prefix));

    PrintSectionHeading ("Search folders");
    PrintUsageLine ("  An included file is searched for beside the source, then in the folders of the options above, then in these environment variables:");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("    CA65_INC   The folder of included files");
    PrintUsageLine ("    CC65_HOME  The folder of a cc65 installation, with its asminc folder");

    PrintExitCodes (CommandLineParser::BuildAssembleExitCodes (GetInstalledGigabytes(), false));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintLd65Page
//
//  The options match ld65's.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintLd65Page (char prefix)
{
    PrintPageBanner (CommandLineOptions::Subcommand::Ld65);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <files>  Object files from ca65, and cc65 libraries, in the order they are linked.");

    PrintSectionHeading ("Libraries");
    PrintUsageLine (std::format ("  A module of a library is linked only when a file before the library uses one of its symbols, so libraries are last. Put {0}( and {0}) around libraries that use each other's symbols.", prefix));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  Casso does not include cc65's libraries. They are in the lib folder of a cc65 installation.");

    PrintSectionHeading ("Linker configurations");
    PrintUsageLine (std::format ("  A configuration sets the memory areas and the segments in them. {0}t uses the target's configuration. {0}C uses a file, which can be one of cc65's.", prefix));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  These are built in, for {}C:", prefix));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("    none.cfg            No target machine");
    PrintUsageLine ("    apple2.cfg          A program with cc65's startup code");
    PrintUsageLine ("    apple2-asm.cfg      An assembly program, with no startup code");
    PrintUsageLine ("    apple2-hgr.cfg      A program around the first hi-res page");
    PrintUsageLine ("    apple2-overlay.cfg  A program with up to nine overlays, each in a file");
    PrintUsageLine ("    apple2-system.cfg   A ProDOS system program");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  Each apple2 file has an apple2enh one too, such as apple2enh-asm.cfg.");

    PrintSectionHeading ("ld65 options");
    PrintUsageBlock     (DialectHelp::ComposeLd65OptionLines (prefix));

    PrintSectionHeading ("Search folders");
    PrintUsageLine ("  A file is searched for in the current folder, then in the folders of the options above, then in these environment variables:");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("    LD65_CFG   The folder of linker configurations");
    PrintUsageLine ("    LD65_LIB   The folder of libraries");
    PrintUsageLine ("    LD65_OBJ   The folder of object files");
    PrintUsageLine ("    CC65_HOME  The folder of a cc65 installation, with its cfg and lib folders");

    PrintExitCodes (std::string (CommandLineParser::kLinkExitStatusHelpText));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintCl65Page
//
//  The options match cl65's.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintCl65Page (char prefix)
{
    PrintPageBanner (CommandLineOptions::Subcommand::Cl65);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <files>  ca65 sources (.s, .asm or .a65), object files (.o or .obj), and cc65 libraries (.a or .lib), in the order they are linked.");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  A C source (.c) is an error, because Casso has no C compiler.");

    PrintSectionHeading ("Target and configuration");
    PrintUsageLine (std::format ("  The default is an assembly program for the Apple II at $0803, as with {0}t apple2 {0}C apple2-asm.cfg.", prefix));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine (std::format ("  {0}t alone uses the target's configuration, for a program with cc65's startup code. {0}C uses a file or a built-in configuration. The ld65 page lists the built-in ones.", prefix));
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  The target's library, such as apple2.lib, is linked last. Casso does not include cc65's libraries, and a program that does not use one links without it.");

    PrintSectionHeading ("cl65 options");
    PrintUsageBlock     (DialectHelp::ComposeCl65OptionLines (prefix));

    PrintSectionHeading ("Search folders");
    PrintUsageLine ("  A file is searched for in the current folder, then in the folders of the options above, then in these environment variables:");
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("    CA65_INC   The folder of included files");
    PrintUsageLine ("    LD65_CFG   The folder of linker configurations");
    PrintUsageLine ("    LD65_LIB   The folder of libraries");
    PrintUsageLine ("    LD65_OBJ   The folder of object files");
    PrintUsageLine ("    CC65_HOME  The folder of a cc65 installation, with its asminc, cfg and lib folders");

    PrintExitCodes (std::string (CommandLineParser::kBuildExitStatusHelpText));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintAr65Page
//
//  The operations match ar65's.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintAr65Page (char prefix)
{
    PrintPageBanner (CommandLineOptions::Subcommand::Ar65);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <library>  A cc65 library, such as game.lib. CassoCli ld65 links the modules in it, which are object files from ca65.");

    PrintSectionHeading ("ar65 operations");
    PrintUsageBlock     (DialectHelp::ComposeAr65OperationLines());

    PrintSectionHeading ("ar65 options");
    PrintUsageLine (std::format ("    {:<24}Show this help",    CommandLineParser::FormatLongOption ("--help", prefix)));
    PrintUsageLine (std::format ("    {:<24}Print the version", CommandLineParser::FormatLongOption ("--version", prefix)));

    PrintExitCodes (std::string (CommandLineParser::kLibraryExitStatusHelpText));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintOd65Page
//
//  The options match od65's.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintOd65Page (char prefix)
{
    PrintPageBanner (CommandLineOptions::Subcommand::Od65);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <files>  Object files from ca65. Put the options before the files.");

    PrintSectionHeading ("od65 options");
    PrintUsageBlock     (DialectHelp::ComposeOd65OptionLines (prefix));
    PrintUsageLine (std::format ("    {:<24}Show this help",    std::format ("{}h  {}", prefix, CommandLineParser::FormatLongOption ("--help", prefix))));
    PrintUsageLine (std::format ("    {:<24}Print the version", std::format ("{}V  {}", prefix, CommandLineParser::FormatLongOption ("--version", prefix))));

    PrintExitCodes (std::string (CommandLineParser::kDumpExitStatusHelpText));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintUsage
//
//  The page the request asked for, and only that page.
//
//  ONE PAGE FOR FOUR GRAMMARS RAN TO FOUR SCREENS. Every switch of AS65, of
//  Merlin, of `run` and of `disk`, printed together whichever one the reader had
//  come for. A reader arrives already knowing which of the four things they mean
//  to do -- they typed the subcommand -- so the general page names the four and
//  says how to ask about one, and the detail waits behind that question.
//
//  `disk` HAS NO ARM HERE, and its absence is the design. Its page is answered
//  by DiskCommandRunner as the Help command of the disk grammar, beside every other
//  disk command's output, which is what lets it be built and tested next to the
//  code it describes.
//
//  EVERY PAGE IS WRITTEN WITH THE PREFIX THE READER CHOSE. `/?` means the page
//  reads `/flag` throughout, and `--help` means it reads `-`/`--`.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintUsage (const CommandLineOptions & options)
{
    char  prefix = options.flagPrefix;



    switch (options.helpPage)
    {
    case CommandLineOptions::HelpPage::Assemble:
        PrintAssemblePage (prefix);
        break;

    case CommandLineOptions::HelpPage::Merlin:
        PrintMerlinPage (prefix);
        break;

    case CommandLineOptions::HelpPage::Ca65:
        PrintCa65Page (prefix);
        break;

    case CommandLineOptions::HelpPage::Ld65:
        PrintLd65Page (prefix);
        break;

    case CommandLineOptions::HelpPage::Cl65:
        PrintCl65Page (prefix);
        break;

    case CommandLineOptions::HelpPage::Ar65:
        PrintAr65Page (prefix);
        break;

    case CommandLineOptions::HelpPage::Od65:
        PrintOd65Page (prefix);
        break;

    case CommandLineOptions::HelpPage::Run:
        PrintRunPage (prefix);
        break;

    case CommandLineOptions::HelpPage::Debug:
        PrintDebugPage (prefix);
        break;

    case CommandLineOptions::HelpPage::Mcp:
        PrintMcpPage (prefix);
        break;

    default:
        PrintUsageBlock (CommandLineHelp::BuildGeneralHelp (BuildBanner(), prefix));
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintPageFor
//
//  The page belonging to one mode, chosen from the mode rather than from a
//  help request.
//
//  A REFUSAL PRINTS A PAGE TOO, and it has to be the same page a help request
//  would have printed. `disk get img.dsk A B` used to answer with two lines
//  naming the surplus argument and nothing else, so a reader who had the command's
//  operands wrong was told they were wrong and not what the right ones are. The
//  answer to "you typed this wrong" is the grammar.
//
//  The disk page is the runner's, because the disk grammar's help is composed
//  where its commands are. Everything else is one of the three above.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintPageFor (CommandLineOptions::Subcommand mode, char prefix,
                                CommandLineOptions::DiskOptions::Command diskCommand)
{
    switch (mode)
    {
    case CommandLineOptions::Subcommand::As65:
        PrintAssemblePage (prefix);
        break;

    case CommandLineOptions::Subcommand::Merlin:
        PrintMerlinPage (prefix);
        break;

    case CommandLineOptions::Subcommand::Ca65:
        PrintCa65Page (prefix);
        break;

    case CommandLineOptions::Subcommand::Ld65:
        PrintLd65Page (prefix);
        break;

    case CommandLineOptions::Subcommand::Cl65:
        PrintCl65Page (prefix);
        break;

    case CommandLineOptions::Subcommand::Ar65:
        PrintAr65Page (prefix);
        break;

    case CommandLineOptions::Subcommand::Od65:
        PrintOd65Page (prefix);
        break;

    case CommandLineOptions::Subcommand::Run:
        PrintRunPage (prefix);
        break;

    case CommandLineOptions::Subcommand::Debug:
        PrintDebugPage (prefix);
        break;

    case CommandLineOptions::Subcommand::Mcp:
        PrintMcpPage (prefix);
        break;

    case CommandLineOptions::Subcommand::Disk:
        if (diskCommand != CommandLineOptions::DiskOptions::Command::None
         && diskCommand != CommandLineOptions::DiskOptions::Command::Help)
        {
            PrintUsageBlock (DiskHelpPage::BuildCommandHelp (diskCommand, prefix));
        }
        else
        {
            PrintUsageBlock (DiskHelpPage::BuildHelpText (prefix, BuildBanner()));
        }

        break;

    case CommandLineOptions::Subcommand::Basic:
        PrintUsageBlock (CommandLineHelp::BuildBasicHelp (BuildBanner(), prefix));
        break;

    case CommandLineOptions::Subcommand::Disasm:
        PrintUsageBlock (CommandLineHelp::BuildDisasmHelp (BuildBanner(), prefix));
        break;

    default:
        PrintUsageBlock (CommandLineHelp::BuildGeneralHelp (BuildBanner(), prefix));
        break;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintRunPage
//
//  A page of its own, reached by asking `run` for help in any form. It closes
//  with the statuses `run` itself spends, which are not the assembler's: an
//  assembly error is 3 under the assembler and 1 here, because here nothing ran.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintRunPage (char prefix)
{
    const char *  sp  = (prefix == '/') ? "/"  : "-";
    const char *  lp  = (prefix == '/') ? "/"  : "--";
    const char *  pad = (prefix == '/') ? " "  : "";



    PrintPageBanner (CommandLineOptions::Subcommand::Run);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  <binary>   An assembled image to load and execute.");
    PrintUsageLine ("  <source>   An assembly source file to assemble and then execute.");
    PrintUsageLine (std::format ("             Specify the assembler: {}, {} or {}.",
                                 CommandLineParser::FormatLongOption ("--as65", prefix),
                                 CommandLineParser::FormatLongOption ("--merlin", prefix),
                                 CommandLineParser::FormatLongOption ("--ca65", prefix)));

    PrintSectionHeading ("Run options");

    for (const char * fmt : s_kRunOptionLines)
    {
        PrintUsageLine (std::vformat (fmt, std::make_format_args (lp, pad)));
    }

    PrintUsageLine (std::format ("  {0}v                     Verbose output", sp));
    CliOutput::PrintLine (s_pUsageStream);

    //  The two dialects get a row each rather than sharing one, because what
    //  differs between them is which assembler options come along -- and that
    //  belongs beside the name that admits them.
    //
    //  One of them is REQUIRED for a source input, and the line above says so
    //  where the reader meets <source>, rather than here where they would have
    //  to notice that neither row claims to be the default.
    PrintUsageLine (std::format ("  {:<22} Assemble the source as AS65. Allows AS65 {}x and {}d.",
                                 CommandLineParser::FormatLongOption ("--as65", prefix), sp, sp));
    PrintUsageLine (std::format ("  {:<22} Assemble the source as Merlin. Allows {}d; the CPU comes from the source's XC directive.",
                                 CommandLineParser::FormatLongOption ("--merlin", prefix), sp));
    PrintUsageLine (std::format ("  {:<22} Assemble the source as ca65 and link it, as cl65 does. Allows {}d, {}t <target> and {}C <file>; the CPU comes from the source's .setcpu directive.",
                                 CommandLineParser::FormatLongOption ("--ca65", prefix), sp, sp, sp));

    PrintSectionHeading ("Examples");
    PrintUsageLine (std::format ("  CassoCli run prog.a65 {0}as65 {0}stop $6010 {0}max-cycles 10000", lp));
    PrintUsageLine ("      Assembles prog.a65 as AS65, loads it at $8000, and runs until the PC reaches $6010 or ten thousand cycles have passed, whichever comes first.");
    PrintUsageLine (std::format ("  CassoCli run prog.bin {0}load $8000", lp));
    PrintUsageLine ("      Loads an already-assembled binary at $8000 and runs it. A binary needs no assembler option.");

    PrintExitCodes (std::string (CommandLineParser::kRunExitStatusHelpText));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintDebugPage
//
//  Reached by asking `debug` for help in any form. The machine is built
//  paused at power-on reset and the script runs line by line; the page ends
//  with the statuses a script reads back.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintDebugPage (char prefix)
{
    const char *  lp  = (prefix == '/') ? "/"  : "--";
    const char *  pad = (prefix == '/') ? " "  : "";



    PrintPageBanner (CommandLineOptions::Subcommand::Debug);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  Builds the machine paused at power-on reset, runs the script's lines and then the command lines, and exits after the last one. Each line is a debugger command in the current mode: AppleWin's names, or the Apple II Monitor's after MODE MONITOR. A line whose first non-blank character is ; is a comment.");

    PrintSectionHeading ("Debug options");

    for (const char * fmt : s_kDebugOptionLines)
    {
        PrintUsageLine (std::vformat (fmt, std::make_format_args (lp, pad)));
    }

    PrintSectionHeading ("Examples");
    PrintUsageLine (std::format ("  CassoCli debug {0}machine Apple2e {0}script stop.txt", lp));
    PrintUsageLine ("      Runs stop.txt against a //e with no disk, printing each command and its reply.");
    PrintUsageLine (std::format ("  CassoCli debug {0}machine Apple2e {0}disk1 game.woz {0}command \"bpmr C000\" {0}command g {0}json", lp));
    PrintUsageLine ("      Boots the disk, stops at the first keyboard read, and prints the reply and stop records as JSON Lines.");
    PrintUsageLine (std::format ("  CassoCli debug {0}list", lp));
    PrintUsageLine ("      Lists every running Casso started with --debugger.");
    PrintUsageLine (std::format ("  CassoCli debug {0}attach 1234 {0}command r", lp));
    PrintUsageLine ("      Prints the registers of the running Casso whose process id is 1234.");

    PrintExitCodes (std::string (CommandLineParser::kDebugExitStatusHelpText));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintMcpPage
//
//  Printed for `mcp --help` in any form: what the server does, and the
//  options that widen the host file access of its client's commands.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintMcpPage (char prefix)
{
    const char *  lp  = (prefix == '/') ? "/"  : "--";
    const char *  pad = (prefix == '/') ? " "  : "";



    PrintPageBanner (CommandLineOptions::Subcommand::Mcp);
    CliOutput::PrintLine (s_pUsageStream);
    PrintUsageLine ("  Serves the debugger of a running Casso to an MCP client, one JSON-RPC message a line on standard input and output. The client's commands read and write host files only in the folders of the mounted disk images and the loaded debug and symbol files, Documents\\Casso, and any folder given with --allow-path. A write never replaces a file unless the command's overwrite option is set, and never writes a program, script or shortcut file or into a Startup folder.");

    PrintSectionHeading ("MCP options");

    for (const char * fmt : s_kMcpOptionLines)
    {
        PrintUsageLine (std::vformat (fmt, std::make_format_args (lp, pad)));
    }

    PrintSectionHeading ("Examples");
    PrintUsageLine (std::format ("  CassoCli mcp {0}allow-path C:\\Work\\Game", lp));
    PrintUsageLine ("      Serves the debugger, and lets the client's commands read and write files under C:\\Work\\Game too.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintVersion
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintVersion()
{
    std::cout << "CassoCli v" VERSION_STRING " (" << s_arch << ")  " VERSION_BUILD_TIMESTAMP "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::BuildBanner
//
//  What the tool is and which build this is.
//
//  Returned rather than printed because the disk help is assembled in the core
//  library, which does not know this build's version, and a page reached
//  directly by `CassoCli disk --help` should still say which binary answered.
//  So the executable builds the line and the library places it.
//
////////////////////////////////////////////////////////////////////////////////

std::string CommandLine::BuildBanner()
{
    //  OPENS ON A BLANK LINE. Every page starts with this, so one here is
    //  one gap between the command the reader typed and what came back --
    //  written once rather than at the head of four pages.
    return std::string ("\nCassoCli - 6502 Assembler and Emulator  v" VERSION_STRING " (")
         + s_arch
         + ")  " VERSION_BUILD_TIMESTAMP "\n"
           "Copyright (c) 2025-" VERSION_YEAR_STRING " by Robert Elmer\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintUnrecognizedArgument
//
//  The full usage, and THEN the message. Usage is long, and what a reader sees
//  is the bottom of the screen, so the line that says what went wrong goes
//  last. `CassoCli input.a65` used to assemble, and the people it stops are
//  build scripts -- which nobody reads again until the day they fail -- so the
//  replacement is written out literally, ready to paste back.
//
//  Usage goes to stdout and the message to stderr, which is why stdout is
//  flushed between them: the order on the screen has to be the order here.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintUnrecognizedArgument (const std::string & word, char prefix)
{
    UsageOnErrorStream  toTheErrorStream;
    std::string         expected;



    PrintUsageBlock (CommandLineHelp::BuildGeneralHelp (BuildBanner(), prefix));
    std::fflush (stderr);

    std::cerr << kGapBeforeTheReason << "Error: '" << word << "' is not a mode\n";

    if (CommandLineParser::IsAssemblySource (word))
    {
        std::cerr << "       It looks like a source file. To assemble it, give its dialect:\n"
                  << "       CassoCli as65 " << word << "\n";
    }
    else
    {
        // Swept from the table, so a subcommand added to the tool is offered
        // here without anyone remembering to add it.
        for (const CommandLineParser::SubcommandName & entry : CommandLineParser::GetAllSubcommands())
        {
            expected += std::string (expected.empty() ? "" : ", ") + entry.name;
        }

        std::cerr << "       expected one of: " << expected << "\n";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintUnrecognizedFlag
//
//  The subcommand was fine; something after it was not. The full usage, then
//  the line naming the argument, last for the same reason as above.
//
//  THAT MODE'S PAGE, NOT THE GENERAL ONE. The general page is a table of
//  contents: it names the four modes and where each mode's flags are written
//  down, and it lists no flag of any of them. So a reader who had typed a flag
//  wrong was handed the one page in the tool that could not tell them the right
//  one. The reader has already said which grammar they are in by naming the
//  subcommand, and that grammar's flags are what they were reaching for.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintUnrecognizedFlag (const std::string & flag, CommandLineOptions::Subcommand subcommand, char prefix)
{
    UsageOnErrorStream  toTheErrorStream;



    PrintPageFor (subcommand, prefix);
    std::fflush (stderr);

    //  THE MODE IS NOT NAMED. It is on the page printed directly above and
    //  in the command the reader just typed, so "is not an option of the
    //  merlin mode" spent a clause saying what they can see -- and said it
    //  in lower case, which is not how the assembler is written.
    std::cerr << kGapBeforeTheReason << "Error: unknown option: " << flag << "\n";
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLine::PrintCpuFlagRefusal
//
//  A CPU flag the active dialect does not take.
//
//  The sentence arrives composed, because naming the in-source directive that
//  replaces the flag is the dialect's own knowledge and this is the printing
//  edge.
//
//  IT NO LONGER PICKS THE EXIT CODE. It used to return kNoOutput, reasoning
//  that a refusal produces no file and a script only asks whether it got one.
//  That reads as65's table backwards: 2 is "unable to open input or output
//  file", and a command line refused before anything is opened never touched a
//  file at all. as65 spends 1 on "incorrect parameter specified on the
//  commandline", which is what both callers of this have. An unknown flag
//  already exited 1 while a rejected flag COMBINATION exited 2, so the tool
//  disagreed with itself about the same class of mistake. The caller now maps
//  the code through GetExitCodeForRefusal like every other refusal does.
//
////////////////////////////////////////////////////////////////////////////////

void CommandLine::PrintCpuFlagRefusal (const std::string & refusal)
{
    std::cerr << "Error: " << refusal << "\n";
}
