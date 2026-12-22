#pragma once

#include "Ca65Expr.h"
#include "Ca65SourceLines.h"





class Ca65LineInfos;
class Ca65Listing;





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataKind
//
//  The type of the bytes from a data directive, for the debug info. None for a
//  directive that has no data type in ca65.
//
////////////////////////////////////////////////////////////////////////////////

enum class Ca65DataKind
{
    None,
    Byte,           // .byte, .literal
    Word,           // .word
    Address,        // .addr
    SwappedWord,    // .dbyt
    FarAddress,     // .faraddr
};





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
    bool                      isFill        = false;   // the linker selects the value; `bytes` are zeros
    uint32_t                  size          = 0;
    bool                      isSigned      = false;
    uint32_t                  offset        = 0;    // in the segment
    std::optional<uint32_t>   originAddress;        // set under .org
    Ca65Position              position;
    int                       lineSet       = -1;   // the lines it came from, in Ca65LineInfos
    int                       listingRow    = -1;
    uint32_t                  order         = 0;    // counts the fragments of all segments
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
//  The five standard segments always exist, in the order ca65 writes them. A
//  source can add others.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Segments
{
public:
    static constexpr int  kCode          = 0;
    static constexpr int  kRoData        = 1;
    static constexpr int  kBss           = 2;
    static constexpr int  kData          = 3;
    static constexpr int  kZeroPage      = 4;
    static constexpr int  kStandardCount = 5;

    struct Segment
    {
        std::string                name;
        Ca65AddressSize            addressSize          = Ca65AddressSize::Absolute;
        uint32_t                   size                 = 0;
        uint32_t                   alignment            = 1;   // from every .align
        uint32_t                   relocatableAlignment = 1;   // from each .align outside .org
        std::optional<uint32_t>    origin;                     // with the org_per_seg feature
        std::vector<Ca65Fragment>  fragments;
    };

    Ca65Segments();

    int              Find           (const std::string & name) const;   // -1 when there is none
    int              GetOrAdd       (const std::string & name, Ca65AddressSize addressSize);
    int              GetCount       () const { return (int) m_segments.size(); }
    const Segment  & Get            (int index) const { return m_segments[(size_t) index]; }
    const Segment  & GetActive      () const { return Get (m_active); }
    int              GetActiveIndex () const { return m_active; }

    //  The number of a segment in the object file, where the NULL segment is
    //  after the standard ones.
    static uint32_t  GetSection     (int index) { return (uint32_t) (index < kStandardCount ? index : index + 1); }

    //  Where a source line starts: the program counter, and whether it is an
    //  offset in a segment or an address set with .org.
    struct LineStart
    {
        uint32_t  address       = 0;
        bool      isRelocatable = true;
    };

    LineStart  GetLineStart() const { return { GetProgramCounter(), IsRelocatable() }; }

    //  The size of each segment, by index. The sizes only change when the count
    //  of fragments does.
    std::vector<uint32_t>  GetSizes         () const;
    uint32_t               GetFragmentCount () const { return m_fragmentCount; }

    void  Use    (int index) { m_active = index; }
    void  Push   () { m_stack.push_back (m_active); }
    bool  TryPop ();

    void           SetOrigin          (uint32_t address, bool isPerSegment);
    void           ClearOrigin        ();
    uint32_t       GetProgramCounter  () const;
    bool           IsRelocatable      () const { return !GetOrigin().has_value(); }
    Ca65Expr::Ptr  MakeProgramCounter () const;

    //  Where the next fragments come from in the source.
    void      SetSource    (const Ca65Position & position) { m_position = position; }

    //  Connects the segments to the lines and the listing, which each fragment
    //  is added to.
    void      SetRecorders (Ca65LineInfos * lineInfos, Ca65Listing * listing);

    void      EmitBytes    (std::span<const Byte> bytes);
    void      EmitByte     (Byte value) { EmitBytes ({ &value, 1 }); }
    //  Without a value, the linker's configuration selects the fill byte.
    void      EmitFill     (uint32_t count, std::optional<Byte> value);
    void      EmitExpr     (const Ca65Expr::Ptr & expr, uint32_t size, bool isSigned);
    //  Returns the number of bytes it added.
    uint32_t  Align        (uint32_t alignment, std::optional<Byte> fill);

private:
    const std::optional<uint32_t>  & GetOrigin    () const;
    Ca65Fragment                     MakeFragment (uint32_t size) const;
    void                             Append       (Ca65Fragment fragment);

    std::vector<Segment>     m_segments;
    std::vector<int>         m_stack;
    int                      m_active        = kCode;
    std::optional<uint32_t>  m_origin;
    Ca65Position             m_position;
    Ca65LineInfos          * m_lineInfos     = nullptr;
    Ca65Listing            * m_listing       = nullptr;
    uint32_t                 m_fragmentCount = 0;
};
