#pragma once

#include "Cc65/Cc65Object.h"
#include "Cc65/Cc65ByteWriter.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectWriter
//
//  Writes a module as a cc65 object file, with the tables in the order ca65
//  writes them.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65ObjectWriter
{
public:
    static std::vector<Byte>  Write (const Cc65Object & object);

private:
    explicit Cc65ObjectWriter (const Cc65Object & object);

    //  Writes one table and stores its offset and size at this place in the
    //  header. The places are in the order the header has them.
    enum TableId { kOptions, kFiles, kSections, kImports, kExports, kDebugSymbols, kLineInfos, kStrings, kAssertions, kScopes, kSpans, kTableCount };

    void  WriteTable        (TableId id, void (Cc65ObjectWriter::* write) ());
    void  WriteOptions      ();
    void  WriteFiles        ();
    void  WriteSections     ();
    void  WriteFragment     (const Cc65Fragment & fragment);
    void  WriteImports      ();
    void  WriteExports      ();
    void  WriteDebugSymbols ();
    void  WriteSymbol       (const Cc65Symbol & symbol, bool isDebugSymbol);
    void  WriteScopes       ();
    void  WriteLineInfos    ();
    void  WriteStrings      ();
    void  WriteAssertions   ();
    void  WriteSpans        ();
    void  WriteIndexList    (const std::vector<uint32_t> & list);

    static constexpr size_t  kTablesOffset = 8;
    static constexpr size_t  kTableEntry   = 8;

    const Cc65Object  & m_object;
    Cc65ByteWriter      m_writer;
};
