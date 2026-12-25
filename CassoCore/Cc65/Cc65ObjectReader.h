#pragma once

#include "Cc65/Cc65Object.h"
#include "Cc65/Cc65ByteReader.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectReader
//
//  Reads one cc65 object file. Every offset, size, count and index in the file
//  is checked, so a damaged file is an error and never a crash.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65ObjectReader
{
public:
    //  `error` is empty on success.
    static bool  TryRead (std::span<const Byte> data, Cc65Object & object, std::string & error);

private:
    struct Table
    {
        uint32_t  offset = 0;
        uint32_t  size   = 0;
    };

    //  The tables in the order the header has them.
    enum TableId { kOptions, kFiles, kSections, kImports, kExports, kDebugSymbols, kLineInfos, kStrings, kAssertions, kScopes, kSpans, kTableCount };

    Cc65ObjectReader (std::span<const Byte> data, Cc65Object & object);

    bool  ReadHeader       (std::string & error);
    void  ReadStrings      ();
    void  ReadOptions      ();
    void  ReadFiles        ();
    void  ReadSections     ();
    void  ReadFragment     (Cc65Section & section);
    void  ReadImports      ();
    void  ReadExports      ();
    void  ReadDebugSymbols ();
    void  ReadSymbol       (Cc65Symbol & symbol, bool isDebugSymbol);
    void  ReadLineInfos    ();
    void  ReadAssertions   ();
    void  ReadScopes       ();
    void  ReadSpans        ();
    void  ReadIndexList    (std::vector<uint32_t> & list);
    bool  AreIndicesValid  () const;
    bool  IsListValid      (const std::vector<uint32_t> & list, size_t limit) const;
    bool  IsSymbolValid    (const Cc65Symbol & symbol) const;

    Cc65ByteReader         m_reader;
    Cc65Object           & m_object;
    Table                  m_tables[kTableCount];
};
