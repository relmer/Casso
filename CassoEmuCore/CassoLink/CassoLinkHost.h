#pragma once

#include "Pch.h"

#include "CassoLink/Host/BlockOrderTuner.h"
#include "CassoLink/Host/CassoLinkAdtProServer.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/CassoLinkClient.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkFault.h"
#include "CassoLink/LinkThroughput.h"
#include "CassoLink/Diagnostics/IDiskCheckLink.h"
#include "CassoLink/Diagnostics/IDiskRecoveryLink.h"

class IByteStream;
class CassoLinkVirtualDrives;
class RawWritePass;
class RawWriteStream;
class CaptureTurn;
class IDiskCheckPrompt;
enum class DiskCheckOutcome;
struct DiskCheckResult;





////////////////////////////////////////////////////////////////////////////////
//
//  ICassoLinkFolder
//
//  The image folder CassoLinkHost serves from: its files by name, read and
//  written whole. A write replaces the file in one step, so a failed transfer
//  writes nothing. With no folder open, as when Casso Explorer's tab is on
//  This PC, every request for a file or folder has ADTPro's unable status
//  for it.
//
////////////////////////////////////////////////////////////////////////////////

class ICassoLinkFolder
{
public:
    virtual ~ICassoLinkFolder () = default;

    virtual bool         IsOpen          () const                                                    = 0;

    //  As ADTPro's Directory prints it: the full path, with a trailing
    //  separator.
    virtual std::string  GetPath         () const                                                    = 0;
    virtual HRESULT      List            (std::vector<std::string> & outNames)                       = 0;
    virtual bool         Exists          (const std::string & name)                                  = 0;
    virtual HRESULT      Read            (const std::string & name, std::vector<Byte> & outBytes)     = 0;
    virtual HRESULT      Write           (const std::string & name, const std::vector<Byte> & bytes)  = 0;

    //  Bytes written over the file's at offset, for a VSDrive write of one block.
    virtual HRESULT      WriteAt         (const std::string & name, uint64_t offset, std::span<const Byte> bytes) = 0;
    virtual HRESULT      ChangeDirectory (const std::string & name)                                  = 0;

    //  A file listed first in a directory listing, ahead of the sorted
    //  names; empty for none.
    virtual std::string  GetPinnedName   () const                                                    { return std::string(); }
};





struct CassoLinkStatus
{
    Byte  operation      = 0;
    Byte  drive          = 0;
    Byte  track          = 0;
    Byte  done           = 0;
    Byte  error          = 0;
    bool  writeProtected = false;   // the drive's disk, as the program sensed it at the operation's start
    bool  thirteenSector = false;   // and whether a 13-sector address field passed during it
};

//  A ProDOS block device or SmartPort unit, as the block module lists it:
//  its slot; its unit, a SmartPort unit's number or a ProDOS drive, 1 or 2;
//  its blocks; its kind, a SmartPort unit's type or kNoKind; and its volume
//  name, empty when block 2 isn't a ProDOS volume header. On an Apple ///,
//  the slot is the SOS device's number, the unit SOS's unit, and the device
//  its name, as .D1. A SmartPort unit's device is the name its device
//  information block has, such as UNIDISK 3.5, and subtype is the block's.
//  runBlocks is the most blocks the module collects in memory before it sends
//  or writes them, 0 for a module that sends or writes each one at once.
//  isWholeDrive is true for a Sider's whole drive, unit 0 of kind
//  kWholeDriveKind, whose block b is the drive's sectors 2b and 2b + 1.
struct CassoLinkBlockDevice
{
    static constexpr Byte  kNoKind         = 0xFF;
    static constexpr Byte  kWholeDriveKind = 0xFE;

    Byte          slot         = 0;
    Byte          unit         = 0;
    bool          isSmartPort  = false;
    bool          isWholeDrive = false;
    uint32_t      blocks       = 0;
    Byte          kind         = kNoKind;
    Byte          subtype      = 0;
    Byte          runBlocks    = 0;
    std::string   volume;
    std::string   device;

    //  A Sider's partition, listed after its whole drive: its number from 1,
    //  0 for any other device, its first block on the whole drive, and
    //  whether its bytes are a DOS volume's sectors in track and sector order.
    Byte          partition    = 0;
    uint32_t      firstBlock   = 0;
    bool          dosSectors   = false;

    //  The blocks of a request from first, at most `most`. On a 400K or 800K
    //  disk the request ends on a track or a side (Disk35Zones), so the
    //  module's runs don't wait a turn for a sector of the next.
    Byte  GetRunCount (uint32_t first, uint32_t most) const;
};





////////////////////////////////////////////////////////////////////////////////
//
//  ICassoLinkBlockIo
//
//  A block device's blocks read and written: CassoLinkHost through the
//  block module, and a fake in tests.
//
////////////////////////////////////////////////////////////////////////////////

class ICassoLinkBlockIo
{
public:
    virtual ~ICassoLinkBlockIo () = default;

    virtual HRESULT  ReadBlocks       (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus) = 0;
    virtual HRESULT  WriteBlocks      (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus)          = 0;

    //  The unit's disk ejected; the Status's error is the firmware's.
    virtual HRESULT  EjectDisk        (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus)                                                                 = 0;

    //  The lines drawn until a key is pressed, in outKey, or a disk is in
    //  one of the units, outUnit its place in units from 1, or 0 for a key.
    virtual HRESULT  WaitForDiskOrKey (const std::vector<CassoLinkBlockDevice> & units, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit)          = 0;
};





//  A capture read's times: from its request to its first packet, which is
//  mostly the arm's step and the read, and from its first packet to its
//  Status, which is mostly the line; and the bytes of the encoding.
struct CaptureTiming
{
    double  diskMs    = 0.0;
    double  lineMs    = 0.0;
    size_t  sentBytes = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  CassoLinkHost
//
//  The PC end of the link for ADTPro's own clients: CD, Directory, Size, Get,
//  Put, Batch, Summary and Home, and virtual drives over 512-byte blocks.
//  Nibble and Multiple have ADTPro's unable reply, as raw tracks are the
//  protected-disk follow-on's; Send File has Home in reply, as the bootstrap
//  files are ADTPro's and not Casso's.
//
//  ServeOne waits for one request and serves it, including the whole
//  transfer a Get, Put or Batch starts. A transfer ends when the client
//  sends its Summary or acknowledges the block past the image's end; it fails
//  when a packet is resent kMaxResends times without success, the host then
//  sending Home as ADTPro's does, or when no byte arrives within the reply
//  timeout. A failed transfer writes nothing, and its result is stored for
//  GetLastResult while the host goes on serving; only a broken stream ends
//  ServeOne with a failure.
//
//  Casso's own client sends Ready instead of ADTPro's commands. ServeOne
//  sends the current program in reply when the client's version differs. The
//  operations below wait for the client's next Ready and send it the
//  operation in reply; the program is loaded first in the same way. Each
//  returns S_OK with the client's Status once the client finished, and a disk
//  error, such as a write-protected disk, is the Status's error code. A
//  failure of the link itself is the HRESULT.
//
//  Under the stream rules (HasStreamRules), the program sends one Ready for
//  each return to its main loop. That Ready is good until the PC's next
//  packet, however old it is, and the host sends a heartbeat every
//  kHeartbeatMs until then. An Idle marks the end of an operation, or with a
//  byte, the PC's work between an operation's requests. A reply that is late
//  is followed by a resync, and a request is sent again only after a Ready. An
//  older program sends Ready each second, and ServeOne sends Idle in reply to
//  each.
//
////////////////////////////////////////////////////////////////////////////////

class CassoLinkHost : public CassoLinkHostTypes, public ICassoLinkBlockIo, public IDiskCheckLink, public IDiskRecoveryLink
{
public:

    static constexpr int     kMaxResends         = 5;

    //  Loads in a row of a program whose CRC differs from the image, after
    //  which the link fails with HRESULT_FROM_WIN32 (ERROR_CRC).
    static constexpr int     kMaxProgramReloads  = 2;

    //  The time after the last packet sent or decoded at which the Readies of
    //  a program before the stream rules are stale (AwaitReady), as it sends
    //  one a second, and the reads of the line that drop them.
    static constexpr DWORD   kStaleReadyMs       = 1500;
    static constexpr int     kDiscardReads       = 64;

    //  How long a wait for the client's Ready lasts before the wait observer
    //  is called.
    static constexpr DWORD   kWaitNoticeMs       = 3000;

    //  A request the client did not take: it sent Ready again, idle, in
    //  place of a reply. HRESULT_FROM_WIN32 (ERROR_RETRY).
    static constexpr HRESULT kLostRequest        = (HRESULT) 0x800704D5;

    //  Under the stream rules: the time between heartbeats, from a request's
    //  last byte to the first resync, and from a resync to the next; the
    //  resyncs with no reply after which the Apple counts as gone; and how
    //  long bytes that make no packet can go on past a command's limit.
    static constexpr DWORD   kHeartbeatMs        = 50;
    static constexpr DWORD   kReplyMs            = 2000;
    static constexpr DWORD   kResyncMs           = 1000;
    static constexpr int     kMostResyncs        = 3;
    static constexpr DWORD   kNoiseMs            = 10000;

    //  A drive test's packets can be many seconds apart, as with tracks that
    //  can't be read. A resync during a test does nothing, and the 6551 can
    //  drop a Cancel sent right after one, so none is sent before this.
    static constexpr DWORD   kDriveTestMs        = 30000;

    static constexpr size_t  kSectorSize         = 256;
    static constexpr size_t  kDosImageSize       = 143360;

    //  A nibble send: 35 tracks, each a capture of 26 blocks with two
    //  revolutions, and a .nib track of one revolution.
    static constexpr size_t  kNibbleTracks       = 35;
    static constexpr size_t  kNibbleCapture      = 13312;
    static constexpr size_t  kNibbleTrackSize    = 6656;

    //  A raw write's stream is sent in pieces of this many bytes.
    static constexpr size_t  kRawPieceBytes      = 1024;

    //  A raw write's request: the drive, the position, the count, the two
    //  percentages, then at kRawMarkerAt a marker's length, its position and
    //  up to kRawMarkerMax nibbles.
    static constexpr size_t  kRawMarkerAt        = 6;
    static constexpr size_t  kRawMarkerMax       = 6;
    static constexpr size_t  kRawRequestBytes    = kRawMarkerAt + 2 + kRawMarkerMax;

    //  Casso's client's Status error codes.
    static constexpr Byte    kErrorNone           = 0x00;
    static constexpr Byte    kErrorWriteProtected = 0x10;
    static constexpr Byte    kErrorNotFound       = 0x20;
    static constexpr Byte    kErrorData           = 0x30;
    static constexpr Byte    kErrorVerify         = 0x40;
    static constexpr Byte    kErrorLink           = 0x50;
    static constexpr Byte    kErrorDrive          = 0x60;
    static constexpr Byte    kErrorChanged        = 0x70;   // Krunch: the directory isn't the one checked

    //  One-byte replies to commands, ADTPro's values.
    static constexpr Byte    kReplyOk          = 0x00;
    static constexpr Byte    kReplyNotFound    = 0x02;
    static constexpr Byte    kReplyNotAnImage  = 0x04;
    static constexpr Byte    kReplyUnableToCd  = 0x06;

    static constexpr Byte    kDriveWrite1      = 0x02;
    static constexpr Byte    kDriveRead3Drive1 = 0x03;

    CassoLinkHost (std::shared_ptr<IByteStream> stream, ICassoLinkFolder & folder, ClockFn clock);

    //  The images virtual drives 1 and 2 serve, by name in the folder;
    //  ADTPro's defaults until set.
    void     SetVirtualDrive (int drive, const std::string & name) { m_adtProServer.SetVirtualDrive (drive, name); }
    void     SetClients      (Clients clients) { m_adtProServer.m_clients = clients; }

    //  The drives the CassoLink ProDOS disk's block driver reads and writes
    //  (CassoLinkCodec::kVirtualBlock). With none set, each request's reply
    //  is ProDOS's no-device error.
    void     SetVirtualDrives (CassoLinkVirtualDrives * drives) { m_virtualDrives = drives; }
    void     SetReplyTimeout  (DWORD timeoutMs) { m_adtProServer.m_replyTimeoutMs = timeoutMs; }

    //  How long an operation for Casso's client waits for each packet, and an
    //  ADTPro transfer for the client's next packet. The default allows for a
    //  machine paused in a debugger, and for ADTPro's client reading or
    //  writing its disk between packets.
    void     SetOperationTimeout (DWORD timeoutMs) { m_adtProServer.m_operationTimeoutMs = timeoutMs; }

    //  Casso's client, once one has sent Ready.
    bool             HasClient () const { return m_hasClient; }

    //  Whether ADTPro's own client has sent a request since the host was
    //  made.
    bool             HasAdtProClient () const { return m_adtProServer.m_adtProClient; }
    CassoLinkClient  GetClient       () const { return m_client; }

    //  Whether the disk in a drive, 1 or 2, was write-protected at the start
    //  of the latest operation on it; false before one.
    bool             IsWriteProtected (Byte drive) const { return drive >= 1 && drive <= 2 && m_writeProtected[drive - 1]; }

    //  A character of text for the Apple's screen: ? for one outside
    //  printable ASCII, and a capital for inverse text or an Apple with no
    //  small letters.
    Byte             ToAppleChar     (char ch, bool isInverse) const;

    //  How long since the last byte arrived from the Apple. An idle Apple sends
    //  nothing under the stream rules, so CheckIdleLink, not this, detects one
    //  that is gone.
    DWORD    GetSilenceMs () const;

    //  Whether the Apple runs only while the host reads (IByteStream::IsClockedByReads).
    bool     IsClockedByReads () const;

    void     SetActivitySink   (ActivityFn sink) { m_adtProServer.m_activity = std::move (sink); }
    void     ReportActivity    (const std::string & text) { if (m_adtProServer.m_activity) { m_adtProServer.m_activity (text); } }
    void     ReportVirtualDrop (bool sized) { if (!sized) { ReportActivity ("Dropped a virtual drive request: damaged, the computer sends it again"); } }
    void     ReportNak         (const CassoLinkPacket & packet, const std::string & item) { if (!packet.payload.empty() && packet.payload[0] == CassoLinkCodec::kNak) { ReportActivity ("Resent " + item + ": damaged on the computer"); } }

    //  Each run of blocks an ADTPro Get sends, reported once it is sent.
    void  SetSendProgressSink (SendProgressFn sink) { m_adtProServer.m_sendProgress = std::move (sink); }

    //  The bytes read from the line and the ADTPro requests decoded, as
    //  they arrive.
    void  SetReceiveSink      (ReceiveFn sink)      { m_adtProServer.m_receive = std::move (sink); }

    //  Each packet sent and received, as CassoLinkPacketText describes it, for
    //  a log; sent is false for one received. A pause's report of no key, once
    //  a second, and each Idle are left out, and a Ready appears only when it
    //  differs from the last one.
    using TraceFn = std::function<void (bool sent, const std::string & text)>;

    void     SetTraceSink    (TraceFn sink) { m_trace = std::move (sink); }

    //  The bytes on the line each way and the time since StartThroughput, on a
    //  line at aud, or 0 for a link with no baud rate.
    void            StartThroughput (DWORD baud);
    LinkThroughput  GetThroughput   () const;

    //  Called for each reply sent to a virtual drive request, with the
    //  model the installer's status request identified, or empty.
    using VirtualFn = std::function<void (const std::wstring & model)>;

    static constexpr size_t  kVirtualIdSize = 5;   // the ROM's identification bytes

    void     SetVirtualSink  (VirtualFn sink) { m_virtualServed = std::move (sink); }

    //  The chip the Apple's program is built for: a 6551, or an Uthernet II's
    //  W5100.
    void     SetProgramChip (LinkChip chip) { m_programChip = chip; m_program.clear(); }

    //  Whether the program sent to the Apple has the Fault command, which a
    //  Debug build's links and the tests of recovery turn on.
    void     SetFaultProgram (bool faults) { m_faultProgram = faults; m_program.clear(); }

    //  Whether a Ready's free card bit is ignored, so that every Apple is
    //  treated as having no free language card. A Debug build's
    //  --link-ignore-card turns it on.
    void     SetFreeCardIgnored (bool ignored) { m_ignoreFreeCard = ignored; }

    //  Whether a read's blocks come with their CRC, checked here. A link over
    //  Ethernet turns it off unless its settings ask for it.
    void     SetBlockCrc    (bool crc) { m_blockCrc = crc; }

    //  Whether each reply goes out as one datagram, as ADTPro's Ethernet
    //  client takes them: the bytes sent since the last read, behind a
    //  packet number one more than the last.
    void     SetDatagramReplies (bool datagrams) { m_datagramReplies = datagrams; }

    //  A fault for what follows: a PC byte's offset is counted from now, and
    //  the Apple's fault is sent ahead of the request it is for, counted from
    //  now. ERROR_NOT_SUPPORTED for the Apple's when the program has no Fault
    //  command.
    HRESULT  ArmFault (const LinkFault & fault);

    //  The activity line sent when the Apple-side program does not assemble.
    static std::string  DescribeAssemblyFailure (const std::string & errors);

    //  Whether the stream rules are in effect: the Apple's last Ready is from
    //  Casso's program at kProgramVersion, that version has the rules, and the
    //  link isn't a cassette's. With them off, packets are sent plain.
    bool     HasStreamRules        () const       { return m_streamRules; }

    //  For tests: the first program version with the stream rules, so either
    //  set of rules can be tested against the current version.
    void     SetStreamRulesVersion (Word version) { m_streamRulesVersion = version; }

    //  A heartbeat, when the next packet is the PC's to send and kHeartbeatMs
    //  have passed since the last one. The reads of the line call it, and so
    //  does a thread on a stream with a real clock.
    HRESULT  SendDueHeartbeat      ();

    //  After an operation of the user's and its notes: the program's label
    //  is cleared, and its drive's motor run-on starts.
    HRESULT  FinishOperation       ();

    //  Between operations: a resync once no packet has arrived for kReplyMs,
    //  and another each kResyncMs until a Ready. outLost is true after
    //  kMostResyncs of them with no Ready.
    HRESULT  CheckIdleLink         (bool & outLost);

    //  Whether a program just loaded has yet to send its Ready, and a prompt
    //  is due.
    bool     IsPromptDue           ();

    //  How the last request ended: S_OK, or why its transfer failed.
    HRESULT  GetLastResult () const { return m_adtProServer.m_lastResult; }

    HRESULT  ServeOne (DWORD timeoutMs) { return m_adtProServer.ServeOne (timeoutMs); }

    //  Casso's client's operations. A sector is the number in its address
    //  field; data is 256 bytes per sector, in the order of `sectors`. A sector
    //  the Apple didn't find is zeros and has its entry false in outRead, and
    //  the Status error is NOT FOUND.
    HRESULT  ReadSectors  (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & outData, CassoLinkStatus & outStatus);
    HRESULT  ReadSectors  (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & outData, std::vector<bool> & outRead, CassoLinkStatus & outStatus);
    HRESULT  WriteSectors (Byte drive, Byte track, std::span<const Byte> sectors, std::span<const Byte> data, CassoLinkStatus & outStatus);

    //  Each sector's CRC, read and computed on the Apple, so a read again takes a
    //  few bytes of the link. A sector not read has its entry false in outRead.
    HRESULT  ReadCrcs     (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Word> & outCrcs, std::vector<bool> & outRead, CassoLinkStatus & outStatus);
    //  `gap` is the self-sync bytes after each sector; 0 is the program's own.
    HRESULT  FormatTrack  (Byte drive, Byte track, Byte volume, CassoLinkStatus & outStatus, Byte gap = 0);

    //  A whole track, its 16 sectors in physical order, formatted under
    //  `volume` with their data in one revolution and read back.
    HRESULT  WriteTrack   (Byte drive, Byte track, Byte volume, std::span<const Byte> data, CassoLinkStatus & outStatus, Byte gap = 0);

    //  The drive's revolution in milliseconds, from the client's marker at
    //  each pass of sector 0 on `track`, over `revolutions` passes. Zero, with
    //  the Status's error, when the track has no sector 0 to time.
    HRESULT  TimeDrive    (Byte drive, Byte track, Byte revolutions, double & outRevolutionMs, CassoLinkStatus & outStatus);

    //  On the track before `track`, sector 0 found, the arm stepped to `track`,
    //  and the nibbles counted to its sector 0 and on through a turn, with
    //  that address field's volume. On track 0 fromStep is 0. Zeros, with the
    //  Status's error, when a track has no sector 0.
    struct TrackMeasure
    {
        Word  fromStep = 0;
        Word  turn     = 0;
        Byte  volume   = 0;
    };

    HRESULT  MeasureTrack (Byte drive, Byte track, TrackMeasure & outMeasure, CassoLinkStatus & outStatus);

    //  The Apple Pascal volume in the drive krunched on the Apple, after it
    //  checks that its directory's CRC is `directoryCrc`, the CRC of the
    //  directory the host checked. `progress` is called with the percentage
    //  and the files moved in each Krunch progress packet. Once the program has the request it
    //  reads nothing from the host but a Cancel, between files, so the request
    //  is sent again only when the Apple didn't take it; a Status lost after
    //  the Apple took it is ERROR_INVALID_DATA. A Cancel takes effect after
    //  the file being moved.
    using KrunchProgressFn = std::function<void (Byte percent, Byte filesMoved)>;

    HRESULT  Krunch       (Byte drive, Word directoryCrc, const KrunchProgressFn & progress, CassoLinkStatus & outStatus);

    //  The gap after each sector for a drive with this revolution: as long as
    //  lets 16 sectors fit in a revolution with a margin, from 4 to 40.
    static Byte  ComputeFormatGap (double revolutionMs);

    //  The //c's 65C02, at 14.318 MHz / 14 less a stretched cycle a scan line.
    static constexpr double  kCpuCyclesPerMs = 1020.484;

    //  The part of the user's operation the requests that follow cover, as
    //  percentages of the whole, for the bar on the program's status row; 0 and
    //  0, with which the bar is not redrawn, until set. Only a whole-disk transfer
    //  sets them, as the bar has a cell for each track.
    void     SetProgress    (Byte start, Byte end) { m_progressStart = start; m_progressEnd = end; }

    //  The Full Send drive whose row has a block read's progress, or 0.
    void     SetBarDrive    (Byte drive)           { m_barDrive = drive; }
    Byte     GetProgressEnd () const                { return m_progressEnd; }

    //  Called with true once a wait for the client's Ready has lasted
    //  noticeMs, and with false when that wait ends.
    void     SetWaitObserver (std::function<void (bool)> observer, DWORD noticeMs = kWaitNoticeMs) { m_waitObserver = std::move (observer); m_waitNoticeMs = noticeMs; }

    //  Whether the reads that follow are checks the PC reports itself, such as
    //  its read of each drive's catalog when it connects. Their requests set
    //  kQuietDrive in the drive, and no error is drawn on the Apple for them.
    static constexpr Byte  kQuietDrive = 0x80;

    void     SetQuiet       (bool quiet)            { m_quiet = quiet; }
    bool     IsQuiet        () const                { return m_quiet; }

    //  The client acknowledges at the old speed and then switches; the
    //  caller switches the line after this returns.
    HRESULT  SetSpeed     (Byte control);

    //  The user's operation as text for the program's screen, in capitals
    //  and cut to CassoLinkCodec::kLabelLength. The program draws it and
    //  sends Ready, which the next operation takes.
    HRESULT  SendLabel    (const std::string & text);

    //  A note on drive 1 or 2's row, cut to CassoLinkCodec::kNoteLength, or
    //  with an empty text, the note cleared. The program draws it and sends
    //  Ready.
    HRESULT  SendDriveNote (Byte drive, const std::string & text);

    //  A line for the program's history, newest at the top: the PC's time,
    //  as the Apple may have no clock, then the text, as SendLabel cuts it,
    //  to GetLogLength.
    HRESULT  SendLog      (int hour, int minute, const std::string & text);

    //  The longest history text after the time: CassoLinkCodec::kWideLogLength
    //  after SetColumns sets 80 columns, else CassoLinkCodec::kLogLength.
    size_t   GetLogLength () const { return m_wide ? CassoLinkCodec::kWideLogLength : CassoLinkCodec::kLogLength; }

    //  A Hello, to which a shim or program whose Ready went out before the
    //  host connected replies with another.
    HRESULT  PromptReady  ();

    //  Up to timeoutMs of the PC's work between an operation's requests, with
    //  an Idle with a byte sent, so the operation's label and the drive's
    //  motor stay on, and the PC isn't counted as gone. The Idle goes out once
    //  for each stretch of work, and to an older program after each Ready.
    HRESULT  AnswerBusy   (DWORD timeoutMs);

    //  A Full Send's screen, in the Session screen packet: whether the session
    //  is active, its tone, and its rows' text. Not active clears the rows and
    //  ends the session.
    //  80 columns where the Apple has them, or 40. The screen is drawn again.
    HRESULT  SetColumns        (bool wide);

    //  The module the program has loaded, 0 and 0 for none; and a module
    //  loaded, chunk by chunk, then checked. EnsureModule loads it when the
    //  program has another, or none, as a disk operation overwrites it.
    HRESULT  QueryModule       (Byte & outId, Byte & outVersion);
    HRESULT  LoadModule        (std::span<const Byte> module);
    HRESULT  EnsureModule      (std::span<const Byte> module);

    //  After a request the client didn't take, or a damaged reply: the line's
    //  errors are reported to the activity, and what the PC has received and
    //  not read is dropped, so the next AwaitReady takes a fresh Ready and
    //  both ends start again from a known state.
    HRESULT  RecoverLine       ();

    //  A raw read of a quarter-track position by the capture module, which
    //  must be loaded: the bytes as the Apple stored them, a sync byte with
    //  its top bit clear. A packet that fails its CRC, arrives out of order
    //  or doesn't decode fails the read. The delay is the second read of each
    //  byte's: 0 for 8 cycles, 1 for 12, with kRecalibrate added to take
    //  the arm to track 0 first. With a position to wait on, not kNoSync,
    //  the read starts a fixed time after the marker passes there
    //  (Capture.s); a marker that doesn't pass is the Status's error. With
    //  the build for a language card loaded and a stored turn given, the
    //  request has its bits for the stored turn, which is updated from the
    //  reply, and cleared when the read fails.
    static constexpr Byte  kNoSync      = 0xFF;
    static constexpr Byte  kRecalibrate = 0x80;

    //  A capture's Status's count of sectors done when the disk is
    //  write-protected.
    static constexpr Byte  kCaptureProtected = 1;

    HRESULT  CaptureQuarterTrack (Byte drive, Byte position, Byte delay, Byte startPercent, Byte endPercent, Byte syncPosition, std::span<const Byte> marker,
                                  std::vector<Byte> & outBytes, CassoLinkStatus & outStatus, CaptureTiming & outTiming, CaptureTurn * ioTurn = nullptr);

    //  The capture module for the program this host loads: the build for a
    //  language card when the program's Ready reports a free one.
    HRESULT  BuildCaptureModule  (std::vector<Byte> & outModule) const;

    //  A track written from a stream by the 13-sector module, which must be
    //  loaded: each byte with its top bit set a nibble, each 0 a self-sync
    //  byte (CassoLinkCodec::kWriteNibbleTrack). A write-protected disk is the
    //  Status's error.
    HRESULT  WriteNibbleTrack    (Byte drive, Byte track, std::span<const Byte> stream, CassoLinkStatus & outStatus);

    //  A track written as its bits by the 13-sector module, which must be
    //  loaded, at a quarter-track position from 0 to 139
    //  (CassoLinkCodec::kWriteRawTrack). E_INVALIDARG for a stream longer
    //  than the module's buffers. `percents` is the Apple bar's percentage at
    //  the track's start and end (GetTrackPercents or GetStepPercents).
    HRESULT  WriteRawTrack       (Byte drive, Byte position, const RawWriteStream & stream, std::array<Byte, 2> percents, CassoLinkStatus & outStatus);

    //  A pass of arcs written from a quarter-track position on, or a track
    //  written after a marker, as RawWritePass has built it, with the same
    //  command. With a marker, the status's done is
    //  RawWritePass::kMarkerMissed when the marker wasn't found.
    HRESULT  WriteRawPass        (Byte drive, const RawWritePass & pass, std::array<Byte, 2> percents, CassoLinkStatus & outStatus);

    //  A 13-sector request's last two bytes: the whole disk's percentage at
    //  the track's start and at its end, for the Apple's bar.
    static std::array<Byte, 2>  GetTrackPercents (Byte track);

    //  The same for step `index` of `count`, for an image whose tracks end
    //  before track 34.
    static std::array<Byte, 2>  GetStepPercents  (size_t index, size_t count);

    //  A 13-sector track's sectors in `requested`, a bit each, read by the
    //  13-sector module, which must be loaded (CassoLinkCodec::kReadThirteenTrack).
    //  outFields has 13 entries, each a sector's data field nibbles, or empty
    //  when it wasn't read or arrived damaged. outUnwritten has a bit for each
    //  sector with no data field.
    HRESULT  ReadThirteenTrack         (Byte drive, Byte track, Word requested, std::vector<std::vector<Byte>> & outFields, Word & outUnwritten, CassoLinkStatus & outStatus);
    HRESULT  BuildThirteenSectorModule (std::vector<Byte> & outModule) const;
    HRESULT  BuildRawWriteModule       (std::vector<Byte> & outModule) const;

    //  A part of the Sider module's Sider probe, which must be loaded
    //  (CassoLinkCodec::kSiderProbe): the part, the card's slot and a page.
    //  outPage has the reply's 256 bytes. A reply that isn't the probe's, is
    //  the wrong size, has another part or fails its CRC is ERROR_INVALID_DATA.
    static constexpr size_t  kSiderPageBytes = 256;

    HRESULT  SiderProbe                (Byte part, Byte slot, Byte page, std::array<Byte, kSiderPageBytes> & outPage);
    HRESULT  BuildSiderModule          (std::vector<Byte> & outModule) const;

    //  The diagnostics modules' requests (DriveTest.s, StepTest.s and
    //  DiskScan.s). RunDriveTest loads the module the command is in when the
    //  program has another, or none, sends a test's request, and passes each
    //  packet before the Status to `reply`: a speed reading, a track's
    //  results or a scan's readings. While it runs, a packet from any other
    //  thread waits until the Status arrives, except Cancel.
    //  ReadDriveTestResults reads the results area of the module loaded,
    //  which must be a diagnostics module: kDriveTestResultsPages pages, each
    //  checked against its CRC.
    static constexpr size_t  kDriveTestResultsPages = 8;

    using DriveTestReplyFn = std::function<void (const CassoLinkPacket & packet)>;

    //  The data of a format and verify pass whose data comes from the PC: the
    //  Apple's CMDDTPHASE with phase kDriveTestPhaseData requests a sector,
    //  and the sector this function fills in is sent as Sector data, or as a
    //  sector of one value when its bytes are all the same. With none set, a
    //  request is passed to `reply` and isn't answered.
    static constexpr Byte  kDriveTestPhaseData = 3;

    using DriveTestDataFn = std::function<HRESULT (int track, int sector, std::array<Byte, CassoLinkCodec::kSectorSize> & outData)>;

    void     SetDriveTestData          (DriveTestDataFn fn) { m_driveTestData = std::move (fn); }

    HRESULT  RunDriveTest              (Byte command, std::span<const Byte> request, const DriveTestReplyFn & reply, CassoLinkStatus & outStatus);

    //  DiskCheckGate's ReadyFn for the writing tests, or none.
    using DiskReadyFn = std::function<bool (const DiskCheckResult & result, Byte command, std::vector<Byte> & ioRequest, const std::function<void()> & keepWaiting)>;

    void     SetDiskReady              (DiskReadyFn fn) { m_diskReady = std::move (fn); }

    //  A writing test's request, sent only through DiskCheckGate: the disk
    //  check of drive first, then with DiskCheckOutcome::Go the request in
    //  the go-ahead and its replies as RunDriveTest passes them. For every
    //  other outcome nothing that writes is sent, and outStatus is the Status
    //  that ended the check. isConfirmedRun is DiskCheckGate::Open's. The
    //  Apple runs the request only when its drive is the drive checked.
    HRESULT  RunCheckedDriveTest       (Byte drive, Byte command, std::span<const Byte> request, IDiskCheckPrompt & prompt, bool isConfirmedRun,
                                        const DriveTestReplyFn & reply, CassoLinkStatus & outStatus, DiskCheckOutcome & outOutcome);

    HRESULT  RunDiskCheck              (Byte drive, DiskCheckReply & outReply, CassoLinkStatus & outStatus, bool & outIsWaiting) override;
    HRESULT  SendDiskCheckGo           (Byte command, std::span<const Byte> request) override;
    HRESULT  EndDiskCheck              (CassoLinkStatus & outStatus) override;
    HRESULT  KeepDiskCheckWaiting      () override { return SendDriveTestAck(); }

    //  The read-only scan's reads (DiskRecoveryScan). A capture the line
    //  drops is made again, kCaptureAttempts times in all, after the line is
    //  recovered. The Apple's progress bar is from kCaptureBarStart to
    //  kCaptureBarEnd percent for each.
    static constexpr int   kCaptureAttempts = 3;
    static constexpr Byte  kCaptureBarStart = 0;
    static constexpr Byte  kCaptureBarEnd   = 100;

    HRESULT  ReadDiskSectors           (std::span<const Byte> request, const DiskReplyFn & reply, CassoLinkStatus & outStatus) override;
    HRESULT  CancelDiskRead            () override { return Cancel(); }
    HRESULT  CaptureDiskTrack          (Byte drive, Byte position, bool isRecalibrated, std::vector<Byte> & outBytes, CassoLinkStatus & outStatus) override;

    HRESULT  ReadDriveTestResults      (std::vector<Byte> & outResults, CassoLinkStatus & outStatus);
    HRESULT  BuildDriveTestModule      (std::vector<Byte> & outModule) const;
    HRESULT  BuildDiagnosticsModule    (Byte command, std::vector<Byte> & outModule) const;
    bool     IsDriveTestRunning        () const { return m_driveTestRunning; }

    //  The block module's requests (Block.s), which must be loaded: each
    //  block device and SmartPort unit the Apple has; `count` blocks read
    //  from `first`, 512 bytes each in outData, as far as the Status's count
    //  of blocks done; and data's blocks written from `first`. With verify,
    //  each block is read again and compared on the Apple. A device's error
    //  is the Status's error, a firmware code below or kErrorVerify, with
    //  the block it failed on `first` plus the Status's count.
    static constexpr Byte    kBlockIoError       = 0x27;
    static constexpr Byte    kBlockNoDevice      = 0x28;
    static constexpr Byte    kBlockWriteProtect  = 0x2B;
    static constexpr Byte    kBlockOffline       = 0x2F;
    static constexpr size_t  kMaxBlocksARequest  = 255;

    HRESULT  ListBlockDevices    (std::vector<CassoLinkBlockDevice> & outDevices);
    HRESULT  ReadBlocks          (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus) override;
    HRESULT  WriteBlocks         (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus) override;
    HRESULT  EjectDisk           (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus) override;
    HRESULT  WaitForDiskOrKey    (const std::vector<CassoLinkBlockDevice> & units, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit) override;
    HRESULT  BuildBlockModule    (std::vector<Byte> & outModule) const;

    //  A block device's error as words for the user, with the block.
    static std::string  DescribeBlockError (Byte error, uint32_t block);

    //  A request of the module loaded, and the first packet in reply.
    HRESULT  RequestModule     (Byte command, std::span<const Byte> payload, CassoLinkPacket & outReply);

    //  The rows in as many Session screen packets as their bytes take, each
    //  with the index of its first row.
    HRESULT  SendSessionScreen  (bool active, Byte tone, const std::vector<std::string> & rows);
    HRESULT  SendScreenPart     (const std::vector<Byte> & screen);

    //  The standard screen, sent until the Apple's Ready reports it drawn.
    //  ERROR_RETRY when the Apple reports its Full Send screen after each.
    HRESULT  ClearSessionScreen ();

    static constexpr size_t  kSessionScreenBytes = 255;

    //  Space or Q on the Apple, with no drive running there: its code.
    //  Any Cancel ends the wait with ERROR_CANCELLED.
    HRESULT  WaitForKey   (const std::vector<std::string> & lines, Byte & outKey);

    //  A key pressed on the PC, from any thread. The next wait for a key
    //  ends with it, at the Apple's next report that no key is pressed: a
    //  Cancel ends the Apple's wait, and its Ready follows.
    void     PressKey     (Byte key) { m_hostKey = key; }

    //  As WaitForKey, with every key the Apple's keyboard sends, for a line
    //  typed there.
    HRESULT  WaitForAnyKey (const std::vector<std::string> & lines, Byte & outKey);

    //  Whether Q was pressed during a Full Send, since the last call.
    bool     TakeQuit   () { bool  quit = m_quit; m_quit = false; return quit; }

    //  Whether V was pressed during a Full Send, since the last call.
    bool     TakeVerifyToggle () { bool  toggle = m_verifyToggle; m_verifyToggle = false; return toggle; }

    //  Whether F was pressed on the Apple's standard screen, since the last call.
    bool     TakeFullSendRequest () { bool  request = m_fullSendRequest; m_fullSendRequest = false; return request; }

    //  Ends CassoLink on the Apple, and control returns to BASIC or the
    //  monitor there; nothing follows on the line.
    HRESULT  Exit         ();

    //  Stops the client's running operation from another thread. The client
    //  sends Ready next, and the operation then returns ERROR_CANCELLED.
    HRESULT  Cancel       ();

private:
    HRESULT  Fill            (size_t count, DWORD timeoutMs, bool & outFilled);
    HRESULT  DiscardReceived ();
    HRESULT  LoadChunk       (const std::vector<Byte> & chunk);
    void     Consume         (size_t count);
    HRESULT  ReadPacket      (DWORD timeoutMs, CassoLinkPacket & outPacket);
    void     TraceReceived   (const CassoLinkPacket & packet);
    HRESULT  AwaitRequest    ();
    HRESULT  Send            (std::span<const Byte> bytes);
    HRESULT  SendByte        (Byte value);
    HRESULT  FlushReply      ();

    void             UpdateStreamRules (const CassoLinkPacket & packet);
    void             EndStreamRules    ();

    //  The stream rules' parts of the wait for a Ready, the wait for a reply,
    //  and AnswerBusy.
    HRESULT          AwaitTurn         ();
    HRESULT          ReadStreamReply   (CassoLinkPacket & outPacket);
    HRESULT          AnswerBusyTurn    (DWORD timeoutMs);

    void             StartTurn         (bool isAtMain);
    HRESULT          TakeTurn          ();
    HRESULT          RecoverTurn       (uint64_t began);
    HRESULT          SendResync        ();
    bool             DropToReady       ();
    HRESULT          SendCancel        ();
    HRESULT          SendReadyOnly     (Byte command, std::span<const Byte> payload);
    HRESULT          WriteControl      (Byte value);
    void             PauseAfterBeat    ();
    void             RunHeartbeats     (std::stop_token stop);
    DWORD            GetBeatWaitMs     ();
    DWORD            GetRecoverWaitMs  () const;
    uint64_t         GetResyncDueMs    () const;
    static DWORD     GetQuietMs        (Byte command);
    static DWORD     GetLongestMs      (Byte command);
    static bool      IsDriveTest       (Byte command);
    static LinkChip  GetReadyChip      (Byte flags);

    //  A request whose stream the Apple requests with an Acknowledge, and
    //  again with a NAK, then a Status.
    HRESULT  SendStreamRequest (Byte command, std::span<const Byte> request, std::span<const Byte> stream, const std::string & item, CassoLinkStatus & outStatus, size_t pieceBytes = 0);

    //  A drive test's run on this thread, from before its request to its
    //  Status. WaitForDriveTest returns at once on that thread, and on any
    //  other waits until the run ends.
    HRESULT  AwaitDriveTestStart  (uint32_t cancelCount);
    void     BeginDriveTest       ();
    void     EndDriveTest         ();
    void     WaitForDriveTest     ();
    HRESULT  SendDriveTestAck     ();
    HRESULT  ReadDriveTestReplies (const DriveTestReplyFn & reply, CassoLinkStatus & outStatus);
    HRESULT  SendDriveTestData    (const CassoLinkPacket & packet);

    HRESULT  ServeReady        (const CassoLinkPacket & packet);
    HRESULT  ServeVirtualBlock (const CassoLinkPacket & packet);
    void     ReadClient        (const CassoLinkPacket & packet);
    HRESULT  CheckProgramCrc   (bool & outIntact);
    HRESULT  AssembleProgram   ();

    HRESULT  AwaitReady        ();
    HRESULT  ReadReply         (CassoLinkPacket & outPacket);
    HRESULT  WaitForKeyOnce    (Byte command, std::vector<Byte> prompt, const std::vector<std::string> & lines, Byte & outKey, Byte & outUnit);
    Byte     GetRequestDrive   (Byte drive) const { return m_quiet ? (Byte) (drive | kQuietDrive) : drive; }
    HRESULT  ReadSectorsOnce   (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Byte> & outData, std::vector<bool> & outRead, CassoLinkStatus & outStatus);
    HRESULT  ReadCrcsOnce      (Byte drive, Byte track, std::span<const Byte> sectors, std::vector<Word> & outCrcs, std::vector<bool> & outRead, CassoLinkStatus & outStatus);
    HRESULT  FormatTrackOnce   (Byte drive, Byte track, Byte volume, CassoLinkStatus & outStatus, Byte gap);
    HRESULT  TimeDriveOnce     (Byte drive, Byte track, Byte revolutions, double & outRevolutionMs, CassoLinkStatus & outStatus);
    HRESULT  EnsureMeasure     ();
    HRESULT  MeasureTrackOnce  (Byte drive, Byte track, TrackMeasure & outMeasure, CassoLinkStatus & outStatus);
    HRESULT  KrunchOnce        (Byte drive, Word directoryCrc, const KrunchProgressFn & progress, CassoLinkStatus & outStatus, bool & outTaken);
    HRESULT  SendSectorsOnce   (Byte command, std::vector<Byte> request, Byte track, std::span<const Byte> sectors,
                                std::span<const Byte> data, CassoLinkStatus & outStatus, std::span<const Byte> trailer);

    //  One attempt each of the block and module requests.
    HRESULT  QueryModuleOnce       (Byte & outId, Byte & outVersion);
    HRESULT  SendStreamRequestOnce (Byte command, std::span<const Byte> request, std::span<const Byte> stream, const std::string & item, CassoLinkStatus & outStatus, size_t pieceBytes);
    HRESULT  ReadThirteenTrackOnce (Byte drive, Byte track, Word requested, std::vector<std::vector<Byte>> & outFields, Word & outUnwritten, CassoLinkStatus & outStatus);
    HRESULT  SiderProbeOnce        (Byte part, Byte slot, Byte page, std::array<Byte, kSiderPageBytes> & outPage);
    HRESULT  ListBlockDevicesOnce  (std::vector<CassoLinkBlockDevice> & outDevices);
    HRESULT  ReadBlocksOnce        (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::vector<Byte> & outData, CassoLinkStatus & outStatus);
    HRESULT  EjectDiskOnce         (const CassoLinkBlockDevice & device, CassoLinkStatus & outStatus);
    HRESULT  WriteBlocksOnce       (const CassoLinkBlockDevice & device, uint32_t first, std::span<const Byte> data, bool verify, CassoLinkStatus & outStatus);

    static bool  IsKeyReport  (const CassoLinkPacket & packet) { return packet.command == CassoLinkCodec::kWaitForKey && packet.payload.size() == 1 && (packet.payload[0] == CassoLinkCodec::kKeyQuit || packet.payload[0] == CassoLinkCodec::kKeyFullSend || packet.payload[0] == CassoLinkCodec::kKeyVerify); }
    void         NoteKey      (const CassoLinkPacket & packet) { m_quit = m_quit || packet.payload[0] == CassoLinkCodec::kKeyQuit; m_fullSendRequest = m_fullSendRequest || packet.payload[0] == CassoLinkCodec::kKeyFullSend; m_verifyToggle = m_verifyToggle != (packet.payload[0] == CassoLinkCodec::kKeyVerify); }
    static bool  IsWholeReady (const CassoLinkPacket & packet) { size_t size = packet.payload.size(); return size == 4 || size == 9 || size == 11 || size == 39; }
    static bool  IsBlank      (std::span<const Byte> sector) { return !sector.empty() && std::all_of (sector.begin(), sector.end(), [&sector] (Byte b) { return b == sector[0]; }); }

    //  An operation sent again while its request is lost or a reply arrives
    //  damaged, up to kMaxResends times. The next attempt's AwaitReady skips
    //  what is left of the damaged reply.
    template <typename Attempt>
    HRESULT  Resend (Attempt attempt)
    {
        HRESULT  hr      = S_OK;
        bool     damaged = false;

        for (int sent = 0; sent <= kMaxResends; sent++)
        {
            hr      = attempt();
            damaged = hr == HRESULT_FROM_WIN32 (ERROR_INVALID_DATA);

            if (hr != kLostRequest && !damaged)
            {
                break;
            }

            if (m_adtProServer.m_activity)
            {
                m_adtProServer.m_activity (damaged ? "Resent a request: its reply was damaged"
                                                   : "Resent a request: the computer did not take it");
            }
        }

        return hr;
    }

    //  A block or module request, sent again as Resend does under the stream
    //  rules. An older program's is sent once, and a retry is the caller's.
    template <typename Attempt>
    HRESULT  ResendStream (Attempt attempt)
    {
        return m_streamRules ? Resend (attempt) : attempt();
    }

    //  A card run through its Pascal firmware has each byte as two
    //  characters, kTextHigh plus its high nibble and then kTextLow plus its
    //  low nibble, with bit 7 ignored (Shim.s). The host takes that form
    //  when a Ready arrives in it, a $C1 as $4C and then $61.
    static constexpr Byte  kTextHigh = 0x40;
    static constexpr Byte  kTextLow  = 0x60;

    void     TakeReceived      (std::span<const Byte> bytes);

    HRESULT  ReadStatus        (const CassoLinkPacket & packet, CassoLinkStatus & outStatus);
    void     MakeBlockRequest  (const CassoLinkBlockDevice & device, uint32_t first, Byte count, bool verify, std::span<const Byte> order, std::vector<Byte> & outRequest) const;
    HRESULT  SendBlock         (uint32_t block, std::span<const Byte> data);
    HRESULT  SendPacket        (Byte command, std::span<const Byte> payload);
    HRESULT  LoadProgram       ();
    HRESULT  LoadImage         (const std::vector<Byte> & image, bool restartOnReady = false);
    HRESULT  LoadImageOnce     (const std::vector<Byte> & image, bool restartOnReady, bool & outRestart);
    HRESULT  AwaitQuietReady   ();
    HRESULT  SendSectors       (Byte command, std::vector<Byte> request, Byte track, std::span<const Byte> sectors,
                                std::span<const Byte> data, CassoLinkStatus & outStatus, std::span<const Byte> trailer = {});

    std::shared_ptr<IByteStream>    m_stream;
    ICassoLinkFolder              & m_folder;
    CassoLinkVirtualDrives        * m_virtualDrives   = nullptr;
    ClockFn                         m_clock;
    bool                            m_hasClient       = false;
    CassoLinkClient                 m_client;
    std::vector<Byte>               m_program;
    LinkChip                        m_programChip     = LinkChip::Acia;
    int                             m_badProgramLoads = 0;
    std::atomic<bool>               m_cancelRequested { false };
    std::atomic<uint32_t>           m_cancelCount     { 0 };       // Cancel's calls, for a drive test's start
    std::atomic<bool>               m_writing         { false };
    std::mutex                      m_sendLock;
    bool                            m_readyPending    = false;
    bool                            m_quit            = false;
    bool                            m_fullSendRequest = false;
    bool                            m_verifyToggle    = false;
    bool                            m_awaitingKey     = false;
    bool                            m_wide            = false;
    std::atomic<Byte>               m_hostKey         { CassoLinkCodec::kKeyNone };
    std::atomic<uint64_t>           m_lastHeardMs     { 0 };
    std::atomic<uint64_t>           m_lastPacketMs    { 0 };   // the last packet sent or decoded
    std::atomic<uint64_t>           m_sentBytes       { 0 };   // on the line, since StartThroughput
    std::atomic<uint64_t>           m_receivedBytes   { 0 };
    std::atomic<uint64_t>           m_countingFromMs  { 0 };
    std::atomic<DWORD>              m_lineBaud        { 0 };
    Byte                            m_progressStart   = 0;
    Byte                            m_barDrive        = 0;
    Byte                            m_progressEnd     = 0;
    std::function<void (bool)>      m_waitObserver;
    std::array<bool, 2>             m_writeProtected  = { false, false };
    DWORD                           m_waitNoticeMs    = kWaitNoticeMs;
    bool                            m_quiet           = false;
    TraceFn                         m_trace;
    VirtualFn                       m_virtualServed;
    std::string                     m_tracedReady;     // text of the last Ready traced
    bool                            m_faultProgram    = false;
    bool                            m_ignoreFreeCard  = false;
    bool                            m_cardCapture     = false;   // the capture module loaded is the build for a language card
    bool                            m_blockCrc        = true;
    BlockOrderTuner                 m_orderTuner;
    LinkByteFault                   m_pcFault;
    std::optional<LinkFault>        m_appleFault;
    int                             m_requests        = 0;   // requests sent since the Apple's fault was armed
    bool                            m_textForm        = false;   // each byte as two characters
    int                             m_textNibble      = -1;      // the high nibble received, or -1
    bool                            m_datagramReplies = false;
    std::vector<Byte>               m_pendingReply;              // the reply sent since the last read, when replies are datagrams
    Byte                            m_packetNumber    = CassoLinkCodec::kFirstAdtProPacketNumber;

    std::atomic<bool>        m_driveTestRunning { false };
    std::thread::id          m_driveTestThread;   // the thread running the drive test, under m_driveTestLock
    std::mutex               m_driveTestLock;
    std::condition_variable  m_driveTestEnded;
    DriveTestDataFn          m_driveTestData;
    DiskReadyFn              m_diskReady;

    //  A command that ends with a Ready alone, whose Ready is due, and how
    //  many times it was sent again.
    struct Unconfirmed
    {
        Byte               command = 0;
        std::vector<Byte>  payload;
        int                resends = 0;
    };

    //  The stream rules: whether they are in effect, and the first program
    //  version with them; whether the next packet is the PC's to send, and
    //  whether the Apple then waits for a command, not for data; and the
    //  resyncs sent since a Ready or a new request.
    std::atomic<bool>           m_streamRules        { false };
    std::atomic<bool>           m_pcTurn             { false };
    Word                        m_streamRulesVersion = LinkProgram::kStreamRulesVersion;
    bool                        m_isAtMain           = false;
    bool                        m_isBusySent         = false;   // an Idle with a payload byte is the last command sent
    bool                        m_isProgramStarting  = false;   // its Ready is due after a load
    Byte                        m_command            = 0;       // the last command sent
    int                         m_resyncs            = 0;
    uint64_t                    m_resyncMs           = 0;
    uint64_t                    m_promptedMs         = 0;       // the last Hello, or the load
    uint64_t                    m_packetHeardMs      = 0;       // the last packet from the Apple
    uint64_t                    m_nextBeatMs         = 0;       // under m_sendLock
    std::optional<uint64_t>     m_beatUs;                       // the last heartbeat; under m_sendLock
    std::atomic<uint64_t>       m_requestEndMs       { 0 };     // when the last byte sent is off the line
    std::optional<Unconfirmed>  m_unconfirmed;

    //  The host's parts, each with the state it uses.
    friend class           CassoLinkAdtProServer;
    CassoLinkAdtProServer  m_adtProServer        { *this };

    //  Last, so the thread ends before the members it uses.
    std::mutex                   m_beatLock;
    std::condition_variable_any  m_beatWake;
    std::jthread                 m_beatThread;
};

