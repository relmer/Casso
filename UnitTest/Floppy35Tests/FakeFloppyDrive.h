#pragma once

#include "Pch.h"

#include "Devices/Floppy35/IDiskDriveBus.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeFloppyDrive
//
//  A 5.25-inch drive on a disk port that counts the calls to it: each phase
//  turning on, which steps a real drive's head, each cell written, and each
//  time it is enabled. Its cells read 1.
//
////////////////////////////////////////////////////////////////////////////////

class FakeFloppyDrive : public IDiskDriveBus
{
public:
    static constexpr uint32_t  kCellNs = 4000;

    void      SetPhases  (bool ph0, bool ph1, bool ph2, bool ph3) override
    {
        std::array<bool, 4>  phases = { ph0, ph1, ph2, ph3 };



        for (size_t i = 0; i < phases.size(); i++)
        {
            m_phaseOns += (phases[i] && !m_phases[i]) ? 1 : 0;
        }

        m_phases = phases;
    }

    bool      GetSense   () const override { return false; }
    Byte      ReadCell   (uint64_t) override { return 1; }
    void      WriteCell  (Byte, uint64_t) override { m_writes++; }
    void      Advance    (uint64_t) override {}
    uint32_t  GetCellNs  () const override { return kCellNs; }
    void      SetEnabled (bool isEnabled) override { m_enables += (isEnabled && !m_isEnabled) ? 1 : 0; m_isEnabled = isEnabled; }

    void      ClearCounts ()       { m_phaseOns = 0; m_writes = 0; m_enables = 0; }
    int       GetPhaseOns () const { return m_phaseOns; }
    int       GetWrites   () const { return m_writes; }
    int       GetEnables  () const { return m_enables; }
    bool      IsEnabled   () const { return m_isEnabled; }

private:
    std::array<bool, 4>  m_phases    = {};
    int                  m_phaseOns  = 0;
    int                  m_writes    = 0;
    int                  m_enables   = 0;
    bool                 m_isEnabled = false;
};
