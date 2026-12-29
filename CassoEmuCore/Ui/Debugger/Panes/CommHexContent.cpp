#include "Pch.h"

#include "Ui/Debugger/Panes/CommHexContent.h"
#include "Ui/Debugger/DebuggerPaneLook.h"
#include "Ui/Debugger/Panes/CommGraph.h"
#include "Ui/Debugger/Panes/CommLogPane.h"
#include "Ui/Debugger/Panes/CommSignalGraph.h"
#include "Ui/Debugger/Panes/FlameGraphView.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::CommHexContent
//
////////////////////////////////////////////////////////////////////////////////

CommHexContent::CommHexContent (
    DxuiHexView             & view,
    CommLogPane             & model,
    const DebuggerPaneLook  & look) :
    m_view  (view),
    m_model (model),
    m_look  (look)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::Configure
//
//  A serial port's text can have the high bit set, as Apple firmware sends
//  it, so its characters are read without that bit.
//
////////////////////////////////////////////////////////////////////////////////

void CommHexContent::Configure (HWND owner)
{
    m_view.SetOwnerWindow         (owner);
    m_view.SetPaneTextInset       (true);
    m_view.SetProportionalOffsets (true);
    m_view.SetTextEncoding        (m_model.IsNetwork() ? DxuiHexViewTypes::TextEncoding::Ascii : DxuiHexViewTypes::TextEncoding::AppleHighBit);

    m_view.SetMarkColor ([this] (uint8_t mark, uint32_t & outArgb)
    {
        outArgb = GetMarkColor (mark);
        return outArgb != 0;
    });

    m_view.SetByteFill ([this] (uint64_t offset) { return GetByteFill (offset); });

    m_view.SetOnSelectionChanged ([this]
    {
        std::optional<size_t>  row = m_view.HasSelection() ? m_source.GetRowAt (m_view.GetCaret()) : std::nullopt;

        if (!m_isMoving && row.has_value() && m_onByte)
        {
            m_onByte (*row);
        }
    });

    m_source.SetNoteFn ([this] (size_t row) { return std::wstring (GetPartName (GetPartOfRow (row))); });
    m_view.SetSource   (&m_source);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetPartOfRow
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Part CommHexContent::GetPartOfRow (size_t row) const
{
    size_t  listed = m_model.GetListedRow (row);
    auto    found  = m_parts.find (listed);



    if (m_model.IsNetwork())
    {
        return ITransferFrame::Part::None;
    }

    if (found == m_parts.end())
    {
        found = m_parts.emplace (listed, FrameParts()).first;
        m_model.GetFrameParts (listed, found->second.rows, found->second.parts);
    }

    auto  at = std::ranges::lower_bound (found->second.rows, row);

    return (at == found->second.rows.end() || *at != row) ? ITransferFrame::Part::None : found->second.parts[(size_t) std::distance (found->second.rows.begin(), at)];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetPart
//
////////////////////////////////////////////////////////////////////////////////

ITransferFrame::Part CommHexContent::GetPart (uint64_t offset) const
{
    std::optional<size_t>  row = m_source.GetRowAt (offset);



    return row.has_value() ? GetPartOfRow (*row) : ITransferFrame::Part::None;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetPartName
//
////////////////////////////////////////////////////////////////////////////////

const wchar_t * CommHexContent::GetPartName (ITransferFrame::Part part)
{
    switch (part)
    {
    case ITransferFrame::Part::Header: return L"Header";
    case ITransferFrame::Part::Data:   return L"Data";
    case ITransferFrame::Part::Check:  return L"Checksum or CRC";
    default:                           return L"";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetPartColor
//
//  Colors of the graph's lanes that aren't those of sent and received bytes.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommHexContent::GetPartColor (ITransferFrame::Part part)
{
    constexpr size_t  kGreen  = 2;
    constexpr size_t  kYellow = 4;
    constexpr size_t  kPink   = 7;



    switch (part)
    {
    case ITransferFrame::Part::Header: return FlameGraphView::GetRoutineColor (kYellow);
    case ITransferFrame::Part::Data:   return FlameGraphView::GetRoutineColor (kGreen);
    case ITransferFrame::Part::Check:  return FlameGraphView::GetRoutineColor (kPink);
    default:                           return 0;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetModemColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommHexContent::GetModemColor() const
{
    static constexpr float   kMinTextContrast = 4.5f;
    static constexpr size_t  kPurple          = 3;
    const DxuiTheme        * theme            = m_look.GetTheme();



    return (theme == nullptr) ? 0 : DxuiColor::ComputeFillForContrast (FlameGraphView::GetRoutineColor (kPurple), theme->ContentBackground(), kMinTextContrast);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetMarkColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommHexContent::GetMarkColor (uint8_t mark) const
{
    static constexpr float   kMinTextContrast = 4.5f;
    const DxuiTheme        * theme            = m_look.GetTheme();



    if (theme == nullptr || mark == CommHexSource::kNoMark)
    {
        return 0;
    }

    if (mark == CommHexSource::kLost)
    {
        return theme->ForegroundMuted();
    }

    return DxuiColor::ComputeFillForContrast (mark == CommHexSource::kSent ? CommSignalGraph::GetSentColor() : CommSignalGraph::GetReceivedColor(),
                                              theme->ContentBackground(), kMinTextContrast);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::GetByteFill
//
////////////////////////////////////////////////////////////////////////////////

uint32_t CommHexContent::GetByteFill (uint64_t offset) const
{
    static constexpr float   kFillMix = 0.35f;
    static constexpr float   kPartMix = 0.25f;
    const DxuiTheme        * theme    = m_look.GetTheme();
    std::optional<size_t>    row      = m_source.GetRowAt (offset);
    ITransferFrame::Part     part     = ITransferFrame::Part::None;
    uint32_t                 fill     = 0;



    if (theme == nullptr || !row.has_value())
    {
        return 0;
    }

    part = GetPartOfRow (*row);
    fill = theme->ContentBackground();

    if (part != ITransferFrame::Part::None)
    {
        fill = DxuiColor::Mix (fill, GetPartColor (part), kPartMix);
    }

    if (m_isWhole && std::ranges::binary_search (m_lit, m_model.GetListedRow (*row)))
    {
        return DxuiColor::Mix (fill, DxuiHexView::GetSelectionFill (*theme), kFillMix);
    }

    return (part == ITransferFrame::Part::None) ? 0 : fill;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::SetWhole
//
////////////////////////////////////////////////////////////////////////////////

void CommHexContent::SetWhole (bool isWhole)
{
    m_isWhole = isWhole;
    m_isDue   = true;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::Update
//
//  The rows are built again only when the ones displayed changed, or when the
//  model's rows were replaced. Newer rows extend what is displayed, and the
//  view follows them while it is scrolled to the end.
//
////////////////////////////////////////////////////////////////////////////////

void CommHexContent::Update (const std::vector<size_t> & chosen, bool isSelection, bool isByteChoice)
{
    const CommHexSource::Rows  & rows       = m_model.GetRows().GetRows();
    bool                         isReplaced = m_isDue || m_buildCount != m_model.GetBuildCount() || rows.size() < m_rowCount;
    bool                         isNewRows  = chosen != m_chosen;
    bool                         isAtEnd    = m_view.GetTopRow() >= m_view.GetMaxTopRow();
    Byte                         channel    = (!chosen.empty() && chosen.front() < rows.size()) ? rows[chosen.front()].event.chip : m_channel;
    bool                         isOpen     = !chosen.empty() && std::ranges::max (chosen) >= m_settled;
    std::vector<size_t>          first;
    std::optional<uint64_t>      offset;



    if (!isReplaced && !isNewRows && isSelection == !m_lit.empty() && rows.size() == m_rowCount)
    {
        return;
    }

    m_isMoving = true;
    m_parts.clear();
    m_source.SetRows (&rows);

    if (m_isWhole)
    {
        BuildWhole (channel, isReplaced || channel != m_channel);
    }
    else if (isReplaced || isNewRows || isOpen)
    {
        BuildChosen (chosen, isReplaced || isNewRows);
    }

    m_chosen     = chosen;
    m_lit        = isSelection ? chosen : std::vector<size_t>();
    m_channel    = channel;
    m_buildCount = m_model.GetBuildCount();
    m_rowCount   = rows.size();
    m_settled    = m_model.GetSettledRowCount();
    m_isDue      = false;

    std::ranges::sort (m_lit);

    if (m_isWhole && isSelection && isNewRows && !isByteChoice)
    {
        m_model.GetDataRows (chosen.front(), first);
        offset = first.empty() ? std::nullopt : m_source.GetOffsetOf (first.front());

        if (offset.has_value())
        {
            m_view.EnsureByteVisible (*offset);
        }
    }
    else if (m_isWhole && !isSelection && (isAtEnd || isReplaced))
    {
        m_view.SetTopRow (m_view.GetMaxTopRow());
    }

    m_isMoving = false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::BuildChosen
//
////////////////////////////////////////////////////////////////////////////////

void CommHexContent::BuildChosen (const std::vector<size_t> & chosen, bool isNew)
{
    std::vector<size_t>  data;



    m_source.Clear();

    for (size_t row : chosen)
    {
        m_model.GetDataRows (row, data);

        for (size_t each : data)
        {
            m_source.AddRow (each);
        }
    }

    if (isNew)
    {
        m_view.SetSource (&m_source);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CommHexContent::BuildWhole
//
//  Every byte the port or socket sent and received up to the machine's
//  position, and those a serial port lost.
//
////////////////////////////////////////////////////////////////////////////////

void CommHexContent::BuildWhole (Byte channel, bool isNew)
{
    const CommHexSource::Rows  & rows = m_model.GetRows().GetRows();
    size_t                       i    = isNew ? 0 : m_rowCount;



    if (isNew)
    {
        m_source.Clear();
    }

    for (; i < rows.size() && rows[i].position < m_model.GetShownBefore(); i++)
    {
        if (rows[i].event.chip == channel)
        {
            m_source.AddRow (i);
        }
    }

    if (isNew)
    {
        m_view.SetSource (&m_source);
    }
}
