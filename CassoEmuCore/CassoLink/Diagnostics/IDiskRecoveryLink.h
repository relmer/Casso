#pragma once

#include "Pch.h"

struct CassoLinkPacket;
struct CassoLinkStatus;





////////////////////////////////////////////////////////////////////////////////
//
//  IDiskRecoveryLink
//
//  The link to an Apple with the disk scan and capture modules, for
//  DiskRecoveryScan. None of its calls writes to the disk.
//
//  ReadDiskSectors sends CMDDSREAD with `request` and passes each packet
//  before the Status to `reply`: a CMDDTPAGE for each sector sent, then a
//  CMDDSTRACK for the read of the track they are from.
//
//  CancelDiskRead, called from `reply`, ends the read after the track the
//  Apple is on.
//
//  CaptureDiskTrack reads a little over two revolutions of a quarter-track
//  position, as the capture module stores them. With isRecalibrated, the arm
//  goes to track 0 first.
//
////////////////////////////////////////////////////////////////////////////////

class IDiskRecoveryLink
{
public:
    using DiskReplyFn = std::function<void (const CassoLinkPacket & packet)>;

    virtual ~IDiskRecoveryLink() = default;

    virtual HRESULT  ReadDiskSectors  (std::span<const Byte> request, const DiskReplyFn & reply, CassoLinkStatus & outStatus)              = 0;
    virtual HRESULT  CancelDiskRead   ()                                                                                              = 0;
    virtual HRESULT  CaptureDiskTrack (Byte drive, Byte position, bool isRecalibrated, std::vector<Byte> & outBytes, CassoLinkStatus & outStatus) = 0;
};
