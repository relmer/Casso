#include "Pch.h"

#include "CassoExplorer/CassoExplorerNewDiskDialog.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/DiskCreateCommand.h"
#include "Machines/Apple2/Common/HfsWriter.h"
#include "Machines/Apple2/Common/PascalVolume.h"
#include "Machines/Apple2/Common/StockBootDisks.h"
#include "Ui/FileBrowseModel.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"



//  What each field takes, shown when the pointer rests on it.
static constexpr const wchar_t *  s_kpszNameTip         = L"The new image's file name. The image type's extension is added when you do not type one.";
static constexpr const wchar_t *  s_kpszDos33VolumeTip  = L"DOS 3.3: a volume number from 1 to 254. Leave it blank for 254.";
static constexpr const wchar_t *  s_kpszDos32VolumeTip  = L"DOS 3.2: a volume number from 1 to 254. Leave it blank for 254.";
static constexpr const wchar_t *  s_kpszProDosVolumeTip = L"ProDOS: up to 15 letters, digits and periods, starting with a letter. Leave it blank for NEWDISK.";
static constexpr const wchar_t *  s_kpszPascalVolumeTip = L"Apple Pascal: up to 7 characters, with no spaces or any of $ = ? , : [ ]. Leave it blank for NEWDISK.";
static constexpr const wchar_t *  s_kpszHfsVolumeTip    = L"HFS: up to 27 characters, with no colon. Leave it blank for Untitled.";
static constexpr const wchar_t *  s_kpszCustomSizeTip   = L"An HFS size from 400K to 4G, written as K, M, or G, such as 1500M.";





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::GetFormatLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerNewDiskChoices::GetFormatLabels()
{
    std::vector<std::wstring>  labels;



    for (const Choice & choice : kFormats)
    {
        labels.push_back (choice.label);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::GetContainerLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerNewDiskChoices::GetContainerLabels()
{
    std::vector<std::wstring>  labels;



    for (const Choice & choice : kContainers)
    {
        labels.push_back (choice.label);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::GetCpmSystemLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerNewDiskChoices::GetCpmSystemLabels()
{
    std::vector<std::wstring>  labels;



    for (const wchar_t * label : kCpmSystems)
    {
        labels.push_back (label);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::MakeBootSource
//
////////////////////////////////////////////////////////////////////////////////

std::string CassoExplorerNewDiskChoices::MakeBootSource (int formatIndex, int cpmSystemIndex, const std::wstring & image)
{
    if (!image.empty())
    {
        return TextEncoding::WideToNarrow (image);
    }

    return (formatIndex == kFormatCpm && cpmSystemIndex == 1) ? std::string (StockBootDisks::kpszSoftCardWord) : std::string();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::MakeRequest
//
////////////////////////////////////////////////////////////////////////////////

DiskOperations::NewDiskRequest CassoExplorerNewDiskChoices::MakeRequest (
    int                   formatIndex,
    int                   containerIndex,
    const std::wstring  & volume,
    bool                  bootable,
    int                   sizeIndex,
    const std::wstring  & customSize)
{
    DiskOperations::NewDiskRequest  request;
    int                             formats    = (int) ARRAYSIZE (kFormats);
    int                             containers = (int) ARRAYSIZE (kContainers);



    request.formatName    = kFormats[(formatIndex >= 0 && formatIndex < formats) ? formatIndex : 0].value;
    request.containerType = kContainers[(containerIndex >= 0 && containerIndex < containers) ? containerIndex : 0].value;
    request.volumeName    = TextEncoding::WideToNarrow (volume);
    request.bootable      = bootable && request.formatName != "none" && request.formatName != "dos32";
    request.sizeName      = (sizeIndex == kSizeCustom) ? TextEncoding::WideToNarrow (customSize)
                                                       : kSizes[(sizeIndex >= 0 && sizeIndex < (int) ARRAYSIZE (kSizes)) ? sizeIndex : 0].value;

    return request;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::ApplyExtension
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerNewDiskChoices::ApplyExtension (const std::wstring & name, int containerIndex)
{
    int           containers = (int) ARRAYSIZE (kContainers);
    const char  * extension  = kContainers[(containerIndex >= 0 && containerIndex < containers) ? containerIndex : 0].value;
    int           container  = 0;
    int           format     = 0;



    if (GetChoicesForExtension (name, container, format))
    {
        return name;
    }

    return name + L"." + TextEncoding::NarrowToWide (extension);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::GetChoicesForExtension
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerNewDiskChoices::GetChoicesForExtension (const std::wstring & name, int & outContainer, int & outFormat)
{
    struct Rule
    {
        const wchar_t  * extension;
        int              container;
        int              format;
    };

    static constexpr Rule  kRules[] =
    {
        { L".woz",  0, -1            },
        { L".dsk",  1, kFormatDos33  },
        { L".do",   1, kFormatDos33  },
        { L".po",   2, kFormatProDos },
        { L".nib",  3, kFormatDos33  },
        { L".nb2",  4, kFormatDos33  },
        { L".hdv",  5, kFormatProDos },
        { L".2mg",  6, kFormatProDos },
        { L".dc42", 7, kFormatProDos },
        { L".d13",  8, kFormatDos32  },
        { L".app",  9, kFormatDos33  },
    };

    size_t  dot = name.rfind (L'.');



    if (dot == std::wstring::npos)
    {
        return false;
    }

    for (const Rule & rule : kRules)
    {
        if (_wcsicmp (name.c_str() + dot, rule.extension) == 0)
        {
            outContainer = rule.container;
            outFormat    = rule.format;
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::ValidateFileName
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerNewDiskChoices::ValidateFileName (const std::wstring & name, int containerIndex, const std::function<bool (const std::wstring &)> & exists)
{
    std::wstring  error;



    if (name.empty())
    {
        error = L"Enter a file name.";
    }
    else if (!FileBrowseModel::IsValidFileName (name))
    {
        error = L"A file name cannot contain \\ / : * ? \" < > |, end in a period or a space, or be a name Windows reserves.";
    }
    else if (exists && exists (ApplyExtension (name, containerIndex)))
    {
        error = L"A file with this name is already in this folder.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::ValidateVolume
//
//  Blank takes the runner's default for the format. A DOS 3.3 volume is a
//  number from 1 to 254; a ProDOS volume is a name of up to 15 letters, digits
//  and periods, starting with a letter, matched without regard to case. An
//  Apple Pascal volume is a name of up to 7 characters, and an HFS volume a
//  name of up to 27 Mac OS Roman characters with no colon. CP/M and an
//  unformatted image have no volume.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerNewDiskChoices::ValidateVolume (int formatIndex, const std::wstring & volume)
{
    std::wstring  error;
    bool          digits = true;
    bool          name   = true;
    size_t        i      = 0;
    long          number = 0;



    if (volume.empty() || formatIndex == kFormatNone || formatIndex == kFormatCpm)
    {
        return error;
    }

    if (formatIndex == kFormatPascal)
    {
        return PascalVolume::IsValidVolumeName (TextEncoding::WideToNarrow (volume))
             ? error
             : std::wstring (L"Use up to 7 characters, with no spaces or any of $ = ? , : [ ], or leave it blank for NEWDISK.");
    }

    if (formatIndex == kFormatHfs)
    {
        return HfsWriter::IsValidVolumeName (TextEncoding::WideToUtf8 (volume))
             ? error
             : std::wstring (L"Use up to 27 characters, with no colon, or leave it blank for Untitled.");
    }

    for (i = 0; i < volume.size(); i++)
    {
        wchar_t  c        = volume[i];
        bool     isLetter = (c >= L'A' && c <= L'Z') || (c >= L'a' && c <= L'z');
        bool     isDigit  = (c >= L'0' && c <= L'9');

        digits = digits && isDigit;
        name   = name   && (isLetter || (i > 0 && (isDigit || c == L'.')));
    }

    if (formatIndex == kFormatDos33 || formatIndex == kFormatDos32)
    {
        number = (digits && volume.size() <= kMaxDos33VolumeLength) ? wcstol (volume.c_str(), nullptr, 10) : 0;

        if (number < 1 || number > 254)
        {
            error = L"Enter a volume number from 1 to 254, or leave it blank for 254.";
        }
    }
    else if (!name || volume.size() > kMaxProDosVolumeLength)
    {
        error = L"Use up to 15 letters, digits and periods, starting with a letter, or leave it blank for NEWDISK.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::ValidateSize
//
//  A disk larger than 140K, and any hard disk, 2IMG or Disk Copy 4.2 image, is
//  a ProDOS or HFS volume; a large one is written in a container with blocks
//  in order, and a Disk Copy 4.2 image is 400K, 720K, 800K or 1.44 MB. An HFS
//  volume is 400K or larger, and only HFS goes past 32 MB, in a .hdv or a .2mg image under 4 GB.
//  DOS 3.2 and the 13-sector image go together.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring CassoExplorerNewDiskChoices::ValidateSize (int formatIndex, int containerIndex, int sizeIndex, const std::wstring & customSize)
{
    constexpr uint32_t  k140KBlocks      = 280;
    constexpr uint32_t  k400KBlocks      = 800;
    constexpr uint32_t  k720KBlocks      = 1440;
    constexpr uint32_t  k800KBlocks      = 1600;
    constexpr uint32_t  k1440KBlocks     = 2880;
    constexpr uint32_t  kProDosMaxBlocks = 65535;
    constexpr uint64_t  kBlockBytes      = 512;



    int           containers = (int) ARRAYSIZE (kContainers);
    std::string   container  = kContainers[(containerIndex >= 0 && containerIndex < containers) ? containerIndex : 0].value;
    bool          isLarge    = sizeIndex > 0;
    bool          isCustom   = sizeIndex == kSizeCustom;
    bool          blockOnly  = container == "hdv" || container == "2mg" || container == "dc42";
    std::string   sizeName   = isCustom ? TextEncoding::WideToNarrow (customSize) : std::string (kSizes[(sizeIndex >= 0 && sizeIndex <= kSizeCustom) ? sizeIndex : 0].value);
    uint32_t      blocks     = k140KBlocks;
    bool          typed      = !isCustom || !sizeName.empty();
    bool          parsed     = !isLarge || (typed && DiskCreateCommand::TryParseHfsSize (sizeName, blocks));
    std::wstring  error;



    if (isCustom && formatIndex != kFormatHfs)
    {
        error = L"Only an HFS volume takes a custom size.";
    }
    else if (!parsed)
    {
        error = L"An HFS size is 400K to 4G, written as K, M, or G, such as 1500M.";
    }
    else if (container == "d13" && formatIndex != kFormatDos32)
    {
        error = L"A .d13 image is a DOS 3.2 disk.";
    }
    else if (formatIndex == kFormatDos32 && container != "d13" && container != "app")
    {
        error = L"A DOS 3.2 disk is written as a .d13 or .app image.";
    }
    else if (isLarge && formatIndex == kFormatDos32)
    {
        error = L"A DOS 3.2 disk cannot be larger than a 5.25\" disk.";
    }
    else if (!isLarge && formatIndex == kFormatHfs)
    {
        error = L"An HFS volume is 400K or larger.";
    }
    else if ((isLarge || blockOnly) && !IsProDosFamily (formatIndex) && formatIndex != kFormatHfs)
    {
        error = L"Disks larger than 140K, and hard disk, 2IMG and Disk Copy 4.2 images, are ProDOS or HFS volumes.";
    }
    else if (blocks > kProDosMaxBlocks && formatIndex != kFormatHfs)
    {
        error = L"A ProDOS volume is 32 MB or smaller. Larger sizes are for HFS.";
    }
    else if (isLarge && !blockOnly && container != "po")
    {
        error = L"A disk larger than 140K is written as a .po, .hdv, .2mg or .dc42 image.";
    }
    else if (container == "dc42" && blocks != k400KBlocks && blocks != k720KBlocks && blocks != k800KBlocks && blocks != k1440KBlocks)
    {
        error = L"A Disk Copy 4.2 image is a 400K, 720K, 800K or 1.44 MB disk.";
    }
    else if (blocks > kProDosMaxBlocks && container != "hdv" && container != "2mg")
    {
        error = L"A volume over 32 MB is written as a .hdv or .2mg image.";
    }
    else if (container == "2mg" && (uint64_t) blocks * kBlockBytes > UINT32_MAX)
    {
        error = L"A .2mg image is smaller than 4 GB. Use .hdv for a 4 GB volume.";
    }

    return error;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::GetSizeLabels
//
////////////////////////////////////////////////////////////////////////////////

std::vector<std::wstring> CassoExplorerNewDiskChoices::GetSizeLabels()
{
    std::vector<std::wstring>  labels;



    for (const Choice & choice : kSizes)
    {
        labels.push_back (choice.label);
    }

    return labels;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::IsProDosFamily
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerNewDiskChoices::IsProDosFamily (int formatIndex)
{
    return formatIndex == kFormatProDos || formatIndex == kFormatSos || formatIndex == kFormatProDosSos;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskChoices::GetVolumeMaxLength
//
////////////////////////////////////////////////////////////////////////////////

size_t CassoExplorerNewDiskChoices::GetVolumeMaxLength (int formatIndex)
{
    return IsProDosFamily (formatIndex)   ? kMaxProDosVolumeLength
         : (formatIndex == kFormatPascal) ? kMaxPascalVolumeLength
         : (formatIndex == kFormatHfs)    ? kMaxHfsVolumeLength
                                          : kMaxDos33VolumeLength;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskPanel::Init (const Children & children, bool showNameRows)
{
    m_kids         = children;
    m_showNameRows = showNameRows;

    if (children.fileLabel != nullptr && children.fileName != nullptr && !showNameRows)
    {
        Adopt (*children.fileLabel);
        Adopt (*children.fileName);
    }

    Adopt (*children.nameLabel);
    Adopt (*children.name);
    Adopt (*children.nameError);
    Adopt (*children.containerLabel);
    Adopt (*children.container);
    Adopt (*children.formatLabel);
    Adopt (*children.format);
    Adopt (*children.sizeLabel);
    Adopt (*children.size);
    Adopt (*children.customLabel);
    Adopt (*children.custom);
    Adopt (*children.sizeError);
    Adopt (*children.volumeLabel);
    Adopt (*children.volume);
    Adopt (*children.volumeError);
    Adopt (*children.bootable);
    Adopt (*children.systemLabel);
    Adopt (*children.system);
    Adopt (*children.imageLabel);
    Adopt (*children.image);

    children.nameLabel->SetVisible (showNameRows);
    children.name->SetVisible (showNameRows);
    children.nameError->SetVisible (showNameRows);
    children.containerLabel->SetVisible (showNameRows);
    children.container->SetVisible (showNameRows);
    children.sizeLabel->SetVisible (showNameRows);
    children.size->SetVisible (showNameRows);
    children.customLabel->SetVisible (false);
    children.custom->SetVisible (false);
    children.sizeError->SetVisible (showNameRows);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskPanel::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  used = 0;



    SetBounds (boundsDip);
    m_scaler = scaler;

    used = ArrangeRows (boundsDip, scaler, true);
    IGNORE_RETURN_VALUE (used, 0);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel::ArrangeRows
//
//  An error sits under its field and pushes the rows below down by its own
//  height; with no error it takes no room, so a cleared error gives the space
//  back.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerNewDiskPanel::ArrangeRows (const RECT & bounds, const DxuiDpiScaler & scaler, bool place) const
{
    int  row    = scaler.ToPx (ExplorerMetrics::kFormRowHeightDip);
    int  gap    = scaler.ToPx (ExplorerMetrics::kFormRowGapDip);
    int  label  = scaler.ToPx (kLabelWidthDip);
    int  y      = bounds.top;
    int  fieldX = bounds.left + label;
    int  fieldW = (std::max) ((int) bounds.right - fieldX, 1);
    int  err    = 0;
    int  errTop = scaler.ToPx (ExplorerMetrics::kFormErrorTopDip);



    if (!m_showNameRows && m_kids.fileLabel != nullptr && m_kids.fileName != nullptr)
    {
        if (place)
        {
            m_kids.fileLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
            m_kids.fileName->Layout  (RECT { fieldX, y, bounds.right, y + row }, scaler);
        }

        y += row + gap;
    }

    if (m_showNameRows)
    {
        if (place)
        {
            m_kids.nameLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
            m_kids.name->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
        }

        y  += row;
        err = GetErrorHeightPx (*m_kids.nameError, fieldW, scaler);
        y  += (err > 0) ? errTop : 0;

        if (place)
        {
            m_kids.nameError->Layout (RECT { fieldX, y, bounds.right, y + err }, scaler);
        }

        y += err + gap;

        if (place)
        {
            m_kids.containerLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
            m_kids.container->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
        }

        y += row + gap;
    }

    if (place)
    {
        m_kids.formatLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
        m_kids.format->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
    }

    y += row + gap;

    if (m_showNameRows)
    {
        if (place)
        {
            m_kids.sizeLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
            m_kids.size->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
        }

        y += row;

        if (m_kids.custom->IsVisible())
        {
            y += gap;

            if (place)
            {
                m_kids.customLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
                m_kids.custom->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
            }

            y += row;
        }

        err = GetErrorHeightPx (*m_kids.sizeError, fieldW, scaler);
        y  += (err > 0) ? errTop : 0;

        if (place)
        {
            m_kids.sizeError->Layout (RECT { fieldX, y, bounds.right, y + err }, scaler);
        }

        y += err + gap;
    }

    if (place)
    {
        m_kids.volumeLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
        m_kids.volume->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
    }

    y  += row;
    err = GetErrorHeightPx (*m_kids.volumeError, fieldW, scaler);
    y  += (err > 0) ? errTop : 0;

    if (place)
    {
        m_kids.volumeError->Layout (RECT { fieldX, y, bounds.right, y + err }, scaler);
    }

    y += err + gap;

    if (place)
    {
        m_kids.bootable->Layout (RECT { fieldX, y, bounds.right, y + row }, scaler);
    }

    y += row + gap;

    if (place)
    {
        m_kids.systemLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
        m_kids.system->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
    }

    y += row + gap;

    if (place)
    {
        m_kids.imageLabel->Layout (RECT { bounds.left, y, fieldX, y + row }, scaler);
        m_kids.image->Layout      (RECT { fieldX, y, bounds.right, y + row }, scaler);
    }

    y += row;

    return y - bounds.top;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel::GetErrorHeightPx
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerNewDiskPanel::GetErrorHeightPx (const DxuiFieldError & error, int widthPx, const DxuiDpiScaler & scaler) const
{
    if (!error.HasError())
    {
        return 0;
    }

    if (m_text == nullptr || m_theme == nullptr)
    {
        return scaler.ToPx (ExplorerMetrics::kFormErrorHeightDip);
    }

    return error.GetHeightPx (*m_text, *m_theme, scaler, widthPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel::OnMouse
//
//  The open dropdowns first, since their lists reach over the rows below;
//  a press that lands takes focus to the field it hit.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerNewDiskPanel::OnMouse (const DxuiMouseEvent & ev)
{
    IDxuiControl *  fields[] = { m_kids.container, m_kids.format, m_kids.size, m_kids.system, m_kids.name, m_kids.custom, m_kids.volume, m_kids.bootable, m_kids.image };
    bool            handled  = false;



    if (ev.kind == DxuiMouseEventKind::Move)
    {
        UpdateTooltip (ev.positionDip.x, ev.positionDip.y);
    }
    else if (ev.kind == DxuiMouseEventKind::Down && m_tips != nullptr)
    {
        m_tips->OnPress();
    }

    for (IDxuiControl * field : fields)
    {
        if (!field->IsVisible())
        {
            continue;
        }

        handled = field->OnMouse (ev);

        if (handled)
        {
            if (ev.kind == DxuiMouseEventKind::Down && m_onPressed)
            {
                m_onPressed (field);
            }

            break;
        }
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskPanel::UpdateTooltip
//
//  Over a field, the tip of what it takes; anywhere else, no tip.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskPanel::UpdateTooltip (int x, int y)
{
    IDxuiControl *  fields[] = { m_kids.name, m_kids.container, m_kids.format, m_kids.size, m_kids.custom, m_kids.volume, m_kids.bootable, m_kids.system, m_kids.image };
    int64_t         now      = (int64_t) GetTickCount64();
    POINT           pt       = { x, y };
    DxuiTip         tip;



    if (m_tips == nullptr || !m_tipFor)
    {
        return;
    }

    for (IDxuiControl * field : fields)
    {
        field->SetTip (m_tipFor (field));

        if (field->TryGetTip (pt, tip))
        {
            m_tips->Show (tip, pt, now);
            return;
        }
    }

    m_tips->Hide (now);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::OnCreate
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskDialog::OnCreate()
{
    CassoExplorerNewDiskPanel::Children  kids;



    for (DxuiLabel * label : { &m_nameLabel, &m_containerLabel, &m_formatLabel, &m_sizeLabel, &m_customLabel, &m_volumeLabel, &m_fileLabel, &m_fileName, &m_systemLabel, &m_imageLabel })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormLabel);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Center);
    }

    m_nameLabel.SetText      (L"File name:");
    m_containerLabel.SetText (L"Image type:");
    m_formatLabel.SetText    (L"Format:");
    m_sizeLabel.SetText      (L"Size:");
    m_customLabel.SetText    (L"Custom size:");
    m_volumeLabel.SetText    (L"Volume:");
    m_fileLabel.SetText      (m_appleDrive ? L"Drive:" : L"File:");
    m_systemLabel.SetText    (L"CP/M system:");
    m_imageLabel.SetText     (L"Boot disk image:");

    //  The volume and the boot disk image may be left empty; the name may not.
    m_nameLabel.SetRequired (true);

    m_fileName.SetText       (m_target);

    for (DxuiTextInput * input : { &m_name, &m_custom, &m_volume, &m_image })
    {
        input->SetTheme        (m_theme);
        input->SetHwnd         (GetHwnd());
        input->SetTextRenderer (GetTextRenderer());
        input->SetOnChange     ([this] (const std::wstring &) { Revalidate(); });
    }

    //  An extension typed on the name picks the container and format to match.
    m_name.SetOnChange ([this] (const std::wstring & text)
    {
        FollowTypedExtension (text);
        Revalidate();
    });

    //  Typing stops at each field's limit rather than being refused afterward.
    m_name.SetMaxLength   (CassoExplorerNewDiskChoices::kMaxFileNameLength);
    m_volume.SetMaxLength (CassoExplorerNewDiskChoices::GetVolumeMaxLength (m_formatIndex));

    //  The default name starts selected, so typing replaces it.
    m_name.SetText   (L"New Disk");
    m_name.SelectAll();

    m_container.SetPopupHost (GetPopupHost());
    m_container.SetItems     (CassoExplorerNewDiskChoices::GetContainerLabels());
    m_container.SetSelected  (m_containerIndex);
    m_container.SetSelect    ([this] (int) { Revalidate(); });

    m_format.SetPopupHost (GetPopupHost());
    m_format.SetItems     (CassoExplorerNewDiskChoices::GetFormatLabels());
    m_format.SetSelected  (m_formatIndex);
    m_format.SetSelect    ([this] (int index)
    {
        size_t  limit = CassoExplorerNewDiskChoices::GetVolumeMaxLength (index);

        m_volume.SetMaxLength (limit);

        if (m_volume.GetText().size() > limit)
        {
            m_volume.SetText (m_volume.GetText().substr (0, limit));
        }

        Revalidate();
    });

    m_size.SetPopupHost (GetPopupHost());
    m_size.SetItems     (CassoExplorerNewDiskChoices::GetSizeLabels());
    m_size.SetSelected  (m_sizeIndex);
    m_size.SetSelect    ([this] (int) { Revalidate(); });

    m_bootable.SetSingleLineLabel (true);
    m_bootable.SetOnChange ([this] (bool) { Revalidate(); });

    m_system.SetPopupHost (GetPopupHost());
    m_system.SetItems     (CassoExplorerNewDiskChoices::GetCpmSystemLabels());
    m_system.SetSelected  (0);

    m_image.SetPlaceholder (L"The stock boot disk");

    m_custom.SetPlaceholder (L"1500M");
    m_custom.SetMaxLength   (CassoExplorerNewDiskChoices::kMaxCustomSizeLength);

    kids.nameLabel      = &m_nameLabel;
    kids.name           = &m_name;
    kids.nameError      = &m_nameError;
    kids.containerLabel = &m_containerLabel;
    kids.container      = &m_container;
    kids.formatLabel    = &m_formatLabel;
    kids.format         = &m_format;
    kids.sizeLabel      = &m_sizeLabel;
    kids.size           = &m_size;
    kids.customLabel    = &m_customLabel;
    kids.custom         = &m_custom;
    kids.sizeError      = &m_sizeError;
    kids.volumeLabel    = &m_volumeLabel;
    kids.volume         = &m_volume;
    kids.volumeError    = &m_volumeError;
    kids.bootable       = &m_bootable;
    kids.systemLabel    = &m_systemLabel;
    kids.system         = &m_system;
    kids.imageLabel     = &m_imageLabel;
    kids.image          = &m_image;
    kids.fileLabel      = &m_fileLabel;
    kids.fileName       = &m_fileName;

    m_body = CreateDialogContent<CassoExplorerNewDiskPanel>();
    m_body->Init (kids, !m_formatMode);
    m_body->SetMeasure (GetTextRenderer(), m_theme);
    m_body->SetOnChildPressed ([this] (IDxuiControl * child) { FocusControl (child); });

    m_tooltip.SetPopupHost (GetPopupHost());

    if (m_theme != nullptr)
    {
        m_tooltip.SetTheme (*m_theme);
    }

    m_body->SetTips (&m_tips, [this] (IDxuiControl * field) -> std::wstring
    {
        std::wstring  tip;

        if (field == &m_name)
        {
            tip = s_kpszNameTip;
        }
        else if (field == &m_custom)
        {
            tip = s_kpszCustomSizeTip;
        }
        else if (field == &m_volume)
        {
            int  format = m_format.GetSelectedIndex();

            tip = CassoExplorerNewDiskChoices::IsProDosFamily (format) ? s_kpszProDosVolumeTip
                : (format == CassoExplorerNewDiskChoices::kFormatPascal) ? s_kpszPascalVolumeTip
                : (format == CassoExplorerNewDiskChoices::kFormatDos32)  ? s_kpszDos32VolumeTip
                : (format == CassoExplorerNewDiskChoices::kFormatHfs)    ? s_kpszHfsVolumeTip
                                                                         : s_kpszDos33VolumeTip;
        }

        return tip;
    });

    m_ok = AddDialogButton (m_formatMode ? L"Format" : L"Create", IDOK);
    AddDialogButton (L"Cancel", IDCANCEL);

    m_ok->SetOnClick ([this]()
    {
        m_outcome.confirmed = true;
        m_outcome.fileName  = CassoExplorerNewDiskChoices::ApplyExtension (m_name.GetText(), m_container.GetSelectedIndex());
        m_outcome.request   = CassoExplorerNewDiskChoices::MakeRequest (m_format.GetSelectedIndex(), m_container.GetSelectedIndex(),
                                                                  m_volume.GetText(), m_bootable.IsChecked(),
                                                                  m_formatMode ? 0 : m_size.GetSelectedIndex(), m_custom.GetText());
        m_outcome.request.bootableFrom = m_outcome.request.bootable
                                       ? CassoExplorerNewDiskChoices::MakeBootSource (m_format.GetSelectedIndex(), m_system.GetSelectedIndex(), m_image.GetText())
                                       : std::string();
        EndDialog (IDOK);
    });

    //  The rules are the core's; the checking, the messages under the fields
    //  and the held-back button are the library's.
    m_validator.AddField ([this]()
    {
        return m_formatMode ? std::wstring()
                            : CassoExplorerNewDiskChoices::ValidateFileName (m_name.GetText(), m_container.GetSelectedIndex(), m_exists);
    }, &m_nameError);

    m_validator.AddField ([this]()
    {
        return CassoExplorerNewDiskChoices::ValidateVolume (m_format.GetSelectedIndex(), m_volume.GetText());
    }, &m_volumeError);

    m_validator.AddField ([this]()
    {
        return m_formatMode ? std::wstring()
                            : CassoExplorerNewDiskChoices::ValidateSize (m_format.GetSelectedIndex(), m_container.GetSelectedIndex(), m_size.GetSelectedIndex(),
                                                                                      m_custom.GetText());
    }, &m_sizeError);

    m_validator.SetConfirmButton (m_ok);

    //  The tooltip opens and closes on a timer the dialog keeps, which also
    //  fits the window to its rows once they are first laid out.
    SetDialogTickIntervalMs (50);

    Revalidate();

    SetInitialFocus (m_formatMode ? (IDxuiControl *) &m_format : (IDxuiControl *) &m_name);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

CassoExplorerNewDiskDialog::Outcome CassoExplorerNewDiskDialog::Ask (HWND owner, const IDxuiTheme * theme, bool formatMode, const ExistsFn & exists,
                                                                     int formatIndex, const std::wstring & target, bool appleDrive,
                                                                     int containerIndex, int sizeIndex)
{
    HRESULT                     hr     = S_OK;
    CassoExplorerNewDiskDialog  dialog;
    DxuiWindow::CreateParams    params;
    int                         rows   = formatMode ? 6 : 8;



    dialog.m_theme      = theme;
    dialog.m_formatMode = formatMode;
    dialog.m_exists     = exists;
    dialog.m_formatIndex = formatIndex;
    dialog.m_target      = target;
    dialog.m_appleDrive  = appleDrive;
    dialog.m_containerIndex = containerIndex;
    dialog.m_sizeIndex      = sizeIndex;

    params.title                    = appleDrive ? L"Format disk" : formatMode ? L"Format disk image" : L"New disk image";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { 460, 130 + rows * (ExplorerMetrics::kFormRowHeightDip + ExplorerMetrics::kFormRowGapDip) };
    params.resizable                = false;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return Outcome();
    }

    dialog.SetTheme (theme);
    dialog.FitBeforeShowing();
    dialog.ShowModalDialog (IDOK);

    //  Its popup goes back to this dialog's pool before the dialog closes it.
    dialog.m_tooltip.HideImmediate();

    return dialog.m_outcome;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::Revalidate
//
//  Run on every change to any field. A format with no volume takes the volume
//  row out of use, and it looks it, rather than checking what it holds.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskDialog::Revalidate()
{
    int   format    = m_format.GetSelectedIndex();
    bool  hasVolume = format != CassoExplorerNewDiskChoices::kFormatNone && format != CassoExplorerNewDiskChoices::kFormatCpm;
    bool  hasName   = CassoExplorerNewDiskChoices::IsProDosFamily (format) || format == CassoExplorerNewDiskChoices::kFormatPascal;
    bool  isCustom  = m_size.GetSelectedIndex() == CassoExplorerNewDiskChoices::kSizeCustom;
    bool  valid     = false;



    m_volumeLabel.SetEnabled (hasVolume);
    m_volume.SetEnabled      (hasVolume);
    m_volume.SetPlaceholder  (hasName                                                ? L"NEWDISK"
                            : (format == CassoExplorerNewDiskChoices::kFormatHfs)    ? L"Untitled"
                            : (format == CassoExplorerNewDiskChoices::kFormatDos33)  ? L"254"
                            : (format == CassoExplorerNewDiskChoices::kFormatDos32)  ? L"254"
                                                                                : L"");

    m_systemLabel.SetEnabled (m_bootable.IsChecked() && format == CassoExplorerNewDiskChoices::kFormatCpm);
    m_system.SetEnabled      (m_bootable.IsChecked() && format == CassoExplorerNewDiskChoices::kFormatCpm);
    m_imageLabel.SetEnabled  (m_bootable.IsChecked());
    m_image.SetEnabled       (m_bootable.IsChecked());

    m_customLabel.SetVisible (!m_formatMode && isCustom);
    m_custom.SetVisible      (!m_formatMode && isCustom);

    valid = m_validator.Revalidate();
    IGNORE_RETURN_VALUE (valid, true);

    FitToContent();
    Invalidate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::FollowTypedExtension
//
//  Only a change of extension moves the lists, so a container or format the
//  user picks afterward stays picked while the rest of the name is typed.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskDialog::FollowTypedExtension (const std::wstring & name)
{
    size_t        dot       = name.rfind (L'.');
    std::wstring  extension = (dot == std::wstring::npos) ? std::wstring() : name.substr (dot);
    int           container = 0;
    int           format    = -1;
    size_t        limit     = 0;



    if (_wcsicmp (extension.c_str(), m_typedExtension.c_str()) == 0)
    {
        return;
    }

    m_typedExtension = extension;

    if (!CassoExplorerNewDiskChoices::GetChoicesForExtension (name, container, format))
    {
        return;
    }

    m_container.SetSelected (container);

    if (format >= 0)
    {
        m_format.SetSelected (format);

        limit = CassoExplorerNewDiskChoices::GetVolumeMaxLength (format);
        m_volume.SetMaxLength (limit);

        if (m_volume.GetText().size() > limit)
        {
            m_volume.SetText (m_volume.GetText().substr (0, limit));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::FitToContent
//
//  The buttons are anchored to the window's bottom, so the window itself grows
//  or shrinks to keep them just under the rows. Nothing happens before the rows
//  have been laid out once, since until then there is nothing to measure.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskDialog::FitToContent()
{
    RECT  content = {};
    RECT  window  = {};
    int   delta   = 0;



    if (m_body == nullptr || GetHwnd() == nullptr)
    {
        return;
    }

    content = m_body->GetBounds();

    if (content.bottom <= content.top || content.right <= content.left)
    {
        return;
    }

    delta = m_body->GetRequiredHeightPx() - (int) (content.bottom - content.top);

    if (delta != 0 && GetWindowRect (GetHwnd(), &window))
    {
        SetWindowPos (GetHwnd(), nullptr, 0, 0, window.right - window.left, window.bottom - window.top + delta,
                      SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::FitBeforeShowing
//
//  The rows are laid out and the window fitted to them while it is still
//  hidden, so it opens at its size rather than jumping to it once shown. The
//  window was centered on its owner at the size it was made, so it moves by
//  half the change to stay centered.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskDialog::FitBeforeShowing()
{
    RECT  client = {};
    RECT  before = {};
    RECT  after  = {};
    int   grown  = 0;



    if (GetHwnd() == nullptr || !GetClientRect (GetHwnd(), &client) || !GetWindowRect (GetHwnd(), &before))
    {
        return;
    }

    SendMessageW (GetHwnd(), WM_SIZE, SIZE_RESTORED, MAKELPARAM (client.right, client.bottom));
    FitToContent();

    if (GetWindowRect (GetHwnd(), &after))
    {
        grown = (after.bottom - after.top) - (before.bottom - before.top);

        SetWindowPos (GetHwnd(), nullptr, after.left, after.top - grown / 2, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerNewDiskDialog::OnDialogTick
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerNewDiskDialog::OnDialogTick()
{
    m_tooltip.Tick ((int64_t) GetTickCount64());

    if (!m_fitted && m_body != nullptr && m_body->GetBounds().bottom > m_body->GetBounds().top)
    {
        m_fitted = true;
        FitToContent();
    }
}
