#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/IWizardryRandom.h"





////////////////////////////////////////////////////////////////////////////////
//
//  WizardryRandom
//
//  IWizardryRandom from a generator seeded once from the system's entropy.
//
////////////////////////////////////////////////////////////////////////////////

class WizardryRandom : public IWizardryRandom
{
public:
    WizardryRandom();

    int  Next (int modulo) override;

private:
    std::mt19937  m_engine;
};
