#include "Pch.h"

#include "CassoExplorer/CassoExplorerOptionsDialog.h"
#include "Config/CrtPresets.h"
#include "Core/TextEncoding.h"
#include "Config/CrtResolver.h"
#include "Ui/Settings/DisplayPage.h"
#include "CassoExplorer/Window/ExplorerTextStyles.h"
#include "CassoExplorer/Window/ExplorerMetrics.h"




static constexpr int  s_kSheetWidthDip  = 720;   // Casso's own Settings sheet's width, which the Display page is laid out for
static constexpr int  s_kSheetHeightDip = 700;
static constexpr int  s_kSheetMinHeight = 320;
static constexpr UINT s_kSlideTickMs    = 16;    // the tick rate while a control slides





struct FullSendFormat
{
    const wchar_t  * label;
    const wchar_t  * car;
    const char     * extension;
};

//  A 3.5-inch disk's types, in the order of FullSendProtectionChoices::blocksAs2mg:
//  .2mg first.
static constexpr FullSendFormat  s_kBlockFormats[] =
{
    { L".2mg: ProDOS-order blocks after a header that records the disk's size and write-protect",
      L"The Honda Odyssey of disk image formats. It hauls six 5.25-inch disks' worth of stuff, has all the creature comforts, and still fits in a compact parking space.",      ".2mg" },
    { L".po: The same blocks with no header, for tools that won't open a .2mg",
      L"Vinyl seats, AM radio, and no A/C. It's a Ford Aerostar, but hey, it's paid off and it hauls just as many disks as your smug neighbor's Odyssey.",                     ".po"  },
};

//  The common types first, then the rest under a heading. The first
//  CassoExplorerFullSendPage::kCommonFormatCount entries are the common ones.
//  Each type's second line is the car it would be.
static constexpr const wchar_t *  s_kEsotericaHeading = L"Esoterica, for the disk image format enthusiast";

static constexpr FullSendFormat  s_kFullSendFormats[] =
{
    { L"Automatic: .po for ProDOS and Pascal disks, .dsk for everything else",
      L"A beige Camry on cruise control. Always arrives, and nobody remembers the trip.",                                                                       ""     },
    { L".dsk: DOS-order sectors, the type every emulator opens",
      L"A '94 Civic with 400,000 miles on it. Every mechanic on Earth has parts for it.",                                                                       ".dsk" },
    { L".woz: A faithful copy of the physical layout of the original disk's tracks and sectors",
      L"A Cybertruck loaded with metadata in the frunk and room for flux data in the bed. No FSD.",                                                             ".woz" },
    { L".do: The same bytes as .dsk, with an extension that settles the sector-order debate",
      L"That same Civic, with aftermarket faux Acura badges. Same engine, better standing at the car show.",                                                    ".do"  },
    { L".po: ProDOS-order sectors, even for a DOS 3.3 disk, if that's your thing",
      L"A right-hand-drive import in Ohio. Everything works, but the drive-through window is on the wrong side. Passing mailmen give you a nod of respect.",    ".po"  },
    { L".nib: Nibbles, padded past a real track's length",
      L"A Saab 900 Turbo. The key goes in the floor between the seats, and its driver will explain why, whether you want him to or not.",                       ".nib" },
    { L".nb2: Nibbles, closer to a real track. For when .nib is too mainstream",
      L"A Pontiac Aztek. A beak only a mother could love, and a tent in the back for when family and friends abandon you due to your automotive proclivities.", ".nb2" },
    { L".app: Nibbles at each track's real length, from a PC that thought it was an Apple II",
      L"An AMC Pacer. A fishbowl on wheels, with an Apple II rocking out inside a PC. Party on.",                                                               ".app" },
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerFullSendPage::GetFormatFilters
//
//  The format list as a save picker's types, grouped as on the page, with
//  each type's car as its note. Automatic lists the types it can save.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<FileDialogFilter> CassoExplorerFullSendPage::GetFormatFilters()
{
    std::vector<FileDialogFilter>  filters;



    for (size_t i = 0; i < std::size (s_kFullSendFormats); i++)
    {
        FileDialogFilter  filter;

        filter.name    = s_kFullSendFormats[i].label;
        filter.note    = s_kFullSendFormats[i].car;
        filter.pattern = (*s_kFullSendFormats[i].extension == '\0') ? std::wstring (L"*.dsk;*.po;*.woz") : L"*" + TextEncoding::NarrowToWide (s_kFullSendFormats[i].extension);
        filter.heading = (i == kCommonFormatCount) ? std::wstring (s_kEsotericaHeading) : std::wstring();

        filters.push_back (filter);
    }

    return filters;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerGeneralPage::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerGeneralPage::Init (DxuiLabel & previewNote, DxuiCheckbox & autoPreview, DxuiCheckbox & enterExpands, DxuiCheckbox & registration, DxuiCheckbox & rawCopyMenu,
                                     DxuiCheckbox & autoThumbnails, DxuiCheckbox & folderThumbnails)
{
    m_previewNote  = &previewNote;
    m_autoPreview  = &autoPreview;
    m_enterExpands = &enterExpands;
    m_register     = &registration;
    m_rawCopyMenu  = &rawCopyMenu;
    m_thumbnails   = &autoThumbnails;
    m_folderThumbs = &folderThumbnails;

    Adopt (previewNote);
    Adopt (autoPreview);
    Adopt (enterExpands);
    Adopt (registration);
    Adopt (rawCopyMenu);
    Adopt (autoThumbnails);
    Adopt (folderThumbnails);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerGeneralPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerGeneralPage::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  fieldH       = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int  groupGap     = scaler.ToPx (kGroupGapDip);
    int  previewEnd   = boundsDip.top + fieldH;
    int  noteTop      = previewEnd;
    int  noteBottom   = noteTop + scaler.ToPx (kNoteHeightDip);
    int  enterTop     = noteBottom;
    int  enterEnd     = enterTop + fieldH;
    int  registerTop  = enterEnd + groupGap;
    int  registerEnd  = registerTop + fieldH;
    int  rawCopyTop   = registerEnd;
    int  rawCopyEnd   = rawCopyTop + fieldH;
    int  thumbsTop    = rawCopyEnd + groupGap;
    int  thumbsEnd    = thumbsTop + fieldH;
    int  foldersTop   = thumbsEnd;
    int  foldersEnd   = foldersTop + fieldH;
    int  walkTop      = foldersEnd + groupGap;
    int  walkEnd      = walkTop + fieldH;
    int  resetTop     = walkEnd;
    int  resetEnd     = resetTop + fieldH;
    int  devTop       = resetEnd + groupGap;
    int  devEnd       = devTop + fieldH;



    SetBounds (boundsDip);

    m_autoPreview->Layout (RECT { boundsDip.left, boundsDip.top, boundsDip.right, previewEnd }, scaler);
    m_previewNote->Layout (RECT { boundsDip.left + scaler.ToPx (kNoteIndentDip), noteTop, boundsDip.right, noteBottom }, scaler);
    m_enterExpands->Layout (RECT { boundsDip.left, enterTop, boundsDip.right, enterEnd }, scaler);
    m_register->Layout    (RECT { boundsDip.left, registerTop, boundsDip.right, registerEnd }, scaler);
    m_rawCopyMenu->Layout (RECT { boundsDip.left, rawCopyTop, boundsDip.right, rawCopyEnd }, scaler);
    m_thumbnails->Layout  (RECT { boundsDip.left, thumbsTop, boundsDip.right, thumbsEnd }, scaler);
    m_folderThumbs->Layout (RECT { boundsDip.left + scaler.ToPx (kNoteIndentDip), foldersTop, boundsDip.right, foldersEnd }, scaler);
    m_walkthroughs->Layout (RECT { boundsDip.left, walkTop, boundsDip.right, walkEnd }, scaler);
    m_resetTopics->Layout  (RECT { boundsDip.left + scaler.ToPx (kNoteIndentDip), resetTop,
                                   boundsDip.left + scaler.ToPx (kNoteIndentDip) + scaler.ToPx (DxuiButtonRow::GetWidthForLabel (m_resetTopics->GetAccessibleName())), resetEnd }, scaler);

    if (m_devRegister != nullptr)
    {
        m_devRegister->Layout (RECT { boundsDip.left, devTop, boundsDip.left + scaler.ToPx (DxuiButtonRow::GetWidthForLabel (m_devRegister->GetAccessibleName())), devEnd }, scaler);
    }

    SetContentHeightPx (((m_devRegister != nullptr) ? devEnd : resetEnd) - boundsDip.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerGeneralPage::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerGeneralPage::OnMouse (const DxuiMouseEvent & ev)
{
    return m_autoPreview->OnMouse (ev) || m_enterExpands->OnMouse (ev) || m_register->OnMouse (ev) || m_rawCopyMenu->OnMouse (ev) || m_thumbnails->OnMouse (ev)
        || m_folderThumbs->OnMouse (ev) || m_walkthroughs->OnMouse (ev) || m_resetTopics->OnMouse (ev) || (m_devRegister != nullptr && m_devRegister->OnMouse (ev));
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerHostNamesPage::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerHostNamesPage::Init (DxuiLabel & namingNote, DxuiRadioGroup & naming)
{
    m_namingNote = &namingNote;
    m_naming     = &naming;

    Adopt (namingNote);
    Adopt (naming);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerHostNamesPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerHostNamesPage::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    std::vector<DxuiRadioOption>  options    = m_naming->GetOptions();
    int                           noteBottom = boundsDip.top + scaler.ToPx (kNoteHeightDip);
    int                           optionH    = scaler.ToPx (kOptionLabelHeightDip + kOptionDescHeightDip + kOptionGapDip);
    int                           optionsTop = noteBottom + scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int                           optionsEnd = optionsTop + optionH * (int) options.size();



    SetBounds (boundsDip);

    //  One option under another, each its name over an example of a name.
    for (size_t i = 0; i < options.size(); i++)
    {
        options[i].rect = RECT { boundsDip.left, optionsTop + optionH * (int) i, boundsDip.right, optionsTop + optionH * (int) (i + 1) };
    }

    m_naming->SetOptions (std::move (options));

    m_namingNote->Layout (RECT { boundsDip.left, boundsDip.top, boundsDip.right, noteBottom }, scaler);
    m_naming->Layout     (RECT { boundsDip.left, optionsTop, boundsDip.right, optionsEnd }, scaler);

    SetContentHeightPx (optionsEnd - boundsDip.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerHostNamesPage::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerHostNamesPage::OnMouse (const DxuiMouseEvent & ev)
{
    return m_naming->OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerFullSendPage::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerFullSendPage::Init (DxuiLabel & note, DxuiLabel & folderLabel, DxuiLabel & folder, DxuiButton & browse, DxuiLabel & soundsLabel, DxuiSegmentedControl & sounds, FormatParts & format)
{
    m_folderLabel = &folderLabel;
    m_note        = &note;
    m_folder      = &folder;
    m_browse      = &browse;
    m_soundsLabel = &soundsLabel;
    m_sounds      = &sounds;
    m_format      = &format;

    Adopt (note);
    Adopt (folderLabel);
    Adopt (folder);
    Adopt (browse);
    Adopt (soundsLabel);
    Adopt (sounds);
    Adopt (format.label);
    Adopt (format.list);
    Adopt (format.note);
    Adopt (format.volume);
    Adopt (format.volumeNote);
    Adopt (format.blocksLabel);
    Adopt (format.blocks);
    Adopt (format.blocksNote);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerFullSendPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerFullSendPage::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  width          = boundsDip.right - boundsDip.left;
    int  noteEnd        = boundsDip.top + CassoExplorerVerifyPage::GetNoteHeightPx (*m_note, width, scaler, kNoteHeightDip);
    int  labelH         = scaler.ToPx (kLabelHeightDip);
    int  fieldH         = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int  indent         = scaler.ToPx (CassoExplorerGeneralPage::kNoteIndentDip);
    int  folderLabelTop = noteEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  folderTop      = folderLabelTop + labelH;
    int  folderEnd      = folderTop + fieldH;
    int  browseX        = boundsDip.right - scaler.ToPx (kBrowseWidthDip);
    int  soundsLabelTop = folderEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip * 2);
    int  soundsTop      = soundsLabelTop + labelH;
    int  soundsEnd      = soundsTop + scaler.ToPx (kSoundsHeightDip);
    int  soundsRight    = std::min ((int) boundsDip.right, (int) boundsDip.left + scaler.ToPx (kSoundsWidthDip));
    int  formatLabelTop = soundsEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip * 2);
    int  formatTop      = formatLabelTop + labelH;
    int  formatEnd      = formatTop + fieldH;
    int  formatNoteTop  = formatEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  formatNoteEnd  = formatNoteTop + CassoExplorerVerifyPage::GetNoteHeightPx (m_format->note, width, scaler, kOptionDescHeightDip * 2);
    int  volumeTop      = formatNoteEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip * 2);
    int  volumeEnd      = volumeTop + fieldH;
    int  volumeNoteTop  = volumeEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  volumeNoteEnd  = volumeNoteTop + CassoExplorerVerifyPage::GetNoteHeightPx (m_format->volumeNote, width - indent, scaler, 0);
    int  blocksLabelTop = volumeNoteEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip * 2);
    int  blocksTop      = blocksLabelTop + labelH;
    int  blocksEnd      = blocksTop + fieldH;
    int  blocksNoteTop  = blocksEnd + scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  blocksNoteEnd  = blocksNoteTop + CassoExplorerVerifyPage::GetNoteHeightPx (m_format->blocksNote, width, scaler, kOptionDescHeightDip * 2);



    SetBounds (boundsDip);

    m_note->Layout               (RECT { boundsDip.left, boundsDip.top, boundsDip.right, noteEnd }, scaler);
    m_folderLabel->Layout        (RECT { boundsDip.left, folderLabelTop, boundsDip.right, folderTop }, scaler);
    m_folder->Layout             (RECT { boundsDip.left, folderTop, browseX - scaler.ToPx (ExplorerMetrics::kStackGapDip), folderEnd }, scaler);
    m_browse->Layout (m_browse->GetBounds(), scaler);
    m_browse->Layout             (RECT { browseX, folderTop, boundsDip.right, folderEnd });
    m_soundsLabel->Layout        (RECT { boundsDip.left, soundsLabelTop, boundsDip.right, soundsTop }, scaler);
    m_sounds->Layout             (RECT { boundsDip.left, soundsTop, soundsRight, soundsEnd }, scaler);
    m_format->label.Layout       (RECT { boundsDip.left, formatLabelTop, boundsDip.right, formatTop }, scaler);
    m_format->list.Layout        (RECT { boundsDip.left, formatTop, boundsDip.right, formatEnd }, scaler);
    m_format->note.Layout        (RECT { boundsDip.left, formatNoteTop, boundsDip.right, formatNoteEnd }, scaler);
    m_format->volume.Layout      (RECT { boundsDip.left, volumeTop, boundsDip.right, volumeEnd }, scaler);
    m_format->volumeNote.Layout  (RECT { boundsDip.left + indent, volumeNoteTop, boundsDip.right, volumeNoteEnd }, scaler);
    m_format->blocksLabel.Layout (RECT { boundsDip.left, blocksLabelTop, boundsDip.right, blocksTop }, scaler);
    m_format->blocks.Layout      (RECT { boundsDip.left, blocksTop, boundsDip.right, blocksEnd }, scaler);
    m_format->blocksNote.Layout  (RECT { boundsDip.left, blocksNoteTop, boundsDip.right, blocksNoteEnd }, scaler);

    SetContentHeightPx (blocksNoteEnd - boundsDip.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerFullSendPage::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerFullSendPage::OnMouse (const DxuiMouseEvent & ev)
{
    return m_format->list.OnMouse (ev) || m_browse->OnMouse (ev) || m_sounds->OnMouse (ev) || m_format->volume.OnMouse (ev) || m_format->blocks.OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerProtectionPage::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerProtectionPage::Init (Parts & parts)
{
    m_parts = &parts;

    Adopt (parts.note);

    for (DxuiCheckbox & condition : parts.conditions)
    {
        Adopt (condition);
    }

    Adopt (parts.actionLabel);
    Adopt (parts.action);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerProtectionPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerProtectionPage::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int                           width    = boundsDip.right - boundsDip.left;
    int                           labelH   = scaler.ToPx (kLabelHeightDip);
    int                           fieldH   = scaler.ToPx (ExplorerMetrics::kStackFieldHeightDip);
    int                           noteEnd  = boundsDip.top + CassoExplorerVerifyPage::GetNoteHeightPx (m_parts->note, width, scaler, kNoteHeightDip);
    int                           at       = noteEnd;
    std::vector<DxuiRadioOption>  options  = m_parts->action.GetOptions();
    int                           labelTop = 0;
    int                           choiceAt = 0;



    SetBounds (boundsDip);

    m_parts->note.Layout (RECT { boundsDip.left, boundsDip.top, boundsDip.right, noteEnd }, scaler);

    for (DxuiCheckbox & condition : m_parts->conditions)
    {
        condition.Layout (RECT { boundsDip.left, at, boundsDip.right, at + fieldH }, scaler);
        at += fieldH;
    }

    //  The checkboxes and the choices are spaced as on the General page: a
    //  row each, and a skipped row between the two groups.
    labelTop = at + scaler.ToPx (CassoExplorerGeneralPage::kGroupGapDip);
    choiceAt = labelTop + labelH;

    m_parts->actionLabel.Layout (RECT { boundsDip.left, labelTop, boundsDip.right, choiceAt }, scaler);

    at = choiceAt;

    //  Each choice is as tall as its description wraps.
    for (size_t i = 0; i < options.size(); i++)
    {
        int  height = std::max (fieldH, DxuiRadioGroup::MeasureOptionHeightPx (options[i], width, scaler) + scaler.ToPx (kOptionGapDip));

        options[i].rect = RECT { boundsDip.left, at, boundsDip.right, at + height };
        at             += height;
    }

    m_parts->action.SetOptions (std::move (options));
    m_parts->action.Layout (RECT { boundsDip.left, choiceAt, boundsDip.right, at }, scaler);

    SetContentHeightPx (at - boundsDip.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerProtectionPage::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerProtectionPage::OnMouse (const DxuiMouseEvent & ev)
{
    bool  handled = false;



    for (DxuiCheckbox & condition : m_parts->conditions)
    {
        handled = handled || condition.OnMouse (ev);
    }

    return handled || m_parts->action.OnMouse (ev);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerVerifyPage::Init
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerVerifyPage::Init (DxuiLabel & intro, std::array<Row, 3> & rows, DxuiLabel & overrideHead, DxuiLabel & overrideNote, DxuiLabel & limitHead, DxuiLabel & limitNote)
{
    m_intro        = &intro;
    m_rows         = &rows;
    m_overrideHead = &overrideHead;
    m_overrideNote = &overrideNote;
    m_limitHead    = &limitHead;
    m_limitNote    = &limitNote;

    Adopt (intro);

    for (Row & row : rows)
    {
        Adopt (row.label);
        Adopt (row.toggle);
        Adopt (row.state);
        Adopt (row.note);
    }

    Adopt (overrideHead);
    Adopt (overrideNote);
    Adopt (limitHead);
    Adopt (limitNote);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerVerifyPage::GetNoteHeightPx
//
//  A note's wrapped height at the page's width plus a gap below it, and no
//  less than its minimum.
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerVerifyPage::GetNoteHeightPx (const DxuiLabel & note, int widthPx, const DxuiDpiScaler & scaler, int minDip)
{
    HRESULT  hr       = S_OK;
    float    widthDip = (float) widthPx * (float) DxuiDpiScaler::kBaseDpi / (float) scaler.GetDpi();
    float    textDip  = 0.0f;
    int      heightPx = scaler.ToPx (minDip);



    hr = note.MeasureWrappedDip (widthDip, textDip);

    if (SUCCEEDED (hr))
    {
        heightPx = std::max (heightPx, scaler.ToPx ((int) std::ceil (textDip) + kNoteGapDip));
    }

    return heightPx;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerVerifyPage::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerVerifyPage::Layout (const RECT & boundsDip, const DxuiDpiScaler & scaler)
{
    int  gap     = scaler.ToPx (ExplorerMetrics::kStackGapDip);
    int  width   = boundsDip.right - boundsDip.left;
    int  y       = boundsDip.top + GetNoteHeightPx (*m_intro, width, scaler, kIntroHeightDip);
    int  rowH    = scaler.ToPx (kRowHeightDip);
    int  noteH   = scaler.ToPx (kNoteHeightDip);
    int  headH   = scaler.ToPx (kHeadHeightDip);
    int  toggleX = boundsDip.left + scaler.ToPx (kToggleColDip);
    int  toggleW = scaler.ToPx (kToggleWidthDip);
    int  stateW  = scaler.ToPx (kStateWidthDip);



    SetBounds (boundsDip);

    m_intro->Layout (RECT { boundsDip.left, boundsDip.top, boundsDip.right, y }, scaler);

    for (Row & row : *m_rows)
    {
        noteH = GetNoteHeightPx (row.note, width, scaler, &row == &m_rows->back() ? kShortNoteDip : kNoteHeightDip);

        row.label.Layout (RECT { boundsDip.left, y, toggleX, y + rowH }, scaler);
        row.toggle.Layout (RECT { toggleX, y, toggleX + toggleW, y + rowH }, scaler);
        row.state.Layout (RECT { toggleX + toggleW + gap, y, toggleX + toggleW + gap + stateW, y + rowH }, scaler);

        y += rowH;

        row.note.Layout (RECT { boundsDip.left, y, boundsDip.right, y + noteH }, scaler);

        y += noteH + gap;
    }

    m_overrideHead->Layout (RECT { boundsDip.left, y, boundsDip.right, y + headH }, scaler);
    y += headH;
    noteH = GetNoteHeightPx (*m_overrideNote, width, scaler, kOverrideDip);
    m_overrideNote->Layout (RECT { boundsDip.left, y, boundsDip.right, y + noteH }, scaler);
    y += noteH + gap;
    m_limitHead->Layout (RECT { boundsDip.left, y, boundsDip.right, y + headH }, scaler);
    y += headH;
    noteH = GetNoteHeightPx (*m_limitNote, width, scaler, kLimitDip);
    m_limitNote->Layout (RECT { boundsDip.left, y, boundsDip.right, y + noteH }, scaler);
    y += noteH;

    SetContentHeightPx (y - boundsDip.top);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerVerifyPage::OnMouse
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerVerifyPage::OnMouse (const DxuiMouseEvent & ev)
{
    for (Row & row : *m_rows)
    {
        if (row.toggle.OnMouse (ev))
        {
            return true;
        }
    }

    return false;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::GetNamingOptions
//
//  Each style's name, the file name of a binary program called GAME that loads
//  at $0803 in that style, and how the style stores the type and address.
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiRadioOption> CassoExplorerOptionsDialog::GetNamingOptions()
{
    return { DxuiRadioOption { {}, L"Descriptive", L"The file type and load address are added to the base filename.", L"GAME.Binary.$0803.bin" },
             DxuiRadioOption { {}, L"CiderPress",  L"A # and six hex digits end the file name: two for the file type (06 is Binary) and four for the load address (0803).", L"GAME#060803" },
             DxuiRadioOption { {}, L"AppleSingle", L"The metadata is stored in the AppleSingle container file, along with the file's data.", L"GAME.as" } };
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnBuildPages
//
//  The General page, the host file name page, then Casso's Display page, which the dialog wires
//  to its own copy of the choices rather than to Casso's settings.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::OnBuildPages()
{
    m_naming.SetOptions  (GetNamingOptions());
    m_naming.SetSelected (m_choices.hostNaming);

    m_namingNote.SetText      (L"Apple files include metadata with the file's type (Applesoft BASIC, TEXT, ...) and, in the case of executable "
                               L"programs, the load address for that program. When an Apple file is copied to the PC, this metadata must be stored "
                               L"along with it so that when the file is copied back to an Apple disk, those properties can be restored.\n\n"
                               L"Casso Explorer can read any of these formats when copying files into an Apple disk. The setting below controls "
                               L"which format is used when Casso Explorer copies files from an Apple disk onto the PC.");
    ExplorerTextStyles::Apply (m_namingNote, ExplorerTextStyles::kFormNote);
    m_namingNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    //  Writes the user's file types only when OK is pressed with it changed.
    m_register.SetLabel   (L"Boot disk images in Casso when you double-click them in File Explorer (.dsk, .do, .po, .woz, .nib, .nb2)");
    m_register.SetChecked (m_choices.registered);
    m_register.SetEnabled (!m_choices.packaged);

    m_rawCopyMenu.SetLabel   (L"Offer Copy here without conversion (raw bytes) on right-drags into File Explorer");
    m_rawCopyMenu.SetChecked (m_choices.rawCopyMenu);

    m_previewNote.SetText      (L"When a file is selected, the preview pane opens if the file is of a known type, and closes if it isn't. "
                                L"Turn the pane on from the toolbar to keep it open for every file.");
    ExplorerTextStyles::Apply (m_previewNote, ExplorerTextStyles::kFormNote);
    m_previewNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_autoPreview.SetLabel   (L"Automatically preview known file types");
    m_autoPreview.SetChecked (m_choices.autoPreview);

    m_enterExpands.SetLabel   (L"Enter on a file expands its preview to fill the tab");
    m_enterExpands.SetChecked (m_choices.enterExpands);

    m_general = CreatePage<CassoExplorerGeneralPage> (L"General");
    m_autoThumbnails.SetLabel   (L"Automatically create thumbnails for disk images by booting them headlessly and capturing the screen");
    m_autoThumbnails.SetChecked (m_choices.autoThumbnails);
    m_autoThumbnails.SetOnChange ([this] (bool checked) { m_folderThumbnails.SetEnabled (checked); });

    m_folderThumbnails.SetLabel   (L"Create thumbnails for disk images in Casso's known folders list and folders that you browse");
    m_folderThumbnails.SetChecked (m_choices.folderThumbnails);
    m_folderThumbnails.SetEnabled (m_choices.autoThumbnails);


    m_general->Init (m_previewNote, m_autoPreview, m_enterExpands, m_register, m_rawCopyMenu, m_autoThumbnails, m_folderThumbnails);

    m_autoWalkthroughs.SetLabel   (L"Show walkthroughs automatically");
    m_autoWalkthroughs.SetChecked (m_choices.autoWalkthroughs);

    m_resetWalkthroughs.SetLabel   (L"Reset walkthroughs");
    m_resetWalkthroughs.SetOnClick ([this]()
    {
        m_choices.resetWalkthroughs = true;
        m_resetWalkthroughs.SetEnabled (false);
    });

    m_general->SetWalkthroughs (m_autoWalkthroughs, m_resetWalkthroughs);

    if (m_display.registerShellExtension)
    {
        m_devRegister.SetLabel   (L"DEBUG: Register CassoShellExtension");
        m_devRegister.SetOnClick ([this]() { m_display.registerShellExtension (GetHwnd()); });
        m_general->SetDevButton  (m_devRegister);
    }

    m_hostNames = CreatePage<CassoExplorerHostNamesPage> (L"Host file names");
    m_hostNames->Init (m_namingNote, m_naming);

    WireFullSend();

    m_fullSend = CreatePage<CassoExplorerFullSendPage> (L"Full Send");
    m_fullSend->Init (m_fullSendNote, m_fullSendFolderLabel, m_fullSendFolder, m_fullSendBrowse, m_fullSendSoundsLabel, m_fullSendSounds, m_fullSendFormat);
    m_fullSendFormat.list.SetPopupHost (GetPopupHost());
    m_fullSendFormat.blocks.SetPopupHost (GetPopupHost());

    WireProtection();

    m_protectionPage = CreatePage<CassoExplorerProtectionPage> (L"Copy protection");
    m_protectionPage->Init (m_fullSendProtection);

    WireVerify();

    m_verifyPage = CreatePage<CassoExplorerVerifyPage> (L"Verified transfers");
    m_verifyPage->Init (m_verifyIntro, m_verifyRows, m_verifyOverrideHead, m_verifyOverrideNote, m_verifyLimitHead, m_verifyLimitNote);

    m_displayPage = CreatePage<DisplayPage> (L"Display");
    m_displayPage->SetPopupHost     (GetPopupHost());
    m_displayPage->SetCustomMonitor (m_choices.customArgb);
    m_displayPage->SetIntro         (L"These settings apply to previews of Hi-Res and Double Hi-Res pictures. Text, programs "
                                     L"and other files are previewed without them.");

    //  Seeded once the pages are laid out: the page sets its lists and its
    //  sliders' ranges as it lays itself out.
    WireDisplay();
    WireColorPicker();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnDialogTick
//
//  Advances the controls that animate, the sounds choice's sliding pill.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::OnDialogTick()
{
    m_fullSendSounds.Tick ((int64_t) GetTickCount64());
    UpdateTickRate();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::UpdateTickRate
//
//  Frame rate while the pill slides, so it moves smoothly and starts at
//  once; the default rate otherwise.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::UpdateTickRate()
{
    SetDialogTickIntervalMs (m_fullSendSounds.WantsTick() ? s_kSlideTickMs : kDefaultDialogTickMs);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::WireFullSend
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::WireFullSend()
{
    std::vector<std::wstring>  rows;
    std::vector<bool>          enabled;
    std::vector<bool>          headings;
    int                        selected   = 0;
    int                        blockIndex = 0;



    for (size_t i = 0; i < std::size (s_kFullSendFormats); i++)
    {
        if (i == CassoExplorerFullSendPage::kCommonFormatCount)
        {
            rows.push_back (s_kEsotericaHeading);
            enabled.push_back (false);
            headings.push_back (true);
        }

        rows.push_back (s_kFullSendFormats[i].label);
        enabled.push_back (true);
        headings.push_back (false);

        selected = m_choices.fullSendExtension == s_kFullSendFormats[i].extension ? (int) i : selected;
    }

    m_fullSendFormat.list.SetItems            (rows);
    m_fullSendFormat.list.SetItemsEnabled     (enabled);
    m_fullSendFormat.list.SetItemHeadings     (headings);
    m_fullSendFormat.list.SetSelected         (GetFormatRow (selected));
    m_fullSendFormat.list.SetSelect           ([this] (int row) { m_fullSendFormat.note.SetText (s_kFullSendFormats[(size_t) GetFormatIndex (row)].car); });

    m_fullSendFormat.note.SetText (s_kFullSendFormats[(size_t) selected].car);
    ExplorerTextStyles::Apply (m_fullSendFormat.note, ExplorerTextStyles::kFormNote);
    m_fullSendFormat.note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_fullSendFormat.volume.SetLabel (L"Save as a WOZ image when the selected image type can't store the disk's volume number");
    m_fullSendFormat.volume.SetSingleLineLabel (true);
    m_fullSendFormat.volume.SetChecked (m_choices.fullSendProtection.volumeWoz);

    m_fullSendFormat.volumeNote.SetText (L"A .dsk, .do or .po image can't store a disk's volume number. For a DOS 3.3 disk, Casso uses the volume number in its catalog, "
                                         L"and 254 for any other disk. With this setting on, a disk with any other volume number is saved as a WOZ image so that it "
                                         L"can include the actual volume number, overriding the otherwise selected image type.");
    ExplorerTextStyles::Apply (m_fullSendFormat.volumeNote, ExplorerTextStyles::kFormNote);
    m_fullSendFormat.volumeNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_fullSendNote.SetText      (L"Full Send quickly archives a stack of floppies. Just keep feeding the drives on the Apple after each disk is completed "
                                 L"and find your disk images in the Full Send folder. Full Send detects duplicates, and can detect and image many "
                                 L"copy-protection schemes. If a particular copy-protection scheme isn't auto-detected, choose Create image on "
                                 L"its drive's menu and save it as a WOZ, which captures the disk raw.");
    ExplorerTextStyles::Apply (m_fullSendNote, ExplorerTextStyles::kFormNote);
    m_fullSendNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_fullSendFolderLabel.SetText (L"Save images to");
    ExplorerTextStyles::Apply (m_fullSendFolderLabel, ExplorerTextStyles::kFormLabel);

    m_fullSendFormat.label.SetText (L"Image type for 5.25-inch disks");
    ExplorerTextStyles::Apply (m_fullSendFormat.label, ExplorerTextStyles::kFormLabel);

    m_fullSendFolder.SetText (m_choices.fullSendFolder);

    m_fullSendSoundsLabel.SetText (L"Play capture success or failure sounds on");
    ExplorerTextStyles::Apply (m_fullSendSoundsLabel, ExplorerTextStyles::kFormLabel);

    m_fullSendSounds.SetOnChange ([this] (int) { UpdateTickRate(); });
    m_fullSendSounds.SetSegments ({ L"The PC", L"The Apple", L"Both", L"Neither" });
    m_fullSendSounds.SetSelected (m_choices.bootSoundPlace);

    m_fullSendFormat.blocksLabel.SetText (L"Image type for 3.5-inch disks");
    ExplorerTextStyles::Apply (m_fullSendFormat.blocksLabel, ExplorerTextStyles::kFormLabel);

    blockIndex = m_choices.fullSendProtection.blocksAs2mg ? 0 : 1;

    m_fullSendFormat.blocks.SetItems    ({ s_kBlockFormats[0].label, s_kBlockFormats[1].label });
    m_fullSendFormat.blocks.SetSelected (blockIndex);
    m_fullSendFormat.blocks.SetSelect   ([this] (int row) { m_fullSendFormat.blocksNote.SetText (s_kBlockFormats[(size_t) std::clamp (row, 0, 1)].car); });

    m_fullSendFormat.blocksNote.SetText (s_kBlockFormats[(size_t) blockIndex].car);
    ExplorerTextStyles::Apply (m_fullSendFormat.blocksNote, ExplorerTextStyles::kFormNote);
    m_fullSendFormat.blocksNote.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    m_fullSendBrowse.SetLabel   (L"Browse...");
    m_fullSendBrowse.SetOnClick ([this] ()
    {
        if (m_display.pickFolder)
        {
            m_display.pickFolder (GetHwnd(), m_choices.fullSendFolder);
            m_fullSendFolder.SetText (m_choices.fullSendFolder);
        }
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::GetFormatIndex
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerOptionsDialog::GetFormatIndex (int row)
{
    return row > CassoExplorerFullSendPage::kCommonFormatCount ? row - 1 : row;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::GetFormatRow
//
////////////////////////////////////////////////////////////////////////////////

int CassoExplorerOptionsDialog::GetFormatRow (int format)
{
    return format >= CassoExplorerFullSendPage::kCommonFormatCount ? format + 1 : format;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::WireProtection
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::WireProtection()
{
    static constexpr const wchar_t *  kConditions[] =
    {
        L"Sectors that can't be read",
        L"A file system that isn't recognized",
        L"A program outside the operating system that accesses the disk drive directly",
        L"Boot code other than the DOS 3.3, ProDOS, Apple Pascal, CP/M or SOS loader",
    };
    const FullSendProtectionChoices  & choices   = m_choices.fullSendProtection;
    bool                               checked[] = { choices.readErrors, choices.unrecognized, choices.diskCode, choices.otherBoot };



    m_fullSendProtection.note.SetText (L"Copy protection often depends on details of the disk that a sector copy can't record, so a copy-protected disk has to be "
                                       L"captured raw. A raw capture is always saved as a WOZ image, even when another image type is selected on the Full Send tab, "
                                       L"and it takes longer than a sector copy.");
    ExplorerTextStyles::Apply (m_fullSendProtection.note, ExplorerTextStyles::kFormNote);
    m_fullSendProtection.note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);

    for (size_t i = 0; i < m_fullSendProtection.conditions.size(); i++)
    {
        m_fullSendProtection.conditions[i].SetLabel (kConditions[i]);
        m_fullSendProtection.conditions[i].SetSingleLineLabel (true);
        m_fullSendProtection.conditions[i].SetChecked (checked[i]);
    }

    m_fullSendProtection.actionLabel.SetText (L"When the selected conditions above are detected:");
    ExplorerTextStyles::Apply (m_fullSendProtection.actionLabel, ExplorerTextStyles::kFormLabel);

    m_fullSendProtection.action.SetOptions ({ DxuiRadioOption { {}, L"Capture the disk raw" },
                                              DxuiRadioOption { {}, L"Save the sector copy and mark the disk as likely copy-protected",
                                                                L"Woz images are able to more faithfully represent the physical sector layout of the disk. If .woz is selected as the image type on the Full Send tab, some copy protection schemes may pass even without using a raw capture." } });
    m_fullSendProtection.action.SetSelected (choices.captureRaw ? 0 : 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::WireVerify
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::WireVerify()
{
    static constexpr const wchar_t *  kLabels[] = { L"Verify disks read from the Apple", L"Verify disks written to the Apple", L"Verify automatically when a read fails" };
    static constexpr const wchar_t *  kNotes[]  =
    {
        L"Each track is read three times, and the sectors are compared. If the reads disagree, the track is read up to nine times to find a consensus "
        L"for the correct data. A sector with read errors is accepted once two good reads match. A sector with only one good read is saved as read, but it is "
        L"listed as unreliable in the .unreadable.txt file beside the image, because no second read confirmed its data. A sector with no good read is "
        L"saved as zeros and listed in the same file.",
        L"Every track is already read back for validation by default. With this additional verification, a track that fails is rewritten up to twice "
        L"more, and the whole disk is compared with the image at the end. That catches a track damaged by a later write, for example on a misaligned drive.",
        L"A track with read errors is read again with the verification steps above. Verification happens only for that track.",
    };
    const bool  values[] = { m_choices.verifyReads, m_choices.verifyWrites, m_choices.autoVerify };



    for (DxuiLabel * label : { &m_verifyIntro, &m_verifyOverrideNote, &m_verifyLimitNote })
    {
        ExplorerTextStyles::Apply (*label, ExplorerTextStyles::kFormNote);
        label->SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    }

    m_verifyIntro.SetText (L"Old disks can read differently from one pass to the next. The magnetic signal weakens with age, the oxide coating wears, "
                           L"and a drive can spin off speed or have its head out of alignment. Each sector has a checksum, but it is not a rigorous test and misses many "
                           L"errors, so a read can pass it with the wrong data. Verified transfers read and write disks more than once to catch a damaged copy. "
                           L"Verification applies to whole disks: Full Send, Create image and Write image. The trade-off for this additional rigor is speed; "
                           L"additional checks take a bit longer.");

    for (size_t i = 0; i < m_verifyRows.size(); i++)
    {
        CassoExplorerVerifyPage::Row  & row = m_verifyRows[i];

        row.label.SetText (kLabels[i]);
        ExplorerTextStyles::Apply (row.label, ExplorerTextStyles::kFormLabel);

        row.toggle.SetLabelVisible (false);
        row.toggle.SetChecked (values[i]);
        row.state.SetText (values[i] ? L"On" : L"Off");
        ExplorerTextStyles::Apply (row.state, ExplorerTextStyles::kFormLabel);
        row.toggle.SetOnChange ([&row] (bool on) { row.state.SetText (on ? L"On" : L"Off"); });

        row.note.SetText (kNotes[i]);
        ExplorerTextStyles::Apply (row.note, ExplorerTextStyles::kFormNote);
        row.note.SetTextAlign (DxuiTextHAlign::Left, DxuiTextVAlign::Top);
    }

    m_verifyOverrideHead.SetText (L"Verify for specific connections, or for a single transfer");
    ExplorerTextStyles::Apply (m_verifyOverrideHead, ExplorerTextStyles::kFormLabel);
    m_verifyOverrideNote.SetText (L"A connection's settings can override these options. "
                                  L"In Full Send on the Apple, press V at any time to turn verification on or off. Tracks already read aren't read again. "
                                  L"The Apple's screen always indicates whether verification is on.");

    m_verifyLimitHead.SetText (L"What it can't do");
    ExplorerTextStyles::Apply (m_verifyLimitHead, ExplorerTextStyles::kFormLabel);
    m_verifyLimitNote.SetText (L"A verified image has sectors that read consistently, but it may not run. Some copy protection schemes store data between tracks or sectors, "
                               L"where sector reads can't capture it. A disk that is likely copy-protected is read once and labeled, without retries. "
                               L"Use a flux tool such as Applesauce for those.");
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::GetOverrides
//
//  The changed effects of the selected monitor, made when first changed.
//
////////////////////////////////////////////////////////////////////////////////

CrtOverrides & CassoExplorerOptionsDialog::GetOverrides()
{
    return m_choices.crtOverrides[CassoExplorerPrefs::kMonitorNames[m_choices.monitor]];
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::SeedDisplay
//
//  The page's values for the selected monitor, each from the monitor, the
//  theme or the user, and labeled with where it came from.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::SeedDisplay()
{
    auto                        found    = m_choices.crtOverrides.find (CassoExplorerPrefs::kMonitorNames[m_choices.monitor]);
    CrtResolved                 resolved = CrtResolver::Resolve (CrtPresets::GetPreset (PicturePreview::GetPresetIndex ((PicturePreview::Monitor) m_choices.monitor)), m_display.themeDefaults,
                                                                 (found != m_choices.crtOverrides.end()) ? found->second : CrtOverrides());
    GlobalUserPrefsCrtSnapshot  snap;
    DisplayDefaultsHint         hint;



    snap.brightness         = resolved.values.brightness;
    snap.contrast           = resolved.values.contrast;
    snap.gamma              = resolved.values.gamma;
    snap.persistence        = resolved.values.persistence;
    snap.scanlinesEnabled   = resolved.values.scanlinesEnabled;
    snap.scanlinesIntensity = resolved.values.scanlinesIntensity;
    snap.bloomEnabled       = resolved.values.bloomEnabled;
    snap.bloomRadius        = resolved.values.bloomRadius;
    snap.bloomStrength      = resolved.values.bloomStrength;
    snap.colorBleedEnabled  = resolved.values.colorBleedEnabled;
    snap.colorBleedWidth    = resolved.values.colorBleedWidth;

    std::copy (std::begin (resolved.source), std::end (resolved.source), std::begin (hint.source));

    m_displayPage->SetMonitorIndex (m_choices.monitor);
    m_displayPage->SetInitialCrt   (snap);
    m_displayPage->SetDefaultsHint (hint);
    m_displayPage->Rebuild();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::WireDisplay
//
//  Each control changes the selected monitor, or one of its effects, and the
//  preview is drawn again with it. Text color is Casso's color monitor's
//  setting for text, which a picture never uses.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::WireDisplay()
{
    m_displayPage->SetOnMonitorChange ([this] (int index)
    {
        if (index >= 0 && index < (int) std::size (CassoExplorerPrefs::kMonitorNames) && index != m_choices.monitor)
        {
            m_choices.monitor = index;
            SeedDisplay();
            PreviewChoices();
        }
    });

    m_displayPage->SetOnBrightnessChange    ([this] (float value) { GetOverrides().brightness         = value / 100.0f; PreviewChoices(); });
    m_displayPage->SetOnContrastChange      ([this] (float value) { GetOverrides().contrast           = value / 100.0f; PreviewChoices(); });
    m_displayPage->SetOnGammaChange         ([this] (float value) { GetOverrides().gamma              = value; PreviewChoices(); });
    m_displayPage->SetOnPersistenceChange   ([this] (float value) { GetOverrides().persistence        = value / 100.0f; PreviewChoices(); });
    m_displayPage->SetOnScanlinesEnChange   ([this] (bool  value) { GetOverrides().scanlinesEnabled   = value; PreviewChoices(); });
    m_displayPage->SetOnScanlinesIntChange  ([this] (float value) { GetOverrides().scanlinesIntensity = value / 100.0f; PreviewChoices(); });
    m_displayPage->SetOnBloomEnChange       ([this] (bool  value) { GetOverrides().bloomEnabled       = value; PreviewChoices(); });
    m_displayPage->SetOnBloomRadiusChange   ([this] (float value) { GetOverrides().bloomRadius        = value; PreviewChoices(); });
    m_displayPage->SetOnBloomStrengthChange ([this] (float value) { GetOverrides().bloomStrength      = value / 100.0f; PreviewChoices(); });
    m_displayPage->SetOnColorBleedEnChange  ([this] (bool  value) { GetOverrides().colorBleedEnabled  = value; PreviewChoices(); });
    m_displayPage->SetOnColorBleedWChange   ([this] (float value) { GetOverrides().colorBleedWidth    = value; PreviewChoices(); });

    m_displayPage->SetOnRestoreDefaults ([this]()
    {
        m_choices.crtOverrides.erase (CassoExplorerPrefs::kMonitorNames[m_choices.monitor]);
        SeedDisplay();
        PreviewChoices();
    });

    m_displayPage->SetOnCustomColor ([this]()
    {
        m_colorPicker.SetHwnd (GetHwnd());
        m_colorPicker.Open    (m_choices.customArgb);
        Invalidate();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::WireColorPicker
//
//  Each color is drawn in the preview as it is picked, as Casso draws its
//  text color; the picker's Cancel returns the color it opened with.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::WireColorPicker()
{
    m_colorPicker.SetTitle    (L"Custom monitor color");
    m_colorPicker.SetOnChange ([this] (uint32_t argb) { SetCustomColor (argb); });
    m_colorPicker.SetOnClose  ([this] (bool, uint32_t argb)
    {
        SetCustomColor (argb);
        Invalidate();
    });
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::SetCustomColor
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::SetCustomColor (uint32_t argb)
{
    m_choices.customArgb = argb;
    m_displayPage->SetCustomMonitor (argb);
    PreviewChoices();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::PreviewChoices
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::PreviewChoices()
{
    if (m_display.preview)
    {
        m_display.preview (m_choices);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnOk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT CassoExplorerOptionsDialog::OnOk()
{
    m_choices.registered  = m_register.IsChecked();
    m_choices.rawCopyMenu = m_rawCopyMenu.IsChecked();
    m_choices.autoPreview  = m_autoPreview.IsChecked();
    m_choices.enterExpands = m_enterExpands.IsChecked();
    m_choices.autoThumbnails = m_autoThumbnails.IsChecked();
    m_choices.folderThumbnails = m_folderThumbnails.IsChecked();
    m_choices.autoWalkthroughs = m_autoWalkthroughs.IsChecked();
    m_choices.fullSendExtension = s_kFullSendFormats[(size_t) GetFormatIndex (m_fullSendFormat.list.GetSelectedIndex())].extension;
    m_choices.bootSoundPlace    = m_fullSendSounds.GetSelected();
    m_choices.verifyReads       = m_verifyRows[0].toggle.IsChecked();
    m_choices.verifyWrites      = m_verifyRows[1].toggle.IsChecked();
    m_choices.autoVerify        = m_verifyRows[2].toggle.IsChecked();
    m_choices.fullSendProtection.readErrors   = m_fullSendProtection.conditions[0].IsChecked();
    m_choices.fullSendProtection.unrecognized = m_fullSendProtection.conditions[1].IsChecked();
    m_choices.fullSendProtection.diskCode     = m_fullSendProtection.conditions[2].IsChecked();
    m_choices.fullSendProtection.otherBoot    = m_fullSendProtection.conditions[3].IsChecked();
    m_choices.fullSendProtection.captureRaw   = m_fullSendProtection.action.GetSelected() == 0;
    m_choices.fullSendProtection.volumeWoz    = m_fullSendFormat.volume.IsChecked();
    m_choices.fullSendProtection.blocksAs2mg  = m_fullSendFormat.blocks.GetSelectedIndex() == 0;
    m_choices.hostNaming = m_naming.GetSelected();
    m_confirmed          = true;

    return DxuiPropertySheet::OnOk();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnCancel
//
//  The preview drawn as it was before the dialog opened.
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::OnCancel()
{
    if (m_display.preview)
    {
        m_display.preview (m_original);
    }

    DxuiPropertySheet::OnCancel();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::Layout
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::Layout (const RECT & boundsPx, const DxuiDpiScaler & scaler)
{
    DxuiPropertySheet::Layout (boundsPx, scaler);
    m_colorPicker.Layout (boundsPx, scaler);

    //  The hex field places a clicked caret, and extends a drag, through it.
    m_colorPicker.SetTextRenderer (GetTextRenderer());
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::HasModalOverlay
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerOptionsDialog::HasModalOverlay() const
{
    return m_colorPicker.IsOpen();
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::PaintModalOverlay
//
////////////////////////////////////////////////////////////////////////////////

void CassoExplorerOptionsDialog::PaintModalOverlay (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme)
{
    if (m_colorPicker.IsOpen())
    {
        m_colorPicker.Paint (painter, text, theme);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnOverlayMouse
//
//  Every mouse event goes to an open picker, the kinds the picker does not
//  handle included, and none goes to the page behind it.
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerOptionsDialog::OnOverlayMouse (const DxuiMouseEvent & ev)
{
    bool  isOpen = m_colorPicker.IsOpen();



    if (isOpen)
    {
        switch (ev.kind)
        {
            case DxuiMouseEventKind::Down:  m_colorPicker.OnLButtonDown (ev.positionDip.x, ev.positionDip.y); break;
            case DxuiMouseEventKind::Up:    m_colorPicker.OnLButtonUp   (ev.positionDip.x, ev.positionDip.y); break;
            case DxuiMouseEventKind::Move:  m_colorPicker.OnMouseHover  (ev.positionDip.x, ev.positionDip.y);
                                            m_colorPicker.OnMouseMove   (ev.positionDip.x, ev.positionDip.y); break;
            default:                        break;
        }

        Invalidate();
    }

    return isOpen;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnOverlayChar
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerOptionsDialog::OnOverlayChar (wchar_t ch)
{
    bool  handled = m_colorPicker.IsOpen() && m_colorPicker.OnChar (ch);



    if (handled)
    {
        Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::OnOverlayKey
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerOptionsDialog::OnOverlayKey (WPARAM vk)
{
    bool  handled = m_colorPicker.IsOpen() && m_colorPicker.OnKey (vk);



    if (handled)
    {
        Invalidate();
    }

    return handled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::GetCursorForPoint
//
////////////////////////////////////////////////////////////////////////////////

LPCWSTR CassoExplorerOptionsDialog::GetCursorForPoint (POINT clientPx) const
{
    return m_colorPicker.IsOpen() ? m_colorPicker.GetCursorForPoint (clientPx) : DxuiPropertySheet::GetCursorForPoint (clientPx);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CassoExplorerOptionsDialog::Ask
//
////////////////////////////////////////////////////////////////////////////////

bool CassoExplorerOptionsDialog::Ask (HWND owner, const IDxuiTheme * theme, const DisplayHost & display, Choices & inOutChoices)
{
    HRESULT                                      hr          = S_OK;
    std::unique_ptr<CassoExplorerOptionsDialog>  dialogOwner = std::make_unique<CassoExplorerOptionsDialog>();   // heap: the pages overflow the frame (C6262)
    CassoExplorerOptionsDialog                 & dialog      = *dialogOwner;
    DxuiWindow::CreateParams                     params;



    dialog.m_theme    = theme;
    dialog.m_display  = display;
    dialog.m_original = inOutChoices;
    dialog.m_choices  = inOutChoices;

    //  OK and Cancel alone: every page commits on OK.
    dialog.SetApplyVisible   (false);
    dialog.SetDesignWidthDip (s_kSheetWidthDip);

    params.title                    = L"Options";
    params.hInstance                = GetModuleHandleW (nullptr);
    params.ownerHwnd                = owner;
    params.initialSizeDip           = { s_kSheetWidthDip, s_kSheetHeightDip };
    params.minSizeDip               = { s_kSheetWidthDip, s_kSheetMinHeight };
    params.resizable                = true;
    params.insetContentBelowCaption = true;
    params.captionStyle             = DxuiCaptionStyle::CloseOnly;
    params.placement                = DxuiWindowPlacement::CenteredOnOwner;

    hr = dialog.Create (params);

    if (FAILED (hr))
    {
        return false;
    }

    dialog.SetTheme (theme);
    dialog.SeedDisplay();
    dialog.ShowModalDialog (IDOK);

    if (dialog.m_confirmed)
    {
        inOutChoices = dialog.m_choices;
    }

    return dialog.m_confirmed;
}
