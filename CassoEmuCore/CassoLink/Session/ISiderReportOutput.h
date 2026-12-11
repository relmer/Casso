#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  ISiderReportOutput
//
//  Where a Sider report's files go: a file in the folder the user picked,
//  by its name, replaced when it is written again.
//
////////////////////////////////////////////////////////////////////////////////

class ISiderReportOutput
{
public:
    virtual ~ISiderReportOutput() = default;

    virtual HRESULT  WriteFile (const std::string & name, std::span<const Byte> bytes) = 0;
};
