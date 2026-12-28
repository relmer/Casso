#include "Pch.h"

#include "PendingPrefsEdits.h"

#include "Config/UserConfigStore.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Bind
//
////////////////////////////////////////////////////////////////////////////////

void PendingPrefsEdits::Bind (PrefsWindow window, GlobalUserPrefs * prefs, UserConfigStore * ucs)
{
    m_window = window;
    m_prefs  = prefs;
    m_ucs    = ucs;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Begin
//
//  Copies the preferences as the baseline and registers it with the store.
//  From here until StartSave, Discard or End, no save writes this window's
//  edits.
//
////////////////////////////////////////////////////////////////////////////////

void PendingPrefsEdits::Begin()
{
    if (m_prefs == nullptr)
    {
        return;
    }

    m_baseline = *m_prefs;

    if (m_ucs != nullptr)
    {
        m_ucs->SetUnsavedEdits (m_window, *m_baseline);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  HasEdits
//
////////////////////////////////////////////////////////////////////////////////

bool PendingPrefsEdits::HasEdits() const
{
    return m_prefs != nullptr && m_baseline.has_value() && m_prefs->HasEdits (m_window, *m_baseline);
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetBaseline
//
////////////////////////////////////////////////////////////////////////////////

const GlobalUserPrefs * PendingPrefsEdits::GetBaseline() const
{
    return m_baseline.has_value() ? &*m_baseline : nullptr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  StartSave
//
//  Removes the baseline from the store, so the save that follows writes the
//  edits.
//
////////////////////////////////////////////////////////////////////////////////

void PendingPrefsEdits::StartSave()
{
    if (m_ucs != nullptr)
    {
        m_ucs->ClearUnsavedEdits (m_window);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  FinishSave
//
//  After a save that failed, the old baseline is registered again, so a later
//  save does not write the edits and Discard has the old values. After one
//  that succeeded, the saved values are the new baseline.
//
////////////////////////////////////////////////////////////////////////////////

void PendingPrefsEdits::FinishSave (HRESULT hrSave)
{
    if (!m_baseline.has_value())
    {
        return;
    }

    if (SUCCEEDED (hrSave))
    {
        Begin();
    }
    else if (m_ucs != nullptr)
    {
        m_ucs->SetUnsavedEdits (m_window, *m_baseline);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  Discard
//
//  Sets this window's fields back to the baseline's and ends.
//
////////////////////////////////////////////////////////////////////////////////

void PendingPrefsEdits::Discard()
{
    if (m_prefs == nullptr || !m_baseline.has_value())
    {
        return;
    }

    m_prefs->CopyEditsFrom (m_window, *m_baseline);

    End();
}





////////////////////////////////////////////////////////////////////////////////
//
//  End
//
//  Ends with the preferences as they are.
//
////////////////////////////////////////////////////////////////////////////////

void PendingPrefsEdits::End()
{
    if (!m_baseline.has_value())
    {
        return;
    }

    m_baseline.reset();

    if (m_ucs != nullptr)
    {
        m_ucs->ClearUnsavedEdits (m_window);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SavePrefs
//
////////////////////////////////////////////////////////////////////////////////

HRESULT PendingPrefsEdits::SavePrefs (IFileSystem & fs, const std::wstring & baseDir) const
{
    HRESULT  hr = S_OK;



    CBRA (m_prefs != nullptr);

    if (m_ucs != nullptr)
    {
        hr = m_ucs->SaveAll (*m_prefs, fs);
    }
    else
    {
        hr = m_prefs->Save (baseDir, fs);
    }

    CHR (hr);

Error:
    return hr;
}
