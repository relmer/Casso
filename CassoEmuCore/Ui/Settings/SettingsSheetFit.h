#pragma once

#include "Pch.h"

struct GlobalUserPrefs;
enum class PrefsWindow;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsSheetFit
//
//  The size of an open settings window: fitted to its pages, grown when they
//  grow, and stored in the prefs when the user has resized it. Any size other
//  than the last one set here is one the user chose.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsSheetFit
{
public:
    SettingsSheetFit (DxuiWindow & window, PrefsWindow prefsWindow) : m_window (window), m_prefsWindow (prefsWindow) {}

    // Sizes the window to its content, up to the work area, so a page scrolls
    // only when the monitor is too small for it.
    void  FitToContent       ();

    void  GrowToContent      ();

    // Stores the size in the prefs when the user has resized the window since
    // it opened; false when there was nothing new to store.
    bool  TryStoreResizedSize (GlobalUserPrefs & prefs) const;

private:
    SIZE  GetSizeDip         () const;
    bool  IsUserResized      () const;

    DxuiWindow   & m_window;
    PrefsWindow    m_prefsWindow;
    SIZE           m_fittedSizeDip = {};
};
