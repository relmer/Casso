#include "Pch.h"

#include "Shell/Layout/DriveBarFan.h"





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::Group
//
//  With only floppies on the bar, drive 1 is alone on the left and the
//  other floppies are one stack to its right, so two floppies sit side by
//  side. With hard disks or a docked recorder on the bar too, the floppies
//  are one stack, so the row is narrower.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::vector<DeskDrive>> DriveBarFan::Group (const std::vector<DeskDrivePlacement> & plan, bool recorderDocked)
{
    std::vector<std::vector<DeskDrive>>  out;
    std::vector<DeskDrive>               hardDisks = GetClassOnBar (plan, DeskDriveClass::HardDisk);
    std::vector<DeskDrive>               floppies  = GetClassOnBar (plan, DeskDriveClass::Floppy);
    bool                                 splitD1   = hardDisks.empty() && !recorderDocked && floppies.size() > 1;



    if (!hardDisks.empty())
    {
        out.push_back (std::move (hardDisks));
    }

    if (splitD1)
    {
        out.push_back ({ floppies.front() });
        out.push_back (std::vector<DeskDrive> (floppies.begin() + 1, floppies.end()));
    }
    else if (!floppies.empty())
    {
        out.push_back (std::move (floppies));
    }

    return out;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetClassOnBar
//
//  The class's drives on the drive bar, from the bottom of its stack up.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DeskDrive> DriveBarFan::GetClassOnBar (const std::vector<DeskDrivePlacement> & plan, DeskDriveClass driveClass)
{
    std::vector<DeskDrivePlacement>  members;
    std::vector<DeskDrive>           drives;



    for (const DeskDrivePlacement & placement : plan)
    {
        if (placement.spot == DeskDriveSpot::DriveBar && DeskDrivePlan::GetClass (placement.drive.model) == driveClass)
        {
            members.push_back (placement);
        }
    }

    std::stable_sort (members.begin(), members.end(),
                      [] (const DeskDrivePlacement & a, const DeskDrivePlacement & b) { return a.level < b.level; });

    for (const DeskDrivePlacement & placement : members)
    {
        drives.push_back (placement.drive);
    }

    return drives;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::PutFirst
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFan::PutFirst (std::vector<std::vector<DeskDrive>> & classes, const std::vector<DeskDrive> & recent)
{
    for (std::vector<DeskDrive> & drives : classes)
    {
        for (const DeskDrive & drive : recent)
        {
            auto  found = std::find (drives.begin(), drives.end(), drive);

            if (found != drives.end())
            {
                std::rotate (drives.begin(), found, found + 1);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetZoomAfterWheel
//
//  The zoom is rounded to a whole step, so a zoom saved off the steps lands
//  back on them and 100% is always one of the stops.
//
////////////////////////////////////////////////////////////////////////////////

float DriveBarFan::GetZoomAfterWheel (float zoom, float notches)
{
    float  steps = (float) lroundf ((zoom + notches * kZoomStep) / kZoomStep);



    return std::clamp (steps * kZoomStep, kMinZoom, kMaxZoom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::SetClasses
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFan::SetClasses (std::vector<std::vector<DeskDrive>> classes)
{
    m_classes = std::move (classes);

    if (m_openClass >= (int) m_classes.size())
    {
        m_openClass = -1;
    }

    if (m_keyboardClass >= (int) m_classes.size())
    {
        m_keyboardClass = -1;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetFittingZoom
//
//  The boxes and their margins grow with the zoom; the edges and the gaps
//  between the boxes do not.
//
////////////////////////////////////////////////////////////////////////////////

float DriveBarFan::GetFittingZoom (int classCount, int boxWidthPx, int recorderBoxPx, int clientWidthPx, int edgePx, int minBoxGapPx)
{
    float  zoom      = kMaxZoom;
    int    boxCount  = classCount + ((recorderBoxPx > 0) ? 1 : 0);
    int    boxesPx   = classCount * boxWidthPx + recorderBoxPx;
    int    room      = clientWidthPx - 2 * edgePx - (boxCount - 1) * minBoxGapPx;



    if (boxCount > 0 && boxesPx > 0)
    {
        zoom = std::max (0.0f, (float) room / (float) boxesPx);
    }

    return zoom;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetEvenGap
//
//  `boxCount` boxes have `boxCount` + 1 gaps: one before each box and one
//  after the last.
//
////////////////////////////////////////////////////////////////////////////////

int DriveBarFan::GetEvenGap (int boxCount, int boxesPx, int clientWidthPx, int minGapPx, int maxGapPx)
{
    return std::clamp ((clientWidthPx - boxesPx) / (std::max (0, boxCount) + 1), minGapPx, std::max (minGapPx, maxGapPx));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::Layout
//
//  Only the inputs are stored: the slots and boxes follow the open fan and
//  its progress, which change between layouts.
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFan::Layout (int originX, int rowTop, SIZE slotPx, int gapXPx, int gapYPx, int panelPadPx, int arrowPx)
{
    m_originX = originX;
    m_rowTop  = rowTop;
    m_slot    = slotPx;
    m_gapX    = gapXPx;
    m_gapY    = gapYPx;
    m_pad     = panelPadPx;
    m_arrow   = arrowPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetBoxWidth
//
//  A stack's box has room for its arrow while the fans can close.
//
////////////////////////////////////////////////////////////////////////////////

int DriveBarFan::GetBoxWidth (int classIndex) const
{
    int  extra = (GetEntryCount (classIndex) > 1 && !m_expandAll) ? m_arrow : 0;



    return (GetEntryCount (classIndex) > 0) ? (int) m_slot.cx + 2 * m_pad + extra : 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetBoxesWidth
//
////////////////////////////////////////////////////////////////////////////////

int DriveBarFan::GetBoxesWidth() const
{
    int  width = 0;



    for (int c = 0; c < GetClassCount(); c++)
    {
        width += GetBoxWidth (c);
    }

    return width;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetExpandedHeight
//
////////////////////////////////////////////////////////////////////////////////

int DriveBarFan::GetExpandedHeight() const
{
    int  tallest = 0;



    for (const std::vector<DeskDrive> & drives : m_classes)
    {
        tallest = std::max (tallest, (int) drives.size());
    }

    return (tallest == 0) ? 0 : tallest * (int) m_slot.cy + (tallest - 1) * m_gapY + m_pad;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetEntryCount
//
////////////////////////////////////////////////////////////////////////////////

int DriveBarFan::GetEntryCount (int classIndex) const
{
    return (classIndex < 0 || classIndex >= (int) m_classes.size()) ? 0 : (int) m_classes[(size_t) classIndex].size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetDrive
//
////////////////////////////////////////////////////////////////////////////////

const DeskDrive & DriveBarFan::GetDrive (int classIndex, int entry) const
{
    _ASSERTE (entry >= 0 && entry < GetEntryCount (classIndex));

    return m_classes[(size_t) classIndex][(size_t) entry];
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::HasDrive
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::HasDrive (int classIndex, const DeskDrive & drive) const
{
    bool  found = false;



    for (int i = 0; i < GetEntryCount (classIndex) && !found; i++)
    {
        found = m_classes[(size_t) classIndex][(size_t) i] == drive;
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::IsClassOpen
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::IsClassOpen (int classIndex) const
{
    return GetEntryCount (classIndex) > 1 && (m_expandAll || classIndex == m_openClass);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetSlotRect
//
//  The fan rises from behind the widget as one stack, keeping its spacing:
//  at progress 0 its top drive is level with the widget, and at 1 the stack
//  is in place. A fan drive below the widget's top is behind the widget.
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveBarFan::GetSlotRect (int classIndex, int entry) const
{
    RECT   rc       = {};
    int    x        = m_originX;
    int    step     = (int) m_slot.cy + m_gapY;
    float  progress = IsClassOpen (classIndex) ? m_fanProgress : 0.0f;
    int    rise     = 0;
    int    y        = 0;



    for (int c = 0; c < classIndex; c++)
    {
        x += GetBoxWidth (c) + m_gapX;
    }

    if (entry >= 0 && entry < GetEntryCount (classIndex))
    {
        rise = (entry == 0) ? 0 : (int) lroundf ((float) ((GetEntryCount (classIndex) - 1) * step) * (1.0f - progress));
        y    = std::min (m_rowTop, m_rowTop - entry * step + rise);
        rc   = { x, y, x + (int) m_slot.cx, y + (int) m_slot.cy };
    }

    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::IsSlotShown
//
//  A class's widget is always visible; the rest only while its fan is open.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::IsSlotShown (int classIndex, int entry) const
{
    return entry >= 0 && entry < GetEntryCount (classIndex) && (entry == 0 || IsClassOpen (classIndex));
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetPanelRect
//
////////////////////////////////////////////////////////////////////////////////

RECT DriveBarFan::GetPanelRect (int classIndex) const
{
    RECT  rc    = {};
    RECT  head  = GetSlotRect (classIndex, 0);
    RECT  top   = head;
    int   count = GetEntryCount (classIndex);
    int   extra = (count > 1 && !m_expandAll) ? m_arrow : 0;



    if (count > 0)
    {
        if (IsClassOpen (classIndex))
        {
            top = GetSlotRect (classIndex, count - 1);
        }

        rc = { head.left - m_pad, top.top - m_pad, head.right + m_pad + extra, head.bottom + m_pad };
    }

    return rc;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::UpdateHover
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::UpdateHover (POINT pt)
{
    int  was  = m_openClass;
    int  open = -1;



    if (m_expandAll)
    {
        return false;
    }

    if (m_openClass >= 0 && m_openClass < (int) m_classes.size())
    {
        RECT  panel = GetPanelRect (m_openClass);

        if (PtInRect (&panel, pt))
        {
            open = m_openClass;
        }
    }

    // The closed box, not only the widget, so the arrow at its right opens
    // the fan too.
    for (int c = 0; c < (int) m_classes.size() && open < 0; c++)
    {
        RECT  box = GetPanelRect (c);

        if (m_classes[(size_t) c].size() > 1 && PtInRect (&box, pt))
        {
            open = c;
        }
    }

    // Off every box, the fan the keyboard opened remains open.
    if (open < 0)
    {
        open = m_keyboardClass;
    }

    m_openClass = open;

    return m_openClass != was;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::Close
//
////////////////////////////////////////////////////////////////////////////////

void DriveBarFan::Close()
{
    m_openClass     = -1;
    m_keyboardClass = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::SetKeyboardClass
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::SetKeyboardClass (int classIndex)
{
    int  was      = m_openClass;
    int  previous = m_keyboardClass;



    m_keyboardClass = (!m_expandAll && GetEntryCount (classIndex) > 1) ? classIndex : -1;

    // Closing the keyboard's fan does not close one the pointer opened.
    if (m_keyboardClass >= 0 || (previous >= 0 && m_openClass == previous))
    {
        m_openClass = m_keyboardClass;
    }

    return m_openClass != was;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::IsStopShown
//
//  The arrow is drawn only while its class is closed.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::IsStopShown (const Stop & stop) const
{
    if (stop.isArrow)
    {
        return GetEntryCount (stop.driveClass) > 1 && !IsClassOpen (stop.driveClass);
    }

    return IsSlotShown (stop.driveClass, stop.entry);
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::GetEntryCounts
//
////////////////////////////////////////////////////////////////////////////////

std::vector<int> DriveBarFan::GetEntryCounts() const
{
    std::vector<int>  counts;



    for (const std::vector<DeskDrive> & drives : m_classes)
    {
        counts.push_back ((int) drives.size());
    }

    return counts;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DriveBarFan::HitTest
//
//  The widget first: the fan drives slide out from behind it, so while they
//  overlap, the widget is the one in front.
//
////////////////////////////////////////////////////////////////////////////////

bool DriveBarFan::HitTest (POINT pt, int & outClass, int & outEntry) const
{
    bool  hit = false;



    for (int c = 0; c < (int) m_classes.size() && !hit; c++)
    {
        for (int i = 0; i < GetEntryCount (c) && !hit; i++)
        {
            RECT  rc = GetSlotRect (c, i);

            if (IsSlotShown (c, i) && PtInRect (&rc, pt))
            {
                outClass = c;
                outEntry = i;
                hit      = true;
            }
        }
    }

    return hit;
}
