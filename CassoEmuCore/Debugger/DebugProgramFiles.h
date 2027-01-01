#pragma once

#include "Debugger/DataBlockTable.h"
#include "Debugger/DebugAddress.h"
#include "Debugger/DebugFile.h"
#include "Debugger/DebugSessionView.h"
#include "Debugger/LineTable.h"
#include "Debugger/ProgramCheck.h"
#include "Debugger/SymbolTable.h"

class CDebugInfo;
class IDebugTarget;
struct DebugCommand;
struct Reply;





////////////////////////////////////////////////////////////////////////////////
//
//  DebugProgramFiles
//
//  The files a debug session loaded for the program in memory: the debug
//  file with its line table and data blocks, the checks of whether memory
//  has the program each file was made for, and the record of each
//  symbol file, added symbol and binary loaded, for a debug project to load
//  again.
//
////////////////////////////////////////////////////////////////////////////////

class DebugProgramFiles
{
public:
    //  Each symbol or debug file loaded, with the table and the offset, one
    //  for each table at each debug project level. The table's symbols are
    //  the innermost level's. Clearing a table removes its loads.
    struct PascalListingLoad
    {
        std::wstring  path;
        ProjectLevel  level = ProjectLevel::Machine;
    };

    struct SymbolLoad
    {
        SymbolTableId  table  = SymbolTableId::User;
        std::wstring   path;
        int            offset = 0;
        DebugAddress   bank;              // the bank a debug file is bound to; the current view for none
        ProjectLevel   level  = ProjectLevel::Machine;

        //  Loaded with a program from the host, whose level hasn't opened
        //  yet.
        bool           isCompanion = false;
    };

    //  Each symbol the user added, with `SYM<table> name = addr` or Add
    //  symbol here...; adding a name again replaces it, and removing it or
    //  clearing its table removes it.
    struct AddedSymbol
    {
        SymbolTableId  table   = SymbolTableId::User;
        std::string    name;
        Word           address = 0;
        DebugAddress   space;                               // the space the address is in
        ProjectLevel   level   = ProjectLevel::Machine;
    };

    //  An executable segment of an ELF debug file, compared with memory at
    //  the first stop with the PC in it.
    struct CodeSegment
    {
        Word               address = 0;
        std::vector<Byte>  bytes;
    };

    //  The processor is the one the symbols are for, whose memory and PC the
    //  checks use.
    DebugProgramFiles (IDebugTarget & target, SymbolTable & symbols, DebugProcessor processor = DebugProcessor::M6502) : m_target (target), m_symbols (symbols), m_processor (processor) {}

    void                  SetDebugFile     (DebugFile file, const std::wstring & path, const std::string & key = {});
    void                  ClearDebugFile   ();
    bool                  HasDebugFile     () const { return !m_debugFilePath.empty(); }
    const DebugFile     & GetDebugFile     () const { return m_debugFile; }
    const std::wstring  & GetDebugFilePath () const { return m_debugFilePath; }
    const std::string   & GetDebugFileKey  () const { return m_debugFileKey; }
    const LineTable     & GetLineTable     () const { return m_lineTable; }

    //  The text of each source file that could be read, by file id, after
    //  SetDebugFile; a file that could not be read has none. A line is
    //  numbered from 1.
    void                SetSourceTexts        (const std::map<int, std::vector<std::string>> & sources);
    std::optional<int>  TryGetSourceLineCount (int file) const;
    bool                TryGetSourceText      (int file, int line, std::string & text) const;

    void                          SetDebugFileTable (SymbolTableId table) { m_debugFileTable = table; m_filesRevision++; }
    std::optional<SymbolTableId>  GetDebugFileTable () const { return m_debugFileTable; }

    //  The bank the program of the debug file loaded in. Its lines in the
    //  banked region match only while that bank is mapped there.
    void                  SetDebugFileBank  (const DebugAddress & bank) { m_debugFileBank = bank; m_filesRevision++; }
    const DebugAddress  & GetDebugFileBank  () const { return m_debugFileBank; }
    bool                  IsInDebugFileBank (Word address) const;

    void                  SetDebugFileData     (std::vector<DataBlockEntry> blocks);
    bool                  TryFindDebugFileData (Word address, DataBlockEntry & block) const;
    void                  RemoveDebugFileData  (Word first, Word last);

    void                  SetDebugFileCheck (std::vector<ProgramCheck::Entry> entries);
    void                  SetLabelCheck     (SymbolTableId table);
    void                  CheckCode         (Word pc);
    void                  CheckProgram      ();
    bool                  IsDebugFileStale  () const { return m_programChecks != nullptr && m_programChecks->isDebugFileStale; }

    //  The debug file's C info, null when it has none or memory has another
    //  program.
    void                                SetCodeCheck   (std::vector<CodeSegment> segments);
    std::shared_ptr<const CDebugInfo>   GetCDebugInfo  () const { return m_debugFile.cDebugInfo; }
    std::vector<std::string>            TakeNotices    ();

    //  RC0's address while the debug file has llvm-mos C info.
    std::optional<Word>                 GetSoftStackAddress () const;

    void                                      SetDebugFileLines       (std::vector<ProgramCheck::Entry> entries) { m_debugFileLines = std::move (entries); }
    const std::vector<ProgramCheck::Entry> &  GetDebugFileLines       () const { return m_debugFileLines; }
    std::set<std::pair<int, int>>             GetUnmatchedSourceLines () const;
    std::vector<std::string>                  GetStaleFileNames       () const;
    uint64_t                                  GetFilesRevision        () const { return m_filesRevision; }

    bool                  TryGetSourceLine  (Word address, std::string & file, int & line) const;
    bool                  HasSourceLines    () const { return !m_lineTable.IsEmpty() && !IsDebugFileStale(); }
    bool                  HasCurrentFile    () const { return HasDebugFile() && !IsDebugFileStale(); }
    void                  GetRoutineEntries (std::set<Word> & outEntries) const;

    //  Whether steps go by source line, and the line table a step takes
    //  when they do: null with no source lines to step by.
    void                  SetStepUnit          (StepUnit unit) { m_stepUnit = unit; }
    StepUnit              GetStepUnit          () const        { return m_stepUnit; }
    bool                  IsStepBySource       () const        { return m_stepUnit == StepUnit::SourceLine; }
    const LineTable     * GetSteppingLineTable () const        { return (IsStepBySource() && HasSourceLines()) ? &m_lineTable : nullptr; }

    //  SRC and its forms, with the PC the source line is looked up at.
    void                  ExecuteSource     (const DebugCommand & command, Word pc, Reply & reply);
    void                  ListSource        (const std::string & file, uint32_t line, Reply & reply) const;
    void                  ListSourceAtPc    (Word pc, Reply & reply) const;

    void                              NoteSymbolLoad     (SymbolTableId table, const std::wstring & path, int offset, const DebugAddress & bank = {}, ProjectLevel level = ProjectLevel::Machine, bool isCompanion = false);
    void                              ForgetSymbolLoad   (const SymbolLoad & load);
    void                              SettleCompanions   ();
    bool                              TrySetLoadLevel    (SymbolTableId table, ProjectLevel level);
    std::optional<SymbolLoad>         GetTableLoad       (SymbolTableId table) const;
    std::optional<ProjectLevel>       GetTableLevel      (SymbolTableId table) const;
    void                              ForgetSymbolLoads  (SymbolTableId table);
    const std::vector<SymbolLoad>   & GetSymbolLoads     () const { return m_symbolLoads; }
    void                              NoteAddedSymbol    (SymbolTableId table, const std::string & name, const DebugAddress & address, ProjectLevel level = ProjectLevel::Machine);
    void                              ForgetAddedSymbol  (SymbolTableId table, const std::string & name);
    void                              ForgetAddedSymbols (SymbolTableId table);
    const std::vector<AddedSymbol>  & GetAddedSymbols    () const { return m_addedSymbols; }

    //  The Pascal listings loaded from host files, for the debug project.
    void                                    NotePascalListing   (const std::wstring & path, ProjectLevel level);
    void                                    ForgetPascalListing (const std::wstring & path);
    const std::vector<PascalListingLoad>  & GetPascalListings   () const { return m_pascalListings; }

    //  The checks and the debug file for the panes' session, copied only
    //  when the files' revision changed.
    void                  TakeView          (DebugSessionView & out) const;
    void                  InstallView       (const DebugSessionView & view);

private:
    IDebugTarget                        & m_target;
    SymbolTable                         & m_symbols;
    DebugProcessor                        m_processor      = DebugProcessor::M6502;
    DebugFile                             m_debugFile;
    std::wstring                          m_debugFilePath;
    std::string                           m_debugFileKey;
    std::optional<SymbolTableId>          m_debugFileTable;
    DebugAddress                          m_debugFileBank;
    DataBlockTable                        m_debugFileData;
    LineTable                             m_lineTable;
    std::map<int, std::vector<std::string>>  m_sourceTexts;
    uint64_t                              m_filesRevision  = 0;
    std::shared_ptr<const ProgramChecks>  m_programChecks;
    std::vector<ProgramCheck::Entry>      m_debugFileLines;
    StepUnit                              m_stepUnit       = StepUnit::Instruction;
    std::vector<CodeSegment>              m_codeSegments;
    bool                                  m_isCodeChecked  = false;
    bool                                  m_isCodeMismatch = false;
    std::shared_ptr<const CDebugInfo>     m_cDebugInfoOff;            // the C info a mismatch turned off, for a later match
    std::vector<std::string>              m_notices;
    std::vector<SymbolLoad>               m_symbolLoads;
    std::vector<AddedSymbol>              m_addedSymbols;
    std::vector<PascalListingLoad>        m_pascalListings;
};
