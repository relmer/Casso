#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkHost.h"

class DiskImage;
class SectorDecodeReport;





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkThirteenSector
//
//  A 13-sector disk, DOS 3.2's, over the link (FR-216). The program reads
//  and writes 16-sector fields alone, so both go through the 13-sector module,
//  which must be loaded. A read is each track's data fields by Read 13-sector
//  track, decoded on the PC; a write is each track's stream as
//  ThirteenSectorCodec lays it out, by Write nibble track.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkThirteenSector
{
public:
    static constexpr Byte  kVolume = 254;

    using ProgressFn = std::function<void (int track)>;
    using CancelFn   = std::function<bool ()>;

    //  The disk's sectors, a .d13 buffer, with each track's sectors in
    //  outReport. A sector with no data field is zeros and in the report, and
    //  its bit is set in that track's entry of pOutBlanks when there is one; one
    //  not read after s_kTrackTries requests is zeros and missing from it. The
    //  first track whose Status has an error stops the read, with the Status
    //  in outStatus. ERROR_CANCELLED for a cancel. With shouldStopAtGap, the
    //  read stops after the first track that isn't complete, so outReport
    //  ends there.
    static HRESULT  ReadDisk  (CassoLinkHost & host, Byte drive, const ProgressFn & progress, const CancelFn & cancel,
                               std::vector<Byte> & outSectors, SectorDecodeReport & outReport, CassoLinkStatus & outStatus, bool shouldStopAtGap = false,
                               std::vector<Word> * pOutBlanks = nullptr);

    //  A .d13 buffer written to the disk, track by track, under kVolume. The
    //  first track whose Status has an error stops the write, with the Status
    //  in outStatus.
    static HRESULT  WriteDisk (CassoLinkHost & host, Byte drive, const std::vector<Byte> & sectors, const ProgressFn & progress, const CancelFn & cancel,
                               CassoLinkStatus & outStatus);

    //  The sectors of a track that a request returned, into the buffer: a
    //  field that decodes with a good checksum, or a sector with no data field
    //  (in unwritten) as zeros. Each sector taken is cleared from inOutPending
    //  and set in inOutCoverage, and in inOutBlanks when it had no data field.
    static void     TakeFields (int track, const std::vector<std::vector<Byte>> & fields, Word unwritten,
                                std::vector<Byte> & inOutSectors, Word & inOutPending, Word & inOutCoverage, Word & inOutBlanks);

    //  A track's bits as Write nibble track's stream: each byte framed from
    //  the bits a nibble, and an FF followed by zero bits a self-sync byte,
    //  a 0.
    static void     MakeStream (const DiskImage & image, int slot, std::vector<Byte> & outStream);

private:
    static constexpr Byte  s_kSyncByte    = 0xFF;
    static constexpr Word  s_kAllSectors  = 0x1FFF;
    static constexpr int   s_kTrackTries  = 4;

    static HRESULT  ReadTrack (CassoLinkHost & host, Byte drive, int track, std::vector<Byte> & inOutSectors, Word & outCoverage, Word & outBlanks, CassoLinkStatus & outStatus);
};
