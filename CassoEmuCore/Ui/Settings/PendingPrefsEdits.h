#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"


class IFileSystem;
class UserConfigStore;





////////////////////////////////////////////////////////////////////////////////
//
//  PendingPrefsEdits
//
//  One window's edits to the global preferences that take effect ahead of its
//  OK: Begin as the window opens, then StartSave and FinishSave around OK's
//  save, or Discard for Cancel.
//
////////////////////////////////////////////////////////////////////////////////

class PendingPrefsEdits
{
public:
    // A null store is allowed; the saves are then not protected.
    void  Bind       (PrefsWindow window, GlobalUserPrefs * prefs, UserConfigStore * ucs);

    void  Begin      ();
    bool  IsOpen     () const { return m_baseline != nullptr; }
    bool  HasEdits   () const;

    // The preferences as Begin found them, or null when not open.
    const GlobalUserPrefs *  GetBaseline () const;

    void  StartSave  ();
    void  FinishSave (HRESULT hrSave);
    void  Discard    ();
    void  End        ();

    // Writes the preferences file through the store, or to baseDir when
    // there is no store.
    HRESULT  SavePrefs (IFileSystem & fs, const std::wstring & baseDir) const;


private:
    PrefsWindow                       m_window = PrefsWindow::Settings;
    GlobalUserPrefs                 * m_prefs  = nullptr;
    UserConfigStore                 * m_ucs    = nullptr;
    std::unique_ptr<GlobalUserPrefs>  m_baseline;
};
