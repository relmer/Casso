#pragma once

struct Cc65Fragment;
struct Ld65AreaEntry;
struct Ld65Config;
struct Ld65Program;
struct Ld65Segment;
class  Ld65Evaluator;
class  Ld65Report;





struct Ld65OutputFile
{
    std::string        path;
    std::vector<Byte>  bytes;
    uint32_t           address = 0;     // where the first byte loads
};





//  Everything that one link writes. The texts are empty unless the input has
//  their options.
struct Ld65LinkOutput
{
    std::vector<Ld65OutputFile>  files;
    std::string                  map;
    std::string                  labels;
    std::string                  debug;
    uint32_t                     startAddress        = 0;       // %S in the configuration
    bool                         hasUndefinedSymbols = false;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65Outputs
//
//  Writes the memory areas of a placed program to its output files.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65Outputs
{
public:
    Ld65Outputs (Ld65Program & program, const Ld65Config & config, Ld65Evaluator & evaluator, Ld65Report & report);

    //  Errors are in the report. The files are complete only without them.
    std::vector<Ld65OutputFile>  Write ();

    static uint32_t  GetAlignmentFill (uint32_t address, uint32_t alignment);

private:
    void  WriteArea      (size_t area, Ld65OutputFile & file);
    void  WriteFill      (size_t area, const Ld65AreaEntry & entry, bool isWritten, uint32_t & address, Ld65OutputFile & file);
    void  WriteOverwrite (size_t area, const Ld65AreaEntry & entry, uint32_t address, Ld65OutputFile & file);
    void  WriteSegment   (const Ld65Segment & segment, std::vector<Byte> & bytes);
    void  WriteExpr      (size_t module, const Cc65Fragment & fragment, std::vector<Byte> & bytes);
    void  CheckSegments  ();

    uint32_t  GetFirstAddress (const Ld65Segment & segment, bool hasData, uint32_t areaStart) const;

    static bool  IsInRange (int32_t value, Byte byteCount, bool isSigned);

    Ld65Program       & m_program;
    const Ld65Config  & m_config;
    Ld65Evaluator     & m_evaluator;
    Ld65Report        & m_report;
};
