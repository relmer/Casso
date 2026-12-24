#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  IWizardryRandom
//
//  The game's RANDOM MOD n: a number from 0 to n - 1. Tests replace it with
//  a fixed sequence.
//
////////////////////////////////////////////////////////////////////////////////

class IWizardryRandom
{
public:
    virtual ~IWizardryRandom() = default;

    virtual int  Next (int modulo) = 0;
};
