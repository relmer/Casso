#pragma once

#include "Cc65/Ld65Config.h"
#include "Cc65/Ld65ConfigScanner.h"

class Ld65Report;





////////////////////////////////////////////////////////////////////////////////
//
//  Ld65ConfigParser
//
//  Reads a cc65 linker configuration. The first problem in the text ends the
//  parse and is reported with its line.
//
////////////////////////////////////////////////////////////////////////////////

class Ld65ConfigParser
{
public:
    struct Settings
    {
        std::string                     title;                       // of the file, for messages
        std::string                     outputFile = "a.out";        // %O
        bool                            hasStartAddress = false;     // from the command line
        uint32_t                        startAddress    = 0;
        std::map<std::string, int32_t>  constants;                   // symbols from the command line
    };

    static bool  TryParse (const std::string & text, const Settings & settings, Ld65Config & config, Ld65Report & report);

    //  "zp", "absolute", "far" and the others that ca65 and ld65 accept.
    static bool  TryParseAddressSize (const std::string & text, Byte & size);

private:
    //  A folded constant, or a node in the configuration's expressions.
    struct Value
    {
        bool     isConst = true;
        int32_t  value   = 0;
        int32_t  node    = Cc65ExprNode::kNone;
    };

    using AttributeFn = std::function<void (const std::string & attribute)>;

    Ld65ConfigParser (const std::string & text, const Settings & settings, Ld65Config & config, Ld65Report & report);

    void  Parse               ();
    void  ParseBlock          (const std::string & block);
    void  ParseEntries        (const std::function<void()> & parseEntry);
    void  ParseMemoryArea     ();
    void  ParseMemoryValue    (Ld65MemoryArea & area, const std::string & attribute);
    void  ParseFile           ();
    void  ParseSegment        ();
    void  ParseSegmentValue   (Ld65SegmentPlacement & segment, const std::string & attribute);
    void  CheckSegment        (Ld65SegmentPlacement & segment, bool hasRunArea);
    void  ParseFormat         ();
    void  ReadFormat          ();
    void  ParseFeature        ();
    void  ParseCondes         ();
    void  ParseCondesType     (size_t & type);
    void  ParseStartAddress   ();
    void  ParseSymbol         ();
    void  AddSymbol           (const std::string & type, Ld65ConfigSymbol & symbol, bool hasValue, const Value & value);

    std::string  ReadName       (const char * what);
    std::string  ReadKeyword    (std::span<const char * const> keywords);
    void         ReadAttributes (const AttributeFn & readValue);
    void         Require        (const std::string & entry, const char * attribute);
    std::string  ReadText       ();
    bool         ReadBoolean    ();
    int32_t      ReadExpr       ();
    uint32_t     ReadConstant   (uint32_t lowest, uint32_t highest);
    size_t       ReadArea       ();
    size_t       GetFile        (const std::string & path);

    Value    ParseSum        ();
    Value    ParseProduct    ();
    Value    ParseFactor     ();
    Value    ParseSymbolUse  ();
    Value    Combine         (Byte op, const Value & left, const Value & right);
    int32_t  AddNode         (const Value & value);
    void     UpdateConstants ();
    bool     TryFold         (int32_t node, int32_t & value) const;

    static bool  TryCompute (Byte op, int32_t left, int32_t right, int32_t & value);

    void                   Next         ();
    void                   Expect       (char mark);
    void                   Skip         (char mark);
    void                   Fail         (const std::string & problem, const std::string & advice = {});
    std::vector<uint32_t>  AddLine      (uint32_t line);
    std::string            DescribeLine (uint32_t line) const;

    const Settings                  & m_settings;
    Ld65Config                      & m_config;
    Ld65Report                      & m_report;
    Ld65ConfigScanner                 m_scanner;
    Ld65ConfigToken                   m_token;
    std::set<std::string>             m_attributes;          // of the current entry
    std::map<std::string, int32_t>    m_constants;
    std::vector<size_t>               m_pendingSymbols;      // indices of exports that are not constant yet
    uint32_t                          m_startAddress  = 0;
    size_t                            m_operatorCount = 0;   // in the current expression
    bool                              m_hasFailed     = false;
};
