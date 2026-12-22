#include "Pch.h"

#include "Ca65Segments.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::Ca65Segments
//
////////////////////////////////////////////////////////////////////////////////

Ca65Segments::Ca65Segments()
{
    m_segments[kCode].name            = "CODE";
    m_segments[kRoData].name          = "RODATA";
    m_segments[kData].name            = "DATA";
    m_segments[kBss].name             = "BSS";
    m_segments[kZeroPage].name        = "ZEROPAGE";
    m_segments[kZeroPage].addressSize = Ca65AddressSize::ZeroPage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::Find
//
////////////////////////////////////////////////////////////////////////////////

int Ca65Segments::Find (const std::string & name)
{
    static const std::map<std::string, int>  s_kNames =
    {
        { "CODE",     kCode     },
        { "RODATA",   kRoData   },
        { "DATA",     kData     },
        { "BSS",      kBss      },
        { "ZEROPAGE", kZeroPage },
    };
    std::map<std::string, int>::const_iterator  found = s_kNames.find (name);



    return found != s_kNames.end() ? found->second : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::TryPop
//
////////////////////////////////////////////////////////////////////////////////

bool Ca65Segments::TryPop()
{
    bool  hasSaved = !m_stack.empty();



    if (hasSaved)
    {
        m_active = m_stack.back();
        m_stack.pop_back();
    }

    return hasSaved;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::GetOrigin
//
////////////////////////////////////////////////////////////////////////////////

const std::optional<uint32_t> & Ca65Segments::GetOrigin() const
{
    const std::optional<uint32_t>  & perSegment = GetActive().origin;



    return perSegment.has_value() ? perSegment : m_origin;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::SetOrigin
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::SetOrigin (uint32_t address, bool isPerSegment)
{
    if (isPerSegment)
    {
        m_segments[(size_t) m_active].origin = address;
    }
    else
    {
        m_origin = address;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::ClearOrigin
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::ClearOrigin()
{
    m_segments[(size_t) m_active].origin.reset();
    m_origin.reset();
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::GetProgramCounter
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ca65Segments::GetProgramCounter() const
{
    return GetOrigin().value_or (GetActive().size);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::MakeProgramCounter
//
//  Under .org an address is a plain number. Otherwise it is an offset from a
//  segment whose address is not known yet.
//
////////////////////////////////////////////////////////////////////////////////

Ca65Expr::Ptr Ca65Segments::MakeProgramCounter() const
{
    return IsRelocatable() ? Ca65Expr::MakeSegment (m_active, (int32_t) GetActive().size)
                           : Ca65Expr::MakeLiteral ((int32_t) GetProgramCounter());
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::SetSource
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::SetSource (const Ca65Position & position, int listingLine)
{
    m_position    = position;
    m_listingLine = listingLine;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::MakeFragment
//
////////////////////////////////////////////////////////////////////////////////

Ca65Fragment Ca65Segments::MakeFragment (uint32_t size) const
{
    Ca65Fragment  fragment;



    fragment.size          = size;
    fragment.offset        = GetActive().size;
    fragment.originAddress = GetOrigin();
    fragment.position      = m_position;
    fragment.listingLine   = m_listingLine;

    return fragment;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::Append
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::Append (Ca65Fragment fragment)
{
    Segment                  & segment = m_segments[(size_t) m_active];
    std::optional<uint32_t>  & origin  = segment.origin.has_value() ? segment.origin : m_origin;



    segment.size += fragment.size;

    if (origin.has_value())
    {
        *origin += fragment.size;
    }

    segment.fragments.push_back (std::move (fragment));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::EmitBytes
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::EmitBytes (std::span<const Byte> bytes)
{
    Ca65Fragment  fragment = MakeFragment ((uint32_t) bytes.size());



    if (!bytes.empty())
    {
        fragment.bytes.assign (bytes.begin(), bytes.end());
        Append (std::move (fragment));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::EmitFill
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::EmitFill (uint32_t count, Byte value)
{
    std::vector<Byte>  bytes (count, value);



    EmitBytes (bytes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::EmitExpr
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::EmitExpr (const Ca65Expr::Ptr & expr, uint32_t size, bool isSigned)
{
    Ca65Fragment  fragment = MakeFragment (size);



    fragment.expr     = expr;
    fragment.isSigned = isSigned;

    Append (std::move (fragment));
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::Align
//
//  Counts from the start of the segment, whatever .org has set. The
//  largest alignment is saved in the segment so the layout can check where it
//  starts.
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::Align (uint32_t alignment, Byte fill)
{
    Segment   & segment   = m_segments[(size_t) m_active];
    uint32_t    remainder = segment.size % alignment;



    if (IsRelocatable())
    {
        segment.alignment = std::lcm (segment.alignment, alignment);
    }

    if (remainder != 0)
    {
        EmitFill (alignment - remainder, fill);
    }
}
