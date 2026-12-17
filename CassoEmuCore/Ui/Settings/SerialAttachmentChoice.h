#pragma once

#include "Pch.h"

#include "Core/MachineConfig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  SerialPortId
//
//  The serial connectors Settings stages: the Super Serial Card's, and the
//  //c's two.
//
////////////////////////////////////////////////////////////////////////////////

enum class SerialPortId
{
    Card,
    Port1,
    Port2,
};





////////////////////////////////////////////////////////////////////////////////
//
//  SerialAttachmentChoice
//
//  What a serial connector has attached: the device string, empty for
//  nothing (see SerialPortDevice), and the host file of the file
//  attachments.
//
////////////////////////////////////////////////////////////////////////////////

struct SerialAttachmentChoice
{
    std::string  device;
    std::string  path;

    bool operator== (const SerialAttachmentChoice & other) const = default;
};
