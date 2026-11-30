#include "Pch.h"

#include "Ui/DiskInspector/CompareDialog.h"
#include "Seams/Win32HostDialogs.h"





static constexpr int                   s_kMaxPathChars = 260;
static constexpr ComparisonSourceKind  s_kVersionKinds[] = { ComparisonSourceKind::DriveNow, ComparisonSourceKind::AsInserted, ComparisonSourceKind::ItsFile };





////////////////////////////////////////////////////////////////////////////////
//
//  CompareBody
//
//  A's column on the left and B's on the right: the heading, the disk list,
//  the version radios, then the path and Browse. The error line runs under
//  both columns.
//
////////////////////////////////////////////////////////////////////////////////

class CompareBody : public DxuiPanel
{
public:
    void  Init (std::array<CompareSide, 2> & sides, DxuiLabel & error, int versionCount, std::function<void (IDxuiControl *)> onPress)
    {
        m_sides        = &sides;
        m_error        = &error;
        m_versionCount = versionCount;
        m_onPress      = std::move (onPress);

        for (CompareSide & side : sides)
        {
            Adopt (side.title);
            Adopt (side.disk);
            Adopt (side.versionLabel);
            Adopt (side.version);
            Adopt (side.path);
            Adopt (side.browse);
        }

        Adopt (error);
    }

    void  Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler) override
    {
        int  pad    = scaler.ToPx (kPadDip);
        int  rowH   = scaler.ToPx (kRowDip);
        int  w      = (boundsPx.right - boundsPx.left - 3 * pad) / 2;
        int  top    = boundsPx.top + pad;
        int  bottom = top;
        int  i      = 0;



        SetBounds (boundsPx);
        m_boundsPx = boundsPx;
        m_scaler   = scaler;

        for (i = 0; i < 2; i++)
        {
            bottom = std::max (bottom, LayoutColumn ((*m_sides)[i], boundsPx.left + pad + i * (w + pad), top, w, scaler));
        }

        m_error->Layout (RECT { boundsPx.left + pad, bottom + pad / 2, boundsPx.right - pad, bottom + pad / 2 + 2 * rowH }, scaler);
    }

    void  Relayout()
    {
        Layout (m_boundsPx, m_scaler);
    }

    bool  OnMouse (const DxuiMouseEvent & ev) override
    {
        bool  isHandled = false;



        for (CompareSide & side : *m_sides)
        {
            isHandled = isHandled || (side.version.IsVisible() && side.version.OnMouse (ev));

            for (IDxuiControl * control : std::initializer_list<IDxuiControl *> { &side.disk, &side.path, &side.browse })
            {
                RECT  bounds = control->GetBounds();

                if (!control->IsVisible())
                {
                    continue;
                }

                if (ev.kind == DxuiMouseEventKind::Down && control->IsEnabled() && PtInRect (&bounds, ev.positionDip) && m_onPress)
                {
                    m_onPress (control);
                }

                isHandled = isHandled || control->OnMouse (ev);
            }
        }

        return isHandled;
    }

private:
    //  Returns the bottom of the column.
    int  LayoutColumn (CompareSide & side, int x, int y, int w, const DxuiDpiScaler & scaler)
    {
        int                           rowH    = scaler.ToPx (kRowDip);
        int                           fieldH  = scaler.ToPx (kFieldDip);
        int                           gap     = scaler.ToPx (kGapDip);
        int                           browseW = scaler.ToPx (kBrowseDip);
        int                           sel     = side.version.GetSelected();
        std::vector<DxuiRadioOption>  options;
        int                           i       = 0;



        side.title.Layout (RECT { x, y, x + w, y + rowH }, scaler);
        y += rowH;

        static_cast<IDxuiControl &> (side.disk).Layout (RECT { x, y, x + w, y + fieldH }, scaler);
        y += fieldH + gap;

        //  A disk takes a version; an image file takes a path, with Browse
        //  under it.
        if (side.version.IsVisible())
        {
            for (i = 0; i < m_versionCount; i++)
            {
                options.push_back ({ RECT { x, y + i * rowH, x + w, y + (i + 1) * rowH - 2 }, side.version.GetOptions()[static_cast<size_t> (i)].label });
            }

            side.version.SetOptions  (std::move (options));
            side.version.SetSelected (sel);
            side.version.Layout (RECT { x, y, x + w, y + m_versionCount * rowH }, scaler);

            return y + m_versionCount * rowH;
        }

        static_cast<IDxuiControl &> (side.path).Layout (RECT { x, y, x + w, y + fieldH }, scaler);
        y += fieldH + gap;

        static_cast<IDxuiControl &> (side.browse).Layout (RECT { x + w - browseW, y, x + w, y + fieldH }, scaler);

        return y + fieldH;
    }

    static constexpr int  kPadDip    = 12;
    static constexpr int  kGapDip    = 6;
    static constexpr int  kRowDip    = 26;
    static constexpr int  kFieldDip  = 28;
    static constexpr int  kBrowseDip = 80;

    std::array<CompareSide, 2> *          m_sides        = nullptr;   // non-owning
    DxuiLabel *                           m_error        = nullptr;   // non-owning
    int                                   m_versionCount = 0;
    std::function<void (IDxuiControl *)>  m_onPress;
    RECT                                  m_boundsPx     = {};
    DxuiDpiScaler                         m_scaler;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::GetDiskLabels
//
//  The disk in each drive, then an image file. With no drives, the window's
//  image, then an image file.
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> CompareDialog::GetDiskLabels (int driveCount)
{
    vector<std::wstring>  labels;



    if (driveCount == 0)
    {
        labels.push_back (L"This image");
    }

    for (int drive = 0; drive < driveCount; drive++)
    {
        labels.push_back (std::format (L"Disk in drive {}", drive + 1));
    }

    labels.push_back (L"Image file");

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::GetVersionLabels
//
////////////////////////////////////////////////////////////////////////////////

vector<std::wstring> CompareDialog::GetVersionLabels (int driveCount)
{
    return (driveCount == 0) ? vector<std::wstring> { L"Now", L"As first opened" }
                             : vector<std::wstring> { L"Now", L"As inserted" };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::MakeSource
//
//  The source for a disk list index and version radio index. The last disk
//  is an image file, which takes the path and no version.
//
////////////////////////////////////////////////////////////////////////////////

ComparisonSource CompareDialog::MakeSource (int driveCount, int disk, int version, const std::wstring & path)
{
    int               diskCount    = static_cast<int> (GetDiskLabels (driveCount).size());
    int               versionCount = static_cast<int> (GetVersionLabels (driveCount).size());
    ComparisonSource  source;



    if (disk >= diskCount - 1)
    {
        source.kind = ComparisonSourceKind::ImageFile;
        source.path = path;
    }
    else
    {
        source.kind  = s_kVersionKinds[std::clamp (version, 0, versionCount - 1)];
        source.drive = std::max (disk, 0);
    }

    return source;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::SplitSource
//
//  The disk list index and version radio index for a source.
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::SplitSource (int driveCount, const ComparisonSource & source, int & disk, int & version)
{
    int  diskCount = static_cast<int> (GetDiskLabels (driveCount).size());



    disk    = (source.kind == ComparisonSourceKind::ImageFile) ? diskCount - 1 : std::clamp (source.drive, 0, diskCount - 2);
    version = 0;

    for (int i = 0; i < static_cast<int> (GetVersionLabels (driveCount).size()); i++)
    {
        version = (s_kVersionKinds[i] == source.kind) ? i : version;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::IsComplete
//
//  An image file is complete once it has a path.
//
////////////////////////////////////////////////////////////////////////////////

bool CompareDialog::IsComplete (const ComparisonSource & source)
{
    return source.kind != ComparisonSourceKind::ImageFile || !source.path.empty();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::GetDefaultB
//
//  B starts on A's disk as inserted, so its changes since then show. When A
//  is already that version, or an image file, or the disk has only one
//  version, B is an image file at the last path used.
//
////////////////////////////////////////////////////////////////////////////////

ComparisonSource CompareDialog::GetDefaultB (const ComparisonSource & a, const std::wstring & lastPath, bool isVersioned)
{
    ComparisonSource  b { ComparisonSourceKind::AsInserted, a.drive };



    if (!isVersioned || a.kind == ComparisonSourceKind::AsInserted || a.kind == ComparisonSourceKind::ImageFile)
    {
        b = { ComparisonSourceKind::ImageFile, 0, lastPath };
    }

    return b;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::Configure
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::Configure (const IDxuiTheme * theme, int driveCount, const ComparisonSource & a, const ComparisonSource & b, bool isVersioned)
{
    m_theme       = theme;
    m_driveCount  = driveCount;
    m_sources     = { a, b };
    m_isVersioned = isVersioned;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::OnCreate()
{
    m_error.SetTextRole  (DxuiTextRole::Error);
    m_error.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    InitSide (0);
    InitSide (1);

    m_body = CreateDialogContent<CompareBody>();
    m_body->Init (m_sides, m_error, static_cast<int> (GetVersionLabels (m_driveCount).size()), [this] (IDxuiControl * control) { FocusControl (control); });

    m_ok = AddDialogButton (L"Compare", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    m_ok->SetOnClick ([this] () { OnOkClicked(); });

    Validate();
    SetInitialFocus (&m_sides[1].disk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::InitSide
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::InitSide (int side)
{
    CompareSide &                 s        = m_sides[side];
    vector<std::wstring>          versions = GetVersionLabels (m_driveCount);
    std::vector<DxuiRadioOption>  options;
    int                           disk     = 0;
    int                           version  = 0;



    SplitSource (m_driveCount, m_sources[side], disk, version);

    s.title.SetText     (side == 0 ? L"Left" : L"Right");
    s.title.SetTextRole (DxuiTextRole::Heading);

    s.disk.SetPopupHost (GetPopupHost());
    s.disk.SetDpi       (GetDpi());
    s.disk.SetItems     (GetDiskLabels (m_driveCount));
    s.disk.SetSelected  (disk);
    s.disk.SetSelect    ([this] (int) { Validate(); });

    for (const std::wstring & label : versions)
    {
        options.push_back ({ RECT {}, label });
    }

    s.version.SetDpi      (GetDpi());
    s.version.SetOptions  (std::move (options));
    s.version.SetSelected (version);
    s.version.SetOnChange ([this] (int) { Validate(); });

    s.path.SetTheme        (m_theme);
    s.path.SetHwnd         (GetHwnd());
    s.path.SetMaxLength    (s_kMaxPathChars);
    s.path.SetTextRenderer (GetTextRenderer());
    s.path.SetPlaceholder  (L"Path to an image file");
    s.path.SetText         (m_sources[side].path);
    s.path.SetOnChange     ([this] (const std::wstring &) { Validate(); });

    s.browse.SetLabel   (L"Browse...");
    s.browse.SetDpi     (GetDpi());
    s.browse.SetOnClick ([this, side] () { Browse (side); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::ReadSide
//
////////////////////////////////////////////////////////////////////////////////

ComparisonSource CompareDialog::ReadSide (int side) const
{
    const CompareSide &  s = m_sides[side];



    return MakeSource (m_driveCount, s.disk.GetSelectedIndex(), m_isVersioned ? s.version.GetSelected() : 0, s.path.GetText());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::Validate
//
//  The version radios apply to a disk and the path to an image file, so
//  each is hidden for the other. A window's image that hasn't changed since
//  it was first opened has one version, so it has no radios. Compare is
//  enabled once both sides are complete and differ.
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::Validate()
{
    ComparisonSource  a       = ReadSide (0);
    ComparisonSource  b       = ReadSide (1);
    std::wstring      error;



    for (int side = 0; side < 2; side++)
    {
        bool  isFile = ReadSide (side).kind == ComparisonSourceKind::ImageFile;

        m_sides[side].version.SetVisible (!isFile && m_isVersioned);
        m_sides[side].path.SetVisible    (isFile);
        m_sides[side].browse.SetVisible  (isFile);
    }

    if (IsComplete (a) && IsComplete (b) && a == b)
    {
        error = L"Both sides are the same. Choose a different disk or version for one of them.";
    }

    m_error.SetText (error);

    if (m_body != nullptr)
    {
        m_body->Relayout();
    }

    if (m_ok != nullptr)
    {
        m_ok->SetEnabled (IsComplete (a) && IsComplete (b) && error.empty());
    }

    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::OnOkClicked
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::OnOkClicked()
{
    m_sources = { ReadSide (0), ReadSide (1) };

    if (IsComplete (m_sources[0]) && IsComplete (m_sources[1]) && m_sources[0] != m_sources[1])
    {
        m_isChosen = true;
        EndDialog (IDOK);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CompareDialog::Browse
//
////////////////////////////////////////////////////////////////////////////////

void CompareDialog::Browse (int side)
{
    HRESULT                hr       = S_OK;
    Win32HostDialogs       dialogs;
    FileDialogSpec         spec;
    std::filesystem::path  chosen;
    bool                   isPicked = false;



    spec.filters = { { L"Disk images", L"*.dsk;*.do;*.po;*.nib;*.nb2;*.woz" },
                     { L"All files",   L"*.*" } };
    spec.content = FileDialogContent::Images;

    hr = dialogs.PickFileToOpen (GetHwnd(), spec, chosen, isPicked);
    CHR (hr);
    BAIL_OUT_IF (!isPicked, S_OK);

    m_sides[side].path.SetText (chosen.wstring());
    Validate();

Error:
    return;
}
