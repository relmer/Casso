#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  GeneralPage
//
//  Settings > General: app-wide options that belong to no one subsystem.
//
//      Updates
//        * Check for updates automatically  (DxuiCheckbox)
//        * When the last check ran           (DxuiLabel) + Check now
//        * The skipped release, when set     (DxuiLabel) + Cancel skip
//      Downloads
//        * Disk drive sounds                 (DxuiCheckbox)
//        * Updated ROMs                      (DxuiCheckbox)
//        * Check for downloads...            (DxuiButton)
//      Machine state
//        * Automatic save and resume         (DxuiCheckbox)
//      Settings folder
//        * The folder's path, as a link      (DxuiButton, Link variant)
//          sized to its measured text and elided in the middle when it
//          is wider than the page
//
//  Every control acts through its callback at once, so Cancel has nothing to
//  revert and the page never marks itself dirty.
//
////////////////////////////////////////////////////////////////////////////////

class GeneralPage : public DxuiPropertyPage
{
public:
    explicit GeneralPage (std::wstring title = L"General");

    using ToggleFn = std::function<void (bool enabled)>;
    using ActionFn = std::function<void()>;

    void  SetOnAutoUpdateToggled (ToggleFn fn) { m_onAutoUpdateToggled = std::move (fn); }
    void  SetOnAudioOfferToggled (ToggleFn fn) { m_onAudioOfferToggled = std::move (fn); }
    void  SetOnRomOfferToggled   (ToggleFn fn) { m_onRomOfferToggled   = std::move (fn); }
    void  SetOnAutoStateToggled  (ToggleFn fn) { m_onAutoStateToggled  = std::move (fn); }
    void  SetOnCheckNow          (ActionFn fn) { m_onCheckNow          = std::move (fn); }
    void  SetOnCheckDownloads    (ActionFn fn) { m_onCheckDownloads    = std::move (fn); }
    void  SetOnStopSkipping      (ActionFn fn) { m_onStopSkipping      = std::move (fn); }
    void  SetOnOpenFolder        (ActionFn fn) { m_onOpenFolder        = std::move (fn); }

    void  SetAutoUpdateChecked   (bool checked) { m_autoUpdateCheckbox.SetChecked (checked); }
    void  SetAudioOfferChecked   (bool checked) { m_audioOfferCheckbox.SetChecked (checked); }
    void  SetRomOfferChecked     (bool checked) { m_romOfferCheckbox.SetChecked   (checked); }
    void  SetAutoStateChecked    (bool checked) { m_autoStateCheckbox.SetChecked  (checked); }

    // The update status lines. An empty skipped text hides that row.
    void  SetLastCheckedText     (const std::wstring & text);
    void  SetSkippedText         (const std::wstring & text);

    // The settings folder's path, shown as the link's text.
    void  SetFolderPath          (const std::wstring & path);

    void  Layout                 (const RECT & rect, const DxuiDpiScaler & scaler) override;
    void  Paint                  (IDxuiPainter & painter, IDxuiTextRenderer & text, const IDxuiTheme & theme) override;

    // Test / wiring accessors.
    DxuiCheckbox        & GetAutoUpdateCheckbox   ()       { return m_autoUpdateCheckbox;   }
    const DxuiCheckbox  & GetAutoUpdateCheckbox   () const { return m_autoUpdateCheckbox;   }
    DxuiCheckbox        & GetAudioOfferCheckbox   ()       { return m_audioOfferCheckbox;   }
    DxuiCheckbox        & GetRomOfferCheckbox     ()       { return m_romOfferCheckbox;     }
    DxuiCheckbox        & GetAutoStateCheckbox    ()       { return m_autoStateCheckbox;    }
    DxuiLabel           & GetLastCheckedLabel     ()       { return m_lastCheckedLabel;     }
    DxuiLabel           & GetSkippedLabel         ()       { return m_skippedLabel;         }
    DxuiButton          & GetCheckNowButton       ()       { return m_checkNowButton;       }
    DxuiButton          & GetCheckDownloadsButton ()       { return m_checkDownloadsButton; }
    DxuiButton          & GetStopSkippingButton   ()       { return m_stopSkipButton;       }
    DxuiButton          & GetFolderLink           ()       { return m_folderLink;           }

private:
    static constexpr int  kRowHeightDp            = 28;
    static constexpr int  kRowGapDp               = 6;
    static constexpr int  kSectionGapDp           = 18;
    static constexpr int  kCheckWidthDp           = 360;
    static constexpr int  kTextIndentDp           = 22;
    static constexpr int  kStatusWidthDp          = 250;
    static constexpr int  kButtonWidthDp          = 130;
    static constexpr int  kDownloadsButtonWidthDp = 180;
    static constexpr int  kPagePadDp              = 16;

    // The face size DxuiButton draws its label in, for measuring the link.
    static constexpr float  kLinkFontDp   = 13.0f;

    static RECT  MakeRect   (int l, int t, int w, int h);
    static void  WireToggle (DxuiCheckbox & checkbox, const ToggleFn & fn);

    ToggleFn      m_onAutoUpdateToggled;
    ToggleFn      m_onAudioOfferToggled;
    ToggleFn      m_onRomOfferToggled;
    ToggleFn      m_onAutoStateToggled;
    ActionFn      m_onCheckNow;
    ActionFn      m_onCheckDownloads;
    ActionFn      m_onStopSkipping;
    ActionFn      m_onOpenFolder;

    DxuiLabel     m_updatesHeading;
    DxuiCheckbox  m_autoUpdateCheckbox;
    DxuiLabel     m_lastCheckedLabel;
    DxuiButton    m_checkNowButton;
    DxuiLabel     m_skippedLabel;
    DxuiButton    m_stopSkipButton;

    DxuiLabel     m_downloadsHeading;
    DxuiCheckbox  m_audioOfferCheckbox;
    DxuiCheckbox  m_romOfferCheckbox;
    DxuiButton    m_checkDownloadsButton;

    DxuiLabel     m_stateHeading;
    DxuiCheckbox  m_autoStateCheckbox;

    DxuiLabel     m_folderHeading;
    DxuiButton    m_folderLink;

    // The last layout, so showing or hiding the skipped row can lay the page
    // out again at once.
    bool           m_hasLayout  = false;
    RECT           m_lastRect   = {};
    DxuiDpiScaler  m_lastScaler;

    // The widest the folder link may grow, from the last layout; Paint narrows
    // it to the path's measured width.
    int            m_folderMaxWidthPx = 0;
};
