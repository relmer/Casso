#pragma once

struct Cc65Object;
struct Ld65Program;
struct Ld65Reference;
struct Ld65Symbol;
class  Ld65Evaluator;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65MapFile
//
//  The map file of cc65's ld65: the modules, the segments, the exports and the
//  imports of a linked program.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65MapFile
{
public:
    //  `configPath` is written for a line of the configuration.
    Ld65MapFile (Ld65Program & program, Ld65Evaluator & evaluator, const std::string & configPath, bool isVerbose);

    std::string  Write      ();
    std::string  WriteShort ();     // the modules and the segments

private:
    struct Export
    {
        const Ld65Symbol * symbol = nullptr;
        int32_t            value  = 0;
    };

    void         WriteModules  ();
    void         WriteSegments ();
    void         WriteExports  (const std::vector<const Export *> & exports);
    void         WriteImports  (const std::vector<const Ld65Symbol *> & symbols);
    void         WriteTitle    (const char * title);
    std::string  GetTitle      (size_t module) const;
    std::string  GetPosition   (const Ld65Reference & reference) const;
    bool         FindPosition  (size_t module, const std::vector<uint32_t> & lines, std::string & position) const;

    static int   CompareValues (const void * left, const void * right);
    static char  GetSizeCode   (Byte addressSize);

    Ld65Program    & m_program;
    Ld65Evaluator  & m_evaluator;
    std::string      m_configPath;
    bool             m_isVerbose = false;
    std::string      m_text;
};
