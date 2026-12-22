#pragma once

#include "Ca65Expr.h"
#include "Ca65SourceLines.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65DataKind
//
//  The data directive a fragment came from, for the debug info. None for an
//  instruction and for a directive that has no data type in ca65.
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
    int                       listingLine   = -1;
    Ca65DataKind              dataKind      = Ca65DataKind::None;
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
//  The five standard segments always exist. A source that is assembled to an
//  object file can add others.
//
////////////////////////////////////////////////////////////////////////////////

class Ca65Segments
{
public:
    static constexpr int  kCode          = 0;
    static constexpr int  kRoData        = 1;
    static constexpr int  kData          = 2;
    static constexpr int  kBss           = 3;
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

    //  Where a source line starts: the program counter, and whether it is an
    //  offset in a segment or an address set with .org.
    struct LineStart
    {
        uint32_t  address       = 0;
        bool      isRelocatable = true;
    };

    const std::map<int, LineStart>  & GetLineStarts() const { return m_lineStarts; }
    LineStart                         GetLineStart () const { return { GetProgramCounter(), IsRelocatable() }; }

    //  The size of each segment, by index.
    std::vector<uint32_t>  GetSizes() const;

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
    void              SetDataKind     (Ca65DataKind kind) { m_dataKind = kind; }

    void              EmitBytes       (std::span<const Byte> bytes);
    void              EmitByte        (Byte value) { EmitBytes ({ &value, 1 }); }
    //  Without a value, the linker's configuration selects the fill byte.
    void              EmitFill        (uint32_t count, std::optional<Byte> value);
    void              EmitExpr        (const Ca65Expr::Ptr & expr, uint32_t size, bool isSigned);
    void              Align           (uint32_t alignment, std::optional<Byte> fill);

private:
    const std::optional<uint32_t>  & GetOrigin    () const;
    Ca65Fragment                     MakeFragment (uint32_t size) const;
    void                             Append       (Ca65Fragment fragment);

    std::vector<Segment>     m_segments;
    std::vector<int>         m_stack;
    int                      m_active      = kCode;
    std::optional<uint32_t>  m_origin;
    Ca65Position             m_position;
    int                      m_listingLine = -1;
    Ca65DataKind             m_dataKind    = Ca65DataKind::None;
    std::map<int, LineStart> m_lineStarts;      // by listing line
};
