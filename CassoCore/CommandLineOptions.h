#pragma once

#include "ExternalChangeIntent.h"
#include "SavedStateChoice.h"

#include "AssemblerTypes.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommandLineOptions
//
//  Everything the CLI's grammars can express, in one struct.
//
//  ONE struct for every subcommand, rather than a variant, because most fields
//  are shared and the subcommand already says which arm applies. A variant
//  would force every consumer to unpack before reading a field that means the
//  same thing either way.
//
//  That rationale holds for the assembler-shaped subcommands, which genuinely
//  do share an input file, an output file, a fill byte, and addresses. It does
//  NOT hold for `disk`: a command, an image path, a file name, and an encoding
//  selector mean nothing to any other subcommand, and nothing already here
//  means anything to `disk`. Flattening eight unrelated fields in would leave
//  the paragraph above technically present and quietly untrue -- "most fields
//  are shared" would stop being so, and the next subcommand would inherit a
//  struct that is half assembler options and half something else.
//
//  So `disk` nests. The grouping is visible at every use site, the shared-field
//  character of the top level survives, and the cost is one level of
//  indirection in code that is not hot.
//
//  Address fields are paired with has-flags because 0 is a legal address. A
//  load address of $0000 and no load address given are different requests, and
//  the value alone cannot tell them apart.
//
//  Defaults are the useful ones rather than zeroes -- $FF fill, $8000 load,
//  strict 6502 -- so an option omitted behaves the way as65 did.
//
//  flagPrefix records which prefix the USER typed, so usage text and
//  diagnostics come back written the way they invoked the tool.
//
//  parseVerdict records what the parser had to SAY about the command line, so
//  the exit code can reflect it. A parser that printed a complaint and left no
//  trace of it behind meant every mistyped flag reported success -- the
//  diagnostic reached the user's screen and never reached their build script.
//
//  Lives in the core library rather than beside the executable's main so the
//  UnitTest project can link the parser that fills it. The executable keeps
//  only the platform edge -- reading files, writing them, printing.
//
////////////////////////////////////////////////////////////////////////////////

struct CommandLineOptions
{
    enum class Subcommand    { None, Run, Help, Version, As65, Merlin, Ca65, Ld65, Cl65, Ar65, Od65, Disk, Debug, Mcp, Basic, Disasm };
    enum class CpuTarget     { M6502, M65C02 };
    enum class MessageColor  { Auto, On, Off };

    //  What the parser made of the command line itself, apart from anything
    //  the assembler, the emulator or a disk found afterwards.
    //
    //  Clean means the command line was taken as written. Refused means nothing
    //  was attempted -- an option no grammar here has, a value that could not be
    //  read, or the EMPTY command line, where nothing was attempted because
    //  nothing was asked for. They map onto the two exit statuses a command line
    //  alone can decide: 0, and the 2 this tool documents as "produced no
    //  output".
    //
    //  THERE WAS A THIRD, `Complaint`, AND NOTHING PRODUCES IT NOW. It existed
    //  for one case -- an unrecognized assembler flag, dropped so the assembly
    //  could run on without it, reported as status 1. as65 prints usage and
    //  assembles nothing instead ("Help message if only parameter is a question
    //  mark, or if an illegal option has been specified"), parity won that by
    //  owner ruling, and the value was removed with the behavior rather than
    //  left as an arm nothing reaches. Status 1 is still spent, by
    //  As65ExitStatus, on an assembly that warned -- which is a fact about the
    //  SOURCE and was never a verdict on the command line.
    enum class ParseVerdict  { Clean, Refused };

    //  Which page a help request asks for.
    //
    //  THE HELP IS TIERED, so a request has to say which tier. One page
    //  describing three grammars ran to four screens, and a reader arrives
    //  already knowing which of the three things they came to do -- so the
    //  general page names the modes and the routes to them, and each mode's
    //  flags wait behind the route to that mode.
    //
    //  A LONE `?` ASKS FOR THE GENERAL PAGE, like every other form of the
    //  request at the top level. It opened the assembler's page while a bare
    //  source file still assembled, which made the top level as65 mode; the
    //  top level names a mode and runs nothing now, so it names no grammar.
    //
    //  `disk` IS ABSENT ON PURPOSE. Its help is a command of the disk grammar
    //  (DiskOptions::Command::Help) and is answered by the runner that answers
    //  every other disk command, which is what lets it be built and tested beside
    //  the code it describes.
    //
    //  ONE ARM PER GRAMMAR, Merlin included. Its flags, its examples and where
    //  its supported subset ends are all its own, and the dialect that answers
    //  `merlin --help` is not the one that answers `as65 --help`.
    enum class HelpPage      { General, Assemble, Merlin, Ca65, Ld65, Cl65, Ar65, Od65, Run, Debug, Mcp };

    //
    //  Everything the `disk` subcommand expresses. Nested rather than
    //  flattened, per the note above.
    //
    struct DiskOptions
    {
        //  Help is not a command the grammar table holds -- it is what `disk
        //  --help` resolves to. Keeping it out of that table is deliberate:
        //  the table is swept to check every command is described in the help,
        //  and the help request is not one of the things being described.
        enum class Command      { None, List, Get, Put, Delete, Boot, Create, Init,
                                  Mkdir, Rmdir, SectorRead, SectorWrite, BlockRead,
                                  BlockWrite, Krunch, Test, Dupes, Search, Inspect,
                                  GetStamp, Repair, SetThumbnail, GetThumbnail, RemoveThumbnail, Help };

        //  How a payload's bytes relate to the file on the host. Verbatim means
        //  no CHARACTER conversion -- length and header semantics still apply,
        //  because those record where a file ends rather than transforming it.
        //
        //  IT IS THE DEFAULT AND NOTHING WRITES IT. There was a --verbatim
        //  flag, and once verbatim became the default the only thing it could
        //  still do was cancel a --text or --basic earlier on the same line --
        //  a combination nothing needs and no caller wrote. An option whose
        //  whole remaining purpose is to undo another option is one more thing
        //  to read in the help for no capability at all.
        enum class Encoding  { Verbatim, Text, Basic };

        Command   command  = Command::None;

        //  What a write to this image should do to any emulator running it.
        //
        //  HERE RATHER THAN AT THE TOP LEVEL until spec 026 gives the
        //  assembler a flat image target to hang it beside. The intent
        //  describes a change to an IMAGE, so it belongs wherever the image
        //  does.
        //
        //  `Unstated` is what every invocation without the flag carries, and it
        //  is a real value: the emulator asks about a change nobody explained.
        ExternalChangeIntent  changeIntent = ExternalChangeIntent::Unstated;
        Encoding              encoding     = Encoding::Verbatim;
        //  The command as it was typed, kept so a refusal can quote it. The
        //  enum above cannot: every word this grammar does not have maps
        //  to the same None, so "unknown disk command" could not say which.
        std::string  commandWord;

        std::string  imagePath;                        // the disk image
        std::string  path;                             // the file ON the disk
        size_t       index          = 0;               // --index: which entry in catalog order, from 1
        bool         hasIndex       = false;
        int          user           = 0;               // --user: a CP/M user number
        bool         hasUser        = false;

        //  Directory commands. `recurse` reaches everything below the path,
        //  `force` takes locked entries too, and `yes` answers the question a
        //  removal would otherwise ask.
        bool         recurse        = false;           // --recurse, -r, -s
        bool         force          = false;           // --force
        bool         yes            = false;           // --yes, -y
        std::string  hostFile;                         // source for put, --out for get
        std::string  picturePath;                      // the picture `set-thumbnail` sets
        bool         noFreeUnowned  = false;           // --no-free-unowned, for `repair`
        bool         listOnly       = false;           // --list, for `repair`
        bool         isJson         = false;           // --json, for `get-stamp`
        std::string  typeName;                         // --type, as the user wrote it
        Word         loadAddress    = 0;               // --load
        bool         hasLoadAddress = false;           // $0000 is a legal address

        //
        //  What `create` and `init` are being asked to make.
        //
        //  Kept as the words the reader typed rather than as enums, because
        //  the parser has no business knowing which container types exist:
        //  the runner owns that table, refuses what is not in it, and can
        //  name the ones that are. `--type` is read only under `create`;
        //  `init` takes the container as it finds it.
        //
        std::string  containerType;                    // --type: dsk, do, po, woz
        std::string  sizeName;                         // --size: 140K-32M, or 400K-4G for HFS
        std::string  formatName;                       // --format: dos33, prodos, none
        std::string  filesystem;                       // --filesystem: cpm, for an image with no recognized file system
        std::string  partition;                        // --partition: a partition's number or volume name
        std::string  volumeName;                       // --volume: a DOS number or a ProDOS name

        //  TWO WAYS TO BOOT, AND THEY ARE NOT THE SAME MECHANISM, which is
        //  why they are two fields rather than one flag with a mode.
        //
        //  `--bootable <image>` copies an operating system onto the disk, so
        //  it needs a DOS 3.3 master or a ProDOS system disk to copy FROM.
        //  `--boot <binary>` writes no operating system at all: the boot
        //  sector loads the binary and jumps to it. Naming both is asking
        //  for a disk that boots two ways, and is refused.
        bool         bootable       = false;          // --bootable, with or without a path
        std::string  bootableFrom;                     // --bootable <os image>, when named
        std::string  directBootFile;                   // --boot <binary>

        //  --flux, bare for every track or with a list such as "0-2,17".
        bool         flux           = false;          // --flux, with or without a list
        std::string  fluxTracks;                       // --flux <tracks>, when given

        //  --exec, for a direct-boot payload whose first byte is not its
        //  first instruction. A header, a jump table or a length word at the
        //  front is ordinary, and making the entry follow the load address
        //  would force such a payload to be rebuilt just to boot.
        Word         entryAddress    = 0;
        bool         hasEntryAddress = false;

        //  WHICH NUMBERING a sector command's track and sector speak, and
        //  there is deliberately no default. The same sixteen sectors answer
        //  to two orders -- DOS logical, which catalogs and reference books
        //  speak, and physical, the address-field order a boot loader asking
        //  the drive ROM sees -- and a command line that does not say which
        //  is exactly how bytes once landed on the wrong sector. Unstated is
        //  refused by the runner, not defaulted.
        enum class Numbering  { Unstated, Logical, Physical };

        Numbering    numbering       = Numbering::Unstated;

        //
        //  Where `sectorwrite` lays its bytes down and `sectorread` picks
        //  them up: a track and a sector, read through `numbering` above.
        //
        int          track           = 0;
        int          sector          = 0;

        //  Where `blockread` and `blockwrite` start: a ProDOS block number,
        //  0 to 279 on a 5.25-inch image. A block is 512 bytes -- two sector
        //  records spread across its track by the ProDOS interleave -- and
        //  the block map is the engine's, not restated here.
        int          block           = 0;

        //  HOW MANY UNITS TO READ -- sectors under `sectorread`, blocks
        //  under `blockread`. A write takes its length from the file it is
        //  given; a read has nothing to take one from, and a disk with no
        //  filesystem has no record of where anything ends. One is the
        //  useful default: a boot sector or a boot block is the thing most
        //  often looked at.
        int          count           = 1;
    };

    //  Raw -- the assembled bytes and nothing else -- is the default, because
    //  it is what somebody assembling a routine actually wants and what every
    //  other step in the build loop takes. NOTHING WRITES IT: a flag whose only
    //  effect is to select the default earns a line in the help and buys no
    //  capability, so the `--raw` that used to name it is gone. Binary is the
    //  full 64 KB padded image, which a ROM burner or a reference comparison
    //  wants and which needs --flat to ask for. THAT IS NOT WHAT AS65 WRITES:
    //  its binary runs from the lowest address the source used to the highest,
    //  the same span Raw holds, which is why Raw is the default here. DosBinary carries
    //  the Apple DOS 3.3 header. See OutputFormats for what each one writes.
    enum class OutputFormat  { Binary, SRecord, IntelHex, Raw, DosBinary };

    Subcommand    subcommand      = Subcommand::None;
    ParseVerdict  parseVerdict    = ParseVerdict::Clean;
    HelpPage      helpPage        = HelpPage::General;
    OutputFormat  outputFormat    = OutputFormat::Raw;

    //  Whether a shape flag was TYPED, as opposed to the default standing.
    //
    //  Separate from outputFormat because the value alone cannot answer it. The
    //  default used to be Binary and nothing written Binary, so "equals Binary"
    //  meant "nobody said" -- which is what let a `.s19` output file select an
    //  S-record when no flag was given. Raw is the default now, and a test
    //  against the value would call every remaining shape flag silence the
    //  moment one of them selected the default too.
    bool          outputFormatNamed = false;
    CpuTarget     cpuTarget       = CpuTarget::M6502;   // --cpu (default: strict 6502)
    std::string   inputFile;
    std::string   outputFile;
    std::string   listingFile;                          // -l<file> listing output file
    std::string   debugFile;                            // -g debug info output file
    Byte          fillByte        = 0xFF;
    Word          loadAddress     = 0x8000;
    Word          stopAddress     = 0;
    Word          entryAddress    = 0;
    uint32_t      maxCycles       = 0;
    bool          useResetVector  = false;
    bool          verbose         = false;
    bool          generateListing = false;
    bool          listingToStdout = false;
    WarningMode   warningMode     = WarningMode::Warn;
    MessageColor  messageColor    = MessageColor::Auto;     // of ca65, ld65, and cl65
    bool          showVersion     = false;
    bool          showHelp        = false;

    //  The first word, when it named no subcommand. Empty otherwise. Carried
    //  rather than turned into a message here so the wording lives with the
    //  other user-facing text, and so a test can assert WHICH word was rejected.
    std::string   unrecognizedArgument;

    //  An argument AFTER a recognized subcommand that its grammar does not
    //  know, as typed. Empty otherwise. The subcommand is valid, so the help
    //  the edge prints is that mode's rather than the general one.
    std::string   unrecognizedFlag;

    //
    //  Why the command line was refused, in the words a user reads. Empty when
    //  it was not.
    //
    //  CARRIED RATHER THAN PRINTED, which it was not until this existed: the
    //  parser wrote each refusal straight to stderr, from a library that has no
    //  business owning a console. Two things fell out of that. Nothing could
    //  test a single one of them, because the test assembly reads what Parse
    //  RETURNS; and the executable could not put the message after the help it
    //  now prints, so a 98-line page would have scrolled the explanation off
    //  the top of the screen.
    //
    std::string   refusalMessage;

    bool          hasLoadAddress  = false;
    bool          hasStopAddress  = false;
    bool          hasEntryAddress = false;
    char          flagPrefix      = '-';                // '-' for Unix-style, '/' for Windows-style

    //  Live only when subcommand == Disk. Grouped so its boundary is visible
    //  at every use site rather than mixed into the assembler's fields.
    //
    //  THE EMULATOR GUI'S OWN FEW OPTIONS, parsed by the same table-driven
    //  grammar as everything else so both prefixes work at both executables
    //  and the help can write them with the reader's own prefix.
    //
    //  AN ARGUMENT THIS GRAMMAR DOES NOT HAVE IS REFUSED. Every unmatched
    //  argument used to be dropped without a word, on the reasoning that a GUI
    //  program Windows may launch with a shell-supplied argument must not fail
    //  to start over one nobody asked about. That reasoning covers the shell's
    //  own arguments and nothing else: a mistyped --dsik1 is a person's doing,
    //  and discarding it in silence is how `--machine Apple2e --dsik1 work.dsk`
    //  booted whatever was mounted last while looking like it had done as it
    //  was told.
    //
    //  So the two cases are separated. The shell's arguments are listed and
    //  still tolerated, and everything else stops startup with the usage text
    //  and the reason. There is no operand: a drive is filled by --disk1 or
    //  --disk2, and a bare image path is refused rather than guessed at.
    //
    struct EmulatorOptions
    {
        //  What the parser made of the command line, which is what decides
        //  whether the emulator starts at all.
        //
        //  Clean starts the machine. Help prints the usage text and exits 0,
        //  the request having been answered. Refused prints the reason above
        //  that text and exits without starting anything, on the same status 2
        //  CassoCli spends on a command line it could not take.
        enum class Verdict  { Clean, Help, Refused };

        //  ~1 minute of emulated 6502 time (~340K instructions/sec). Each
        //  ring entry is ~10 bytes, so the default ring is ~200 MB. A trace
        //  too short to contain the fault is worth nothing, and anyone
        //  passing the flag has already accepted the cost.
        static constexpr size_t  kTraceDefaultEntries = 20000000;

        std::string  machine;                          // --machine <name>
        std::string  disk1;                            // --disk1 <image>
        std::string  disk2;                            // --disk2 <image>
        std::string  disk3;                            // --disk3 <image>, Apple /// only
        std::string  disk4;                            // --disk4 <image>, Apple /// only
        std::string  tape;                             // --tape <file>
        std::string  videoRom;                         // --videorom <file>: replaces the machine's character ROM

        //  An image for one unit of a block device card, or for one device
        //  on a //c disk port chain, for this run only.
        struct BlockAttachment
        {
            int          slot    = 0;                  // --hd: the card's slot
            int          unit    = -1;                 // --hd: SCSI ID or drive; -1 for the card's first unit
            int          chain   = 0;                  // --smartport: the position, from 1
            std::string  image;
        };

        std::vector<BlockAttachment>  hdAttachments;        // --hd <slot>[.<unit>]=<image>
        std::vector<BlockAttachment>  smartPortAttachments; // --smartport <n>=<image>
        std::string  explore;                          // --explore <image>: open it in Casso Explorer instead
        std::string  launch;                           // --launch <image>: boot it in a temporary copy of the saved machine
        std::string  open;                             // --open <image>: boot it in the saved machine, else open the picker
        std::string  choose;                           // --prompt-for-machine <image>: open the machine picker
        size_t       traceEntries = 0;                 // --trace [size]; 0 = off

        //  The power-on DRAM seed, so a startup fault seen once can be
        //  replayed. The trace file records the seed each run used.
        bool         hasSeed      = false;             // --seed <value>
        uint64_t     seed         = 0;

        Verdict     verdict      = Verdict::Clean;

        //  Why the command line was refused, in the words a user reads. Empty
        //  when it was not. Composed here rather than at the window that shows
        //  it, for the reason CommandLineOptions::refusalMessage already gives:
        //  the test assembly reads what the parser RETURNS, and a message
        //  written at the printing edge is a message nothing can check.
        std::string  refusalMessage;

        //  Which prefix the USER typed, so the refusal and the usage come back
        //  written the way they invoked the program. The first prefixed
        //  argument is the one that counts, matching the top-level grammar.
        char         flagPrefix   = '-';

        //  Runs with change notification deliberately broken, so the check
        //  made before every write can be measured on its own.
        //
        //  UNDOCUMENTED AND NOT IN THE HELP. It is not an off-switch for a
        //  user: with it set the emulator still refuses to write over a change
        //  it did not see, which is the whole point of measuring it, but it
        //  learns about changes only when it is about to write. Designed in
        //  where the watcher is built rather than bolted on later, which is how
        //  a developer switch ends up in the interface.
        bool         noImageWatch = false;             // --no-image-watch

        //  Start with --launch without the download dialogs. UNDOCUMENTED AND
        //  NOT IN THE HELP: the MCP server passes it, after checking that the
        //  machine has its ROMs.
        bool         noDownloads  = false;             // --no-downloads

        //  Open the debug channel as the machine starts. The machine is NOT
        //  paused: a debugger attaching to a program that is already running
        //  is the case this exists for, and stopping it at start would change
        //  what the client came to watch.
        bool         openDebugger = false;             // --debugger

        //  Text put in front of the window caption, so one window out of
        //  several can be told from the others at a glance.
        //
        //  UNDOCUMENTED AND NOT IN THE HELP, for the same reason as the switch
        //  above: it answers a question nobody running the emulator has. It
        //  exists for the case where several instances are open at once on
        //  behalf of different agent sessions or worktrees, and every caption
        //  reads "Casso - Apple //e" -- the launcher knows which is which and
        //  is the only thing that can say so.
        //
        //  A PREFIX RATHER THAN A REPLACEMENT. The caption's own contents --
        //  the machine, [Paused], the debug build stamp -- are what makes the
        //  window readable while it runs, and a label that took the whole
        //  caption would buy identity at the cost of all of it.
        std::string  titlePrefix;                       // --title <text>

        //  Whether closing replaces the automatic state of an earlier session
        //  when this launch started with media from the command line.
        SavedStateChoice  savedState = SavedStateChoice::Ask;  // --saved-state keep|replace|ask

        //  A file that every byte on a bridged serial port is written to, with
        //  its port, direction and machine cycle, for protocol captures. The
        //  path is optional; without one, the log is a new timestamped file in
        //  the SerialLogs folder of Casso's data directory.
        //
        //  UNDOCUMENTED AND NOT IN THE HELP, for the same reason as
        //  --no-image-watch: it serves work on the serial link's protocol, not
        //  anyone running the emulator.
        bool         serialLogRequested = false;        // --serial-log [file]
        std::string  serialLog;                         // empty for the default file

        //  Set by Casso itself when it relaunches after replacing its own
        //  files from a release zip: `--updated` marks the launch, and
        //  `--cleanup-old` gives the id of the process that ran the old files,
        //  which this one waits out before deleting them.
        //
        //  UNDOCUMENTED AND NOT IN THE HELP. Nobody types these; they are a
        //  message from one process to its successor.
        bool           wasUpdated    = false;           // --updated
        std::uint32_t  cleanupOldPid = 0;               // --cleanup-old <pid>
    };

    DiskOptions   disk;

    //
    //  Everything the `debug` subcommand expresses: a machine, its disks, the
    //  script and command lines to run against it, and how the run is paced
    //  and printed. Nested for the reason DiskOptions is.
    //
    //  THE BUDGET AND THE SEED ARE WHAT MAKE A RUN REPEATABLE. Every run a
    //  script starts carries the budget, so a missed stop ends rather than
    //  hangs; the seed pins the DRAM power-on pattern, so two runs of one
    //  script print the same bytes.
    //
    struct DebugOptions
    {
        static constexpr uint64_t  kDefaultMaxCycles = 100000000;
        static constexpr uint64_t  kDefaultSeed      = 0xCA550001;
        static constexpr uint32_t  kDefaultTimeout   = 120;

        std::string               machine;                       // --machine <name>
        std::string               disk1;                         // --disk1 <image>
        std::string               disk2;                         // --disk2 <image>
        std::string               tape;                          // --tape <file>
        std::string               scriptPath;                    // --script <path>, or - for standard input
        std::vector<std::string>  commands;                      // --command <line>, repeatable
        std::string               mode          = "applewin";    // --mode applewin|monitor|gssquared|windbg
        std::string               output;                        // --output applewin|monitor|gssquared|windbg; empty: the mode's own
        bool                      json          = false;         // --json
        uint64_t                  maxCycles     = kDefaultMaxCycles;
        uint64_t                  seed          = kDefaultSeed;
        bool                      writeDisks    = false;         // --write-disks

        //  A running Casso instead of a machine built here. list prints the
        //  instances with a debug channel open; `attachPid` runs the script
        //  against one of them, waiting at most 	imeoutSeconds for a run.
        bool                      list           = false;                 // --list
        uint32_t                  attachPid      = 0;                     // --attach <pid>
        bool                      isAttach       = false;
        uint32_t                  timeoutSeconds = kDefaultTimeout;       // --timeout <seconds>
    };

    DebugOptions  debug;

    //
    //  What the `mcp` subcommand expresses: the host folders its client's
    //  commands may read and write besides the default ones.
    //
    struct McpOptions
    {
        std::vector<std::string>  allowPaths;                    // --allow-path <folder>, repeatable
    };

    McpOptions    mcp;

    //
    //  The `basic` subcommand: a listing or a tokenized program in one file
    //  on the host, and the result in another.
    //
    struct BasicOptions
    {
        enum class Command  { None, Tokenize, List, Renumber, Xref, Help };
        enum class Dialect  { Unstated, Applesoft, Integer };

        Command      command  = Command::None;
        Dialect      dialect  = Dialect::Unstated;     // --applesoft or --integer
        std::string  inputFile;
        std::string  outputFile;
        uint32_t     start    = 10;                    // --start
        uint32_t     step     = 10;                    // --step
    };

    BasicOptions  basic;

    //
    //  The `disasm` subcommand: a binary on the host, and what the user knows
    //  about it that isn't in its bytes.
    //
    struct DisasmOptions
    {
        bool                                isHelp    = false;
        std::string                         inputFile;
        std::string                         outputFile;                // --out; empty for standard output
        std::string                         traceFile;                 // --trace
        Word                                origin    = 0;             // --org
        bool                                hasOrigin = false;
        bool                                isCmos    = false;         // -x
        DialectId                           dialect   = DialectId::As65;  // --as65, --merlin
        std::vector<Word>                   entryPoints;               // --entry <addr>
        std::vector<std::pair<Word, Word>>  dataRanges;                // --data <first>-<last>
        std::map<Word, std::string>         labels;                    // --label <name>=<addr>
    };

    DisasmOptions  disasm;

    //
    //  What the invocation said about writing the object into a disk image.
    //
    //  FLAT FIELDS RATHER THAN A NESTED GROUP, unlike `disk` above. That group
    //  nests because its fields mean nothing to any other subcommand; these
    //  mean something to both assembler grammars, which is exactly the
    //  shared-field character the top level already has.
    //
    //  `imagePath` EMPTY IS THE WHOLE SWITCH. Whether an assembly targets a
    //  disk is one question asked in one place, so the two sinks cannot come to
    //  disagree about it.
    //
    std::string   imagePath;                       // --disk <image>
    std::string   onDiskName;                      // --as <name>, overrides DSK and SAV
    std::string   imageTypeName;                   // --type <t>, overrides TYP
    bool          setStartupProgram = false;       // --startup

    //  What the assembler says a pick-up of this image should do, carried to a
    //  running emulator after the write lands.
    //
    //  BESIDE THE IMAGE TARGET RATHER THAN IN THE `disk` GROUP, because it is
    //  answered by the same `imagePath` question above: an assembly that writes
    //  onto an image may state an intent, and one that does not has nothing to
    //  state it about.
    ExternalChangeIntent  changeIntent = ExternalChangeIntent::Unstated;   // --on-change <what>

    //  Whether a prefixed argument has been seen yet, which is what makes the
    //  FIRST one the one that counts. Without it a mixed command line would be
    //  answered with whichever prefix happened to come last, so the same
    //  invocation could be echoed back two different ways depending on the
    //  order of flags nobody thinks of as ordered.
    bool          flagPrefixSeen  = false;

    //  Which dialect the invocation named, and whether it named one at all.
    //  Two fields rather than one, because the default dialect is also a dialect
    //  a caller can ask for by name: the value alone cannot say which happened,
    //  and what gets reported back to the developer turns on exactly that.
    DialectId         dialect          = DialectId::As65;
    DialectSelection  dialectSelection = DialectSelection::Defaulted;

    //  Whether a CPU flag was given at all, since an explicitly requested target
    //  and the one nothing asked for are the same value.
    bool              hasCpuTarget     = false;

    //  Why a CPU flag could not be honored, already worded. Empty when none was
    //  given, or when the active dialect takes its CPU from the command line.
    //  Composed where the dialect's own data is rather than at the printing
    //  edge, so the sentence naming the in-source directive is reachable from a
    //  test -- and so no caller has to know which dialects have one.
    std::string       cpuFlagRefusal;

    //  Why two output-format flags could not both be honored, already worded,
    //  and which flag chose the format that stands. Empty when at most one was
    //  given.
    //
    //  Two flags naming different formats is a request for two files where the
    //  tool writes one. Taking the last and discarding the first would be
    //  answering a question the user did not ask -- and silently, since both
    //  spellings are perfectly valid on their own.
    std::string       outputFormatConflict;
    std::string       outputFormatFlag;

    // AS65-compatible options
    bool                                      cycleCounts       = false;   // -c
    bool                                      macroExpansion    = false;   // -m
    int                                       pageHeight        = 0;   // -h<N>
    //  79, which is as65's: "Normally, the listing is printed using 79 columns
    //  for output to a 80-column screen or printer." It was 80 -- the width of
    //  the SCREEN rather than of the listing, which is the one column that does
    //  not fit on it. This project's own 002 contract said 79 as well, so the
    //  80 was drift from both authorities at once.
    //
    //  `-i` SETS NOTHING. It asks for case-insensitive opcodes, which this
    //  assembler does unconditionally, so the field it used to set was one
    //  nothing read and nothing could usefully read. See As65ExitStatus's
    //  neighbours in CommandLineParser for the flag itself.
    int                                       pageWidth         = 79;   // -w<N> (as65's default)
    bool                                      pass1Listing      = false;   // -p
    bool                                      symbolTable       = false;   // -t
    bool                                      debugInfo         = false;   // -g
    bool                                      quiet             = false;   // -q
    bool                                      disableOpt        = false;   // -n
    bool                                      fillZero          = false;   // -z
    std::unordered_map<std::string, int32_t>  predefinedSymbols;   // -d
    std::vector<std::string>                  includeFolders;      // -I
    Ca65Settings                              ca65;

    //  A file of the ld65 command line, or a mark around a group of libraries.
    //  File is one whose extension selects the folders it is searched in.
    //  Source is a ca65 source, which cl65 assembles.
    struct Ld65Input
    {
        enum class Kind { File, Object, Library, StartGroup, EndGroup, Source };

        Kind         kind = Kind::File;
        std::string  path;

        bool operator== (const Ld65Input &) const = default;
    };

    //  For ld65, cl65, and run with a ca65 source.
    struct Ld65Options
    {
        std::vector<Ld65Input>                        inputs;            // in order
        std::string                                   configFile;        // -C
        std::string                                   target;            // -t
        std::vector<std::string>                      configFolders;     // --cfg-path
        std::vector<std::string>                      objectFolders;     // --obj-path
        std::vector<std::string>                      libraryFolders;    // -L
        std::string                                   mapFile;           // -m
        std::string                                   labelFile;         // -Ln
        std::string                                   debugFile;         // --dbgfile
        bool                                          isVerboseMap         = false;     // -vm
        bool                                          allowsDuplicates     = false;     // --allow-multiple-definition
        bool                                          allowsLargeAlignment = false;     // --large-alignment
        bool                                          warnsAlignWaste      = false;     // --warn-align-waste
        bool                                          warningsAsErrors     = false;     // --warnings-as-errors
        std::vector<std::pair<std::string, int32_t>>  definitions;       // -D
        std::vector<std::pair<std::string, Byte>>     forcedImports;     // -u, with an address size
        bool                                          hasStartAddress      = false;
        uint32_t                                      startAddress         = 0;
        std::string                                   targetLibrary;                  // linked last when it is found
    };

    Ld65Options                               ld65;

    //  Live only when subcommand == Cl65.
    struct Cl65Options
    {
        //  Something to print, in place of a build.
        enum class Query
        {
            None,
            Targets,        // --list-targets
            TargetFolder,   // --print-target-path
        };

        bool   isObjectOnly     = false;     // -c
        bool   hasTargetLibrary = true;      // false with --no-target-lib
        Query  query            = Query::None;
    };

    Cl65Options                               cl65;

    //  Live only when subcommand == Ar65.
    struct Ar65Options
    {
        enum class Operation { None, Add, Delete, List, Extract };

        Operation                 operation = Operation::None;
        std::string               library;
        std::vector<std::string>  files;             // object files or modules, in order
        int                       verbosity = 0;     // the number of v operations
    };

    Ar65Options                               ar65;

    //  Live only when subcommand == Od65.
    struct Od65Options
    {
        struct Input
        {
            std::string  path;
            uint32_t     tables = 0;     // of Cc65ObjectDumper; the options before the file
        };

        std::vector<Input>  inputs;
    };

    Od65Options                               od65;
};
