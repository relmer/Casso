#pragma once

#include "Pch.h"





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkPacket
//
//  One framed packet: its command byte and its payload. For Send Image Data
//  the payload is the two-byte starting block followed by the decoded data,
//  so the page encoding and the CRC are handled inside the codec alone.
//
////////////////////////////////////////////////////////////////////////////////

struct CassoLinkPacket
{
    Byte               command = 0;
    std::vector<Byte>  payload;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkCodec
//
//  CassoLink's framing, ADTPro's and Casso's alike:
//
//      $C1, payload length (LSB first), command, EOR of those four bytes,
//      payload, EOR of the payload (absent when the payload is empty)
//
//  Send Image Data ($D3) differs: its length field is the data's length
//  after decoding; its payload is a two-byte starting block and the data
//  encoded page by page; and a CRC-16/XMODEM of the decoded data, LSB first,
//  takes the place of the payload EOR.
//
//  The page encoding writes each byte as its difference from the previous
//  decoded byte, starting from 0 in each packet. A repeat of the previous
//  byte is written as 0 and an offset within the current 256-byte page, the
//  repeat running up to that offset; 0 for the offset is the end of the page.
//  A repeat cannot cross a page, and a repeat of one byte cannot be written
//  any other way, so the encoding of given data has one form.
//
//  Sector data ($CA), Casso's own, is ordinary framing: track, sector, the
//  256 bytes unencoded and their CRC-16/XMODEM, LSB first.
//
//  The reply to Read sectors ($D5) is a Sector data packet for each sector
//  read, in the order of the request, then a Status. A sector the Apple
//  didn't find has no packet, and the Status error is NOT FOUND. Each
//  packet's sector indicates which sectors arrived.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkCodec
{
public:
    static constexpr Byte  kStart        = 0xC1;

    // ADTPro's commands.
    static constexpr Byte  kCd           = 0xC3;
    static constexpr Byte  kDirectory    = 0xC4;
    static constexpr Byte  kGet          = 0xC7;
    static constexpr Byte  kPut          = 0xD0;
    static constexpr Byte  kBatch        = 0xC2;
    static constexpr Byte  kNibble       = 0xCE;
    static constexpr Byte  kMultiple     = 0xCD;
    static constexpr Byte  kSize         = 0xDA;
    static constexpr Byte  kImageData    = 0xD3;
    static constexpr Byte  kAcknowledge  = 0xCB;
    static constexpr Byte  kSummary      = 0xD9;
    static constexpr Byte  kHome         = 0xD8;
    static constexpr Byte  kSendFile     = 0xC6;
    static constexpr Byte  kVirtualDrive = 0xC5;

    // Casso's commands.
    static constexpr Byte  kReady         = 0xD2;
    static constexpr Byte  kIdle          = 0xC9;
    static constexpr Byte  kSectorData    = 0xCA;
    static constexpr Byte  kSectorNibbles = 0xCC;
    static constexpr Byte  kLoadProgram   = 0xCF;
    static constexpr Byte  kSetSpeed      = 0xD7;
    static constexpr Byte  kReadSectors   = 0xD5;
    static constexpr Byte  kWriteSectors  = 0xD6;
    static constexpr Byte  kFormatTrack   = 0xC8;
    static constexpr Byte  kWriteTrack    = 0xDB;
    static constexpr Byte  kStatus        = 0xD4;

    //  The bit of Status's drive byte that marks a write-protected disk.
    static constexpr Byte  kStatusWriteProtected = 0x40;

    //  The bit for a drive whose disk has 13-sector address fields, which a
    //  read for 16 sectors passes over.
    static constexpr Byte  kStatusThirteenSector = 0x20;

    static constexpr Byte  kCancel        = 0xD1;
    static constexpr Byte  kLabel         = 0xDC;
    static constexpr Byte  kLog           = 0xDD;
    static constexpr Byte  kTimeDrive     = 0xDE;
    static constexpr Byte  kExit          = 0xDF;

    //  No payload: a new connection, to which Casso's program replies with a
    //  Ready. The shim and older programs reply with one too, as they do
    //  to any command they don't have.
    static constexpr Byte  kHello         = 0xFF;

    //  The bytes reserved from the PC to Casso's program under the stream
    //  rules (CassoLinkHost::HasStreamRules). In a packet, a byte of one of
    //  these values is sent as kStreamEscape and the byte EOR kEscapeFlip.
    static constexpr Byte  kStreamEscape    = 0xDC;
    static constexpr Byte  kStreamHeartbeat = 0xDD;
    static constexpr Byte  kStreamResync    = 0xDE;
    static constexpr Byte  kStreamCancel    = 0xDF;
    static constexpr Byte  kEscapeFlip      = 0x20;

    //  Write track's sector of zeros, as its track and sector alone, which the
    //  Apple fills in.
    static constexpr Byte  kSectorBlank   = 0xE0;

    //  A Full Send's screen, and its pause for Space or Q. Key has the same
    //  command byte as Wait for key, and one byte: the key's code, kKeyQuit also
    //  unprompted during a Full Send, kKeyFullSend unprompted on the standard
    //  screen, and kKeyNone once a second in a pause. Wait for key's first byte
    //  is kWaitTyped while a line is typed, when every key is sent, or
    //  kWaitKeys for the session's keys alone; its lines follow it.
    static constexpr Byte  kSessionScreen = 0xE1;
    static constexpr Byte  kWaitForKey    = 0xE2;
    static constexpr Byte  kSetColumns    = 0xE3;
    static constexpr Byte  kReadCrcs      = 0xE4;
    static constexpr Byte  kSectorCrcs    = 0xE5;
    static constexpr Byte  kFault         = 0xE6;     // a Debug build's program alone

    //  Measure track, drive and track, and Track measure in reply: the nibbles
    //  from the step to sector 0's address field and the nibbles in a turn,
    //  each low byte first, and the field's volume.
    static constexpr Byte  kMeasureTrack  = 0xEC;
    static constexpr Byte  kTrackMeasure  = 0xED;
    static constexpr Byte  kKeySpace      = 0xA0;
    static constexpr Byte  kKeyQuit       = 0xD1;
    static constexpr Byte  kKeyNone       = 0x00;
    static constexpr Byte  kKeyFullSend   = 0xC6;
    static constexpr Byte  kKeyDrive1     = 0xB1;
    static constexpr Byte  kKeyDrive2     = 0xB2;
    static constexpr Byte  kKeyVerify     = 0xD6;
    static constexpr Byte  kKeyPrefix     = 0xD0;
    static constexpr Byte  kKeyReturn     = 0x8D;
    static constexpr Byte  kKeyEscape     = 0x9B;
    static constexpr Byte  kKeyLeft       = 0x88;
    static constexpr Byte  kKeyDelete     = 0xFF;
    static constexpr Byte  kKeyRawDrive1  = 0x01;     // pressed on the PC, never sent by the Apple
    static constexpr Byte  kKeyRawDrive2  = 0x02;
    static constexpr Byte  kWaitKeys      = 0x00;
    static constexpr Byte  kWaitTyped     = 0x01;

    //  Krunch: the drive, then the CRC-16/XMODEM of the Apple Pascal directory
    //  the host checked, low byte first. Krunch progress in reply has the
    //  percentage done and the files moved.
    static constexpr Byte  kKrunch         = 0xE7;
    static constexpr Byte  kKrunchProgress = 0xE8;

    //  Load module: with no payload, the module loaded's id and version in
    //  reply, 0 and 0 for none; with an offset into the module and bytes,
    //  an Acknowledge with the offset; with $FFFF alone, the module checked,
    //  and its id and version in reply, 0 and 0 when it fails.
    static constexpr Byte    kLoadModule      = 0xE9;
    static constexpr Word    kModuleCheck     = 0xFFFF;
    static constexpr size_t  kModuleChunk     = 240;

    //  The capture module's request: the percentages at its start and end,
    //  the drive, the quarter-track position and the delay. Its reply is the
    //  read's kCapturePages pages encoded (CaptureStream::Decode), in Capture
    //  data packets of a sequence number, 256 bytes of the encoding and their
    //  CRC-16/XMODEM, low byte first; then a Status. The build for a
    //  language card reads kCaptureCardPages, and its delay byte has
    //  kCompareTurn to compare the read with the stored turn, the first
    //  kStoredTurnPages pages of an earlier read, and kStoreTurn to store this
    //  read once it is sent (CaptureStream::DecodeTurn).
    static constexpr Byte    kCapture          = 0xEA;
    static constexpr Byte    kCaptureData      = 0xEB;
    static constexpr size_t  kCapturePages     = 53;
    static constexpr size_t  kCaptureCardPages = 52;
    static constexpr size_t  kStoredTurnPages  = 46;
    static constexpr Byte    kCompareTurn      = 0x40;
    static constexpr Byte    kStoreTurn        = 0x20;
    static constexpr int     kQuarterTracks    = 140;

    //  The block module's requests (Block.s): List block devices, with
    //  Block devices in reply; Read blocks, with a Block data packet for
    //  each block, then a Status; and Write blocks, with an Acknowledge
    //  that requests each block's Block data, then a Status.
    static constexpr Byte    kListBlocks      = 0xEE;
    static constexpr Byte    kBlockDevices    = 0xEF;
    static constexpr Byte    kReadBlocks      = 0xF0;
    static constexpr Byte    kBlockData       = 0xF1;
    static constexpr Byte    kWriteBlocks     = 0xF2;
    static constexpr size_t  kBlockSize       = 512;

    //  A read's blocks come as Block plain, Block data's fields with no EOR
    //  check, or Block runs. In both, a read asked for with no CRC
    //  (kBlockNoCrc in the request's flags) has 0 for its CRC, which isn't
    //  checked. Block runs: the block, its bytes with each run
    //  of 4 or more of a byte as kRunEscape, the run's length less 4 and the
    //  byte, and a kRunEscape alone as kRunEscape and kRunLiteral, then the
    //  CRC of the block and the bytes as sent. The CRC covers the payload, so
    //  its EOR is 0 and isn't checked.
    static constexpr Byte    kBlockRuns       = 0xF8;
    static constexpr Byte    kBlockPlain      = 0xF9;
    static constexpr Byte    kRunEscape       = 0xDB;
    static constexpr Byte    kRunLiteral      = 0xFF;
    static constexpr size_t  kRunMinimum      = 4;
    static constexpr Byte    kBlockVerify     = 0x01;
    static constexpr Byte    kBlockNoCrc      = 0x02;

    //  The 13-sector module's Write nibble track: the drive, the track and the
    //  stream's length; an Acknowledge requests the stream, in a Nibble data
    //  packet with its CRC, and a Status ends it. In the stream, a byte with
    //  its top bit set is a nibble and a 0 a self-sync byte.
    static constexpr Byte    kWriteNibbleTrack = 0xF3;
    static constexpr Byte    kNibbleData       = 0xF4;
    static constexpr size_t  kMaxNibbleStream  = 0x3500;

    //  The 13-sector module's Write raw track: the drive, the quarter-track
    //  position and the count of bytes, low byte first; then the stream as
    //  Write nibble track's (RawWriteStream::BuildModuleStream).
    static constexpr Byte    kWriteRawTrack    = 0xFA;

    //  A drive's note: the drive, then the text, at most kNoteLength
    //  characters, drawn on the drive's row in place of its idle text until
    //  another note replaces it. An empty text clears it. The program's
    //  NOTELEN is the same.
    static constexpr Byte    kDriveNote        = 0xFB;
    static constexpr size_t  kNoteLength       = 36;

    //  The 13-sector module's Read 13-sector track: the drive, the track and
    //  the sectors requested, a bit each, low byte first. The reply is a
    //  13-sector data packet for each sector found, in physical order: the
    //  sector, its data field's nibbles as the drive read them and their CRC;
    //  or the sector with kNoDataField set alone, for one with no data field.
    //  A Status ends it, its count the packets.
    static constexpr Byte    kReadThirteenTrack = 0xF6;
    static constexpr Byte    kThirteenData      = 0xF7;
    static constexpr size_t  kThirteenSectors   = 13;
    static constexpr size_t  kThirteenField     = 411;
    static constexpr Byte    kNoDataField       = 0x80;

    //  The CassoLink ProDOS disk's block driver's request, from the Apple:
    //  the drive, the operation (kVirtualStatus, kVirtualRead or
    //  kVirtualWrite) and the block, low byte first, and for a write the
    //  block and its CRC. The reply has ProDOS's error, then for a status the
    //  drive's blocks and for a read the block and its CRC.
    static constexpr Byte    kVirtualBlock     = 0xF5;

    //  The Sider module's Sider probe: the part, the slot and a page. The
    //  reply is one packet with the same code, as sendpage builds it.
    static constexpr Byte    kSiderProbe       = 0xFE;

    //  The drive test module's requests and replies (DriveTest.s). Their
    //  bytes are below the other commands', which use $C1 to $FE.
    static constexpr Byte    kDriveTestSpeed         = 0x80;
    static constexpr Byte    kDriveTestSpeedReading  = 0x81;
    static constexpr Byte    kDriveTestVerify        = 0x82;
    static constexpr Byte    kDriveTestTrack         = 0x83;
    static constexpr Byte    kDriveTestScan          = 0x84;
    static constexpr Byte    kDriveTestScanReading   = 0x85;
    static constexpr Byte    kDriveTestResults       = 0x86;
    static constexpr Byte    kDriveTestPage          = 0x87;

    //  The PC's keepalive for a running speed test: one byte, outside any
    //  packet, after each speed reading. The test stops after about 2
    //  seconds without one.
    static constexpr Byte    kDriveTestAck           = 0x88;

    //  The step test module's requests and replies (StepTest.s), and the
    //  disk scan module's (DiskScan.s): kDiskScanRead has the drive, the
    //  first and last track, and the retries. A read of a track is a
    //  kDriveTestPage for each sector sent, then kDiskScanTrack: the track,
    //  its 16 results, the retry, and the angle from the track before
    //  (TrackAngle).
    static constexpr Byte    kStepTestStep           = 0x89;
    static constexpr Byte    kStepTestStepReading    = 0x8A;
    static constexpr Byte    kStepTestAlign          = 0x8B;
    static constexpr Byte    kStepTestAlignReading   = 0x8C;
    static constexpr Byte    kDiskScanRead           = 0x8D;
    static constexpr Byte    kDiskScanTrack          = 0x8E;

    //  The drive test module's disk check (DriveTest.s): the drive. The reply
    //  is a CMDDTPAGE for each sector of tracks 0, 1, 2, 3, and 17 that reads,
    //  then CMDDTCHECKR. The module then waits, motor off, for the go-ahead,
    //  CMDDTGO, whose payload is a writing command and its request.
    static constexpr Byte    kDriveTestCheck         = 0x8F;
    static constexpr Byte    kDriveTestCheckReply    = 0x90;
    static constexpr Byte    kDriveTestGo            = 0x91;

    //  The format and verify's phase (DriveTest.s): the track, then the
    //  phase: 0 its write starts, 1 its read, 2 the neighbor-track check's
    //  reread. Phase 3, with the sector after it, requests that sector's data
    //  in a pass whose data comes from the PC; the PC sends Sector data or a
    //  sector of one value.
    static constexpr Byte    kDriveTestPhase         = 0x92;

    //  The block module's Eject, a Read blocks request with a count of 0, and
    //  its Wait for a disk or a key: a count of units, each unit's slot and
    //  unit, then the lines. Its reply is Key, the key pressed or the place
    //  from 1 of the first unit with a disk in the drive.
    static constexpr Byte    kEjectDisk        = 0xFC;
    static constexpr Byte    kWaitForDisk      = 0xFD;
    static constexpr Byte    kVirtualStatus    = 0x00;
    static constexpr Byte    kVirtualRead      = 0x01;
    static constexpr Byte    kVirtualWrite     = 0x02;

    //  The longest row on the Session screen.
    static constexpr size_t  kSessionRowLength = 80;

    //  Time drive's marker, one a revolution, outside any packet.
    static constexpr Byte  kTimeMark     = 0xA5;

    //  The longest Label text the program draws.
    static constexpr size_t  kLabelLength = 38;

    //  The longest Log text the program draws, after the time.
    static constexpr size_t  kLogLength   = 34;

    //  The same in 80 columns.
    static constexpr size_t  kWideLogLength = 74;

    // Acknowledgement kinds.
    static constexpr Byte  kAck          = 0x06;
    static constexpr Byte  kNak          = 0x15;
    static constexpr Byte  kCan          = 0x18;
    static constexpr Byte  kEnq          = 0x05;

    //  ADTPro's server numbers its first UDP reply one past this.
    static constexpr Byte  kFirstAdtProPacketNumber = 1;

    static constexpr size_t  kPageSize   = 256;
    static constexpr size_t  kSectorSize = 256;

    //  Every packet's command, ADTPro's and Casso's, each once, so no two
    //  have the same byte: CassoLinkCodecTests checks it. LinkProgram puts
    //  each one with an assembler name ahead of the Apple sources it
    //  assembles, and the sources don't define any. Acknowledge is
    //  ADTPro's, and Casso's program sends it too.
    struct Command
    {
        Byte          value;
        const char *  symbol;      // the Apple sources' name, or nullptr for ADTPro's alone
    };

    static constexpr Command  kCommands[] =
    {
        { kCd,            nullptr       },
        { kDirectory,     nullptr       },
        { kGet,           nullptr       },
        { kPut,           nullptr       },
        { kBatch,         nullptr       },
        { kNibble,        nullptr       },
        { kMultiple,      nullptr       },
        { kSize,          nullptr       },
        { kImageData,     nullptr       },
        { kSummary,       nullptr       },
        { kHome,          nullptr       },
        { kSendFile,      nullptr       },
        { kVirtualDrive,  nullptr       },
        { kAcknowledge,   "CMDACK"      },
        { kReady,         "CMDREADY"    },
        { kIdle,          "CMDIDLE"     },
        { kSectorData,    "CMDDATA"     },
        { kSectorNibbles, "CMDNIBS"     },
        { kLoadProgram,   "CMDLOAD"     },
        { kSetSpeed,      "CMDSPEED"    },
        { kReadSectors,   "CMDREAD"     },
        { kWriteSectors,  "CMDWRITE"    },
        { kFormatTrack,   "CMDFORMAT"   },
        { kWriteTrack,    "CMDWTRACK"   },
        { kStatus,        "CMDSTATUS"   },
        { kCancel,        "CMDCANCEL"   },
        { kLabel,         "CMDLABEL"    },
        { kLog,           "CMDLOG"      },
        { kTimeDrive,     "CMDTIME"     },
        { kExit,          "CMDEXIT"     },
        { kHello,         "CMDHELLO"    },
        { kSectorBlank,   "CMDBLANK"    },
        { kSessionScreen, "CMDSCREEN"   },
        { kWaitForKey,    "CMDKEY"      },
        { kSetColumns,    "CMDCOLS"     },
        { kReadCrcs,      "CMDREADCRC"  },
        { kSectorCrcs,    "CMDCRCS"     },
        { kFault,         "CMDFAULT"    },
        { kKrunch,        "CMDKRUNCH"   },
        { kKrunchProgress, "CMDKPROG"   },
        { kLoadModule,    "CMDMODULE"   },
        { kCapture,       "CMDCAPTURE"  },
        { kCaptureData,   "CMDCAPDATA"  },
        { kMeasureTrack,  "CMDMEASURE"  },
        { kTrackMeasure,  "CMDMEASURED" },
        { kListBlocks,    "CMDBLKLIST"  },
        { kBlockDevices,  "CMDBLKDEVS"  },
        { kReadBlocks,    "CMDBLKREAD"  },
        { kBlockData,     "CMDBLKDATA"  },
        { kWriteBlocks,   "CMDBLKWRITE" },
        { kBlockRuns,     "CMDBLKRUNS"  },
        { kEjectDisk,     "CMDBLKEJECT" },
        { kWaitForDisk,   "CMDBLKWAIT"  },
        { kBlockPlain,    "CMDBLKPLAIN" },
        { kWriteNibbleTrack, "CMDWNIBS"  },
        { kNibbleData,    "CMDNIBDATA"  },
        { kWriteRawTrack, "CMDWRAW"     },
        { kDriveNote,     "CMDNOTE"     },
        { kReadThirteenTrack, "CMDRD13" },
        { kThirteenData,  "CMDSEC13"    },
        { kVirtualBlock,  "CMDVBLOCK"   },
        { kSiderProbe,    "CMDSIDER"    },
        { kDriveTestSpeed,        "CMDDTSPEED"   },
        { kDriveTestSpeedReading, "CMDDTSPEEDR"  },
        { kDriveTestVerify,       "CMDDTVERIFY"  },
        { kDriveTestTrack,        "CMDDTTRACK"   },
        { kDriveTestScan,         "CMDDTSCAN"    },
        { kDriveTestScanReading,  "CMDDTSCANR"   },
        { kDriveTestResults,      "CMDDTRESULTS" },
        { kDriveTestPage,         "CMDDTPAGE"    },
        { kDriveTestAck,          "CMDDTACK"     },
        { kStepTestStep,          "CMDSTSTEP"    },
        { kStepTestStepReading,   "CMDSTSTEPR"   },
        { kStepTestAlign,         "CMDSTALIGN"   },
        { kStepTestAlignReading,  "CMDSTALIGNR"  },
        { kDiskScanRead,          "CMDDSREAD"    },
        { kDiskScanTrack,         "CMDDSTRACK"   },
        { kDriveTestCheck,        "CMDDTCHECK"   },
        { kDriveTestCheckReply,   "CMDDTCHECKR"  },
        { kDriveTestGo,           "CMDDTGO"      },
        { kDriveTestPhase,        "CMDDTPHASE"   },
    };

    static HRESULT   Encode            (Byte command, std::span<const Byte> payload, std::vector<Byte> & out);
    static HRESULT   EncodeImageData   (Word startBlock, std::span<const Byte> data, std::vector<Byte> & out);
    static HRESULT   EncodeSectorData  (Byte track, Byte sector, std::span<const Byte> data, std::vector<Byte> & out);
    static HRESULT   EncodeSectorBlank (Byte track, Byte sector, Byte value, std::vector<Byte> & out);
    static HRESULT   EncodeAcknowledge (Byte kind, Word block, std::vector<Byte> & out);

    //  A packet's bytes as they are sent under the stream rules.
    static void      EscapeStream      (std::span<const Byte> packet, std::vector<Byte> & out);

    //  A reply to ADTPro's Ethernet client: the packet number, then the reply's
    //  bytes as they go over a serial line.
    static void      EncodeAdtProDatagram (Byte packetNumber, std::span<const Byte> reply, std::vector<Byte> & out);

    // One packet from the front of `in`: with outComplete set, the packet and
    // the bytes it took; with it clear, nothing, as `in` ends inside the
    // packet. ERROR_INVALID_DATA when the packet is damaged, with the bytes to
    // skip -- one when the envelope is bad, so the caller looks for the next
    // start, and the whole packet when only its payload is.
    static HRESULT   Decode            (std::span<const Byte> in, size_t & outConsumed, CassoLinkPacket & outPacket, bool & outComplete);

    // The track, sector and 256 bytes of a Sector data packet, once its CRC
    // is checked.
    static HRESULT   ParseSectorData   (const CassoLinkPacket & packet, Byte & outTrack, Byte & outSector, std::span<Byte> outData);

    // The block and its 512 bytes from a Block data, Block plain or Block runs
    // packet, with its CRC checked when `checkCrc` is set. ERROR_INVALID_DATA
    // for any other packet or one that doesn't decode to a whole block, and
    // ERROR_CRC for a failed CRC.
    static HRESULT   ParseBlock        (const CassoLinkPacket & packet, bool checkCrc, uint32_t & outBlock, std::vector<Byte> & outData);

    // Sector nibbles: the track, the sector, its data field's 343 nibbles as
    // DiskFieldFormat encodes them, and their CRC. Write sectors sends
    // these, so the Apple writes them as they are rather than encoding them.
    static HRESULT   EncodeSectorNibbles (Byte track, Byte sector, std::span<const Byte> data, std::vector<Byte> & out);
    static HRESULT   ParseSectorNibbles  (const CassoLinkPacket & packet, Byte & outTrack, Byte & outSector, std::span<Byte> outData);

    static Word      ComputeCrc        (std::span<const Byte> data);
    static Byte      ComputeEor        (std::span<const Byte> data);
    static void      EncodePages       (std::span<const Byte> data, std::vector<Byte> & out);

    // Decodes `length` bytes from the front of `in`, as EncodePages wrote
    // them. outComplete is clear when `in` ends first.
    static HRESULT   DecodePages       (std::span<const Byte> in, size_t length, size_t & outConsumed, std::vector<Byte> & outData, bool & outComplete);

private:
    static constexpr size_t  kEnvelopeSize = 5;

    static void      AppendEnvelope    (Byte command, Word length, std::vector<Byte> & out);
    static HRESULT   DecodeFramed      (std::span<const Byte> in, size_t length, size_t & outConsumed, CassoLinkPacket & outPacket, bool & outComplete);
    static HRESULT   DecodeImageData   (std::span<const Byte> in, size_t length, size_t & outConsumed, CassoLinkPacket & outPacket, bool & outComplete);
};
