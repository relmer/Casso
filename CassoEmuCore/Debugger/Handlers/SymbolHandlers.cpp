#include "Pch.h"

#include "Debugger/Handlers/SymbolHandlers.h"

#include "ApplesoftTokenizer.h"
#include "Config/IFileSystem.h"
#include "Debugger/CDebug/Cc65Notice.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/ElfDebugFileBuilder.h"
#include "Debugger/CDebug/ElfImage.h"
#include "Debugger/DebugFileReader.h"
#include "Debugger/Handlers/PascalHandlers.h"
#include "Debugger/Pascal/PascalListingReader.h"
#include "Debugger/SymbolFileReader.h"
#include "Debugger/DebugSession.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/DebugFileData.h"
#include "Debugger/ProgramCheck.h"
#include "Core/TextEncoding.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/ReplyJson.h"
#include "Sha1.h"
#include "Utils.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::TryExecute
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::TryExecute (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    switch (command.verb)
    {
    case DebugVerb::LookupSymbol:   Lookup (session, command, reply); return true;
    case DebugVerb::ShowSymbolInfo: Info   (session, reply);          return true;
    case DebugVerb::ListSymbols:    List   (session, command, reply); return true;
    case DebugVerb::LoadSymbols:    Load   (session, command, reply); return true;
    case DebugVerb::SaveSymbols:    Save   (session, command, reply); return true;
    case DebugVerb::ClearSymbols:   Clear  (session, command, reply); return true;
    case DebugVerb::EnableSymbols:  Enable (session, command, reply); return true;
    case DebugVerb::AddSymbol:      Add    (session, command, reply); return true;
    case DebugVerb::RemoveSymbol:   Remove (session, command, reply); return true;
    default:                                                          return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Lookup
//
//  Finds a symbol's address, or the symbol at a hex address. A word
//  that is both, such as FADD, is the symbol; $FADD is the address.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Lookup (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    const SymbolTable  & symbols  = session.GetSymbols();
    std::string          text     = Trim (command.text);
    SymbolTableId        table    = SymbolTableId::Main;
    bool                 hasTable = TryGetTable (command, table);
    bool                 isFound  = false;
    SymbolInfo           symbol;
    SymbolData           data;



    if (text.find_first_of ("*?") != std::string::npos)
    {
        LookupPattern (session, command, text, reply);
        return;
    }

    isFound = hasTable ? symbols.TryFindSymbolIn (table, text, symbol) : symbols.TryFindSymbol (text, symbol);

    if (!isFound && TryParseHex (text, symbol.address))
    {
        isFound      = hasTable ? symbols.TryFindNameIn (table, symbol.address, symbol.name) : symbols.TryFindName (symbol.address, symbol.name, symbol.table);
        symbol.table = hasTable ? table : symbol.table;
    }

    if (!isFound)
    {
        reply.SetError (CommandStatus::Error, "symbol not found",
                        std::format ("{} is not in {}.", text, hasTable ? ReplyJson::GetSymbolTableName (table) : "any enabled symbol table"));
        return;
    }

    data.symbols.push_back (symbol);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::LookupPattern
//
//  Every symbol whose name the pattern matches, table by table in lookup
//  order: the enabled tables through SYM, the one table through SYM<table>.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::LookupPattern (DebugSession & session, const DebugCommand & command, const std::string & pattern, Reply & reply)
{
    const SymbolTable        & symbols  = session.GetSymbols();
    SymbolTableId              table    = SymbolTableId::Main;
    bool                       hasTable = TryGetTable (command, table);
    SymbolData                 data;
    std::vector<SymbolInfo>    all;



    for (int i = 0; i < SymbolTable::kTableCount; i++)
    {
        SymbolTableId  id = (SymbolTableId) i;



        if (hasTable ? id != table : !symbols.IsEnabled (id))
        {
            continue;
        }

        all.clear();
        symbols.GetAll (id, all);

        for (SymbolInfo & symbol : all)
        {
            if (IsPatternMatch (pattern, symbol.name))
            {
                symbol.table = id;
                data.symbols.push_back (symbol);
            }
        }
    }

    if (data.symbols.empty())
    {
        reply.SetError (CommandStatus::Error, "symbol not found",
                        std::format ("No symbol matches {}.", pattern));
        return;
    }

    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::IsPatternMatch
//
//  `*` matches any run of characters and `?` any one, without regard to
//  case.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::IsPatternMatch (const std::string & pattern, const std::string & name)
{
    size_t  p         = 0;
    size_t  n         = 0;
    size_t  starAt    = std::string::npos;
    size_t  resumeAt  = 0;



    while (n < name.size())
    {
        if (p < pattern.size() && (pattern[p] == '?' || toupper ((unsigned char) pattern[p]) == toupper ((unsigned char) name[n])))
        {
            p++;
            n++;
        }
        else if (p < pattern.size() && pattern[p] == '*')
        {
            starAt   = p++;
            resumeAt = n;
        }
        else if (starAt != std::string::npos)
        {
            p = starAt + 1;
            n = ++resumeAt;
        }
        else
        {
            return false;
        }
    }

    while (p < pattern.size() && pattern[p] == '*')
    {
        p++;
    }

    return p == pattern.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Info
//
//  One line per table: its name, count, and whether it is on.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Info (DebugSession & session, Reply & reply)
{
    const SymbolTable  & symbols = session.GetSymbols();
    MessageData          message;



    for (int i = 0; i < SymbolTable::kTableCount; ++i)
    {
        SymbolTableId  table = (SymbolTableId) i;



        message.lines.push_back (std::format ("{:<7} {:>5} symbols, {}",
                                              ReplyJson::GetSymbolTableName (table),
                                              symbols.GetCount (table),
                                              symbols.IsEnabled (table) ? "on" : "off"));
    }

    reply.data = message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::List
//
//  SYMLIST table lists one table; SYMLIST alone lists the User table.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::List (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    SymbolTableId  table = SymbolTableId::User;
    std::string    text  = Trim (command.text);
    SymbolData     data;



    if (!text.empty() && !SymbolTable::TryGetTableId (text, table))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments",
                        "SYMLIST takes a table: MAIN, BASIC, ASM, USER, USER2, SRC, SRC2, DOS33, or PRODOS.");
        return;
    }

    session.GetSymbols().GetAll (table, data.symbols);
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Load
//
//  SYM<table> LOAD "file"[,offset] replaces the table with the file's
//  symbols, each address moved by the offset.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Load (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem                    * files   = session.GetHostFiles().GetFileSystem();
    SymbolTableId                    table   = SymbolTableId::User;
    std::string                      name;
    std::string                      content;
    std::string                      error;
    int                              offset  = 0;
    DebugAddress                     bank;
    size_t                           loaded  = 0;
    HRESULT                          hr      = S_OK;
    bool                             isElf   = false;
    std::optional<DebugProcessor>    outer;
    std::vector<std::string>         lines;



    TryGetTable (command, table);

    if (!TryGetFileName (command.text, name, offset, bank, error))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", error);
        return;
    }

    if (bank.IsCurrentView())
    {
        bank = session.MakeCommandAddress (0);
    }

    if (bank.GetSpace() == DebugAddressSpace::System || bank.GetSpace() == DebugAddressSpace::Rom)
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Only a numbered bank, as in BANK2:0, binds a debug file.");
        return;
    }

    if (!IsKnownBank (session, bank))
    {
        reply.SetError (CommandStatus::Error, "illegal address", std::format ("This machine doesn't have bank {:X}.", bank.GetBank()));
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    hr = files->ReadAllText (session.GetHostFiles().ResolvePath (name), content);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not found", std::format ("{} could not be read.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    //  A file with source lines is a 6502 program's, whichever processor is
    //  current.
    isElf = ElfImage::IsElf (std::span<const Byte> ((const Byte *) content.data(), content.size()));

    if (isElf)
    {
        outer = session.SetLineProcessor (DebugProcessor::M6502);
        LoadElf (session, table, name, content, reply);
        session.SetLineProcessor (outer);
        return;
    }

    if (PascalListingReader::IsListing (content))
    {
        PascalHandlers::LoadListing (session, name, content, reply);
        return;
    }

    if (IsBasicListing (name, content))
    {
        reply.SetError (CommandStatus::Error, "not a symbol file", std::format ("{} is a BASIC program; BASICLOAD loads it into memory.", name));
        return;
    }

    if (DebugFileReader::IsDebugFile (content))
    {
        outer = session.SetLineProcessor (DebugProcessor::M6502);
        LoadDebugFile (session, table, name, content, offset, bank, false, reply);
        session.SetLineProcessor (outer);
        return;
    }

    //  A Merlin listing with assembled lines is its own source (FR-033b); one
    //  holding only a symbol table loads its symbols as before.
    if (SymbolFileReader::Detect (content) == SymbolFileFormat::MerlinListing && IsListingWithLines (content))
    {
        outer = session.SetLineProcessor (DebugProcessor::M6502);
        LoadDebugFile (session, table, name, content, offset, bank, true, reply);
        session.SetLineProcessor (outer);
        return;
    }

    if (!bank.IsCurrentView())
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "Only a debug file or a Merlin listing loads into a bank.");
        return;
    }

    hr = session.GetSymbols().LoadFrom (table, content, offset, loaded, error);

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "not a symbol file", error);
        return;
    }

    //  The table's symbols are replaced, and with them the debug file loaded
    //  into it: its lines and labels are a program no longer loaded.
    if (session.GetFiles (session.GetProcessor()).GetDebugFileTable() == table)
    {
        session.GetFiles (session.GetProcessor()).ClearDebugFile();
    }

    //  A table that is off by default, such as src, is turned on by a load, so
    //  its symbols resolve in commands.
    session.GetSymbols().SetEnabled (table, true);
    session.GetSymbols().AddOrigin (table, name.substr (name.find_last_of ("/\\") + 1));
    session.GetFiles (session.GetProcessor()).NoteSymbolLoad (table, session.GetHostFiles().ResolvePath (name), offset, DebugAddress(), session.GetLevels().GetSymbolLevel(), session.GetLevels().IsCompanion());
    session.SetLabelCheck (table);

    lines.push_back (std::format ("Loaded {} {} into {}{}.", loaded, Utils::GetSingularOrPluralForm ((long long) loaded, "symbol", "symbols"), ReplyJson::GetSymbolTableName (table), session.GetHostFiles().GetPathEcho (name, "from", reply)));
    AddRegisterNameNote (session, table, lines);
    BreakpointHandlers::FollowSymbols (session, lines);

    reply.data = MessageData { lines };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::LoadElf
//
//  An llvm-mos ELF gives the session its C source lines, its C debug info,
//  and its symbols. Its executable segments are compared with memory at the
//  first stop in them. An offset does not apply: the ELF's addresses are
//  where the linker put the code.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::LoadElf (DebugSession & session, SymbolTableId table, const std::string & name, const std::string & content, Reply & reply)
{
    constexpr uint32_t                           kAddressSpace = 0x10000;
    ElfImage                                     elf;
    DebugFile                                    file;
    std::string                                  error;
    std::vector<std::string>                     message;
    std::vector<std::string>                     notes;
    std::vector<DebugProgramFiles::CodeSegment>  code;
    size_t                                       functions     = 0;
    size_t                                       sources       = 0;
    bool                                         hasCInfo      = false;
    size_t                                       slash         = name.find_last_of ("/\\");
    std::string                                  base          = (slash == std::string::npos) ? name : name.substr (slash + 1);
    HRESULT                                      hr            = ElfImage::Parse (std::span<const Byte> ((const Byte *) content.data(), content.size()), elf, error);



    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "not a debug file", error);
        return;
    }

    ElfDebugFileBuilder::Build (elf, base, file, notes);

    for (const ElfSegment & segment : elf.GetSegments())
    {
        size_t  count = 0;



        if ((segment.flags & ElfImage::kSegmentExecute) == 0 || segment.fileBytes.empty() || segment.physicalAddress >= kAddressSpace)
        {
            continue;
        }

        count = std::min<size_t> (segment.fileBytes.size(), kAddressSpace - segment.physicalAddress);
        code.push_back ({ (Word) segment.physicalAddress, std::vector<Byte> (segment.fileBytes.begin(), segment.fileBytes.begin() + count) });
    }

    functions = (file.cDebugInfo != nullptr) ? file.cDebugInfo->functions.size() : 0;
    sources   = file.files.size();
    hasCInfo  = file.cDebugInfo != nullptr;

    session.GetSymbols().Clear (table);

    for (const DebugSymbol & symbol : file.symbols)
    {
        session.GetSymbols().Add (table, symbol.name, (Word) symbol.value, symbol.type == "equ", (Word) symbol.size);
    }

    message.push_back (std::format ("Loaded {} {} {}{}.",
                                    file.symbols.size(), ReplyJson::GetSymbolTableName (table), Utils::GetSingularOrPluralForm ((long long) file.symbols.size(), "symbol", "symbols"),
                                    session.GetHostFiles().GetPathEcho (name, "from", reply)));
    message.push_back (std::format ("Loaded debug info for {} C {} in {} source {}.", functions, Utils::GetSingularOrPluralForm ((long long) functions, "function", "functions"), sources, Utils::GetSingularOrPluralForm ((long long) sources, "file", "files")));

    session.GetFiles().SetDebugFile (std::move (file), session.GetHostFiles().ResolvePath (name), Sha1::ComputeTextHex (content));
    session.GetFiles().SetDebugFileTable (table);
    session.GetFiles().SetCodeCheck (std::move (code));

    //  A C program's steps are its source statements: its entry point is
    //  startup code with no line of its own.
    if (hasCInfo)
    {
        session.GetFiles().SetStepUnit (StepUnit::SourceLine);
    }

    session.GetSymbols().SetEnabled (table, true);
    session.GetSymbols().AddOrigin  (table, base);
    session.GetFiles().NoteSymbolLoad (table, session.GetHostFiles().ResolvePath (name), 0, DebugAddress(), session.GetLevels().GetSymbolLevel(), session.GetLevels().IsCompanion());
    session.GetFiles().SetDebugFileLines ({});
    session.GetFiles().SetDebugFileData ({});
    session.GetFiles().SetSourceTexts (ReadSources (session, session.GetFiles().GetDebugFile(), session.GetHostFiles().ResolvePath (name)));
    session.SetDebugFileCheck ({});

    message.insert (message.end(), notes.begin(), notes.end());
    notes = session.GetFiles().TakeNotices();
    message.insert (message.end(), notes.begin(), notes.end());
    AddRegisterNameNote (session, table, message);
    BreakpointHandlers::FollowSymbols (session, message);

    reply.data = MessageData { message };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::LoadDebugFile
//
//  A cc65 debug file gives the session its source lines as well as its
//  symbols. The offset moves every segment, and so every line, with the
//  symbols, and the file's own labels. A file with lines and no top-level symbols still loads. A Merlin
//  listing is read the same way, with the listing as its one source file.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::LoadDebugFile (DebugSession & session, SymbolTableId table, const std::string & name,
                                    const std::string & content, int offset, const DebugAddress & bank, bool isListing, Reply & reply)
{
    DebugFile                                file;
    std::string                              error;
    size_t                                   loaded      = 0;
    size_t                                   lines       = 0;
    bool                                     hasCSymbols = false;
    std::vector<std::string>                 message;
    std::map<int, std::vector<std::string>>  sources;
    size_t       slash  = name.find_last_of ("/\\");
    std::string  base   = (slash == std::string::npos) ? name : name.substr (slash + 1);
    HRESULT      hr     = isListing ? DebugFileReader::ReadMerlinListing (content, base, file, error)
                                    : DebugFileReader::Read (content, file, error);



    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "not a debug file", error);
        return;
    }

    for (DebugSegment & segment : file.segments)
    {
        // A segment past 64K keeps its start, so the line table drops its spans.
        if (segment.start <= 0xFFFF)
        {
            segment.start = (uint32_t) (Word) (segment.start + offset);
        }
    }

    //  The labels move with the code they mark; the call stack reads them
    //  from the file as routine entries.
    for (DebugSymbol & symbol : file.symbols)
    {
        if (symbol.type == "lab")
        {
            symbol.value = (uint32_t) (Word) (symbol.value + offset);
        }
    }

    lines       = file.lines.size();
    hasCSymbols = file.hasCSymbols;
    session.GetFiles().SetDebugFile (std::move (file), session.GetHostFiles().ResolvePath (name), Sha1::ComputeTextHex (content));
    session.GetFiles().SetDebugFileTable (table);
    session.GetFiles().SetDebugFileBank  (bank);

    hr = session.GetSymbols().LoadFrom (table, content, offset, loaded, error, bank);

    if (FAILED (hr))
    {
        session.GetSymbols().Clear (table);
        loaded = 0;
    }
    else
    {
        session.GetSymbols().SetEnabled (table, true);
        session.GetSymbols().SetCNames  (table, hasCSymbols);
        session.GetSymbols().AddOrigin  (table, base);
    }

    session.GetFiles().NoteSymbolLoad (table, session.GetHostFiles().ResolvePath (name), offset, bank, session.GetLevels().GetSymbolLevel(), session.GetLevels().IsCompanion());

    //  A listing has the bytes of each of its lines; a debug file's source
    //  has the mnemonic of each instruction line, and its data directives.
    sources = isListing ? std::map<int, std::vector<std::string>>() : ReadSources (session, session.GetFiles().GetDebugFile(), session.GetHostFiles().ResolvePath (name));
    session.SetDebugFileCheck (ProgramCheck::GetDebugFileEntries (session.GetFiles().GetDebugFile(), sources));
    session.GetFiles().SetDebugFileLines (ProgramCheck::GetDebugFileLineEntries (session.GetFiles().GetDebugFile(), sources));
    session.GetFiles().SetDebugFileData (DebugFileData::GetBlocks (session.GetFiles().GetDebugFile(), sources));
    session.GetFiles().SetSourceTexts (sources);

    message.push_back (std::format ("Loaded {} {} into {} and {} source {}{}.",
                                    loaded, Utils::GetSingularOrPluralForm ((long long) loaded, "symbol", "symbols"), ReplyJson::GetSymbolTableName (table), lines, Utils::GetSingularOrPluralForm ((long long) lines, "line", "lines"), session.GetHostFiles().GetPathEcho (name, "from", reply)));
    AddRegisterNameNote (session, table, message);
    BreakpointHandlers::FollowSymbols (session, message);

    if (hasCSymbols)
    {
        message.push_back (Cc65Notice::GetText (base));
    }

    reply.data = MessageData { message };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::ReadSources
//
//  Each source file beside the debug file, by its record's id, as lines. A
//  file that can't be read is left out, so its lines aren't checked.
//
////////////////////////////////////////////////////////////////////////////////

std::map<int, std::vector<std::string>> SymbolHandlers::ReadSources (DebugSession & session, const DebugFile & file, const std::wstring & debugFilePath)
{
    std::map<int, std::vector<std::string>>  sources;
    IFileSystem                            * files  = session.GetHostFiles().GetFileSystem();
    fs::path                                 folder = fs::path (debugFilePath).parent_path();



    if (files == nullptr)
    {
        return sources;
    }

    for (const DebugSourceFile & record : file.files)
    {
        std::string               text;
        std::vector<std::string>  lines;
        std::istringstream        stream;
        std::string               line;
        std::wstring              path   = (folder / TextEncoding::Utf8ToWide (record.name)).wstring();
        HRESULT                   hr     = S_OK;

        //  A library's sources are listed by the paths of the machine that
        //  built it. A path outside the allowed folders is skipped before the
        //  read, so the denied read doesn't fail the load.
        if (!files->Exists (path))
        {
            continue;
        }

        hr = files->ReadAllText (path, text);

        if (FAILED (hr))
        {
            continue;
        }

        stream.str (text);

        while (std::getline (stream, line))
        {
            if (!line.empty() && line.back() == '\r')
            {
                line.pop_back();
            }

            lines.push_back (std::move (line));
        }

        sources[record.id] = std::move (lines);
    }

    return sources;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::AddRegisterNameNote
//
//  A symbol with a register's name comes before the register in an
//  expression, so the load reports each one and that @ and the name is the
//  register.
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::AddRegisterNameNote (DebugSession & session, SymbolTableId table, std::vector<std::string> & lines)
{
    static constexpr const char * s_kpszRegisters[] = { "A", "X", "Y", "P", "S", "PC" };
    static constexpr const char * s_kpszZ80[]       = { "A", "F", "B", "C", "D", "E", "H", "L", "AF", "BC", "DE", "HL", "IX", "IY", "SP", "PC", "I", "R", "IM", "IFF1", "IFF2" };
    std::span<const char * const>  registers = session.GetProcessor() == DebugProcessor::Z80 ? std::span<const char * const> (s_kpszZ80) : std::span<const char * const> (s_kpszRegisters);
    std::vector<std::string>       found;
    std::string                    names;
    std::string                    ats;
    Word                           address   = 0;



    for (const char * pszRegister : registers)
    {
        if (session.GetSymbols().TryResolveIn (table, pszRegister, address))
        {
            found.push_back (pszRegister);
        }
    }

    if (found.empty())
    {
        return;
    }

    for (size_t i = 0; i < found.size(); ++i)
    {
        std::string_view  separator = (i == 0) ? "" : (i + 1 == found.size()) ? " and " : ", ";



        names += std::format ("{}{}", separator, found[i]);
        ats   += std::format ("{}@{}", separator, found[i]);
    }

    lines.push_back (found.size() == 1
                         ? std::format ("The file defines {0}, a register's name. {0} is now the symbol; {1} is the register.", names, ats)
                         : std::format ("The file defines {0}, the names of registers. Each is now the symbol; {1} are the registers.", names, ats));
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::IsBasicListing
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::IsBasicListing (const std::string & path, const std::string & content)
{
    std::istringstream  in (content);
    std::string         line;
    size_t              digits = 0;
    size_t              start  = 0;
    long                number = -1;
    long                last   = -1;
    int                 count  = 0;



    if (path.size() >= 4 && SymbolTable::ToUpper (path.substr (path.size() - 4)) == ".BAS")
    {
        return true;
    }

    while (std::getline (in, line))
    {
        bool  isKeyword = false;

        if (line.find_first_not_of (" \t\r") == std::string::npos)
        {
            continue;
        }

        digits = line.find_first_not_of ("0123456789");
        start  = (digits == std::string::npos) ? std::string::npos : line.find_first_not_of (' ', digits);

        //  Applesoft lists a line's number with no leading zero, and each
        //  number is above the one before.
        number = (digits > 0 && digits <= 5) ? std::stol (line.substr (0, digits)) : -1;

        if (digits == std::string::npos || number <= last || (line[0] == '0' && digits > 1) || start == std::string::npos)
        {
            return false;
        }

        last = number;

        for (Byte token = ApplesoftTokenizer::kFirstToken; token <= ApplesoftTokenizer::kLastToken && !isKeyword; token++)
        {
            const char  * keyword = ApplesoftTokenizer::GetKeyword (token);

            isKeyword = keyword != nullptr && SymbolTable::ToUpper (line.substr (start)).starts_with (keyword);
        }

        if (!isKeyword)
        {
            return false;
        }

        count++;
    }

    //  A few lines at least: a symbol file of one or two symbols that start
    //  with keywords, such as PRINTIT, isn't taken for a program.
    return count >= 3;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::IsListingWithLines
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::IsListingWithLines (const std::string & content)
{
    DebugFile    file;
    std::string  error;
    HRESULT      hr = DebugFileReader::ReadMerlinListing (content, "", file, error);



    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Save
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Save (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    IFileSystem   * files  = session.GetHostFiles().GetFileSystem();
    SymbolTableId   table  = SymbolTableId::User;
    std::string     name;
    std::string     error;
    int             offset = 0;
    DebugAddress    bank;
    HRESULT         hr     = S_OK;



    TryGetTable (command, table);

    if (!TryGetFileName (command.text, name, offset, bank, error))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", error);
        return;
    }

    if (HasOffset (command.text))
    {
        reply.SetError (CommandStatus::Error, "invalid arguments", "SAVE doesn't take an offset; only LOAD moves the symbols.");
        return;
    }

    if (files == nullptr)
    {
        reply.SetError (CommandStatus::Error, "no file access", "This session cannot read or write host files.");
        return;
    }

    hr = files->WriteAllText (session.GetHostFiles().ResolvePath (name), session.GetSymbols().Format (table));

    if (FAILED (hr))
    {
        reply.SetError (CommandStatus::Error, "file not written", std::format ("{} could not be written.", session.GetHostFiles().GetFullPath (name)));
        return;
    }

    reply.data = MessageData { { std::format ("Saved {} {} from {}{}.", session.GetSymbols().GetCount (table), Utils::GetSingularOrPluralForm ((long long) session.GetSymbols().GetCount (table), "symbol", "symbols"), ReplyJson::GetSymbolTableName (table), session.GetHostFiles().GetPathEcho (name, "to", reply)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Clear
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Clear (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    SymbolTableId  table = SymbolTableId::User;



    TryGetTable (command, table);
    session.GetSymbols().Clear (table);
    session.GetFiles (session.GetProcessor()).ForgetSymbolLoads (table);
    session.GetFiles (session.GetProcessor()).ForgetAddedSymbols (table);

    if (session.GetFiles (session.GetProcessor()).GetDebugFileTable() == table)
    {
        session.GetFiles (session.GetProcessor()).ClearDebugFile();
    }

    reply.data = MessageData { { std::format ("Cleared {}.", ReplyJson::GetSymbolTableName (table)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Enable
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Enable (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    SymbolTableId  table = SymbolTableId::User;
    bool           isOn  = command.count != 0;



    TryGetTable (command, table);
    session.GetSymbols().SetEnabled (table, isOn);
    reply.data = MessageData { { std::format ("{}: {}", ReplyJson::GetSymbolTableName (table), isOn ? "on" : "off") } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Add
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Add (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    SymbolTableId  table   = SymbolTableId::User;
    SymbolData     data;
    DebugAddress   address = session.MakeCommandAddress (command.a1);



    TryGetTable (command, table);
    session.GetSymbols().Add (table, command.text, address);
    session.GetFiles (session.GetProcessor()).NoteAddedSymbol (table, command.text, address, command.level.value_or (session.GetLevels().GetSymbolLevel()));
    data.symbols.push_back ({ command.text, command.a1, table, false, 0, address });
    reply.data = data;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Remove
//
////////////////////////////////////////////////////////////////////////////////

void SymbolHandlers::Remove (DebugSession & session, const DebugCommand & command, Reply & reply)
{
    SymbolTableId  table = SymbolTableId::User;



    TryGetTable (command, table);

    if (!session.GetSymbols().TryRemove (table, command.text))
    {
        reply.SetError (CommandStatus::Error, "symbol not found",
                        std::format ("{} is not in {}.", command.text, ReplyJson::GetSymbolTableName (table)));
        return;
    }

    session.GetFiles (session.GetProcessor()).ForgetAddedSymbol (table, command.text);
    reply.data = MessageData { { std::format ("Removed {} from {}.", command.text, ReplyJson::GetSymbolTableName (table)) } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::TryGetTable
//
//  The command's table; SYM alone and GSSquared's x carry none.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::TryGetTable (const DebugCommand & command, SymbolTableId & table)
{
    return SymbolTable::TryGetTableId (command.symbolTable, table);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::TryParseHex
//
//  Up to four hex digits, with or without $. A name made only of hex digits
//  is read as an address, as AppleWin reads it.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::TryParseHex (const std::string & text, Word & value)
{
    static constexpr size_t  kDigits = 4;
    std::string              digits  = text.starts_with ('$') ? text.substr (1) : text;



    if (digits.empty() || digits.size() > kDigits || digits.find_first_not_of ("0123456789ABCDEFabcdef") != std::string::npos)
    {
        return false;
    }

    value = (Word) std::stoul (digits, nullptr, 16);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::HasOffset
//
//  A comma after the file name, outside any quotes around it.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::HasOffset (const std::string & text)
{
    size_t  comma     = text.rfind (',');
    size_t  lastQuote = text.find_last_of ("\"'");



    return comma != std::string::npos && (lastQuote == std::string::npos || comma > lastQuote);
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::TryGetFileName
//
//  "file" or file, then an optional ,offset in hex. The offset can have a
//  bank, as in BANK2:0, for a program loaded in that bank.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::TryGetFileName (const std::string & text, std::string & name, int & offset, DebugAddress & bank, std::string & error)
{
    std::string   trimmed = Trim (text);
    size_t        comma   = trimmed.rfind (',');
    DebugAddress  value;
    HRESULT       parsed  = S_OK;



    offset = 0;
    bank   = DebugAddress();

    if (HasOffset (trimmed))
    {
        parsed = DebugAddress::Parse (Trim (trimmed.substr (comma + 1)), DebugAddress::kColon, value);

        if (FAILED (parsed))
        {
            error = "The offset after the file name must be hex, with an optional bank, as in BANK2:0.";
            return false;
        }

        offset  = value.GetAddress();
        bank    = DebugAddress::MakeInSpace (value, 0);
        trimmed = Trim (trimmed.substr (0, comma));
    }

    if (trimmed.size() >= 2 && (trimmed.front() == '"' || trimmed.front() == '\'') && trimmed.back() == trimmed.front())
    {
        trimmed = trimmed.substr (1, trimmed.size() - 2);
    }

    if (trimmed.empty())
    {
        error = "Type the symbol file's name.";
        return false;
    }

    name = trimmed;
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::IsKnownBank
//
//  The current view, or a numbered bank in the machine's spaces.
//
////////////////////////////////////////////////////////////////////////////////

bool SymbolHandlers::IsKnownBank (DebugSession & session, const DebugAddress & bank)
{
    std::vector<DebugMemorySpace>  spaces;
    std::string                    word = std::format ("{}{:X}", DebugAddress::kBankWord, bank.GetBank());



    if (bank.IsCurrentView())
    {
        return true;
    }

    session.GetTarget().GetMemorySpaces (spaces);

    return std::ranges::any_of (spaces, [&word] (const DebugMemorySpace & space) { return space.word == word; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  SymbolHandlers::Trim
//
////////////////////////////////////////////////////////////////////////////////

std::string SymbolHandlers::Trim (const std::string & text)
{
    size_t  first = text.find_first_not_of (" \t\r\n");
    size_t  last  = text.find_last_not_of  (" \t\r\n");



    return (first == std::string::npos) ? std::string() : text.substr (first, last - first + 1);
}
