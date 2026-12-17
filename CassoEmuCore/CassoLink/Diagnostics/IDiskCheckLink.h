#pragma once

#include "Pch.h"

struct CassoLinkStatus;
struct DiskCheckReply;





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskCheckLink
//
//  The link to an Apple with the drive test module, for DiskCheckGate.
//
//  RunDiskCheck sends the disk check for `drive` and reads its reply.
//  outIsWaiting is set when the whole reply arrived, and the Apple then waits
//  with the motor on for the go-ahead or Cancel; it is clear when the Apple
//  ended the check with a Status, which is in outStatus.
//
//  SendDiskCheckGo sends the go-ahead to a waiting Apple, with the writing
//  command and its request, which the Apple runs at once.
//
//  KeepDiskCheckWaiting sends the keepalive byte to a waiting Apple, which
//  starts its wait for the go-ahead again.
//
//  EndDiskCheck sends Cancel to a waiting Apple, which turns the motor off,
//  and reads the Status that ends the check.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskCheckLink
{
public:
    virtual ~IDiskCheckLink() = default;

    virtual HRESULT  RunDiskCheck         (Byte drive, DiskCheckReply & outReply, CassoLinkStatus & outStatus, bool & outIsWaiting) = 0;
    virtual HRESULT  SendDiskCheckGo      (Byte command, std::span<const Byte> request)                                            = 0;
    virtual HRESULT  EndDiskCheck         (CassoLinkStatus & outStatus)                                                            = 0;
    virtual HRESULT  KeepDiskCheckWaiting ()                                                                                  = 0;
};
