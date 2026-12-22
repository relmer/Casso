#pragma once

class ByteCursor;
class DwarfSections;
struct DwarfFormValue;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfLineFile, DwarfLineRow
//
//  A file of the line program's file table, and one row of its matrix. A row
//  with isEndSequence marks the first address past a sequence; it has no
//  source line.
//
////////////////////////////////////////////////////////////////////////////////

struct DwarfLineFile
{
    std::string  name;
    std::string  directory;
    std::string  path;
    std::string  md5;
};



struct DwarfLineRow
{
    uint32_t  address       = 0;
    uint32_t  file          = 0;
    uint32_t  line          = 0;
    uint32_t  column        = 0;
    bool      isStatement   = false;
    bool      isEndSequence = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfLineProgram
//
//  One unit's DWARF 5 line program from .debug_line: the directory and file
//  tables and the rows the state machine produces.
//
////////////////////////////////////////////////////////////////////////////////

class DwarfLineProgram
{
public:
    static constexpr uint16_t  kVersion = 5;

    static HRESULT  Parse (const DwarfSections & sections, uint64_t offset, DwarfLineProgram & out, std::string & error);

    //  A directory and a file name joined, or the name alone when it is
    //  absolute or the directory is empty or ".".
    static std::string  JoinPath (const std::string & directory, const std::string & name);

    const std::vector<std::string>    & GetDirectories () const { return m_directories; }
    const std::vector<DwarfLineFile>  & GetFiles       () const { return m_files; }
    const std::vector<DwarfLineRow>   & GetRows        () const { return m_rows; }

private:
    struct Header
    {
        Byte                   addressSize       = 0;
        Byte                   minimumLength     = 1;
        Byte                   maximumOperations = 1;
        bool                   defaultIsStmt     = true;
        int8_t                 lineBase          = 0;
        Byte                   lineRange         = 1;
        Byte                   opcodeBase        = 1;
        std::vector<Byte>      opcodeLengths;
    };

    struct State
    {
        uint32_t  address     = 0;
        uint32_t  file        = 1;
        int64_t   line        = 1;
        uint32_t  column      = 0;
        bool      isStatement = true;
    };

    using EntryFormat = std::vector<std::pair<uint32_t, uint32_t>>;

    HRESULT  ParseHeader     (const DwarfSections & sections, ByteCursor & cursor, Header & header, std::string & error);
    HRESULT  ParseEntries    (const DwarfSections & sections, ByteCursor & cursor, Byte addressSize, bool isFileTable, std::string & error);
    HRESULT  RunProgram      (ByteCursor & cursor, size_t end, const Header & header, std::string & error);
    HRESULT  RunExtended     (ByteCursor & cursor, const Header & header, State & state, std::string & error);
    void     AppendRow       (const State & state, bool isEndSequence);

    std::vector<std::string>    m_directories;
    std::vector<DwarfLineFile>  m_files;
    std::vector<DwarfLineRow>   m_rows;
};
