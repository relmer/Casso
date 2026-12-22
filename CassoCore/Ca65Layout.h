#pragma once

#include "Ca65Checks.h"
#include "Ca65Segments.h"
#include "AssemblerTypes.h"





struct Ca65Context;
struct Ca65ExprSummary;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Layout
//
//  Places the segments, checks every value, and fills in the result.
//
//  CODE, RODATA, and DATA are contiguous. BSS follows them and ZEROPAGE starts
//  at zero, and neither is in the image.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Layout
{
public:
    static constexpr uint32_t  kDefaultStart = 0x0803;

    explicit Ca65Layout (Ca65Context & context);

    void  Build         (AssemblyResult & result);

private:
    static constexpr uint32_t  kMemorySize   = 0x10000;
    static constexpr int       kBitsPerByte  = 8;

    void  PlaceSegments      ();
    void  CheckSegments      ();
    void  CheckUninitialized (int segment);
    void  CheckAssertions    ();
    void  RefuseImports      ();
    void  WriteSegment       (int segment);
    void  WriteFragment      (const Ca65Fragment & fragment, uint32_t address);
    bool  TryGetValue        (const Ca65Fragment & fragment, int32_t & value);
    void  ListFragment       (const Ca65Fragment & fragment, uint32_t address, std::span<const Byte> bytes);
    void  AddSymbols         (AssemblyResult & result) const;
    void  AddListing         (AssemblyResult & result) const;

    static std::string  GetFullName (const Ca65Symbol & symbol);
    static bool         IsInImage   (int segment) { return segment <= Ca65Segments::kData; }

    struct ListedLine
    {
        std::optional<uint32_t>  address;
        std::vector<Byte>        bytes;
    };

    Ca65Context                                         & m_context;
    Ca65Checks                                            m_checks;
    std::array<uint32_t, Ca65Segments::kStandardCount>    m_addresses   = {};
    std::vector<Byte>                                     m_image;
    std::optional<uint32_t>                               m_loadAddress;
    std::map<int, ListedLine>                             m_listing;
};
