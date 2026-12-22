#pragma once

#include "Ca65Expr.h"
#include "Ca65SourceLines.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Fragment
//
//  Bytes, or an expression whose bytes are found once the segments are placed.
//
////////////////////////////////////////////////////////////////////////////////

struct Ca65Fragment
{
    std::vector<Byte>         bytes;
    Ca65Expr::Ptr             expr;                 // null for literal bytes
    uint32_t                  size          = 0;
    bool                      isSigned      = false;
    uint32_t                  offset        = 0;    // in the segment
    std::optional<uint32_t>   originAddress;        // set under .org
    Ca65Position              position;
    int                       listingLine   = -1;
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments
//
//  The output of the assembly: a list of fragments for each segment, and the
//  program counter.
//
//  .org changes the program counter and nothing else. The bytes go on being
//  added to the end of the segment.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Segments
{
public:
    static constexpr int  kCode         = 0;
    static constexpr int  kRoData       = 1;
    static constexpr int  kData         = 2;
    static constexpr int  kBss          = 3;
    static constexpr int  kZeroPage     = 4;
    static constexpr int  kSegmentCount = 5;

    struct Segment
    {
        const char                 * name        = "";
        Ca65AddressSize              addressSize = Ca65AddressSize::Absolute;
        uint32_t                     size        = 0;
        uint32_t                     alignment   = 1;
        std::optional<uint32_t>      origin;                // with the org_per_seg feature
        std::vector<Ca65Fragment>    fragments;
    };

    Ca65Segments();

    static int       Find           (const std::string & name);   // -1 for any other name
    const Segment  & Get            (int index) const { return m_segments[(size_t) index]; }
    const Segment  & GetActive      () const { return Get (m_active); }
    int              GetActiveIndex () const { return m_active; }

    void  Use    (int index) { m_active = index; }
    void  Push   () { m_stack.push_back (m_active); }
    bool  TryPop ();

    void           SetOrigin          (uint32_t address, bool isPerSegment);
    void           ClearOrigin        ();
    uint32_t       GetProgramCounter  () const;
    bool           IsRelocatable      () const { return !GetOrigin().has_value(); }
    Ca65Expr::Ptr  MakeProgramCounter () const;

    //  Where the next fragments come from in the source.
    void              SetSource       (const Ca65Position & position, int listingLine);

    void              EmitBytes       (std::span<const Byte> bytes);
    void              EmitByte        (Byte value) { EmitBytes ({ &value, 1 }); }
    void              EmitFill        (uint32_t count, Byte value);
    void              EmitExpr        (const Ca65Expr::Ptr & expr, uint32_t size, bool isSigned);
    void              Align           (uint32_t alignment, Byte fill);

private:
    const std::optional<uint32_t>  & GetOrigin    () const;
    Ca65Fragment                     MakeFragment (uint32_t size) const;
    void                             Append       (Ca65Fragment fragment);

    std::array<Segment, kSegmentCount>  m_segments;
    std::vector<int>                    m_stack;
    int                                 m_active      = kCode;
    std::optional<uint32_t>             m_origin;
    Ca65Position                        m_position;
    int                                 m_listingLine = -1;
};
