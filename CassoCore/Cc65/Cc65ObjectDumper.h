#pragma once

#include "Cc65/Cc65Object.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Cc65ObjectDumper
//
//  Prints the tables of an object file in the format of od65, byte for byte.
//
////////////////////////////////////////////////////////////////////////////////

class Cc65ObjectDumper
{
public:
    //  The tables to print. They are always printed in this order.
    static constexpr uint32_t  kHeader       = 0x0001;
    static constexpr uint32_t  kOptions      = 0x0002;
    static constexpr uint32_t  kFiles        = 0x0004;
    static constexpr uint32_t  kSegments     = 0x0008;
    static constexpr uint32_t  kImports      = 0x0010;
    static constexpr uint32_t  kExports      = 0x0020;
    static constexpr uint32_t  kDebugSymbols = 0x0040;
    static constexpr uint32_t  kLineInfos    = 0x0080;
    static constexpr uint32_t  kScopes       = 0x0100;
    static constexpr uint32_t  kSegmentSizes = 0x0200;
    static constexpr uint32_t  kAll          = 0x03FF;

    //  Returns the text of a time in seconds since 1970, in the local time zone.
    using FormatTimeFn = std::function<std::string (uint32_t time)>;

    static bool  IsObject (std::span<const Byte> data);

    //  The file is checked before any of it is printed.
    static bool  TryDump  (std::span<const Byte> data, uint32_t tables, const FormatTimeFn & formatTime, std::string & text, std::string & error);

private:
    Cc65ObjectDumper (std::span<const Byte> data, const FormatTimeFn & formatTime, std::string & text);

    void  AddHeader       ();
    void  AddOptions      ();
    void  AddFiles        ();
    void  AddSegments     ();
    void  AddImports      ();
    void  AddExports      ();
    void  AddDebugSymbols ();
    void  AddLineInfos    ();
    void  AddScopes       ();
    void  AddSegmentSizes ();
    void  AddCount        (const char * title, size_t count);
    void  AddIndex        (size_t index);
    void  AddName         (const char * field, uint32_t string);
    void  AddAddressSize  (Byte addressSize);
    void  AddValue        (const Cc65Symbol & symbol);

    static std::string   FormatFlags       (const Cc65Symbol & symbol);
    static std::string   Pad               (const std::string & text);
    static const char  * DescribeOption    (Byte type);
    static const char  * DescribeSize      (Byte addressSize);
    static const char  * DescribeScopeType (uint32_t type);

    std::span<const Byte>    m_data;
    const FormatTimeFn     & m_formatTime;
    std::string            & m_text;
    Cc65Object               m_object;
};
