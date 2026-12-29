#pragma once

#include "Pch.h"

class IDriveAuditionHost;
struct SettingsUiPrefs;





////////////////////////////////////////////////////////////////////////////////
//
//  SettingsDriveAudition
//
//  The drive-sound audition behind the Machine page's (>) buttons: the
//  staged volumes, pan and mechanism are pushed to the engine and a one-shot
//  test of the sound is posted. The running machine's values are saved
//  first, so a cancel puts the mixer back after an audition that was never
//  committed. OK persists the staged values through the normal apply path.
//
////////////////////////////////////////////////////////////////////////////////

class SettingsDriveAudition
{
public:
    explicit SettingsDriveAudition (IDriveAuditionHost & host) : m_host (host) {}

    void  Audition         (int drive, int kind, bool centered);
    void  SnapshotBaseline (const SettingsUiPrefs & prefs);
    void  RevertIfDirty    ();

    //  Pushes the given drive sound levels, pans and mechanism to the engine
    //  when an audition changed the mixer, so the mixer matches those prefs.
    void  PushPrefs        (const SettingsUiPrefs & prefs);

private:
    //  The mechanism is reloaded only when it differs from what the engine
    //  last loaded, avoiding a redundant WAV reload.
    void  Push (float motor, float head, float door, float pan0, float pan1, const std::string & mechanism);

    IDriveAuditionHost  & m_host;
    std::string           m_lastMechanism;
    bool                  m_isDirty           = false;
    float                 m_baselineMotorVol  = 0.0f;
    float                 m_baselineHeadVol   = 0.0f;
    float                 m_baselineDoorVol   = 0.0f;
    float                 m_baselineOnePan    = 0.0f;
    float                 m_baselineTwoPan    = 0.0f;
    std::string           m_baselineMechanism;
};
