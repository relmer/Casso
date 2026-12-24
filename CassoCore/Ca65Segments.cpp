#include "Pch.h"

#include "Ca65Segments.h"
#include "Ca65LineInfos.h"
#include "Ca65Listing.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::Ca65Segments
//
////////////////////////////////////////////////////////////////////////////////

Ca65Segments::Ca65Segments() :
    m_segments (kStandardCount)
{
    m_segments[kCode].name            = "CODE";
    m_segments[kRoData].name          = "RODATA";
    m_segments[kBss].name             = "BSS";
    m_segments[kData].name            = "DATA";
    m_segments[kZeroPage].name        = "ZEROPAGE";
    m_segments[kZeroPage].addressSize = Ca65AddressSize::ZeroPage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::Find
//
////////////////////////////////////////////////////////////////////////////////

int Ca65Segments::Find (const std::string & name) const
{
    std::vector<Segment>::const_iterator  found = std::ranges::find (m_segments, name, &Segment::name);



    return found != m_segments.end() ? (int) (found - m_segments.begin()) : -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::GetOrAdd
//
//  The address size applies only to a new segment.
//
////////////////////////////////////////////////////////////////////////////////

int Ca65Segments::GetOrAdd (const std::string & name, Ca65AddressSize addressSize)
{
    int  index = Find (name);



    if (index < 0)
    {
        index = (int) m_segments.size();

        m_segments.emplace_back();
        m_segments.back().name        = name;
        m_segments.back().addressSize = addressSize;
    }

    return index;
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
//  Ca65Segments::SetRecorders
//
////////////////////////////////////////////////////////////////////////////////

void Ca65Segments::SetRecorders (Ca65LineInfos * lineInfos, Ca65Listing * listing)
{
    m_lineInfos = lineInfos;
    m_listing   = listing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Ca65Segments::GetSizes
//
////////////////////////////////////////////////////////////////////////////////

std::vector<uint32_t> Ca65Segments::GetSizes() const
{
    std::vector<uint32_t>  sizes;



    for (const Segment & segment : m_segments)
    {
        sizes.push_back (segment.size);
    }

    return sizes;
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



    fragment.lineSet    = m_lineInfos != nullptr ? m_lineInfos->GetActiveSet() : fragment.lineSet;
    fragment.listingRow = m_listing   != nullptr ? m_listing->AddFragment()    : fragment.listingRow;
    fragment.order      = m_fragmentCount++;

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

void Ca65Segments::EmitFill (uint32_t count, std::optional<Byte> value)
{
    std::vector<Byte>  bytes (count, value.value_or (0));
    Ca65Fragment       fragment = MakeFragment (count);



    if (value.has_value())
    {
        EmitBytes (bytes);
    }
    else if (count != 0)
    {
        fragment.bytes  = std::move (bytes);
        fragment.isFill = true;

        Append (std::move (fragment));
    }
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
//  alignment is saved in the segment, for the linker and so the layout can
//  check where the segment starts.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Ca65Segments::Align (uint32_t alignment, std::optional<Byte> fill)
{
    Segment   & segment   = m_segments[(size_t) m_active];
    uint32_t    remainder = segment.size % alignment;
    uint32_t    count     = remainder != 0 ? alignment - remainder : 0;



    segment.alignment = std::lcm (segment.alignment, alignment);

    if (IsRelocatable())
    {
        segment.relocatableAlignment = std::lcm (segment.relocatableAlignment, alignment);
    }

    if (count != 0)
    {
        EmitFill (count, fill);
    }

    return count;
}
