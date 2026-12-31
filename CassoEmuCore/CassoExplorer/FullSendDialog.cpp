#include "Pch.h"

#include "CassoExplorer/FullSendDialog.h"
#include "CassoLink/FullSend/FullSendManifest.h"
#include "CassoLink/Session/CassoLinkCapture.h"
#include "Core/TextEncoding.h"
#include "Core/UnicodeSymbols.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::GetColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t FullSendPanel::GetColor (FullSendTrackMark mark, const IDxuiTheme & theme)
{
    switch (mark)
    {
        case FullSendTrackMark::Read:       return 0xFF3E7EBF;
        case FullSendTrackMark::Verified:   return 0xFF2EA043;
        case FullSendTrackMark::Unreliable: return 0xFFD29922;
        case FullSendTrackMark::Unreadable: return 0xFFDA3633;
        default:                            return theme.BackgroundElevated();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::GetColor
//
////////////////////////////////////////////////////////////////////////////////

uint32_t FullSendPanel::GetColor (FullSendPositionMark mark, const IDxuiTheme & theme)
{
    switch (mark)
    {
        case FullSendPositionMark::Read:     return 0xFF3E7EBF;
        case FullSendPositionMark::Skipped:  return 0xFF6E6E6E;
        case FullSendPositionMark::Weak:     return 0xFFD29922;
        case FullSendPositionMark::Unstable: return 0xFFE07B39;
        default:                             return theme.BackgroundElevated();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::TryGetQuarterColor
//
//  A quarter track's stripe in its track's cell, by its quarter, 1 to 3: a
//  quarter track read is a lighter blue toward the next track, and a weak or
//  unstable one has its mark's color. One that wasn't read has no stripe.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::TryGetQuarterColor (FullSendPositionMark mark, int quarter, uint32_t & outColor)
{
    constexpr std::array<uint32_t, 3>  kShades = { 0xFF5B95D1, 0xFF7FAEE0, 0xFFA6C8EE };



    switch (mark)
    {
        case FullSendPositionMark::Read:     outColor = kShades[(size_t) std::clamp (quarter, 1, 3) - 1]; return true;
        case FullSendPositionMark::Weak:     outColor = 0xFFD29922;                                  return true;
        case FullSendPositionMark::Unstable: outColor = 0xFFE07B39;                                  return true;
        default:                                                                                     return false;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::GetCellColor
//
//  In a raw capture a track's cell has its whole-track read's color, as the
//  sector read before it found the tracks unreadable; otherwise the track's.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t FullSendPanel::GetCellColor (const FullSendDriveStatus & drive, int track, const IDxuiTheme & theme)
{
    return drive.positions.empty() ? GetColor (drive.tracks[(size_t) track], theme) : GetColor (drive.positions[(size_t) track * 4], theme);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::GetTrackSwatches
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiTooltipSwatch> FullSendPanel::GetTrackSwatches (const FullSendDriveStatus & drive, int track, const IDxuiTheme & theme)
{
    std::vector<DxuiTooltipSwatch>  swatches = { { 0, GetCellColor (drive, track, theme) } };
    int                             last     = drive.positions.empty() ? track * 4 : std::min (track * 4 + 3, (int) drive.positions.size() - 1);
    uint32_t                        color    = 0;



    for (int position = track * 4 + 1; position <= last; position++)
    {
        if (TryGetQuarterColor (drive.positions[(size_t) position], position - track * 4, color))
        {
            swatches.push_back ({ (int) swatches.size(), color });
        }
    }

    return swatches;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::FormatSeconds
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::FormatSeconds (double seconds)
{
    int  whole = (int) std::max (0.0, seconds + 0.5);



    if (whole >= 3600)
    {
        return std::format (L"{}:{:02}:{:02}", whole / 3600, whole / 60 % 60, whole % 60);
    }

    return std::format (L"{}:{:02}", whole / 60, whole % 60);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeSummary
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeSummary (const FullSendSnapshot & snapshot, const std::wstring & connection)
{
    int           done  = snapshot.totals.sent + snapshot.totals.duplicates;
    std::wstring  tally = std::format (L"{} {} done", done, done == 1 ? L"disk" : L"disks");
    std::wstring  prefix = connection.empty() ? std::wstring (L"Full Send: ") : std::format (L"Full Send on {}: ", connection);
    std::wstring  text;



    switch (snapshot.activity)
    {
        case FullSendActivity::Starting:        text = prefix + L"waiting for you to press Space on the computer";           break;
        case FullSendActivity::WaitingForDisk:  text = prefix + std::format (L"waiting for a disk, {}", tally);             break;
        case FullSendActivity::WaitingForApple: text = prefix + L"waiting for the computer";                                 break;
        case FullSendActivity::EditingPrefix:   text = prefix + L"a file name prefix is being typed on the computer";        break;
        case FullSendActivity::Checking:        text = prefix + std::format (L"checking drive {}, {}", snapshot.drive, tally); break;
        case FullSendActivity::Validating:      text = prefix + std::format (L"validating the image, {}", tally);             break;
        case FullSendActivity::Saving:          text = prefix + std::format (L"saving the image, {}", tally);                 break;
        default:                                                                                                                break;
    }

    if ((snapshot.activity == FullSendActivity::Sending || snapshot.activity == FullSendActivity::Capturing) && snapshot.drive >= 1 && snapshot.drive <= (int) snapshot.drives.size())
    {
        const FullSendDriveStatus  & drive = snapshot.drives[(size_t) snapshot.drive - 1];

        text = prefix + std::format (L"drive {}", snapshot.drive);
        text += drive.title.empty() ? std::wstring() : L", " + TextEncoding::NarrowToWide (drive.title);
        text += snapshot.activity == FullSendActivity::Capturing ? L", raw capture" : L"";
        text += std::format (L", {}%", std::clamp (drive.percent, 0, 100));
        text += drive.secondsLeft >= 0.0 ? std::format (L", about {} left", FormatSeconds (drive.secondsLeft)) : std::wstring();
        text += L", " + tally;
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeCell
//
//  In a raw capture every cell has its position's mark; otherwise a track's
//  cell has the track's.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeCell (const FullSendDriveStatus & drive, int position)
{
    std::wstring  track = (position % 4 == 0) ? std::format (L"Track {}", position / 4) : std::format (L"Track {:.2f}", position / 4.0);
    std::wstring  state = drive.writing ? L"not written yet" : L"not read yet";



    if (!drive.positions.empty())
    {
        switch (drive.positions[(size_t) position])
        {
            case FullSendPositionMark::Read:     state = L"read";                                        break;
            case FullSendPositionMark::Weak:     state = L"weak bits which read differently each time"; break;
            case FullSendPositionMark::Unstable: state = L"the reads differ in length";                 break;
            default:                                                                                     break;
        }
    }
    else
    {
        switch (drive.tracks[(size_t) position / 4])
        {
            case FullSendTrackMark::Read:       state = drive.writing ? L"written" : L"read";                           break;
            case FullSendTrackMark::Verified:   state = drive.writing ? L"written and verified" : L"read and verified"; break;
            case FullSendTrackMark::NotInImage: state = L"no data in the image";                                        break;
            case FullSendTrackMark::Unreliable: state = L"a sector's reads disagree";                                   break;
            case FullSendTrackMark::Unreadable: state = L"a sector could not be read";                                  break;
            default:                                                                                                    break;
        }
    }

    return track + L": " + state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeTrack
//
//  The track's cell, and in a raw capture each of its quarter tracks that
//  was read. Most disks have nothing between their tracks.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeTrack (const FullSendDriveStatus & drive, int track)
{
    int           last = drive.positions.empty() ? track * 4 : std::min (track * 4 + 3, (int) drive.positions.size() - 1);
    std::wstring  text = DescribeCell (drive, track * 4);



    for (int position = track * 4 + 1; position <= last; position++)
    {
        FullSendPositionMark  mark = drive.positions[(size_t) position];

        if (mark == FullSendPositionMark::Read || mark == FullSendPositionMark::Weak || mark == FullSendPositionMark::Unstable)
        {
            text += L"\n" + DescribeCell (drive, position);
        }
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::AddCell
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::AddCell (float left, float top, float width, float height, int number, int position) const
{
    Cell  cell;



    cell.bounds   = { (LONG) left, (LONG) top, (LONG) (left + width + 1.0f), (LONG) (top + height + 1.0f) };
    cell.drive    = number - 1;
    cell.position = position;

    m_cells.push_back (cell);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::TryGetTrackAt
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::TryGetTrackAt (POINT pointPx, int & outDrive, int & outTrack, RECT * outBounds) const
{
    auto  found = std::find_if (m_cells.begin(), m_cells.end(), [&] (const Cell & cell) { return PtInRect (&cell.bounds, pointPx) != FALSE; });



    outDrive = found == m_cells.end() ? 0 : found->drive + 1;
    outTrack = found == m_cells.end() ? 0 : found->position / 4;

    if (outBounds != nullptr && found != m_cells.end())
    {
        *outBounds = found->bounds;
    }

    return found != m_cells.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::OnMouse
//
//  A map is magnified while the pointer is over it, or over where its
//  magnified cells are, and the track under the pointer has a tip at once.
//  The track is found on the map at rest, so it is the same one while the
//  map grows under the pointer. A move that changes the magnification is
//  taken, so the window is drawn again.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::OnMouse (const DxuiMouseEvent & ev)
{
    int64_t   now       = (int64_t) GetTickCount64();
    POINT     pt        = { ev.positionDip.x, ev.positionDip.y };
    bool      isMove    = ev.kind == DxuiMouseEventKind::Move || ev.kind == DxuiMouseEventKind::Enter;
    bool      wasActive = m_magnifier.IsActive (now);
    int       drive     = isMove ? FindMapAt (pt) : -1;
    int       track     = -1;
    MapItems  items     = {};



    if (HandleClick (ev) || HandleWheel (ev))
    {
        return true;
    }

    if (ev.IsRightRelease())
    {
        return false;
    }

    if (drive >= 0)
    {
        MakeMapItems (m_maps[(size_t) drive], items);

        track      = DxuiMagnifiedRow::FindItemAt (items, (float) pt.x);
        m_hotDrive = drive;
        m_pointerX = (float) pt.x;
    }

    m_magnifier.SetNear (drive >= 0, now);
    UpdateTip (drive, track, pt, now);

    return wasActive || drive >= 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::UpdateTip
//
//  The track's tip is under the pointer, clear of the magnified cells above
//  it, and follows the pointer. Each line has its color mark.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::UpdateTip (int drive, int track, POINT pointPx, int64_t nowMs)
{
    if (m_tooltip != nullptr && drive >= 0 && track >= 0 && m_theme != nullptr)
    {
        const FullSendDriveStatus  & status = m_view.snapshot.drives[(size_t) drive];

        m_tooltip->SetSwatches (GetTrackSwatches (status, track, *m_theme));
        m_tooltip->RequestShowNowBelowPointer (pointPx, DescribeTrack (status, track), nowMs);
    }
    else if (m_tooltip != nullptr)
    {
        m_tooltip->RequestHide (nowMs);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::FindMapAt
//
//  The drive, from 0, whose map is under a point: over its cells at rest,
//  or, once it is magnified, above them where its magnified cells are, so
//  the line above a map can be pointed at without magnifying it. -1 for
//  none.
//
////////////////////////////////////////////////////////////////////////////////

int FullSendPanel::FindMapAt (POINT pointPx) const
{
    int  found = -1;



    for (size_t i = 0; i < m_maps.size(); i++)
    {
        const Map  & map   = m_maps[i];
        float        x     = (float) pointPx.x;
        float        y     = (float) pointPx.y;
        float        right = map.left + map.pitch * (FullSendDriveStatus::kTracks - 1) + map.cellW;
        float        top   = (m_magnifier.IsNear() && (int) i == m_hotDrive) ? map.top - (kMagnifyMax - 1.0f) * map.cellH : map.top;

        if (map.isPainted && x >= map.left && x < right && y >= top && y < map.top + map.cellH)
        {
            found = (int) i;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::MakeMapItems
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::MakeMapItems (const Map & map, MapItems & outItems)
{
    for (size_t track = 0; track < outItems.size(); track++)
    {
        outItems[track] = { map.left + (float) track * map.pitch, map.cellW, kMagnifyMax };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::LayMap
//
//  A drive's map magnified about a pointer at a strength. The cells near
//  the pointer grow taller and wider, and the row spreads around them.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::LayMap (int drive, float pointer, float strength, MapSpans & outSpans) const
{
    MapItems                   items = {};
    DxuiMagnifiedRow::Options  options;



    MakeMapItems (m_maps[(size_t) drive], items);

    options.reach  = m_maps[(size_t) drive].pitch * kMagnifyReachTracks;
    options.anchor = DxuiMagnifiedRow::Anchor::Pointer;

    DxuiMagnifiedRow::Lay (items, pointer, strength, options, outSpans);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::HandleClick
//
//  A second press on a disk's row within the double-click time opens it. The
//  window opens a row's or the activity list's menu on the release of a
//  right-click.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::HandleClick (const DxuiMouseEvent & ev)
{
    int64_t      now     = (int64_t) GetTickCount64();
    POINT        pt      = { ev.positionDip.x, ev.positionDip.y };
    std::string  file;
    bool         onRow   = TryGetDiskAt (pt, file);
    bool         handled = false;



    if (ev.kind != DxuiMouseEventKind::Down)
    {
        return false;
    }

    if (ev.button == DxuiMouseButton::Left && onRow)
    {
        handled = file == m_lastClicked && now - m_lastClickMs <= (int64_t) GetDoubleClickTime();

        m_lastClicked = handled ? std::string() : file;
        m_lastClickMs = now;

        if (handled && m_onOpen)
        {
            m_onOpen (file);
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::TryGetContextMenu
//
//  The menu of the disk's row or of the activity list under the pointer. For
//  the keyboard, the activity list's, at its top left.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::TryGetContextMenu (const DxuiContextMenuRequest & request, std::vector<DxuiPopupMenuItem> & outItems, POINT & outAt)
{
    std::string  file;
    bool         found = m_menu != nullptr;



    if (request.isKeyboard)
    {
        found = found && !IsRectEmpty (&m_activity);
        outAt = { m_activity.left, m_activity.top };
    }
    else
    {
        found = found && (TryGetDiskAt (request.pointPx, file) || IsOverActivity (request.pointPx));
        outAt = request.pointPx;
    }

    if (found)
    {
        outItems = m_menu (file);
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::TryGetDiskAt
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::TryGetDiskAt (POINT pointPx, std::string & outFile) const
{
    auto  found = std::find_if (m_rows.begin(), m_rows.end(), [pointPx] (const Row & row) { return PtInRect (&row.bounds, pointPx) != FALSE; });



    outFile = (found != m_rows.end()) ? found->file : std::string();

    return found != m_rows.end();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::IsOverActivity
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::IsOverActivity (POINT pointPx) const
{
    return PtInRect (&m_activity, pointPx) != FALSE;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::FormatActivity
//
//  Every line of the session, not only those the list has room for.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::FormatActivity (const FullSendSnapshot & snapshot)
{
    std::wstring  text;



    for (const auto & line : snapshot.lines)
    {
        text += TextEncoding::NarrowToWide (line.time) + L"  " + TextEncoding::NarrowToWide (line.text) + L"\r\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::MakeManifestView
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::MakeManifestView (std::span<const Byte> manifest, FullSendSnapshot & outSnapshot)
{
    HRESULT           hr     = S_OK;
    FullSendManifest  parsed;



    outSnapshot = FullSendSnapshot();

    hr = parsed.Parse (manifest);
    CHR (hr);

    for (auto row = parsed.GetRows().rbegin(); row != parsed.GetRows().rend(); row++)
    {
        FullSendDoneDisk  disk;

        disk.row = *row;
        outSnapshot.disks.push_back (std::move (disk));
    }

Error:
    return SUCCEEDED (hr);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeActivity
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeActivity (const FullSendSnapshot & snapshot, const std::wstring & machine)
{
    std::wstring  computer = machine.empty() ? std::wstring (L"computer") : machine.substr (0, machine.find (L" ("));



    switch (snapshot.activity)
    {
        case FullSendActivity::Starting:        return std::format (L"The {} is waiting for disks to send.", computer);
        case FullSendActivity::Checking:        return std::format (L"Checking the disk in drive {}.", snapshot.drive);
        case FullSendActivity::Sending:         return std::format (L"Sending the disk in drive {}.", snapshot.drive);
        case FullSendActivity::Capturing:       return std::format (L"The disk in drive {} is likely copy-protected; using raw capture mode.", snapshot.drive);
        case FullSendActivity::WaitingForDisk:  return std::format (L"The {} is waiting for more disks to send.", computer);
        case FullSendActivity::Validating:      return std::format (L"Validating the image of the disk in drive {}: booting it to check that it runs.", snapshot.drive);
        case FullSendActivity::Saving:          return std::format (L"Saving the image of the disk in drive {}.", snapshot.drive);
        case FullSendActivity::WaitingForApple: return std::format (L"Waiting for the {} to reply, {}.", computer, FormatSeconds (snapshot.waited));
        case FullSendActivity::EditingPrefix:   return std::format (L"A file name prefix is being typed on the {}.", computer);
        case FullSendActivity::Ended:           return L"The session ended. " + TextEncoding::NarrowToWide (snapshot.reason);
        default:                                return std::format (L"No Full Send is in progress. Press F on the {}'s CassoLink screen to start one.", computer);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeDrive
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeDrive (const FullSendDriveStatus & drive)
{
    std::wstring  state;



    switch (drive.state)
    {
        case FullSendDiskState::Checking:  state = L"Checking";                              break;
        case FullSendDiskState::Sending:   state = drive.writing ? (drive.verified ? L"Writing, with verification" : L"Writing")
                                                                 : (drive.verified ? L"Sending, with verification" : L"Sending"); break;
        case FullSendDiskState::Capturing: state = L"Capturing raw";                         break;
        case FullSendDiskState::Sent:      state = drive.writing ? L"Written" : L"Sent";     break;
        case FullSendDiskState::Duplicate: state = L"Duplicate";                             break;
        case FullSendDiskState::Empty:     state = L"Unformatted, or no disk";               break;
        case FullSendDiskState::Blank:     state = L"Blank";                                 break;
        case FullSendDiskState::Failed:    state = L"Failed";                                break;
        default:                           state = L"No disk read yet";                      break;
    }

    if (!drive.fileSystem.empty())
    {
        state += L", " + TextEncoding::NarrowToWide (drive.fileSystem);
    }

    return state;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeHeading
//
//  A drive's state around its disk's title, as Sending, the title, and with
//  verification. Before or after is empty where the state has no words
//  there, and the title is empty for a state that has none.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::DescribeHeading (const FullSendDriveStatus & drive, std::wstring & outBefore, std::wstring & outTitle, std::wstring & outAfter)
{
    outBefore.clear();
    outAfter.clear();
    outTitle = TextEncoding::NarrowToWide (drive.title);

    switch (drive.state)
    {
        case FullSendDiskState::Checking:
            outBefore = L"Checking";
            break;

        case FullSendDiskState::Sending:
            outBefore = drive.writing ? L"Writing" : L"Sending";
            outAfter  = drive.verified ? L"with verification" : L"";
            break;

        case FullSendDiskState::Capturing:
            outBefore = L"Capturing";
            outAfter  = L"raw";
            break;

        case FullSendDiskState::Sent:
            outBefore = drive.writing ? L"Wrote" : L"Sent";
            break;

        case FullSendDiskState::Duplicate:
            outAfter = L"is a duplicate";
            break;

        case FullSendDiskState::Failed:
            outBefore = L"Failed to read";
            break;

        case FullSendDiskState::Empty:
            outBefore = L"Unformatted, or no disk";
            outTitle.clear();
            break;

        case FullSendDiskState::Blank:
            outBefore = L"Blank disk";
            outTitle.clear();
            break;

        default:
            outBefore = L"No disk read yet";
            outTitle.clear();
            break;
    }

    if (outTitle.empty() && outBefore.empty())
    {
        outBefore = L"No disk";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeTimes
//
//  Empty for a drive with no disk begun. A raw capture's time on the disk and
//  on the line follows the time it took, once it is done.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeTimes (const FullSendDriveStatus & drive)
{
    bool  busy = drive.state == FullSendDiskState::Sending || drive.state == FullSendDiskState::Capturing;
    bool  done = drive.state == FullSendDiskState::Sent;



    if (done)
    {
        return std::format (L"Took {}", FormatSeconds (drive.elapsed)) + (drive.positions.empty() ? std::wstring() : DescribeCaptureTime (drive.diskSeconds, drive.lineSeconds));
    }

    if (drive.state == FullSendDiskState::Failed)
    {
        return std::format (L"Failed after {}", FormatSeconds (drive.elapsed));
    }

    if (!busy)
    {
        return std::wstring();
    }

    if (drive.secondsLeft < 0.0)
    {
        return std::format (L"{} elapsed", FormatSeconds (drive.elapsed));
    }

    return std::format (L"{} elapsed, about {} left", FormatSeconds (drive.elapsed), FormatSeconds (drive.secondsLeft));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeBlocks
//
//  A 3.5-inch disk's size, the blocks read of those that will be, and the
//  unreadable ones.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeBlocks (const FullSendDriveStatus & drive)
{
    std::wstring  line = std::format (L"{}K", drive.GetSizeKb());



    if (drive.state == FullSendDiskState::Sending)
    {
        line += std::format (L", {} of {} {} {}", drive.blocksRead, drive.GetBlocksToRead(), drive.skipped > 0 ? L"used blocks" : L"blocks", drive.writing ? L"written" : L"read");
    }

    if (drive.badBlocks == 1)
    {
        line += L", 1 unreadable block";
    }
    else if (drive.badBlocks > 1)
    {
        line += std::format (L", {} unreadable blocks", drive.badBlocks);
    }

    return line;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeCapture
//
//  Where a raw capture is, and once it is done, its time on the disk and on
//  the line. A read after a position's first kWholeReads is one that times
//  its zero bits. Empty for a disk not captured raw.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeCapture (const FullSendDriveStatus & drive)
{
    if (drive.positions.empty())
    {
        return std::wstring();
    }

    if (drive.state != FullSendDiskState::Capturing)
    {
        return std::format (L"Raw capture: {} on the disk, {} on the line", FormatSeconds (drive.diskSeconds), FormatSeconds (drive.lineSeconds));
    }

    if (drive.reads == 0)
    {
        return L"Raw capture: starting";
    }

    return std::format (L"Raw capture: {}, track {:.2f}, {} {} of {}", drive.pass == 1 ? L"whole tracks" : L"between tracks",
                        drive.position / 4.0, drive.read > CassoLinkCapture::kWholeReads ? L"measuring timing" : L"read", drive.read, drive.reads);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeCaptureTime
//
//  A raw capture's time on the disk and on the line, after a middle dot.
//  Empty with no time on the line, as for a disk not captured raw.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeCaptureTime (double diskSeconds, double lineSeconds)
{
    if (lineSeconds <= 0.0)
    {
        return std::wstring();
    }

    return std::format (L" {} {} on the disk, {} on the line", s_kpszMiddleDot, FormatSeconds (diskSeconds), FormatSeconds (lineSeconds));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeTotals
//
//  The raw captures' summed time on the disk and on the line ends the text,
//  when there is one.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeTotals (const FullSendTotals & totals)
{
    std::wstring  text = std::format (L"{} sent", totals.sent);



    //  A count of none is left out, so a duplicate or a bad sector stands out.
    if (totals.duplicates != 0)
    {
        text += std::format (L", {} {}", totals.duplicates, totals.duplicates == 1 ? L"duplicate" : L"duplicates");
    }

    if (totals.blanks != 0)
    {
        text += std::format (L", {} blank", totals.blanks);
    }

    if (totals.rawCaptures != 0)
    {
        text += std::format (L", {} raw {}", totals.rawCaptures, totals.rawCaptures == 1 ? L"capture" : L"captures");
    }

    if (totals.badSectors != 0)
    {
        text += std::format (L", {} with bad sectors", totals.badSectors);
    }

    text += std::format (L" {} {} active, {} idle", s_kpszMiddleDot, FormatSeconds (totals.elapsed), FormatSeconds (totals.idle));

    if (totals.sent != 0)
    {
        text += std::format (L", {} per disk, {:.1f} MB", FormatSeconds (totals.average), (double) totals.bytes / (1024.0 * 1024.0));
    }

    text += DescribeCaptureTime (totals.captureDiskSeconds, totals.captureLineSeconds);

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeStatus
//
//  A manifest row's status in words, with its boot result and file-system
//  verdict after it. A raw capture or a likely copy-protected disk with no
//  standard file system has no verdict after it, as its status implies it
//  and the column is narrow.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeStatus (const FullSendRow & row)
{
    bool             isProtected = row.status == FullSendManifest::kStatusRawCapture || row.status == FullSendManifest::kStatusProtected;
    const wchar_t  * result      = row.boot == FullSendManifest::kBootBooted      ? L", boots"
                                 : row.boot == FullSendManifest::kBootDidNotBoot  ? L", did not boot"
                                 : row.boot == FullSendManifest::kBootNotBootable ? L", not bootable"
                                 : row.boot == FullSendManifest::kBootUnclear     ? L", boot unclear"
                                 : row.boot == FullSendManifest::kBootNotTested   ? L", not tested"
                                                                                  : L"";
    const wchar_t  * check       = row.fsCheck == FullSendManifest::kCheckOk                     ? L", file system OK"
                                 : row.fsCheck == FullSendManifest::kCheckSuspect                ? L", file system possible inconsistencies"
                                 : row.fsCheck == FullSendManifest::kCheckBad                    ? L", file system bad"
                                 : row.fsCheck == FullSendManifest::kCheckNone && !isProtected   ? L", no standard file system"
                                                                                                 : L"";
    std::wstring     boot        = std::wstring (result) + check;



    if (row.status == FullSendManifest::kStatusDuplicate)
    {
        return L"Duplicate of " + TextEncoding::NarrowToWide (row.duplicateOf);
    }

    if (row.status == FullSendManifest::kStatusRawCapture)
    {
        return std::wstring (L"Raw capture") + boot;
    }

    if (row.status == FullSendManifest::kStatusProtected)
    {
        return std::wstring (L"Likely copy-protected") + boot;
    }

    if (row.unreadable != 0)
    {
        return std::format (L"{} unreadable {}", row.unreadable, row.unreadable == 1 ? L"sector" : L"sectors") + boot;
    }

    if (row.unreliable != 0)
    {
        return std::format (L"{} unreliable {}", row.unreliable, row.unreliable == 1 ? L"sector" : L"sectors") + boot;
    }

    return std::wstring (row.verification == FullSendManifest::kVerifyFull ? L"Sent, verified" : L"Sent") + boot;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DescribeDone
//
//  A disk done's status in words, and for a raw capture its time on the disk
//  and on the line after it.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring FullSendPanel::DescribeDone (const FullSendDoneDisk & disk)
{
    return DescribeStatus (disk.row) + DescribeCaptureTime (disk.diskSeconds, disk.lineSeconds);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::SetView
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::SetView (View view)
{
    m_view = std::move (view);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    SetBounds (boundsPx);

    m_scaler = scaler;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DrawLine
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::DrawLine (IDxuiTextRenderer & text, const std::wstring & line, float left, float top, float width, uint32_t color, bool heading, DxuiTextHAlign align) const
{
    HRESULT  hr = S_OK;



    hr = text.DrawString (line.c_str(), left, top, width, m_scaler.ToPxf (heading ? kHeadingDip : kLineDip),
                          color, m_scaler.ToPxf (heading ? kHeadingFontDip : kFontDip), s_kpszFont,
                          align, DxuiTextVAlign::Center, heading ? DxuiFontWeight::SemiBold : DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::IsBusy
//
//  Whether a drive's disk is being sent or captured.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::IsBusy (const FullSendDriveStatus & drive)
{
    return drive.state == FullSendDiskState::Sending || drive.state == FullSendDiskState::Capturing;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::Paint
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::Paint (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    RECT                 bounds  = GetBounds();
    float                left    = (float) bounds.left;
    float                width   = (float) (bounds.right - bounds.left);
    float                section = m_scaler.ToPxf (kSectionGapDip);
    float                top     = (float) bounds.top;
    float                bottom  = 0.0f;
    float                lineH   = m_scaler.ToPxf (kLineDip);
    float                floorPx = 0.0f;
    float                spare   = 0.0f;
    float                grow    = 0.0f;
    float                gapPx   = 0.0f;
    std::vector<size_t>  shown;
    int                  present = 0;
    float                gain    = m_magnifier.GetStrength ((int64_t) GetTickCount64());
    MapSpans             spans   = {};



    if (!IsVisible() || width < 1.0f)
    {
        return;
    }

    m_cells.clear();
    m_rows.clear();
    m_activity = {};
    m_theme    = &theme;

    //  A window made shorter than the drives and the activity cuts them off
    //  at its edge instead of drawing them over the controls below.
    painter.PushClip (left, top, width, (float) (bounds.bottom - bounds.top));

    UpdateCover (gain);

    m_maps = {};

    if (!m_view.isJob)
    {
        DrawLine (text, DescribeActivity (m_view.snapshot, m_view.machine), left, top, width, theme.Foreground(), true);

        if (!m_view.connection.empty())
        {
            DrawLine (text, m_view.connection, left, top, width, theme.ForegroundMuted(), false, DxuiTextHAlign::Right);
        }

        top += m_scaler.ToPxf (kHeadingDip) + section;
    }

    //  A drive the Apple lacks is omitted. Each drive has a row, the one
    //  being read at the top and then the rest by when their disks started,
    //  newest first. Past kFullDrives drives, the oldest aren't drawn.
    for (size_t i = 0; i < FullSendScreen::kDrives; i++)
    {
        if (m_view.snapshot.present[i])
        {
            shown.push_back (i);
        }
    }

    present = (int) shown.size();

    std::stable_sort (shown.begin(), shown.end(), [this] (size_t a, size_t b)
    {
        const FullSendDriveStatus  & da = m_view.snapshot.drives[a];
        const FullSendDriveStatus  & db = m_view.snapshot.drives[b];

        return IsBusy (da) != IsBusy (db) ? IsBusy (da) : da.started > db.started;
    });

    if (present > kFullDrives)
    {
        shown.resize (kFullDrives);
    }

    //  The rows below the drives share the room left: the gaps between the
    //  drives widen first, then the activity gains lines, and the disks done
    //  list has the rest, between kMinDiskRows and kDiskRows rows.
    m_lineRows = kActivityRows;
    m_diskRows     = kDiskRows;
    gapPx          = m_scaler.ToPxf (kDriveGapDip);

    if (!m_view.isJob)
    {
        floorPx = (float) ((m_floorPx > bounds.top) ? std::min (bounds.bottom, m_floorPx) : bounds.bottom);
        spare   = floorPx - top - m_scaler.ToPxf (kHeadingDip) * 2.0f - lineH * (float) (kActivityRows + kMinDiskRows) - section - gapPx * (float) shown.size();

        for (size_t i : shown)
        {
            spare -= GetDriveHeight (m_view.snapshot.drives[i]);
        }

        spare  = std::max (0.0f, spare);
        grow   = std::min (spare, m_scaler.ToPxf (kDriveGapMaxDip - kDriveGapDip) * (float) shown.size());
        gapPx += shown.empty() ? 0.0f : grow / (float) shown.size();
        spare -= grow;

        m_lineRows = kActivityRows + std::min ((int) (spare / lineH), kActivityMax - kActivityRows);
        spare         -= lineH * (float) (m_lineRows - kActivityRows);
        m_diskRows     = std::min (kMinDiskRows + (int) (spare / lineH), kDiskRows);
    }

    bottom = top;

    for (size_t i : shown)
    {
        bottom = PaintDrive (painter, text, theme, (int) i + 1, m_view.snapshot.drives[i], left, bottom, width) + gapPx;
    }

    //  A magnified map's cells are drawn over the text near them: the text
    //  drawn so far is flushed first. The map at rest isn't drawn under it,
    //  as the spread cells leave gaps where it would show.
    if (m_cover.right > m_cover.left && m_hotDrive >= 0 && m_maps[(size_t) m_hotDrive].isPainted)
    {
        LayMap (m_hotDrive, m_pointerX, gain, spans);

        painter.FlushLayer();
        PaintCells (painter, theme, m_view.snapshot.drives[(size_t) m_hotDrive], m_maps[(size_t) m_hotDrive], spans);
    }

    //  The activity is under the drives it's about; the disks done are last.
    top = PaintActivity (painter, text, theme, bottom) + section;

    if (!m_view.isJob)
    {
        PaintDisks (painter, text, theme, top);
    }

    painter.PopClip();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::GetDriveHeight
//
//  A drive's row's height as PaintDrive draws it, without its gap.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::GetDriveHeight (const FullSendDriveStatus & drive) const
{
    float  space  = std::max (1.0f, std::floor (m_scaler.ToPxf (1.0f)));
    float  height = m_scaler.ToPxf (kHeadingDip) + space * 2.0f + m_scaler.ToPxf (kBarDip) + space * 2.0f;
    bool   detail = IsBusy (drive) && (drive.IsBlockDisk() || !DescribeCapture (drive).empty());



    if (!drive.IsBlockDisk())
    {
        height += m_scaler.ToPxf (kMapCellDip) + space * 4.0f;
    }

    return height + (detail ? m_scaler.ToPxf (kLineDip) : 0.0f);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintDrive
////  A drive's heading and state, its disk's title, the map of its tracks with
//  the quarter tracks of a raw capture, its progress bar, and its times.
//  Returns the bottom.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::PaintDrive (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, int number, const FullSendDriveStatus & drive, float left, float top, float width) const
{
    float         lineH   = m_scaler.ToPxf (kLineDip);
    float         cellH   = m_scaler.ToPxf (kMapCellDip);
    float         barH    = m_scaler.ToPxf (kBarDip);
    float         space   = std::max (1.0f, std::floor (m_scaler.ToPxf (1.0f)));
    float         pitch   = std::floor (width / FullSendDriveStatus::kTracks);
    MapSpans      spans   = {};
    bool          busy    = drive.state == FullSendDiskState::Sending || drive.state == FullSendDiskState::Capturing;
    float         header  = top;
    bool          atRest  = m_cover.right <= m_cover.left || m_hotDrive != number - 1;



    top = PaintHeading (text, theme, number, drive, left, top, width) + space * 2.0f;

    //  A 3.5-inch disk has no tracks to map: its bar spans the column.
    if (drive.IsBlockDisk())
    {
        PaintBar (painter, theme, drive, left, top, width - space, busy);
        top += barH + space * 2.0f;

        if (busy)
        {
            DrawLine (text, DescribeBlocks (drive), left, top, width, theme.ForegroundMuted());
            top += lineH;
        }

        return top;
    }

    //  The map at rest, unless Paint draws it magnified after the text.
    m_maps[(size_t) number - 1] = { true, left, top, pitch, pitch - space, cellH, header, width };

    if (atRest)
    {
        LayMap (number - 1, 0.0f, 0.0f, spans);
        PaintCells (painter, theme, drive, m_maps[(size_t) number - 1], spans);
    }

    for (int track = 0; track < FullSendDriveStatus::kTracks; track++)
    {
        AddCell (left + track * pitch, top, pitch - space, cellH, number, track * 4);
    }

    top += cellH + space * 4.0f;

    PaintBar (painter, theme, drive, left, top, pitch * FullSendDriveStatus::kTracks - space, busy);

    top += barH + space * 2.0f;

    //  Only the drive being read has the capture's pass and read under it.
    if (busy && !DescribeCapture (drive).empty())
    {
        DrawLine (text, DescribeCapture (drive), left, top, width, theme.ForegroundMuted());
        top += lineH;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintHeading
//
//  A drive's line above its map: its name, its state around its disk's
//  title in bold, and its times at the right. A title too long for the
//  space left is cut short with an ellipsis. Returns the bottom.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::PaintHeading (IDxuiTextRenderer & text, const IDxuiTheme & theme, int number, const FullSendDriveStatus & drive, float left, float top, float width) const
{
    HRESULT       hr       = S_OK;
    std::wstring  name     = m_view.driveNames[(size_t) number - 1].empty() ? std::format (L"Drive {}:", number) : m_view.driveNames[(size_t) number - 1] + L":";
    std::wstring  times    = DescribeTimes (drive);
    std::wstring  before;
    std::wstring  title;
    std::wstring  after;
    float         size     = m_scaler.ToPxf (kHeadingFontDip);
    float         gap      = m_scaler.ToPxf (kRunGapDip);
    float         timesW   = 0.0f;
    float         titleW   = 0.0f;
    float         afterW   = 0.0f;
    float         height   = 0.0f;
    float         x        = left;
    float         room     = 0.0f;



    DescribeHeading (drive, before, title, after);

    hr = text.DrawString (times.c_str(), left, top, width, m_scaler.ToPxf (kHeadingDip), theme.ForegroundMuted(), m_scaler.ToPxf (kFontDip), s_kpszFont,
                          DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.MeasureString (times.c_str(), m_scaler.ToPxf (kFontDip), s_kpszFont, timesW, height);
    IGNORE_RETURN_VALUE (hr, S_OK);

    room = width - (times.empty() ? 0.0f : timesW + gap * 2.0f);

    x += DrawRun (text, name, x, top, room, theme.HeadingForeground(), DxuiFontWeight::SemiBold) + gap;
    x += before.empty() ? 0.0f : DrawRun (text, before, x, top, left + room - x, theme.Foreground(), DxuiFontWeight::Normal) + gap;

    if (!after.empty())
    {
        hr = text.MeasureString (after.c_str(), size, s_kpszFont, afterW, height);
        IGNORE_RETURN_VALUE (hr, S_OK);
    }

    //  The title is cut short a character at a time until it fits.
    if (!title.empty())
    {
        float  limit = left + room - x - (after.empty() ? 0.0f : afterW + gap);

        hr = text.MeasureStringWeighted (title.c_str(), size, s_kpszFont, DxuiFontWeight::Bold, titleW, height);
        IGNORE_RETURN_VALUE (hr, S_OK);

        while (titleW > limit && title.size() > 1)
        {
            title.pop_back();
            while (!title.empty() && title.back() == L' ')
            {
                title.pop_back();
            }

            hr = text.MeasureStringWeighted ((title + s_kchEllipsis).c_str(), size, s_kpszFont, DxuiFontWeight::Bold, titleW, height);
            IGNORE_RETURN_VALUE (hr, S_OK);

            if (titleW <= limit)
            {
                title += s_kchEllipsis;
            }
        }

        x += DrawRun (text, title, x, top, std::max (0.0f, limit), theme.Foreground(), DxuiFontWeight::Bold) + gap;
    }

    if (!after.empty())
    {
        DrawRun (text, after, x, top, left + room - x, theme.Foreground(), DxuiFontWeight::Normal);
    }

    return top + m_scaler.ToPxf (kHeadingDip);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::DrawRun
//
//  A run of a drive's heading at the heading's size, centered in its line.
//  Returns its width.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::DrawRun (IDxuiTextRenderer & text, const std::wstring & run, float left, float top, float width, uint32_t color, DxuiFontWeight weight) const
{
    HRESULT  hr     = S_OK;
    float    size   = m_scaler.ToPxf (kHeadingFontDip);
    float    runW   = 0.0f;
    float    height = 0.0f;



    hr = text.DrawString (run.c_str(), left, top, std::max (0.0f, width), m_scaler.ToPxf (kHeadingDip), color, size, s_kpszFont,
                          DxuiTextHAlign::Left, DxuiTextVAlign::Center, weight, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    hr = text.MeasureStringWeighted (run.c_str(), size, s_kpszFont, weight, runW, height);
    IGNORE_RETURN_VALUE (hr, S_OK);

    return runW;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintCells
//
//  A map's cells as laid out. In a raw capture a track's cell has a stripe
//  for each of its quarter tracks that was read; most disks have nothing
//  between their tracks, and the cell is one color. A magnified cell grows
//  up from the map's bottom edge.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::PaintCells (IDxuiPainter & painter, const IDxuiTheme & theme, const FullSendDriveStatus & drive, const Map & map, const MapSpans & spans) const
{
    uint32_t  shade = 0;



    for (int track = 0; track < FullSendDriveStatus::kTracks; track++)
    {
        const DxuiMagnifiedSpan  & span    = spans[(size_t) track];
        float                      height  = map.cellH * span.scale;
        float                      cellTop = map.top + map.cellH - height;
        float                      stripe  = span.width / 4.0f;

        painter.FillRect (span.left, cellTop, span.width, height, GetCellColor (drive, track, theme));

        if (drive.positions.empty() && drive.tracks[(size_t) track] == FullSendTrackMark::NotInImage)
        {
            PaintNoData (painter, theme, span.left, cellTop, span.width, height);
        }

        for (int quarter = 1; quarter < 4 && (size_t) (track * 4 + quarter) < drive.positions.size(); quarter++)
        {
            if (TryGetQuarterColor (drive.positions[(size_t) (track * 4 + quarter)], quarter, shade))
            {
                painter.FillRect (span.left + quarter * stripe, cellTop, stripe, height, shade);
            }
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintNoData
//
//  A track with no data in the image: the cell's lower-right half is blue,
//  below the diagonal from its bottom-left to its top-right corner.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::PaintNoData (IDxuiPainter & painter, const IDxuiTheme & theme, float left, float top, float width, float height)
{
    float  right  = left + width;
    float  bottom = top + height;



    painter.FillConvexQuad (right, top, right, bottom, left, bottom, left, bottom, GetColor (FullSendTrackMark::Read, theme));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::UpdateCover
//
//  What a magnified map covers, from the maps as last painted: from its
//  drive's heading down to the map's bottom edge, across its drive's column
//  and as far as its cells spread past it. Empty with no map magnified.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::UpdateCover (float strength) const
{
    MapSpans  spans = {};



    m_cover = {};

    if (strength > 0.0f && m_hotDrive >= 0 && m_maps[(size_t) m_hotDrive].isPainted)
    {
        const Map  & map = m_maps[(size_t) m_hotDrive];

        LayMap (m_hotDrive, m_pointerX, strength, spans);

        m_cover = { (LONG) std::floor (std::min (map.left, spans.front().left)),
                    (LONG) std::floor (map.header),
                    (LONG) std::ceil  (std::max (map.left + map.width, spans.back().left + spans.back().width)),
                    (LONG) std::ceil  (map.top + map.cellH) };
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintBar
//
//  A drive's progress bar: its track, and the part done once the disk is
//  being read or has been sent.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::PaintBar (IDxuiPainter & painter, const IDxuiTheme & theme, const FullSendDriveStatus & drive, float left, float top, float width, bool isGrowing) const
{
    float  barH = m_scaler.ToPxf (kBarDip);



    painter.FillRect (left, top, width, barH, theme.BackgroundElevated());

    if (isGrowing || drive.state == FullSendDiskState::Sent)
    {
        PaintProgress (painter, left, top, width * (float) std::clamp (drive.percent, 0, 100) / 100.0f, barH, isGrowing);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintProgress
//
//  A thin green line. While it grows, its last kBarGlowDip brighten toward
//  the end, drawn a pixel at a time, as the painter's gradients are
//  vertical.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::PaintProgress (IDxuiPainter & painter, float left, float top, float width, float height, bool isGrowing) const
{
    float  glow = isGrowing ? std::min (width, m_scaler.ToPxf (kBarGlowDip)) : 0.0f;
    float  step = std::max (1.0f, std::floor (m_scaler.ToPxf (1.0f)));



    painter.FillRect (left, top, width - glow, height, kBarArgb);

    for (float x = 0.0f; x < glow; x += step)
    {
        painter.FillRect (left + width - glow + x, top, std::min (step, glow - x), height, DxuiColor::Mix (kBarArgb, kBarTipArgb, (x + step) / glow));
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintLegend
//
//  The marks' colors, one to a line: the tracks' marks, then the quarter
//  tracks'. Returns the bottom.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::PaintLegend (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float left, float top) const
{
    float  lineH  = m_scaler.ToPxf (kLineDip);
    float  swatch = m_scaler.ToPxf (kSwatchDip);



    for (const LegendEntry & entry : GetLegendEntries (theme))
    {
        painter.FillRect (left, top + (lineH - swatch) * 0.5f, swatch, swatch, entry.color);

        if (entry.noData)
        {
            PaintNoData (painter, theme, left, top + (lineH - swatch) * 0.5f, swatch, swatch);
        }

        DrawLine (text, entry.label, left + swatch * 1.6f, top, m_scaler.ToPxf (kLegendWidthDip), theme.Foreground());
        top += lineH;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::GetLegendEntries
//
//  A write's marks while a drive writes an image, a read's otherwise.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FullSendPanel::LegendEntry> FullSendPanel::GetLegendEntries (const IDxuiTheme & theme) const
{
    bool  writing = false;



    for (size_t i = 0; i < FullSendScreen::kDrives; i++)
    {
        writing = writing || (m_view.snapshot.present[i] && m_view.snapshot.drives[i].writing);
    }

    if (writing)
    {
        return { { GetColor (FullSendTrackMark::Read, theme),        L"Written" },
                 { GetColor (FullSendTrackMark::Verified, theme),    L"Verified" },
                 { GetColor (FullSendTrackMark::NotInImage, theme),  L"No data in the image", true } };
    }

    return { { GetColor (FullSendTrackMark::Read, theme),          L"Read" },
             { GetColor (FullSendTrackMark::Verified, theme),      L"Verified" },
             { GetColor (FullSendTrackMark::Unreliable, theme),    L"Unreliable or weak" },
             { GetColor (FullSendTrackMark::Unreadable, theme),    L"Unreadable" },
             { GetColor (FullSendPositionMark::Unstable, theme),   L"Reads differ in length" } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintDisks
//
//  The disks done, the newest first, from the m_diskScroll'th: drive,
//  number, file, file system, status and time. The wheel scrolls the list,
//  and a thumb at its right marks the visible rows. Returns the bottom of
//  m_diskRows rows, whether or not as many are done.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::PaintDisks (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float top) const
{
    HRESULT  hr     = S_OK;
    RECT     bounds = GetBounds();
    float    left   = (float) bounds.left;
    float    width  = (float) (bounds.right - bounds.left) - m_scaler.ToPxf (kThumbGutterDip);
    float    lineH  = m_scaler.ToPxf (kLineDip);
    size_t   count  = m_view.snapshot.disks.size();
    size_t   first  = std::min (m_diskScroll, count > (size_t) m_diskRows ? count - m_diskRows : 0);
    float    drive  = width * 0.05f;
    float    number = width * 0.07f;
    float    file   = width * 0.28f;
    float    system = width * 0.14f;
    float    took   = width * 0.08f;
    float    status = width - drive - number - file - system - took;
    bool     timed  = std::any_of (m_view.snapshot.disks.begin(), m_view.snapshot.disks.end(), [] (const FullSendDoneDisk & disk) { return disk.lineSeconds > 0.0; });



    //  The status column has the time on the disk and on the line after a
    //  raw capture's status, so it takes room from the file and file system columns.
    if (timed)
    {
        file   = width * kTimedFileFraction;
        system = width * kTimedSystemFraction;
        status = width - drive - number - file - system - took;
    }

    DrawLine (text, count > 0 ? std::format (L"Disks done: {}", count) : std::wstring (L"Disks done"),
              left, top, width, theme.HeadingForeground(), true);

    //  The session's totals are at the right of the heading.
    hr = text.DrawString (DescribeTotals (m_view.snapshot.totals).c_str(), left, top, width, m_scaler.ToPxf (kHeadingDip), theme.ForegroundMuted(), m_scaler.ToPxf (kFontDip), s_kpszFont,
                          DxuiTextHAlign::Right, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false);
    IGNORE_RETURN_VALUE (hr, S_OK);

    top += m_scaler.ToPxf (kHeadingDip);

    m_disksArea = RECT { (LONG) left, (LONG) top, (LONG) (left + width), (LONG) (top + lineH * m_diskRows) };
    PaintThumb (painter, theme, m_disksArea, first, m_diskRows, count);

    for (size_t i = first; i < first + (size_t) m_diskRows; i++)
    {
        if (i < count)
        {
            const FullSendDoneDisk  & disk = m_view.snapshot.disks[i];
            std::wstring              name = disk.row.file.empty() ? std::wstring (L"(no image)") : TextEncoding::NarrowToWide (disk.row.file);

            float                     x    = left + drive;

            DrawLine (text, std::format (L"D{}", disk.row.drive), left, top, drive, theme.ForegroundMuted());
            DrawLine (text, std::format (L"{:04}", disk.row.sequence), x, top, number, theme.ForegroundMuted());
            DrawLine (text, name, x + number, top, file, theme.Foreground());
            DrawLine (text, TextEncoding::NarrowToWide (disk.fileSystem), x + number + file, top, system, theme.ForegroundMuted());
            DrawLine (text, DescribeDone (disk), x + number + file + system, top, status, theme.ForegroundMuted());
            DrawLine (text, (disk.seconds > 0.0) ? FormatSeconds (disk.seconds) : std::wstring(), left + width - took, top, took, theme.ForegroundMuted(), false, DxuiTextHAlign::Right);

            if (!disk.row.file.empty())
            {
                m_rows.push_back ({ RECT { (LONG) left, (LONG) top, (LONG) (left + width), (LONG) (top + lineH) }, disk.row.file });
            }
        }

        top += lineH;
    }

    return top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintActivity
//
//  The activity lines, the newest first, from m_lineScroll lines back from
//  the newest, each after its time and the drive it's about. A line wider
//  than the list wraps onto a second row, and the list has as many lines as
//  fit its rows. The wheel scrolls the list, and a thumb at its right marks the
//  visible lines.
//
////////////////////////////////////////////////////////////////////////////////

float FullSendPanel::PaintActivity (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme, float top) const
{
    RECT                       bounds = GetBounds();
    float                      left   = (float) bounds.left;
    float                      width  = (float) (bounds.right - bounds.left) - m_scaler.ToPxf (kThumbGutterDip);
    float                      lineH  = m_scaler.ToPxf (kLineDip);
    float                      time   = width * 0.10f;
    float                      drive  = width * 0.05f;
    size_t                     count  = m_view.snapshot.lines.size();
    size_t                     end    = count - std::min (m_lineScroll, count > 0 ? count - 1 : 0);
    size_t                     first  = end;
    int                        used   = 0;
    std::vector<std::wstring>  lines  (count);
    std::vector<int>           rows   (count, 1);
    float                      textH  = lineH;



    DrawLine (text, L"Activity", left, top, width, theme.HeadingForeground(), true);
    top += m_scaler.ToPxf (kHeadingDip);

    m_activity = RECT { (LONG) left, (LONG) top, (LONG) (left + width), (LONG) (top + lineH * m_lineRows) };

    while (first > 0)
    {
        HRESULT  hr       = S_OK;
        float    measured = 0.0f;
        float    height   = 0.0f;
        size_t   i        = first - 1;

        lines[i] = TextEncoding::NarrowToWide (m_view.snapshot.lines[i].text);

        hr = text.MeasureString (lines[i].c_str(), m_scaler.ToPxf (kFontDip), s_kpszFont, measured, height);
        IGNORE_RETURN_VALUE (hr, S_OK);

        rows[i] = (measured > width - time - drive) ? 2 : 1;
        textH   = (height > 0.0f) ? std::min (height, lineH) : textH;

        if (used + rows[i] > m_lineRows)
        {
            break;
        }

        used += rows[i];
        first = i;
    }

    PaintThumb (painter, theme, m_activity, count - end, end - first, count);

    //  A wrapped line's text begins where a single line's does, centered in
    //  the first row, and its block is one row and one more line of text
    //  tall, so the space below it matches the space below a single line.
    for (size_t i = end; i-- > first; )
    {
        HRESULT  hr     = S_OK;
        float    inset  = (lineH - textH) * 0.5f;
        float    blockH = rows[i] == 1 ? lineH : lineH + textH;
        float    x      = left + time + drive;
        int      number = m_view.snapshot.lines[i].drive;

        DrawLine (text, TextEncoding::NarrowToWide (m_view.snapshot.lines[i].time), left, top, time, theme.ForegroundMuted());
        DrawLine (text, number > 0 ? std::format (L"D{}", number) : std::wstring(), left + time, top, drive, theme.ForegroundMuted());

        hr = rows[i] == 1 ? text.DrawString (lines[i].c_str(), x, top, width - time - drive, lineH, theme.Foreground(), m_scaler.ToPxf (kFontDip), s_kpszFont,
                                             DxuiTextHAlign::Left, DxuiTextVAlign::Center, DxuiFontWeight::Normal, false)
                          : text.DrawString (lines[i].c_str(), x, top + inset, width - time - drive, blockH - inset, theme.Foreground(), m_scaler.ToPxf (kFontDip), s_kpszFont,
                                             DxuiTextHAlign::Left, DxuiTextVAlign::Top, DxuiFontWeight::Normal, true);
        IGNORE_RETURN_VALUE (hr, S_OK);

        top += blockH;
    }

    //  The list keeps its height with fewer lines, so the disks done don't move.
    return std::max (top, (float) m_activity.bottom);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::PaintThumb
//
//  A list's thumb in the gutter at its right, the share of its height that
//  the visible entries are of all of them, `first` entries down from the top.
//  A list with every entry visible has no thumb.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendPanel::PaintThumb (IDxuiPainter & painter, const IDxuiTheme & theme, const RECT & area, size_t first, size_t shown, size_t total) const
{
    float  height = (float) (area.bottom - area.top);
    float  thumbW = m_scaler.ToPxf (kThumbDip);
    float  thumbH = 0.0f;
    float  thumbY = 0.0f;



    if (total == 0 || shown >= total)
    {
        return;
    }

    thumbH = std::max (height * (float) shown / (float) total, thumbW * 2.0f);
    thumbY = (float) area.top + (height - thumbH) * (float) first / (float) (total - shown);

    painter.FillRect ((float) GetBounds().right - thumbW, thumbY, thumbW, thumbH, theme.ForegroundMuted());
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendPanel::HandleWheel
//
//  The wheel over the disks done or the activity scrolls that list a row a
//  notch: up toward the newest entry, and down toward older ones.
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendPanel::HandleWheel (const DxuiMouseEvent & ev)
{
    POINT   pt      = { ev.positionDip.x, ev.positionDip.y };
    int     notches = (int) std::lround (ev.wheelDelta);
    size_t  disks   = m_view.snapshot.disks.size();
    size_t  lines   = m_view.snapshot.lines.size();
    bool    handled = false;



    if (ev.kind != DxuiMouseEventKind::Wheel || ev.wheelHorizontal || notches == 0)
    {
        return false;
    }

    if (PtInRect (&m_disksArea, pt))
    {
        int64_t  most = disks > (size_t) m_diskRows ? (int64_t) (disks - m_diskRows) : 0;

        m_diskScroll = (size_t) std::clamp ((int64_t) m_diskScroll - notches, (int64_t) 0, most);
        handled      = true;
    }
    else if (PtInRect (&m_activity, pt))
    {
        int64_t  most = lines > 0 ? (int64_t) lines - 1 : 0;

        m_lineScroll = (size_t) std::clamp ((int64_t) m_lineScroll - notches, (int64_t) 0, most);
        handled      = true;
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::Configure
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::Configure (const IDxuiTheme * theme, SnapshotFn snapshot, ActionFn endSession, ActionFn openFolder)
{
    m_theme      = theme;
    m_snapshot   = std::move (snapshot);
    m_endSession = std::move (endSession);
    m_openFolder = std::move (openFolder);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::IsRunning
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendDialog::IsRunning (const FullSendSnapshot & snapshot)
{
    return snapshot.activity != FullSendActivity::None && snapshot.activity != FullSendActivity::Ended;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::IsReadingDisk
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendDialog::IsReadingDisk (const FullSendSnapshot & snapshot)
{
    return std::any_of (snapshot.drives.begin(), snapshot.drives.end(), [] (const FullSendDriveStatus & drive)
    {
        return drive.state == FullSendDiskState::Checking || drive.state == FullSendDiskState::Sending || drive.state == FullSendDiskState::Capturing;
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::OnCreate()
{
    DxuiButton  * folder = nullptr;



    m_panel     = CreateDialogContent<FullSendPanel>();

    m_tooltip.SetPopupHost (GetPopupHost());
    m_tooltip.SetFollowPointer (true);

    if (m_theme != nullptr)
    {
        m_tooltip.SetTheme (*m_theme);
    }

    m_panel->SetTooltip (&m_tooltip);
    m_panel->SetOnOpenDisk ([this] (const std::string & file)
    {
        if (m_diskAction)
        {
            m_diskAction (file, DiskAction::Select);
        }
    });
    m_panel->SetMenu ([this] (const std::string & file) { return MakeMenu (file); });
    m_legendButton = CreateChild<DxuiIconButton>();
    m_legendButton->SetGlyph          (s_kpszMdl2Palette);
    m_legendButton->SetRound          (true);
    m_legendButton->SetAccessibleName (L"Legend");
    m_legendButton->SetOnClick ([this]()
    {
        if (m_isLegendPinned)
        {
            HideLegend();
        }
        else
        {
            ShowLegend (true);
        }
    });

    m_endButton = AddDialogButton (L"End session", kEndId);
    folder      = AddDialogButton (L"Open folder", kFolderId);

    AddDialogButton (L"Close", IDCANCEL);

    m_endButton->SetOnClick ([this]()
    {
        if (m_endSession)
        {
            m_endSession();
        }

        Refresh();
    });

    folder->SetOnClick ([this]()
    {
        if (m_openFolder)
        {
            m_openFolder();
        }
    });

    SetDialogTickIntervalMs (kTipTickMs);
    Refresh();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::OnDialogTick()
{
    int64_t  now    = (int64_t) GetTickCount64();
    UINT     tickMs = m_panel->IsMagnifying (now) ? kFrameMs : kTipTickMs;



    m_tooltip.Tick (now);
    NoteMoved();
    TrackLegendHover();

    if (tickMs != m_tickMs)
    {
        m_tickMs = tickMs;
        SetDialogTickIntervalMs (tickMs);
    }

    if (now - m_refreshedMs >= (int64_t) kTickMs)
    {
        m_refreshedMs = now;
        Refresh();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::Layout
//
//  The legend's button is square, at the left of the button row and level
//  with its buttons.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    RECT  row  = {};
    int   pad  = scaler.ToPx (DxuiButtonRow::kEdgePadDip);



    DxuiDialogWindow::Layout (boundsPx, scaler);

    if (m_legendButton != nullptr && m_endButton != nullptr)
    {
        row = m_endButton->GetBounds();
        m_legendButton->Layout ({ boundsPx.left + pad, row.top, boundsPx.left + pad + (row.bottom - row.top), row.bottom }, scaler);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::ShowLegend
//
//  The legend in a popup above its button. Pinned by a click, it stays open
//  until a click outside it; opened by hovering, it closes when the pointer
//  leaves the button.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::ShowLegend (bool isPinned)
{
    HRESULT                    hr       = S_OK;
    DxuiHwndSource           * host     = GetPopupHost();
    DxuiPopupHost::ShowParams  params;
    RECT                       button   = m_legendButton->GetBounds();
    POINT                      topLeft  = { button.left,  button.top };
    POINT                      botRight = { button.right, button.bottom };



    HideLegend();
    BAIL_OUT_IF (host == nullptr || m_theme == nullptr, S_OK);

    m_legendPopup = host->AcquirePopup();
    BAIL_OUT_IF (m_legendPopup == nullptr, S_OK);

    ClientToScreen (GetHwnd(), &topLeft);
    ClientToScreen (GetHwnd(), &botRight);

    params.ownerHwnd        = GetHwnd();
    params.anchorRectScreen = { topLeft.x, topLeft.y, botRight.x, botRight.y };
    params.placement        = DxuiPopupPlacement::Above;
    params.flipIfOffscreen  = true;
    params.dismiss          = isPinned ? DxuiPopupDismiss::OnClickOutside : DxuiPopupDismiss::Manual;
    params.input            = isPinned ? DxuiPopupInput::Interactive : DxuiPopupInput::PassThrough;
    params.sizeDip          = { FullSendPanel::kLegendWidthDip, m_panel->GetLegendHeightDip (*m_theme) };
    params.backgroundArgb   = m_theme->BackgroundElevated();
    params.renderContent    = [this] (IDxuiPainter & painter, IDxuiTextRenderer & text)
                              {
                                  float  pad = (float) MulDiv (FullSendPanel::kLegendPadDip, (int) GetDpiForWindow (GetHwnd()), USER_DEFAULT_SCREEN_DPI);

                                  m_panel->PaintLegend (painter, text, *m_theme, pad, pad);
                              };
    params.onClosed         = [this]()
                              {
                                  m_legendPopup    = nullptr;
                                  m_isLegendPinned = false;
                              };

    hr = m_legendPopup->Show (std::move (params));
    CHRF (hr, host->ReleasePopup (m_legendPopup); m_legendPopup = nullptr);

    m_isLegendPinned = isPinned;

Error:
    return;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::HideLegend
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::HideLegend()
{
    DxuiPopupHost  * popup = m_legendPopup;



    m_legendPopup    = nullptr;
    m_isLegendPinned = false;

    if (popup != nullptr && GetPopupHost() != nullptr)
    {
        GetPopupHost()->ReleasePopup (popup);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::TrackLegendHover
//
//  The legend opens while the pointer is over its button, unless a click
//  pinned it open.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::TrackLegendHover()
{
    RECT   button = m_legendButton->GetBounds();
    POINT  screen = {};
    POINT  point  = {};
    bool   isOver = false;



    //  A window over the button hides it from the pointer.
    if (GetCursorPos (&screen) && WindowFromPoint (screen) == GetHwnd())
    {
        point  = screen;
        isOver = ScreenToClient (GetHwnd(), &point) && PtInRect (&button, point);
    }

    if (isOver && m_legendPopup == nullptr)
    {
        ShowLegend (false);
    }
    else if (!isOver && m_legendPopup != nullptr && !m_isLegendPinned)
    {
        HideLegend();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::AddCommand
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::AddCommand (std::vector<DxuiPopupMenuItem> & items, const wchar_t * label, std::function<void()> dispatch)
{
    std::shared_ptr<DxuiCommand>  command = std::make_shared<DxuiCommand>();



    command->label    = label;
    command->dispatch = std::move (dispatch);

    items.push_back (DxuiPopupMenuItem::ForCommand (command));
    m_menuCommands.push_back (std::move (command));
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::MakeMenu
//
//  A disk's row has Open, Inspect disk image and, for a WOZ image, Disk
//  properties, as the image's menu in the folder has them, then Repair disk
//  image when the file system is bad or suspect and the inspector can
//  repair it, and Report a problem last. The activity list has Copy, which
//  copies every line of the session, and while a session runs, a raw capture
//  of each drive's disk at the next pause.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiPopupMenuItem> FullSendDialog::MakeMenu (const std::string & file)
{
    std::vector<DxuiPopupMenuItem>  items;
    std::filesystem::path           name     = file;
    const FullSendDoneDisk        * disk     = nullptr;
    bool                            isFaulty = false;



    m_menuCommands.clear();

    if (file.empty())
    {
        AddCommand (items, L"&Copy", [this]() { DxuiClipboard::SetText (GetHwnd(), FullSendPanel::FormatActivity (m_view.snapshot)); });

        if (m_rawCapture && IsRunning (m_view.snapshot))
        {
            AddCommand (items, L"Capture drive &1 raw", [this]() { m_rawCapture (1); });
            AddCommand (items, L"Capture drive &2 raw", [this]() { m_rawCapture (2); });
        }

        return items;
    }

    AddCommand (items, L"&Open",               [this, file]() { if (m_diskAction) { m_diskAction (file, DiskAction::Open); } });
    AddCommand (items, L"&Inspect disk image", [this, file]() { if (m_diskAction) { m_diskAction (file, DiskAction::Inspect); } });

    if (_wcsicmp (name.extension().c_str(), L".woz") == 0)
    {
        AddCommand (items, L"&Disk properties", [this, file]() { if (m_diskAction) { m_diskAction (file, DiskAction::Properties); } });
    }

    for (const FullSendDoneDisk & each : m_view.snapshot.disks)
    {
        disk = (each.row.file == file) ? &each : disk;
    }

    isFaulty = disk != nullptr && IsRepairOffered (disk->row);

    if (isFaulty && m_canRepair && m_canRepair (file))
    {
        AddCommand (items, L"&Repair disk image...", [this, file]() { if (m_diskAction) { m_diskAction (file, DiskAction::Repair); } });
    }

    AddCommand (items, L"Report a &problem...", [this, file]() { if (m_diskAction) { m_diskAction (file, DiskAction::Report); } });

    return items;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::IsRepairOffered
//
////////////////////////////////////////////////////////////////////////////////

bool FullSendDialog::IsRepairOffered (const FullSendRow & row)
{
    return !row.file.empty() && (row.fsCheck == FullSendManifest::kCheckBad || row.fsCheck == FullSendManifest::kCheckSuspect);
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::NoteMoved
//
//  The window's top left, passed on each time it changes, so it opens there
//  the next time.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::NoteMoved()
{
    RECT  frame   = {};
    BOOL  hasRect = (GetHwnd() != nullptr) ? GetWindowRect (GetHwnd(), &frame) : FALSE;
    POINT topLeft = { frame.left, frame.top };



    if (!hasRect || !m_onMoved || (topLeft.x == m_lastTopLeft.x && topLeft.y == m_lastTopLeft.y))
    {
        return;
    }

    if (m_lastTopLeft.x != LONG_MIN)
    {
        m_onMoved (topLeft);
    }

    m_lastTopLeft = topLeft;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::Refresh
//
//  The times move while a session runs, so each tick is drawn.
//
////////////////////////////////////////////////////////////////////////////////

void FullSendDialog::Refresh()
{
    if (m_snapshot)
    {
        m_snapshot (m_view);
    }

    m_panel->SetView (m_view);
    m_panel->SetFloor (m_endButton->GetBounds().top);
    m_endButton->SetEnabled (IsRunning (m_view.snapshot));

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  FullSendDialog::Open
//
//  Without activation for a window that opens when a session starts, so the
//  keyboard focus is where it was.
//
////////////////////////////////////////////////////////////////////////////////

std::unique_ptr<FullSendDialog> FullSendDialog::Open (HWND owner, const IDxuiTheme * theme, bool activate, SnapshotFn snapshot, ActionFn endSession, ActionFn openFolder,
                                                      const POINT * position, const std::wstring & connection)
{
    HRESULT                          hr       = S_OK;
    std::unique_ptr<FullSendDialog>  dialog   = std::make_unique<FullSendDialog>();
    DxuiWindow::CreateParams         params;
    bool                             isPlaced = position != nullptr && MonitorFromPoint (*position, MONITOR_DEFAULTTONULL) != nullptr;



    dialog->Configure (theme, std::move (snapshot), std::move (endSession), std::move (openFolder));

    params.title                    = connection.empty() ? std::wstring (L"Full Send") : L"Full Send - " + connection;
    params.hInstance                = (owner != nullptr) ? (HINSTANCE) GetWindowLongPtrW (owner, GWLP_HINSTANCE) : GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { kWidthDip, kHeightDip };
    params.minSizeDip               = { kWidthDip, kHeightDip };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;
    params.createNoActivate         = !activate;

    hr = dialog->Create (params);
    CHRA (hr);

    dialog->SetTheme (theme);

    if (isPlaced)
    {
        SetWindowPos (dialog->GetHwnd(), nullptr, position->x, position->y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }

    dialog->ShowModelessDialog (IDCANCEL, activate);

Error:
    return SUCCEEDED (hr) ? std::move (dialog) : nullptr;
}
