#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/DebugCommand.h"
#include "Debugger/DebugProgramFiles.h"
#include "Debugger/Handlers/BreakpointHandlers.h"
#include "Debugger/IDebugTarget.h"
#include "Debugger/Reply.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SetDebugFile
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SetDebugFile (DebugFile file, const std::wstring & path, const std::string & key)
{
    m_debugFile     = std::move (file);
    m_debugFilePath = path;
    m_debugFileKey  = key;
    m_debugFileBank = DebugAddress();
    m_debugFileTable.reset();
    m_debugFileData.Clear();
    m_lineTable.Build (m_debugFile);
    m_sourceTexts.clear();
    m_codeSegments.clear();
    m_isCodeChecked  = false;
    m_isCodeMismatch = false;
    m_cDebugInfoOff.reset();
    m_filesRevision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SetSourceTexts
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SetSourceTexts (const std::map<int, std::vector<std::string>> & sources)
{
    m_sourceTexts = sources;
    m_filesRevision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TryGetSourceLineCount
//
////////////////////////////////////////////////////////////////////////////////

std::optional<int> DebugProgramFiles::TryGetSourceLineCount (int file) const
{
    auto  found = m_sourceTexts.find (file);



    return (found != m_sourceTexts.end()) ? std::optional<int> ((int) found->second.size()) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TryGetSourceText
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProgramFiles::TryGetSourceText (int file, int line, std::string & text) const
{
    auto  found = m_sourceTexts.find (file);



    if (found == m_sourceTexts.end() || line < 1 || line > (int) found->second.size())
    {
        return false;
    }

    text = found->second[(size_t) line - 1];
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SetCodeCheck
//
//  The check runs at the next CheckProgram with the PC in a segment.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SetCodeCheck (std::vector<CodeSegment> segments)
{
    m_codeSegments   = std::move (segments);
    m_isCodeChecked  = false;
    m_isCodeMismatch = false;
    m_cDebugInfoOff.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::CheckCode
//
//  At a check with the PC in the ELF's code, its executable segments are
//  compared with memory. On a mismatch the C info is turned off,
//  CheckProgram marks the file stale so its lines and symbols are hidden, and
//  a console line reports it. Data segments are not compared, since the
//  program changes them.
//
//  A match ends the checks. A mismatch does not: the ELF may have been
//  loaded before its program, with a loader or another program at those
//  addresses for now, so each later stop compares again and the C info
//  comes back on at the first match.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::CheckCode (Word pc)
{
    bool         isInCode = false;
    bool         isMatch  = true;
    std::string  name;



    if (m_codeSegments.empty() || m_isCodeChecked)
    {
        return;
    }

    for (const CodeSegment & segment : m_codeSegments)
    {
        isInCode = isInCode || (pc >= segment.address && pc - segment.address < segment.bytes.size());
    }

    if (!isInCode)
    {
        return;
    }

    for (const CodeSegment & segment : m_codeSegments)
    {
        for (size_t i = 0; i < segment.bytes.size() && isMatch; i++)
        {
            Byte  value = 0;



            isMatch = m_target.TryPeek ((Word) (segment.address + i), value) && value == segment.bytes[i];
        }
    }

    name = TextEncoding::WideToUtf8 (fs::path (m_debugFilePath).filename().wstring());

    if (isMatch)
    {
        m_isCodeChecked = true;

        if (m_isCodeMismatch)
        {
            m_isCodeMismatch       = false;
            m_debugFile.cDebugInfo = std::move (m_cDebugInfoOff);
            m_filesRevision++;
            m_notices.push_back (std::format ("The program in memory matches {} now, so its C debug info is on.", name));
        }

        return;
    }

    if (m_isCodeMismatch)
    {
        return;
    }

    m_isCodeMismatch = true;
    m_cDebugInfoOff  = std::move (m_debugFile.cDebugInfo);
    m_debugFile.cDebugInfo.reset();
    m_filesRevision++;
    m_notices.push_back (std::format ("The program in memory doesn't match {}, so its C debug info is off. Load the ELF that was built with this program.", name));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TakeNotices
//
//  The console lines from the checks since the last call.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DebugProgramFiles::TakeNotices()
{
    std::vector<std::string>  notices = std::move (m_notices);



    m_notices.clear();
    return notices;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SetDebugFileData
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SetDebugFileData (std::vector<DataBlockEntry> blocks)
{
    m_debugFileData.Clear();

    for (const DataBlockEntry & block : blocks)
    {
        m_debugFileData.Insert (block);
    }

    m_filesRevision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TryFindDebugFileData
//
//  The debug file's block counts only while the program in memory is the
//  file's.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProgramFiles::TryFindDebugFileData (Word address, DataBlockEntry & block) const
{
    return HasDebugFile() && !IsDebugFileStale() && m_debugFileData.TryFindAt (address, block);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::RemoveDebugFileData
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::RemoveDebugFileData (Word first, Word last)
{
    m_debugFileData.Remove (first, last);

    //  The panes' copy of the debug file's data is taken again at a new
    //  revision.
    if (HasDebugFile())
    {
        m_filesRevision++;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::IsInDebugFileBank
//
//  A debug file loaded with no bank matches everywhere. One bound to a bank
//  matches an address in the banked region only while the current view maps
//  that bank there, so a program in bank 2 has no source lines in bank 1.
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProgramFiles::IsInDebugFileBank (Word address) const
{
    if (m_debugFileBank.IsCurrentView() || !DebugAddress (address).IsInBankedRegion())
    {
        return true;
    }

    return m_debugFileBank.IsSameSpace (m_target.ResolveCurrentView (address));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TryGetSourceLine
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProgramFiles::TryGetSourceLine (Word address, std::string & file, int & line) const
{
    const SourcePosition  * position = m_lineTable.GetInnermostAt (address);



    if (position == nullptr || IsDebugFileStale() || !IsInDebugFileBank (address))
    {
        return false;
    }

    for (const DebugSourceFile & each : m_debugFile.files)
    {
        if (each.id == position->file)
        {
            file = each.name;
            line = position->line;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::GetRoutineEntries
//
//  Every address a label in the debug file has: a routine entry, for the
//  call stack's walk.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::GetRoutineEntries (std::set<Word> & outEntries) const
{
    for (const DebugSymbol & symbol : m_debugFile.symbols)
    {
        if (symbol.type == "lab")
        {
            outEntries.insert ((Word) symbol.value);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SetDebugFileCheck
//
//  A debug file checks the tables of no symbol file loaded into its table.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SetDebugFileCheck (std::vector<ProgramCheck::Entry> entries)
{
    ProgramChecks  checks = (m_programChecks != nullptr) ? *m_programChecks : ProgramChecks();



    checks.debugFile        = std::move (entries);
    checks.isDebugFileStale = false;

    if (m_debugFileTable.has_value())
    {
        checks.tables.erase (*m_debugFileTable);
        m_symbols.SetHidden (*m_debugFileTable, false);
    }

    m_programChecks = std::make_shared<const ProgramChecks> (std::move (checks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SetLabelCheck
//
//  The labels in RAM, whose bytes are taken at the first stop in their
//  range.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SetLabelCheck (SymbolTableId table)
{
    ProgramChecks            checks = (m_programChecks != nullptr) ? *m_programChecks : ProgramChecks();
    ProgramChecks::Labels    labels;
    std::vector<SymbolInfo>  symbols;



    m_symbols.GetAll (table, symbols);

    for (const SymbolInfo & symbol : symbols)
    {
        if (!symbol.isConstant && ProgramCheck::IsRamLabel (symbol.address))
        {
            labels.labels.push_back (symbol.address);
        }
    }

    checks.tables.erase (table);
    m_symbols.SetHidden (table, false);

    if (!labels.labels.empty())
    {
        labels.first         = *std::ranges::min_element (labels.labels);
        labels.last          = *std::ranges::max_element (labels.labels);
        checks.tables[table] = std::move (labels);
    }

    m_programChecks = std::make_shared<const ProgramChecks> (std::move (checks));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::GetUnmatchedSourceLines
//
////////////////////////////////////////////////////////////////////////////////

std::set<std::pair<int, int>> DebugProgramFiles::GetUnmatchedSourceLines() const
{
    ProgramCheck::PeekFn  peek = [this] (Word address, Byte & value) { return m_target.TryPeek (address, value); };



    return ProgramCheck::GetUnmatchedLines (m_debugFileLines, peek, m_target.GetInstructionSet());
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::CheckProgram
//
//  A table whose labels have no bytes yet takes them at a stop in the
//  labels' range, since a symbol file loaded before its program would
//  otherwise be matched to whatever was in memory then.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::CheckProgram()
{
    ProgramChecks         checks;
    const Microcode     * set   = m_target.GetInstructionSet();
    bool                  isZ80 = m_processor == DebugProcessor::Z80;
    Word                  pc    = isZ80 ? m_target.GetZ80Registers().pc : m_target.GetRegisters().pc;
    ProgramCheck::PeekFn  peek  = [this, isZ80] (Word address, Byte & value) { return isZ80 ? m_target.TryPeekZ80 (address, value) : m_target.TryPeek (address, value); };



    CheckCode (pc);

    if (m_programChecks == nullptr)
    {
        return;
    }

    checks                  = *m_programChecks;
    checks.isDebugFileStale = HasDebugFile() && (m_isCodeMismatch || !ProgramCheck::IsMatch (checks.debugFile, peek, set));

    for (auto it = checks.tables.begin(); it != checks.tables.end(); )
    {
        auto & [table, labels] = *it;

        //  A table cleared since its file loaded has nothing to check.
        if (m_symbols.GetOrigins (table).empty())
        {
            it = checks.tables.erase (it);
            continue;
        }

        if (labels.entries.empty() && labels.IsInRange (pc))
        {
            labels.entries = ProgramCheck::GetLabelEntries (labels.labels, peek);
        }

        labels.isStale = !labels.entries.empty() && !ProgramCheck::IsMatch (labels.entries, peek, set);
        m_symbols.SetHidden (table, labels.isStale);
        ++it;
    }

    if (m_debugFileTable.has_value())
    {
        m_symbols.SetHidden (*m_debugFileTable, checks.isDebugFileStale);
    }

    if (checks != *m_programChecks)
    {
        m_programChecks = std::make_shared<const ProgramChecks> (std::move (checks));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::GetStaleFileNames
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::string> DebugProgramFiles::GetStaleFileNames() const
{
    std::vector<std::string>  names;



    if (m_programChecks == nullptr)
    {
        return names;
    }

    if (IsDebugFileStale())
    {
        names.push_back (TextEncoding::WideToUtf8 (fs::path (m_debugFilePath).filename().wstring()));
    }

    for (const auto & [table, labels] : m_programChecks->tables)
    {
        if (labels.isStale)
        {
            names.insert (names.end(), m_symbols.GetOrigins (table).begin(), m_symbols.GetOrigins (table).end());
        }
    }

    return names;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ClearDebugFile
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ClearDebugFile()
{
    if (m_debugFileTable.has_value())
    {
        m_symbols.SetHidden (*m_debugFileTable, false);
    }

    if (m_programChecks != nullptr && (!m_programChecks->debugFile.empty() || m_programChecks->isDebugFileStale))
    {
        ProgramChecks  checks = *m_programChecks;

        checks.debugFile.clear();
        checks.isDebugFileStale = false;
        m_programChecks         = std::make_shared<const ProgramChecks> (std::move (checks));
    }

    m_debugFile = DebugFile();
    m_debugFilePath.clear();
    m_debugFileKey.clear();
    m_debugFileBank = DebugAddress();
    m_debugFileTable.reset();
    m_debugFileData.Clear();
    m_lineTable.Clear();
    m_codeSegments.clear();
    m_isCodeChecked  = false;
    m_isCodeMismatch = false;
    m_cDebugInfoOff.reset();
    m_filesRevision++;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ExecuteSource
//
//  SRC gives the source line at PC and how steps go; SRC ON and SRC OFF
//  choose between source lines and instructions. SRC CLEAR unloads the
//  debug file and the symbols it put in its table. WinDbg's lsa lists the
//  source around a line, or around the one at PC.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ExecuteSource (const DebugCommand & command, Word pc, Reply & reply)
{
    MessageData  message;
    std::string  file;
    int          line      = 0;
    bool         hasSource = HasSourceLines();
    std::string  name;



    if (command.verb == DebugVerb::ShowSource && command.count != 0)
    {
        ListSource (command.text, command.count, reply);
        return;
    }

    if (command.verb == DebugVerb::ShowSource && command.isSourceList)
    {
        ListSourceAtPc (pc, reply);
        return;
    }

    if (command.verb == DebugVerb::ShowSource && command.text == "CLEAR")
    {
        name = TextEncoding::WideToNarrow (std::filesystem::path (m_debugFilePath).filename().wstring());

        if (!HasDebugFile())
        {
            message.lines.push_back ("No debug file is loaded.");
        }
        else
        {
            if (m_debugFileTable.has_value())
            {
                m_symbols.Clear (*m_debugFileTable);
            }

            ClearDebugFile();
            message.lines.push_back (std::format ("Unloaded the debug file {}.", name));
        }

        reply.data = message;
        return;
    }

    if (command.verb == DebugVerb::SetSourceStepping)
    {
        m_stepUnit = command.stepUnit.value_or (command.count != 0 ? StepUnit::SourceLine : StepUnit::Instruction);
    }

    if (!HasDebugFile())
    {
        message.lines.push_back ("No debug file is loaded. Use SYM LOAD to load one.");
    }
    else if (!hasSource)
    {
        message.lines.push_back ("The debug file has no source lines.");
    }
    else if (TryGetSourceLine (pc, file, line))
    {
        message.lines.push_back (std::format ("${:04X} is {} line {}.", pc, file, line));
    }
    else
    {
        message.lines.push_back (std::format ("${:04X} has no source line.", pc));
    }

    message.lines.push_back ((m_stepUnit == StepUnit::PCode)       ? "P-code mode."
                             : (IsStepBySource() && hasSource)      ? "Source mode."
                             : (IsStepBySource() && HasDebugFile()) ? "Source mode. The debug file has no source lines, so steps go by instruction."
                             : IsStepBySource()                     ? "Source mode. Until a debug file is loaded, steps go by instruction."
                             :                                        "Disassembly mode.");
    reply.data = message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ListSource
//
//  The lines around one line of a source file, with > at that line.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ListSource (const std::string & file, uint32_t line, Reply & reply) const
{
    static constexpr int  kLinesEachSide = 5;
    MessageData           message;
    std::optional<int>    fileId;
    std::optional<int>    lineCount;
    std::string           text;
    int                   first          = 0;
    int                   last           = 0;
    size_t                width          = 0;



    if (!HasDebugFile())
    {
        reply.SetError (CommandStatus::Error, "no debug file", "There is no debug file to find a source line in. Load one with !sym load.");
        return;
    }

    fileId = BreakpointHandlers::FindSourceFile (m_debugFile.files, file);

    if (!fileId.has_value())
    {
        reply.SetError (CommandStatus::Error, "no such file", BreakpointHandlers::GetUnknownSourceFileError (file, m_debugFilePath));
        return;
    }

    lineCount = TryGetSourceLineCount (*fileId);

    if (!lineCount.has_value())
    {
        reply.SetError (CommandStatus::Error, "no source text", std::format ("The text of {} couldn't be read.", file));
        return;
    }

    if (line > (uint32_t) *lineCount)
    {
        reply.SetError (CommandStatus::Error, "invalid line", BreakpointHandlers::GetInvalidLineError (line, file));
        return;
    }

    first = std::max (1, (int) line - kLinesEachSide);
    last  = std::min (*lineCount, (int) line + kLinesEachSide);
    width = std::to_string (last).size();

    for (int each = first; each <= last; each++)
    {
        (void) TryGetSourceText (*fileId, each, text);
        message.lines.push_back (std::format ("{}{:>{}}: {}", each == (int) line ? '>' : ' ', each, width, text));
    }

    reply.data = message;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ListSourceAtPc
//
//  The lines around the source line the instruction at PC is from.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ListSourceAtPc (Word pc, Reply & reply) const
{
    std::string  file;
    int          line      = 0;
    bool         hasSource = HasSourceLines();



    if (!HasDebugFile())
    {
        reply.SetError (CommandStatus::Error, "no debug file", "There is no debug file to find a source line in. Load one with !sym load.");
        return;
    }

    if (!hasSource || !TryGetSourceLine (pc, file, line))
    {
        reply.SetError (CommandStatus::Error, "no source line", hasSource ? std::format ("${:04X} has no source line.", pc) : "The debug file has no source lines.");
        return;
    }

    ListSource (file, (uint32_t) line, reply);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::NoteSymbolLoad
//
//  A load replaces its table's symbols, so it replaces the level's earlier
//  load too. Another level's load stays, and is loaded again when the levels
//  inside it end.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::NoteSymbolLoad (SymbolTableId table, const std::wstring & path, int offset, const DebugAddress & bank, ProjectLevel level, bool isCompanion)
{
    std::erase_if (m_symbolLoads, [&] (const SymbolLoad & load) { return load.table == table && load.level == level && load.isCompanion == isCompanion; });
    m_symbolLoads.push_back ({ table, path, offset, bank, level, isCompanion });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ForgetSymbolLoad
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ForgetSymbolLoad (const SymbolLoad & load)
{
    std::erase_if (m_symbolLoads, [table = load.table, level = load.level, isCompanion = load.isCompanion] (const SymbolLoad & each)
    {
        return each.table == table && each.level == level && each.isCompanion == isCompanion;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::NotePascalListing
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::NotePascalListing (const std::wstring & path, ProjectLevel level)
{
    ForgetPascalListing (path);
    m_pascalListings.push_back ({ path, level });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ForgetPascalListing
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ForgetPascalListing (const std::wstring & path)
{
    std::erase_if (m_pascalListings, [&path] (const PascalListingLoad & each) { return each.path == path; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::SettleCompanions
//
//  The program's level is open, so each file loaded with it is that level's,
//  in place of the one the table had there.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::SettleCompanions()
{
    std::vector<SymbolLoad>  loads = m_symbolLoads;



    for (const SymbolLoad & load : loads)
    {
        if (load.isCompanion)
        {
            ForgetSymbolLoad (load);
            NoteSymbolLoad (load.table, load.path, load.offset, load.bank, load.level);
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TrySetLoadLevel
//
////////////////////////////////////////////////////////////////////////////////

bool DebugProgramFiles::TrySetLoadLevel (SymbolTableId table, ProjectLevel level)
{
    std::optional<SymbolLoad>  load = GetTableLoad (table);



    if (!load.has_value())
    {
        return false;
    }

    ForgetSymbolLoad (*load);
    std::erase_if (m_symbolLoads, [&] (const SymbolLoad & each) { return each.table == table && each.level >= level; });
    NoteSymbolLoad (table, load->path, load->offset, load->bank, level);
    return true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::GetTableLoad
//
//  The load the table has its symbols from.
//
////////////////////////////////////////////////////////////////////////////////

std::optional<DebugProgramFiles::SymbolLoad> DebugProgramFiles::GetTableLoad (SymbolTableId table) const
{
    std::optional<SymbolLoad>  found;



    for (const SymbolLoad & load : m_symbolLoads)
    {
        if (load.table == table && (!found.has_value() || load.level > found->level || (load.level == found->level && load.isCompanion)))
        {
            found = load;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::GetTableLevel
//
////////////////////////////////////////////////////////////////////////////////

std::optional<ProjectLevel> DebugProgramFiles::GetTableLevel (SymbolTableId table) const
{
    std::optional<SymbolLoad>  load = GetTableLoad (table);



    return load.has_value() ? std::optional<ProjectLevel> (load->level) : std::nullopt;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ForgetSymbolLoads
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ForgetSymbolLoads (SymbolTableId table)
{
    std::erase_if (m_symbolLoads, [table] (const SymbolLoad & load) { return load.table == table; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::NoteAddedSymbol
//
//  A name matches without regard to case, as the symbol tables match it.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::NoteAddedSymbol (SymbolTableId table, const std::string & name, const DebugAddress & address, ProjectLevel level)
{
    ForgetAddedSymbol (table, name);
    m_addedSymbols.push_back ({ table, name, address.GetAddress(), DebugAddress::MakeInSpace (address, 0), level });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ForgetAddedSymbol
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ForgetAddedSymbol (SymbolTableId table, const std::string & name)
{
    std::string  upper = SymbolTable::ToUpper (name);



    std::erase_if (m_addedSymbols, [&] (const AddedSymbol & added) { return added.table == table && SymbolTable::ToUpper (added.name) == upper; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::ForgetAddedSymbols
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::ForgetAddedSymbols (SymbolTableId table)
{
    std::erase_if (m_addedSymbols, [table] (const AddedSymbol & added) { return added.table == table; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::TakeView
//
//  The debug file already in out is reused while its revision matches, so
//  taking a view copies it once per change rather than once per frame.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::TakeView (DebugSessionView & out) const
{
    if (m_processor == DebugProcessor::Z80)
    {
        out.programChecksZ80 = m_programChecks;
        return;
    }

    out.stepUnit      = m_stepUnit;
    out.programChecks = m_programChecks;

    if (out.files == nullptr || out.filesRevision != m_filesRevision)
    {
        out.files         = std::make_shared<const DebugSessionFiles> (DebugSessionFiles { m_debugFile, m_debugFilePath, m_debugFileKey,
                                                                                           m_debugFileTable, m_debugFileBank, m_lineTable, m_debugFileData, m_sourceTexts });
        out.filesRevision = m_filesRevision;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::InstallView
//
//  The debug file is copied in only when its revision differs from the one
//  already here.
//
////////////////////////////////////////////////////////////////////////////////

void DebugProgramFiles::InstallView (const DebugSessionView & view)
{
    if (m_processor == DebugProcessor::Z80)
    {
        m_programChecks = view.programChecksZ80;
        return;
    }

    m_stepUnit      = view.stepUnit;
    m_programChecks = view.programChecks;

    if (view.files != nullptr && view.filesRevision != m_filesRevision)
    {
        m_debugFile      = view.files->debugFile;
        m_debugFilePath  = view.files->path;
        m_debugFileKey   = view.files->key;
        m_debugFileTable = view.files->table;
        m_debugFileBank  = view.files->bank;
        m_lineTable      = view.files->lineTable;
        m_debugFileData  = view.files->data;
        m_sourceTexts    = view.files->sourceTexts;
        m_filesRevision  = view.filesRevision;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles::GetSoftStackAddress
//
////////////////////////////////////////////////////////////////////////////////

std::optional<Word> DebugProgramFiles::GetSoftStackAddress() const
{
    if (m_debugFile.cDebugInfo == nullptr)
    {
        return std::nullopt;
    }

    return m_debugFile.cDebugInfo->registerMap.GetRc0();
}
