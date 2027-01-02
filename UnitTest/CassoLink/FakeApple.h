#pragma once

#include "Pch.h"

#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/CassoLinkHost.h"
#include "CassoLink/CassoLinkSession.h"
#include "CassoLink/LinkBootstrap.h"
#include "CassoLink/LinkProgram.h"
#include "CassoLink/Session/CassoLinkConnector.h"
#include "Seams/IByteStreamFactory.h"
#include "Seams/InProcessByteStream.h"





////////////////////////////////////////////////////////////////////////////////
//
//  FakeApple
//
//  The Apple end of a link, in C++: Casso's client as the program speaks
//  it -- Ready, Idle, Load program, Set speed, Read and Write sectors,
//  Format and Write track, Status and Cancel -- over two drive images in
//  DOS-logical buffers. Each connection is served on its own thread until
//  the line closes, and the drives outlast the connection.
//
//  As a shim, it reports program version 0 and loads the program it is
//  sent before answering as the program.
//
//  As an Apple /// (appleIII), its replies are the SOS program's.
//
//  With streamRules, the program has the stream rules: a Ready for each
//  return to its command loop and none repeated, escaped bytes, heartbeats,
//  a resync, and a Cancel of one byte. A program already running sends
//  nothing on a new line until a Hello or a resync. Without them it is an
//  older program, whose Ready is sent again after each readyEveryMs. The shim
//  is the same with either.
//
////////////////////////////////////////////////////////////////////////////////

class FakeApple
{
public:
    std::array<std::vector<Byte>, 2>  drives;
    std::array<bool, 2>               writeProtected = {};
    std::atomic<bool>                 startAsShim    { false };
    std::atomic<bool>                 nakFirstPage   { false };

    //  The stream rules, and what arrives under them: the Hellos, resyncs, and
    //  heartbeats, and each Idle's payload.
    std::atomic<bool>                 streamRules    { LinkProgram::kProgramVersion >= LinkProgram::kStreamRulesVersion };
    std::atomic<int>                  hellos         { 0 };
    std::atomic<int>                  resyncs        { 0 };
    std::atomic<int>                  heartbeats     { 0 };
    std::vector<std::vector<Byte>>    idles;

    //  Resyncs to ignore, as an Apple that is off does; and Set speeds taken
    //  whose Acknowledge is lost.
    std::atomic<int>                  resyncsMissed  { 0 };
    std::atomic<int>                  speedAcksLost  { 0 };

    //  As an Apple whose Ready went out before the line was open: silent
    //  until the host sends it something.
    std::atomic<bool>                 readySentEarly { false };

    //  As the SOS program on an Apple ///: Ready with the SOS flag, no
    //  drives and the SOS build's CRC; the block module reported as loaded,
    //  and a chunk of one NAKed; the block device listed as SOS device 1,
    //  unit 0, with its name, .D1; and Set speed NAKed for the external
    //  clock's rate.
    std::atomic<bool>                 appleIII       { false };
    std::atomic<int>                  moduleChunks   { 0 };   // chunks of a module sent to the Apple ///

    //  As a boot disk still starting when the host prompts: that many of the
    //  first prompts are lost, and it stays silent through them.
    std::atomic<int>                  promptsMissed  { 0 };
    std::atomic<int>                  holdAt         { -1 };   // with this many sectors read, reads stop until Release
    std::atomic<int>                  sectorsRead    { 0 };
    std::atomic<int>                  catalogReads   { 0 };   // read requests on drive 1's track 17, a DOS 3.3 catalog's
    std::atomic<int>                  quietReads     { 0 };   // read requests marked as checks the PC reports itself
    std::atomic<int>                  plainReads     { 0 };   // and the other read requests
    std::atomic<bool>                 speedSet       { false };   // a Set speed has arrived
    std::atomic<int>                  blanksReceived { 0 };       // Write track's sectors of zeros, sent as their numbers
    std::atomic<int>                  sectorsWritten { 0 };
    std::atomic<int>                  cancels        { 0 };
    //  Prompts received as a shim, before the program is loaded.
    std::atomic<int>                  shimIdles      { 0 };
    //  Time drive: the time between markers, and the requests received.
    std::atomic<int>                  revolutionMs   { 2 };
    std::atomic<int>                  timedDrives    { 0 };
    //  Measure track: each track's measure is GetMeasure's.
    std::atomic<int>                  measuredTracks { 0 };
    //  Requests to drop as if lost on the line, and those dropped.
    std::atomic<int>                  dropRequests   { 0 };
    std::atomic<int>                  readyEveryMs   { 3000 };
    std::atomic<int>                  dropped        { 0 };

    //  Sectors the drive cannot read, as track and physical sector, and
    //  sectors that read on a full read but fail every re-read.
    std::set<std::pair<int, int>>     badSectors;
    std::set<std::pair<int, int>>     onceSectors;

    //  Sectors that fail that many reads of Read sectors and then read, and
    //  each Read sectors request's track and sectors, in the order received.
    std::map<std::pair<int, int>, int>              flakySectors;
    std::vector<std::pair<int, std::vector<Byte>>>  readRequests;

    //  Written tracks to fail as not reading back, and the writes received.
    std::atomic<int>                  writeFailures  { 0 };
    std::atomic<int>                  trackWrites    { 0 };
    std::vector<int>                  rawWrites;            // the quarter-track positions of the raw writes requested
    std::vector<Byte>                 loadedProgram;

    //  As the serial loader typed in by a bootstrap: once the command that
    //  runs it arrives, it sends the ready byte and reads the shim into
    //  loadedShim, then serves as the shim. A line opened after that finds
    //  the shim running.
    std::atomic<bool>                 typedLoader    { false };
    std::vector<Byte>                 loadedShim;

    //  As Applesoft's prompt, where the loader returns when the shim's XOR
    //  fails: silent until the host's prompt probe arrives, then the ready
    //  byte is sent and the serial loader is typed in again. The Apple stays
    //  at the prompt across connections.
    std::atomic<bool>                 atPrompt       { false };
    std::atomic<int>                  loaderXorFails { 0 };
    //  A Full Send: each Session screen's payload, the keys to answer Wait for
    //  key with, the Waits for key received, and Q to press before the next
    //  Ready. With no key left, a wait goes on until the host sends a byte.
    std::vector<std::vector<Byte>>  screens;
    std::deque<Byte>                keys;
    std::atomic<int>                keyWaits        { 0 };
    std::atomic<bool>               quitPending     { false };
    std::atomic<bool>               fullSendPending { false };
    std::atomic<bool>               fullSendScreen  { false };   // a Session screen marked active is up
    std::atomic<int>                dropScreens     { 0 };       // Session screens to lose, as sent during a Ready
    //  A block device in slot 7, a SmartPort's unit 1, with blockDisk's
    //  blocks when it has any; and the module the host loaded, by its
    //  header's id and version.
    std::vector<Byte>                 blockDisk;
    std::atomic<bool>                 blockOffline   { false };   // a read fails as the drive with no disk does
    std::atomic<int>                  blocksRead     { 0 };
    std::atomic<int>                  blocksWritten  { 0 };
    //  A Sider's whole drive in slot 7, listed after blockDisk as unit 0
    //  with kind $FE when it has any bytes. Its blocks are the module's:
    //  the cylinders times the heads times 16 from sector 1, or 0 when
    //  sector 0 doesn't have the Sider's boot text.
    std::vector<Byte>                 siderDisk;

    //  The Sider module's probe, with the Sider module loaded: the card in
    //  slot 7 when siderDisk has any bytes. siderRom is the card's 2,048-byte
    //  ROM as a ROM file has it, $C800-$CEFF then the slot's page; the status
    //  page is part 2's reply; part 3's byte 0 is 1 after a whole-drive read
    //  that failed, and its bytes 1 to 4 are siderSense.
    std::vector<Byte>                 siderRom       = std::vector<Byte> (2048, 0);
    std::vector<Byte>                 siderStatus    = std::vector<Byte> (256, 0);
    std::array<Byte, 4>               siderSense     = {};
    //  Whole-drive blocks whose reads fail with error $27, with the block
    //  module loaded; and each Write blocks request received.
    std::set<uint32_t>                siderBadBlocks;
    std::atomic<int>                  writeRequests  { 0 };
    std::atomic<int>                  siderProbes    { 0 };

    //  The drive test module's results area, sent for Send results while
    //  that module is loaded, with page damagedPage's CRC wrong when it is
    //  0 or more. A test's request is answered with each of driveTestTracks
    //  as a track's results, then each of driveTestSpeedReadings as a speed
    //  reading, with driveTestAcks counting the keepalives that follow
    //  them; then, while holdDriveTest is set, the Apple
    //  takes packets as a running test does, records each one's command in
    //  heardDuringTest, and stops at a Cancel. Then the Status.
    std::vector<Byte>                 driveTestResults = std::vector<Byte> (CassoLinkHost::kDriveTestResultsPages * CassoLinkCodec::kPageSize, 0);
    std::atomic<int>                  damagedPage      { -1 };
    std::atomic<int>                  resultsRequests  { 0 };
    std::vector<std::vector<Byte>>    driveTestTracks;
    std::vector<std::vector<Byte>>    driveTestSpeedReadings;
    std::atomic<int>                  driveTestAcks    { 0 };
    std::atomic<bool>                 holdDriveTest    { false };
    std::atomic<bool>                 driveTestHeld    { false };
    std::vector<Byte>                 heardDuringTest;

    //  The module the Apple has loaded, as a module left from an earlier
    //  connection.
    void  SetLoadedModule (Byte id, Byte version)
    {
        std::lock_guard<std::mutex>  guard (lock);

        m_moduleId      = id;
        m_moduleVersion = version;
    }

    //  Each Label's text, in the order received, and each history line's.
    std::vector<std::string>          labels;
    std::vector<std::string>          logs;
    std::mutex                        lock;

    //  The host's last packet can be read here after its operation is done,
    //  so a test waits for the label rather than reading the list at once.
    bool  WaitForLabel (const std::string & text, DWORD timeoutMs = 10000)
    {
        auto  deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds (timeoutMs);
        auto  isSent   = [this, &text] () { std::lock_guard<std::mutex>  guard (lock); return std::find (labels.begin(), labels.end(), text) != labels.end(); };
        bool  found    = isSent();



        while (!found && std::chrono::steady_clock::now() < deadline)
        {
            std::this_thread::sleep_for (std::chrono::milliseconds (10));
            found = isSent();
        }

        return found;
    }




    ~FakeApple()
    {
        Detach();
    }

    //  Serves a new connection's Apple end. The session's thread attaches as
    //  it opens a line while a test's thread may detach, so both are under
    //  one lock.
    void  Attach (std::shared_ptr<InProcessByteStream> end)
    {
        std::lock_guard<std::recursive_mutex>  guard (m_attachLock);

        Detach();

        end->SetOneThread (false);
        m_end    = end;
        m_thread = std::jthread ([this, end] (std::stop_token stop) { Serve (stop, *end); });
    }

    //  Waits until reads stop at holdAt sectors, so a test can act during a
    //  read.
    void  WaitHeld()
    {
        std::unique_lock<std::mutex>  guard (m_holdLock);

        m_holdChanged.wait_for (guard, std::chrono::seconds (10), [this] () { return m_held; });
    }

    //  Lets the reads that stopped at holdAt go on.
    void  Release()
    {
        {
            std::lock_guard<std::mutex>  guard (m_holdLock);

            holdAt = -1;
        }

        m_holdChanged.notify_all();
    }

    //  Drops the line, as a cable pulled.
    void  Detach()
    {
        std::lock_guard<std::recursive_mutex>  guard (m_attachLock);

        if (m_end)
        {
            m_end->Close();
        }

        if (m_thread.joinable())
        {
            m_thread.request_stop();
            m_thread.join();
        }

        m_end.reset();
    }

    //  A track's Measure track reply: a turn of a disk at 300 rpm, with
    //  sector 0 a little later on each track.
    static CassoLinkHost::TrackMeasure  GetMeasure (int track)
    {
        return CassoLinkHost::TrackMeasure { (Word) (track == 0 ? 0 : 1000 + track * 7), 6330, 254 };
    }

private:
    struct Line
    {
        InProcessByteStream  & stream;
        std::vector<Byte>      buffer;
        std::deque<Byte>       raw       = {};      // received and not yet taken, under the stream rules
        bool                   hasRules  = false;
        bool                   isEscaped = false;
        bool                   resync    = false;   // one arrived, and ended the last wait
        bool                   cancel    = false;
    };

    //  Takes received bytes by the stream rules until a packet is whole, or a
    //  resync or a Cancel arrives.
    bool  TakeStream (Line & line, CassoLinkPacket & outPacket)
    {
        size_t  consumed = 0;
        bool    complete = false;
        bool    damaged  = false;

        while (!line.raw.empty() && !line.resync && !line.cancel && !complete)
        {
            Byte  b = line.raw.front();

            line.raw.pop_front();

            if (b == CassoLinkCodec::kStreamHeartbeat)
            {
                heartbeats++;
            }
            else if (b == CassoLinkCodec::kStreamResync)
            {
                resyncs++;
                line.isEscaped = false;
                line.buffer.clear();

                if (resyncsMissed > 0)
                {
                    resyncsMissed--;
                }
                else
                {
                    line.resync = true;
                }
            }
            else if (b == CassoLinkCodec::kStreamCancel)
            {
                line.cancel = true;
            }
            else if (b == CassoLinkCodec::kStreamEscape)
            {
                line.isEscaped = true;
            }
            else
            {
                line.buffer.push_back (line.isEscaped ? (Byte) (b ^ CassoLinkCodec::kEscapeFlip) : b);
                line.isEscaped = false;

                //  A damaged packet's bytes are dropped up to the next start
                //  byte.
                do
                {
                    HRESULT  decoded = CassoLinkCodec::Decode (line.buffer, consumed, outPacket, complete);

                    damaged = FAILED (decoded);
                    line.buffer.erase (line.buffer.begin(), line.buffer.begin() + (ptrdiff_t) consumed);
                }
                while (damaged && !line.buffer.empty());
            }
        }

        return complete;
    }

    //  The bytes the line has now, into raw.
    static void  Gather (Line & line)
    {
        HRESULT  hr          = S_OK;
        Byte     chunk[4096];
        size_t   got         = 0;

        while (SUCCEEDED (hr) && line.stream.GetReadableCount() > 0)
        {
            hr = line.stream.Read (chunk, sizeof (chunk), 0, got);
            line.raw.insert (line.raw.end(), chunk, chunk + got);
        }
    }

    //  Whether the host cancels an operation in progress: any byte of a
    //  packet to an older program, and a Cancel byte under the stream rules,
    //  with every other byte dropped.
    bool  TakeCancel (std::stop_token stop, Line & line)
    {
        CassoLinkPacket  ignored;
        bool             canceled = false;

        if (line.hasRules)
        {
            Gather (line);
            canceled = std::find (line.raw.begin(), line.raw.end(), CassoLinkCodec::kStreamCancel) != line.raw.end();
            line.raw.clear();
            line.buffer.clear();
            line.isEscaped = false;
        }
        else if (line.stream.GetReadableCount() > 0 || !line.buffer.empty())
        {
            Receive (stop, line, ignored, 100);
            canceled = true;
        }

        cancels += canceled ? 1 : 0;
        return canceled;
    }

    //  An Acknowledge that requests a packet, and the packet. False when the
    //  operation ends in its place: on a resync, a Cancel, or, to an older
    //  program, a wait of three seconds.
    bool  RequestPacket (std::stop_token stop, Line & line, std::vector<Byte> acknowledge, CassoLinkPacket & outPacket)
    {
        bool  received = false;

        if (line.hasRules && TakeCancel (stop, line))
        {
            return false;
        }

        SendPacket (line, CassoLinkCodec::kAcknowledge, std::move (acknowledge));

        do
        {
            received = Receive (stop, line, outPacket, 3000);
        }
        while (line.hasRules && !received && !line.resync && !line.cancel && !stop.stop_requested() && !line.stream.IsClosed());

        if (line.cancel || (received && outPacket.command == CassoLinkCodec::kCancel))
        {
            cancels++;
            received = false;
        }

        line.resync = false;
        line.cancel = false;

        return received;
    }

    static void  Send (Line & line, std::span<const Byte> bytes)
    {
        line.stream.Write (bytes.data(), bytes.size());
    }

    static void  SendPacket (Line & line, Byte command, std::vector<Byte> payload)
    {
        std::vector<Byte>  wire;

        CassoLinkCodec::Encode (command, payload, wire);
        Send (line, wire);
    }

    //  False on a timeout or a closed line, and, under the stream rules, on a
    //  resync or a Cancel.
    bool  Receive (std::stop_token stop, Line & line, CassoLinkPacket & outPacket, DWORD timeoutMs)
    {
        Byte      chunk[4096];
        size_t    got         = 0;
        size_t    consumed    = 0;
        bool      complete    = false;
        uint64_t  until       = line.stream.GetTickMs() + timeoutMs;

        while (!stop.stop_requested() && line.stream.GetTickMs() < until)
        {
            if (line.hasRules && TakeStream (line, outPacket))
            {
                return true;
            }

            if (line.resync || line.cancel)
            {
                return false;
            }

            if (!line.hasRules && !line.buffer.empty())
            {
                HRESULT  hr = CassoLinkCodec::Decode (line.buffer, consumed, outPacket, complete);

                line.buffer.erase (line.buffer.begin(), line.buffer.begin() + (ptrdiff_t) consumed);

                if (SUCCEEDED (hr) && complete)
                {
                    return true;
                }

                if (FAILED (hr))
                {
                    continue;
                }
            }

            HRESULT  read = line.stream.Read (chunk, sizeof (chunk), 20, got);

            if (FAILED (read) || (got == 0 && line.stream.IsClosed()))
            {
                return false;
            }

            if (line.hasRules)
            {
                line.raw.insert (line.raw.end(), chunk, chunk + got);
            }
            else
            {
                line.buffer.insert (line.buffer.end(), chunk, chunk + got);
            }
        }

        return false;
    }

    //  Skips what the host types until its prompt probe, as Applesoft takes
    //  the lines in, then sends the ready byte. The serial loader is typed in
    //  next, so the state changes before the ready byte is sent.
    bool  AwaitPromptProbe (std::stop_token stop, Line & line)
    {
        const std::string_view  probe = CassoLinkConnector::kPromptProbe[0];
        Byte                    chunk[4096];
        size_t                  got   = 0;
        auto                    found = line.buffer.end();



        while (!stop.stop_requested() && !line.stream.IsClosed())
        {
            found = std::search (line.buffer.begin(), line.buffer.end(), probe.begin(), probe.end());

            if (found != line.buffer.end())
            {
                break;
            }

            line.stream.Read (chunk, sizeof (chunk), 20, got);
            line.buffer.insert (line.buffer.end(), chunk, chunk + got);
        }

        if (found == line.buffer.end())
        {
            return false;
        }

        line.buffer.erase (line.buffer.begin(), found + (ptrdiff_t) probe.size());

        atPrompt    = false;
        typedLoader = true;

        Send (line, std::array<Byte, 1> { LinkBootstrap::kLoaderReady });
        return true;
    }

    //  Skips the typed lines through the command that runs the loader, then
    //  reads the page count, the pages and their XOR. A wrong XOR returns to
    //  Applesoft's prompt, as the loader does.
    bool  RunLoader (std::stop_token stop, Line & line)
    {
        static constexpr std::string_view  kRun = "3950G\r";
        Byte                               chunk[4096];
        size_t                             got  = 0;
        size_t                             need = 0;
        Byte                               sum  = 0;
        auto                               run  = line.buffer.end();

        while (!stop.stop_requested() && !line.stream.IsClosed())
        {
            run = std::search (line.buffer.begin(), line.buffer.end(), kRun.begin(), kRun.end());

            if (run != line.buffer.end())
            {
                break;
            }

            line.stream.Read (chunk, sizeof (chunk), 20, got);
            line.buffer.insert (line.buffer.end(), chunk, chunk + got);
        }

        if (run == line.buffer.end())
        {
            return false;
        }

        line.buffer.erase (line.buffer.begin(), run + (ptrdiff_t) kRun.size());
        Send (line, std::array<Byte, 1> { LinkBootstrap::kLoaderReady });

        while (!stop.stop_requested() && !line.stream.IsClosed())
        {
            need = line.buffer.empty() ? 1 : (size_t) line.buffer[0] * 256 + 2;

            if (line.buffer.size() >= need && need > 1)
            {
                break;
            }

            line.stream.Read (chunk, sizeof (chunk), 20, got);
            line.buffer.insert (line.buffer.end(), chunk, chunk + got);
        }

        if (need <= 1 || line.buffer.size() < need)
        {
            return false;
        }

        for (size_t i = 1; i + 1 < need; i++)
        {
            sum ^= line.buffer[i];
        }

        if (sum != line.buffer[need - 1])
        {
            line.buffer.erase (line.buffer.begin(), line.buffer.begin() + (ptrdiff_t) need);
            loaderXorFails++;
            typedLoader = false;
            atPrompt    = true;
            return false;
        }

        {
            std::lock_guard<std::mutex>  guard (lock);

            loadedShim.assign (line.buffer.begin() + 1, line.buffer.begin() + (ptrdiff_t) need - 1);
        }

        line.buffer.erase (line.buffer.begin(), line.buffer.begin() + (ptrdiff_t) need);
        typedLoader = false;
        return true;
    }

    static size_t  Index (int track, int physical)    {
        return (size_t) (track * 16 + CassoLinkSession::GetLogicalSector (physical)) * 256;
    }

    void  Serve (std::stop_token stop, InProcessByteStream & stream)
    {
        Line             line    { stream, {} };
        Word             version = (startAsShim && !m_isRunning.exchange (false)) ? 0 : LinkProgram::kProgramVersion;
        CassoLinkPacket  packet;
        bool             silent  = readySentEarly;
        bool             isDue   = false;   // under the stream rules, whether a Ready is next

        //  After a loader whose XOR fails, the Apple is at the prompt, where
        //  the probe starts the bootstrap again.
        while (atPrompt || typedLoader)
        {
            if (atPrompt && !AwaitPromptProbe (stop, line))
            {
                return;
            }

            if (RunLoader (stop, line))
            {
                break;
            }

            if (!atPrompt)
            {
                return;
            }
        }

        while (!stop.stop_requested() && !stream.IsClosed())
        {
            line.hasRules = streamRules && version != 0;

            if (quitPending.exchange (false))
            {
                SendPacket (line, CassoLinkCodec::kWaitForKey, { CassoLinkCodec::kKeyQuit });
            }

            if (fullSendPending.exchange (false))
            {
                SendPacket (line, CassoLinkCodec::kWaitForKey, { CassoLinkCodec::kKeyFullSend });
            }

            if (line.hasRules && isDue)
            {
                TakeCancel (stop, line);
            }

            if (line.hasRules ? isDue : !silent)
            {
                SendPacket (line, CassoLinkCodec::kReady, appleIII ? MakeSosReady() : std::vector<Byte> { (Byte) (version & 0xFF), (Byte) (version >> 8), LinkProgram::kShimVersion, (Byte) (0x03 | (fullSendScreen ? LinkProgram::kReadyFullSend : 0)) });
            }

            silent      = false;
            isDue       = false;
            line.resync = false;
            line.cancel = false;

            if (!Receive (stop, line, packet, line.hasRules ? 100 : readyEveryMs.load()))
            {
                isDue = line.resync;
                continue;
            }

            if (promptsMissed > 0)
            {
                promptsMissed--;
                silent = true;
                continue;
            }

            if (packet.command != CassoLinkCodec::kIdle && packet.command != CassoLinkCodec::kHello && dropRequests > 0)
            {
                dropRequests--;
                dropped++;
                continue;
            }

            isDue = true;

            switch (packet.command)
            {
                case CassoLinkCodec::kIdle:
                {
                    std::lock_guard<std::mutex>  guard (lock);

                    idles.push_back (packet.payload);
                    shimIdles += (version == 0) ? 1 : 0;
                    line.stream.Advance (2);
                    break;
                }

                case CassoLinkCodec::kHello:
                    hellos++;
                    shimIdles     += (version == 0) ? 1 : 0;
                    fullSendScreen = fullSendScreen && !line.hasRules;   // a Hello ends a Full Send's session
                    line.stream.Advance (2);
                    break;

                case CassoLinkCodec::kLoadProgram:
                    version = (version == 0 && Load (stop, line, packet.payload.at (0))) ? LinkProgram::kProgramVersion : 0;
                    break;

                //  The new speed is set before the acknowledgment is sent. The
                //  host opens the port again as soon as it reads the
                //  acknowledgment, and a port opened before the flag is set
                //  is silent at the new speed.
                case CassoLinkCodec::kSetSpeed:
                    speedSet    = true;
                    m_isRunning = version != 0;

                    if (speedAcksLost > 0)
                    {
                        speedAcksLost--;
                        isDue = false;
                        break;
                    }

                    SendPacket (line, CassoLinkCodec::kAcknowledge, { (appleIII && (packet.payload.at (0) & 0x0F) == 0) ? CassoLinkCodec::kNak : CassoLinkCodec::kAck, 0, 0 });
                    break;

                case CassoLinkCodec::kReadSectors:
                    ReadSectors (stop, line, packet.payload);
                    break;

                case CassoLinkCodec::kWriteSectors:
                    WriteSectors (stop, line, packet.payload);
                    break;

                case CassoLinkCodec::kFormatTrack:
                    FormatTrack (line, packet.payload);
                    break;

                case CassoLinkCodec::kWriteTrack:
                    WriteSectors (stop, line, { packet.payload.at (0), packet.payload.at (1), 16, 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 });
                    break;

                //  A revolution of revolutionMs: markers that far apart, then
                //  the Status.
                case CassoLinkCodec::kTimeDrive:
                    for (Byte pass = 0; pass < packet.payload.at (2) && !stop.stop_requested(); pass++)
                    {
                        line.stream.Advance (revolutionMs);
                        Send (line, std::vector<Byte> { CassoLinkCodec::kTimeMark });
                    }

                    timedDrives++;
                    SendPacket (line, CassoLinkCodec::kStatus, { 1, packet.payload.at (0), packet.payload.at (1), 100, 0 });
                    break;

                case CassoLinkCodec::kMeasureTrack:
                {
                    CassoLinkHost::TrackMeasure  measure = GetMeasure (packet.payload.at (1));

                    measuredTracks++;
                    SendPacket (line, CassoLinkCodec::kTrackMeasure, { (Byte) measure.fromStep, (Byte) (measure.fromStep >> 8), (Byte) measure.turn, (Byte) (measure.turn >> 8), measure.volume });
                    SendPacket (line, CassoLinkCodec::kStatus, { 1, packet.payload.at (0), packet.payload.at (1), 100, 0 });
                    break;
                }

                //  The bits aren't requested: the write ends at once.
                case CassoLinkCodec::kWriteRawTrack:
                {
                    std::lock_guard<std::mutex>  guard (lock);

                    rawWrites.push_back (packet.payload.at (1));
                    SendPacket (line, CassoLinkCodec::kStatus, { 1, packet.payload.at (0), (Byte) (packet.payload.at (1) / 4), 100, 0 });
                    break;
                }

                case CassoLinkCodec::kLabel:
                {
                    std::lock_guard<std::mutex>  guard (lock);

                    labels.emplace_back (packet.payload.begin(), packet.payload.end());
                    break;
                }

                case CassoLinkCodec::kLog:
                {
                    std::lock_guard<std::mutex>  guard (lock);
                    std::string                  text;

                    for (size_t at = 2; at < packet.payload.size(); at++)
                    {
                        text.push_back ((char) (packet.payload[at] & 0x7F));
                    }

                    logs.push_back (text);
                    break;
                }

                case CassoLinkCodec::kSetColumns:
                    break;

                case CassoLinkCodec::kReadCrcs:
                    ReadCrcs (line, packet.payload);
                    break;

                case CassoLinkCodec::kSessionScreen:
                {
                    std::lock_guard<std::mutex>  guard (lock);

                    if (dropScreens > 0)
                    {
                        dropScreens--;
                        dropped++;
                        isDue = false;
                        break;
                    }

                    screens.push_back (packet.payload);
                    fullSendScreen = !packet.payload.empty() && packet.payload[0] != 0;
                    break;
                }

                case CassoLinkCodec::kWaitForKey:
                    WaitForKey (stop, line);
                    break;

                case CassoLinkCodec::kLoadModule:
                    LoadModule (line, packet.payload);
                    break;

                case CassoLinkCodec::kListBlocks:
                    ListBlocks (line);
                    break;

                case CassoLinkCodec::kReadBlocks:
                    ReadBlocks (line, packet.payload);
                    break;

                case CassoLinkCodec::kWriteBlocks:
                    writeRequests++;
                    WriteBlocks (stop, line, packet.payload);
                    break;

                case CassoLinkCodec::kSiderProbe:
                    SiderProbe (line, packet.payload);
                    break;

                case CassoLinkCodec::kDriveTestResults:
                    SendDriveTestResults (line);
                    break;

                case CassoLinkCodec::kDriveTestSpeed:
                case CassoLinkCodec::kDriveTestVerify:
                case CassoLinkCodec::kDriveTestScan:
                    RunDriveTest (stop, line);
                    break;

                default:
                    break;
            }
        }
    }

    //  The SOS program's Ready, with the CRC of the SOS build as the host
    //  assembles it.
    static std::vector<Byte>  MakeSosReady()
    {
        std::vector<Byte>  program;
        std::string        errors;
        Word               crc     = 0;

        AssertSucceeded (LinkProgram::AssembleProgram (program, errors, LinkChip::Sos));

        crc = CassoLinkCodec::ComputeCrc (program);

        return { (Byte) (LinkProgram::kProgramVersion & 0xFF), (Byte) (LinkProgram::kProgramVersion >> 8), LinkProgram::kSosReadyFlag, 0,
                 0, 0, 0, 0, 0, (Byte) (crc & 0xFF), (Byte) (crc >> 8) };
    }

    //  Send results: with a diagnostics module loaded, its results area as
    //  page packets, then the Status. With another module, the request is
    //  not the module's, and the Apple goes back to its Ready.
    void  SendDriveTestResults (Line & line)
    {
        resultsRequests++;

        if (!LinkProgram::IsDiagnosticsModule (m_moduleId, m_moduleVersion))
        {
            return;
        }

        for (size_t page = 0; page < CassoLinkHost::kDriveTestResultsPages; page++)
        {
            std::span<const Byte>  bytes (driveTestResults.data() + page * CassoLinkCodec::kPageSize, CassoLinkCodec::kPageSize);
            Word                   crc     = CassoLinkCodec::ComputeCrc (bytes);
            std::vector<Byte>      payload = { (Byte) page };

            if ((int) page == damagedPage)
            {
                crc ^= 1;
            }

            payload.insert (payload.end(), bytes.begin(), bytes.end());
            payload.push_back ((Byte) (crc & 0xFF));
            payload.push_back ((Byte) (crc >> 8));
            SendPacket (line, CassoLinkCodec::kDriveTestPage, payload);
        }

        SendPacket (line, CassoLinkCodec::kStatus, { 0, 1, 0, (Byte) CassoLinkHost::kDriveTestResultsPages, 0 });
    }

    //  A byte outside any packet, as the keepalive is; false on a timeout.
    static bool  ReceiveRaw (std::stop_token stop, Line & line, Byte & outByte, DWORD timeoutMs)
    {
        Byte      chunk[4096];
        size_t    got   = 0;
        uint64_t  until = line.stream.GetTickMs() + timeoutMs;

        while (!stop.stop_requested() && line.stream.GetTickMs() < until)
        {
            if (!line.buffer.empty())
            {
                outByte = line.buffer.front();
                line.buffer.erase (line.buffer.begin());
                return true;
            }

            HRESULT  read = line.stream.Read (chunk, sizeof (chunk), 20, got);

            if (FAILED (read) || (got == 0 && line.stream.IsClosed()))
            {
                return false;
            }

            line.buffer.insert (line.buffer.end(), chunk, chunk + got);
        }

        return false;
    }

    //  A drive test: each track's results, then each speed reading with the
    //  byte that follows it counted when it is the keepalive, then the wait on driveTestHeld,
    //  then the Status.
    void  RunDriveTest (std::stop_token stop, Line & line)
    {
        CassoLinkPacket  packet;
        Byte             ack = 0;

        for (const std::vector<Byte> & track : driveTestTracks)
        {
            SendPacket (line, CassoLinkCodec::kDriveTestTrack, track);
        }

        for (const std::vector<Byte> & reading : driveTestSpeedReadings)
        {
            SendPacket (line, CassoLinkCodec::kDriveTestSpeedReading, reading);

            if (ReceiveRaw (stop, line, ack, 2000) && ack == CassoLinkCodec::kDriveTestAck)
            {
                driveTestAcks++;
            }
        }

        driveTestHeld = holdDriveTest.load();

        while (holdDriveTest && !stop.stop_requested() && !line.stream.IsClosed())
        {
            bool  received = Receive (stop, line, packet, 20);

            //  Under the stream rules a Cancel is a byte outside any packet,
            //  and a resync does nothing to a running test.
            if (line.cancel)
            {
                packet.command = CassoLinkCodec::kCancel;
                received       = true;
            }

            line.cancel = false;
            line.resync = false;

            if (!received)
            {
                continue;
            }

            {
                std::lock_guard<std::mutex>  guard (lock);

                heardDuringTest.push_back (packet.command);
            }

            if (packet.command == CassoLinkCodec::kCancel)
            {
                cancels++;
                break;
            }
        }

        driveTestHeld = false;
        SendPacket (line, CassoLinkCodec::kStatus, { 0, 1, 0, (Byte) (driveTestTracks.size() + driveTestSpeedReadings.size()), 0 });
    }

    //  Load module: its id and version, a chunk at its offset, or the check.
    void  LoadModule (Line & line, const std::vector<Byte> & payload)
    {
        std::lock_guard<std::mutex>  guard (lock);
        size_t                       at    = payload.size() >= 2 ? (size_t) (payload[0] | (payload[1] << 8)) : 0;

        if (appleIII)
        {
            bool  query = payload.empty() || (payload.size() == 2 && payload[0] == 0xFF && payload[1] == 0xFF);

            if (query)
            {
                SendPacket (line, CassoLinkCodec::kLoadModule, { LinkProgram::kBlockModuleId, LinkProgram::kBlockModuleVersion });
            }
            else
            {
                moduleChunks++;
                SendPacket (line, CassoLinkCodec::kAcknowledge, { CassoLinkCodec::kNak, payload[0], payload[1] });
            }

            return;
        }

        if (payload.size() == 2 && payload[0] == 0xFF && payload[1] == 0xFF)
        {
            m_moduleId      = m_module.size() > 3 ? m_module[2] : 0;
            m_moduleVersion = m_module.size() > 3 ? m_module[3] : 0;
        }

        if (payload.empty() || (payload.size() == 2 && payload[0] == 0xFF && payload[1] == 0xFF))
        {
            SendPacket (line, CassoLinkCodec::kLoadModule, { m_moduleId, m_moduleVersion });
            return;
        }

        m_module.resize (std::max (m_module.size(), at + payload.size() - 2));
        std::copy (payload.begin() + 2, payload.end(), m_module.begin() + (ptrdiff_t) at);
        SendPacket (line, CassoLinkCodec::kAcknowledge, { CassoLinkCodec::kAck, payload[0], payload[1] });
    }

    //  The block device, with block 2's volume name.
    void  ListBlocks (Line & line)
    {
        std::lock_guard<std::mutex>  guard (lock);
        std::vector<Byte>            reply  = { (Byte) ((blockDisk.empty() ? 0 : 1) + (siderDisk.empty() ? 0 : 1)) };
        uint32_t                     blocks = (uint32_t) (blockDisk.size() / CassoLinkCodec::kBlockSize);

        if (!blockDisk.empty() && appleIII)
        {
            static constexpr Byte  kDevice[16] = { 3, '.', 'D', '1' };

            reply.insert (reply.end(), { 1, 0, 0, (Byte) blocks, (Byte) (blocks >> 8), 0, 0xFF, (Byte) (blockDisk[2 * 512 + 4] & 0x0F) });
            reply.insert (reply.end(), blockDisk.begin() + 2 * 512 + 5, blockDisk.begin() + 2 * 512 + 20);
            reply.insert (reply.end(), std::begin (kDevice), std::end (kDevice));
        }
        else if (!blockDisk.empty())
        {
            //  The firmware's name, padded with spaces as SmartPort pads it,
            //  and the subtype.
            static constexpr Byte  kUnit[17] = { 11, 'H', 'A', 'R', 'D', ' ', 'D', 'I', 'S', 'K', ' ', ' ', 0, 0, 0, 0, 0x20 };

            reply.insert (reply.end(), { 7, 1, 1, (Byte) blocks, (Byte) (blocks >> 8), (Byte) (blocks >> 16), 2, (Byte) (blockDisk[2 * 512 + 4] & 0x0F) });
            reply.insert (reply.end(), blockDisk.begin() + 2 * 512 + 5, blockDisk.begin() + 2 * 512 + 20);
            reply.insert (reply.end(), std::begin (kUnit), std::end (kUnit));
        }

        if (!siderDisk.empty())
        {
            uint32_t  whole = GetSiderBlocks();

            reply.insert (reply.end(), { 7, 0, 0, (Byte) whole, (Byte) (whole >> 8), (Byte) (whole >> 16), CassoLinkBlockDevice::kWholeDriveKind });
            reply.insert (reply.end(), 16 + 17, (Byte) 0);
        }

        SendPacket (line, CassoLinkCodec::kBlockDevices, reply);
    }

    //  The whole drive's blocks as the module counts them.
    uint32_t  GetSiderBlocks() const
    {
        static constexpr char    kBootText[]  = "FIRST CLASS PERIPHERIALS";
        static constexpr size_t  kBootTextAt  = 0xD0;
        static constexpr size_t  kCylindersAt = 0x100 + 0x19;

        if (siderDisk.size() < 0x200 || !std::equal (kBootText, kBootText + sizeof (kBootText) - 1, siderDisk.begin() + kBootTextAt))
        {
            return 0;
        }

        return (((uint32_t) siderDisk[kCylindersAt] << 8) | siderDisk[kCylindersAt + 1]) * siderDisk[kCylindersAt + 2] * 16;
    }

    //  The image a request's slot, unit and SmartPort flag select.
    std::vector<Byte> &  GetRequestDisk (const std::vector<Byte> & request)
    {
        return IsSiderRequest (request) ? siderDisk : blockDisk;
    }

    bool  IsSiderRequest (const std::vector<Byte> & request) const
    {
        return request.at (1) == 0 && request.at (2) == 0 && !siderDisk.empty();
    }

    //  The Sider module's probe: one page, as the module's sendpage sends
    //  it, the part as its sequence number. Without the Sider module loaded
    //  the reply is a Status with an error, since the command isn't loaded.
    void  SiderProbe (Line & line, const std::vector<Byte> & request)
    {
        static constexpr size_t  kPage     = 256;
        static constexpr size_t  kSlotPage = 0x700;
        static constexpr size_t  kFoundAt  = 35;
        static constexpr Byte    kSlot     = 7;

        std::vector<Byte>  payload;
        std::vector<Byte>  page (kPage, 0);
        Byte               part    = request.size() == 3 ? request[0] : (Byte) 0xFF;
        Byte               slot    = request.size() == 3 ? request[1] : (Byte) 0;
        Byte               index   = request.size() == 3 ? (Byte) (request[2] & 7) : (Byte) 0;
        bool               present = false;
        Word               crc     = 0;

        siderProbes++;

        {
            std::lock_guard<std::mutex>  guard (lock);

            present = !siderDisk.empty();

            if (m_moduleId != LinkProgram::kSiderModuleId || part > 3)
            {
                SendPacket (line, CassoLinkCodec::kStatus, { 0, 0, 0, 0, CassoLinkHost::kBlockNoDevice });
                return;
            }

            if (part == 0 && present)
            {
                static constexpr Byte  kSignature[] = { 0x20, 0x00, 0x03, 0x3C, 0x59 };

                std::copy (std::begin (kSignature), std::end (kSignature), page.begin() + (kSlot - 1) * 5);
                page[kFoundAt] = kSlot;
            }
            else if (part == 1 && slot != 0)
            {
                size_t  from = index == 0 ? kSlotPage : (size_t) (index - 1) * kPage;

                std::copy_n (siderRom.begin() + (ptrdiff_t) from, kPage, page.begin());
            }
            else if (part == 2 && slot != 0)
            {
                std::copy (siderStatus.begin(), siderStatus.end(), page.begin());
            }
            else if (part == 3 && slot != 0)
            {
                page[0] = m_siderFailed ? 1 : 0;
                std::copy (siderSense.begin(), siderSense.end(), page.begin() + 1);
                m_siderFailed = false;
            }
        }

        crc = CassoLinkCodec::ComputeCrc (page);

        payload.push_back (part);
        payload.insert (payload.end(), page.begin(), page.end());
        payload.push_back ((Byte) (crc & 0xFF));
        payload.push_back ((Byte) (crc >> 8));
        SendPacket (line, CassoLinkCodec::kSiderProbe, payload);
    }

    //  Each block in Block data, then the Status.
    void  ReadBlocks (Line & line, const std::vector<Byte> & request)
    {
        uint32_t  first = (uint32_t) request.at (3) | ((uint32_t) request.at (4) << 8) | ((uint32_t) request.at (5) << 16);
        Byte      count = request.at (6);

        if (blockOffline)
        {
            SendPacket (line, CassoLinkCodec::kStatus, { 1, request.at (0), request.at (1), 0, CassoLinkHost::kBlockOffline });
            return;
        }

        //  The whole drive's reads are the block module's, so they fail
        //  while the Sider module is loaded in its place.
        if (IsSiderRequest (request) && m_moduleId != LinkProgram::kBlockModuleId)
        {
            SendPacket (line, CassoLinkCodec::kStatus, { 1, request.at (0), request.at (1), 0, CassoLinkHost::kBlockNoDevice });
            return;
        }

        for (uint32_t block = first; block < first + count; block++)
        {
            std::vector<Byte>  payload   = { (Byte) block, (Byte) (block >> 8), (Byte) (block >> 16) };
            Word               crc       = 0;
            bool               isPastEnd = IsSiderRequest (request) && (size_t) (block + 1) * CassoLinkCodec::kBlockSize > siderDisk.size();

            //  A block past the drive's end fails as the controller fails it.
            if (IsSiderRequest (request) && (siderBadBlocks.contains (block) || isPastEnd))
            {
                m_siderFailed = true;
                SendPacket (line, CassoLinkCodec::kStatus, { 1, request.at (0), request.at (1), (Byte) (block - first), CassoLinkHost::kBlockIoError });
                return;
            }

            {
                std::lock_guard<std::mutex>  guard (lock);
                auto                         at = GetRequestDisk (request).begin() + (ptrdiff_t) (block * CassoLinkCodec::kBlockSize);

                payload.insert (payload.end(), at, at + (ptrdiff_t) CassoLinkCodec::kBlockSize);
                crc = CassoLinkCodec::ComputeCrc (std::span<const Byte> (payload).subspan (3));
            }

            payload.push_back ((Byte) (crc & 0xFF));
            payload.push_back ((Byte) (crc >> 8));
            SendPacket (line, CassoLinkCodec::kBlockData, payload);
            blocksRead++;
        }

        SendPacket (line, CassoLinkCodec::kStatus, { 1, request.at (0), request.at (1), count, CassoLinkHost::kErrorNone });
    }

    //  Each block requested with an Acknowledge of its index, then the Status.
    void  WriteBlocks (std::stop_token stop, Line & line, const std::vector<Byte> & request)
    {
        uint32_t         first = (uint32_t) request.at (3) | ((uint32_t) request.at (4) << 8) | ((uint32_t) request.at (5) << 16);
        Byte             count = request.at (6);
        CassoLinkPacket  packet;

        for (Byte index = 0; index < count; index++)
        {
            bool  received = RequestPacket (stop, line, { CassoLinkCodec::kAck, index, 0 }, packet);

            if (!received && line.hasRules)
            {
                return;
            }

            if (!received || packet.command != CassoLinkCodec::kBlockData || packet.payload.size() != 3 + CassoLinkCodec::kBlockSize + 2)
            {
                SendPacket (line, CassoLinkCodec::kStatus, { 2, request.at (0), request.at (1), index, CassoLinkHost::kErrorLink });
                return;
            }

            std::lock_guard<std::mutex>  guard (lock);

            std::copy (packet.payload.begin() + 3, packet.payload.begin() + 3 + (ptrdiff_t) CassoLinkCodec::kBlockSize,
                       GetRequestDisk (request).begin() + (ptrdiff_t) ((first + index) * CassoLinkCodec::kBlockSize));
            blocksWritten++;
        }

        SendPacket (line, CassoLinkCodec::kStatus, { 2, request.at (0), request.at (1), count, CassoLinkHost::kErrorNone });
    }

    //  Whether a resync or the start of a new connection's packet ends a
    //  pause.
    static bool  IsWaitEnded (Line & line)
    {
        Gather (line);

        return std::any_of (line.raw.begin(), line.raw.end(), [] (Byte b) { return b == CassoLinkCodec::kStreamResync || b == CassoLinkCodec::kStart; });
    }

    void  WaitForKey (std::stop_token stop, Line & line)
    {
        keyWaits++;

        while (!stop.stop_requested() && !line.stream.IsClosed())
        {
            {
                std::lock_guard<std::mutex>  guard (lock);

                if (!keys.empty())
                {
                    SendPacket (line, CassoLinkCodec::kWaitForKey, { keys.front() });
                    keys.pop_front();
                    return;
                }
            }

            if (line.hasRules && IsWaitEnded (line))
            {
                return;
            }

            if (TakeCancel (stop, line))
            {
                return;
            }

            SendPacket (line, CassoLinkCodec::kWaitForKey, { CassoLinkCodec::kKeyNone });
            line.stream.Advance (5);
        }
    }

    bool  Load (std::stop_token stop, Line & line, size_t pages)
    {
        CassoLinkPacket    packet;
        std::vector<Byte>  page (256);
        std::vector<Byte>  program;
        Byte               track  = 0;
        Byte               sector = 0;
        bool               naked  = false;

        for (size_t i = 0; i < pages; )
        {
            if (!Receive (stop, line, packet, 3000))
            {
                return false;
            }

            HRESULT  parsed = CassoLinkCodec::ParseSectorData (packet, track, sector, page);

            if (FAILED (parsed))
            {
                return false;
            }

            if (nakFirstPage && !naked)
            {
                naked = true;
                Send (line, std::vector<Byte> { CassoLinkCodec::kNak });
                continue;
            }

            program.insert (program.end(), page.begin(), page.end());
            Send (line, std::vector<Byte> { CassoLinkCodec::kAck });
            i++;
        }

        std::lock_guard<std::mutex>  guard (lock);

        loadedProgram = program;
        return true;
    }

    void  ReadCrcs (Line & line, const std::vector<Byte> & request)
    {
        int                drive = request.at (0) & ~CassoLinkHost::kQuietDrive;
        int                track = request.at (1);
        size_t             count = request.at (2);
        std::vector<Byte>  reply;

        for (size_t i = 0; i < count; i++)
        {
            Byte  physical = request.at (3 + i);

            if (drive < 1 || drive > 2 || drives[(size_t) drive - 1].empty() || badSectors.contains ({ track, physical }) || onceSectors.contains ({ track, physical }))
            {
                reply.insert (reply.end(), { 0, 0, 0 });
                continue;
            }

            std::lock_guard<std::mutex>  guard (lock);
            auto                         at  = drives[(size_t) drive - 1].begin() + (ptrdiff_t) Index (track, physical);
            Word                         crc = CassoLinkCodec::ComputeCrc (std::span<const Byte> (at, at + 256));

            reply.insert (reply.end(), { (Byte) (crc & 0xFF), (Byte) (crc >> 8), 1 });
        }

        SendPacket (line, CassoLinkCodec::kSectorCrcs, reply);
        SendPacket (line, CassoLinkCodec::kStatus, { 1, (Byte) drive, (Byte) track, (Byte) count, CassoLinkHost::kErrorNone });
    }

    void  ReadSectors (std::stop_token stop, Line & line, const std::vector<Byte> & request)
    {
        int                drive = request.at (0) & ~CassoLinkHost::kQuietDrive;
        int                track = request.at (1);
        size_t             count = request.at (2);
        std::vector<Byte>  wire;
        size_t             done  = 0;
        Byte               error = CassoLinkHost::kErrorNone;

        if (drive < 1 || drive > 2 || drives[(size_t) drive - 1].empty())
        {
            SendPacket (line, CassoLinkCodec::kStatus, { 1, (Byte) drive, (Byte) track, 0, CassoLinkHost::kErrorDrive });
            return;
        }

        if (drive == 1 && track == 17)
        {
            catalogReads++;
        }

        if ((request.at (0) & CassoLinkHost::kQuietDrive) != 0)
        {
            quietReads++;
        }
        else
        {
            plainReads++;
        }

        {
            std::lock_guard<std::mutex>  guard (lock);

            readRequests.push_back ({ track, std::vector<Byte> (request.begin() + 3, request.begin() + 3 + (ptrdiff_t) count) });
        }

        //  A sector not found is skipped, and the Status has NOT FOUND.
        for (done = 0; done < count && !stop.stop_requested(); done++)
        {
            Byte  physical = request.at (3 + done);
            auto  flaky    = flakySectors.find ({ track, physical });

            if (flaky != flakySectors.end() && flaky->second > 0)
            {
                flaky->second--;
                error = CassoLinkHost::kErrorNotFound;
                continue;
            }

            if (badSectors.contains ({ track, physical }))
            {
                error = CassoLinkHost::kErrorNotFound;
                continue;
            }

            if (holdAt >= 0 && sectorsRead >= holdAt)
            {
                std::unique_lock<std::mutex>  guard (m_holdLock);

                m_held = true;
                m_holdChanged.notify_all();
                m_holdChanged.wait (guard, [this, &stop] () { return holdAt < 0 || stop.stop_requested(); });
                m_held = false;
            }

            {
                std::lock_guard<std::mutex>  guard (lock);
                auto                         at = drives[(size_t) drive - 1].begin() + (ptrdiff_t) Index (track, physical);

                //  A sector of one value goes as Sector blank, as the program
                //  sends it.
                wire.clear();

                if (std::all_of (at, at + 256, [at] (Byte b) { return b == *at; }))
                {
                    CassoLinkCodec::EncodeSectorBlank ((Byte) track, physical, *at, wire);
                }
                else
                {
                    CassoLinkCodec::EncodeSectorData ((Byte) track, physical, std::span<const Byte> (at, at + 256), wire);
                }
            }

            Send (line, wire);
            sectorsRead++;

            if (TakeCancel (stop, line))
            {
                return;
            }
        }

        SendPacket (line, CassoLinkCodec::kStatus, { 1, (Byte) drive, (Byte) track, (Byte) done, error });
    }

    void  WriteSectors (std::stop_token stop, Line & line, const std::vector<Byte> & request)
    {
        int                drive = request.at (0) & ~CassoLinkHost::kQuietDrive;
        int                track = request.at (1);
        size_t             count = request.at (2);
        CassoLinkPacket    packet;
        std::vector<Byte>  data (256);
        Byte               gotTrack  = 0;
        Byte               gotSector = 0;
        size_t             done      = 0;

        if (writeProtected[(size_t) drive - 1])
        {
            SendPacket (line, CassoLinkCodec::kStatus, { 2, (Byte) drive, (Byte) track, 0, CassoLinkHost::kErrorWriteProtected });
            return;
        }

        for (done = 0; done < count; done++)
        {
            Byte  physical = request.at (3 + done);

            if (!RequestPacket (stop, line, { CassoLinkCodec::kAck, physical, (Byte) track }, packet))
            {
                return;
            }

            if (packet.command == CassoLinkCodec::kSectorNibbles)
            {
                CassoLinkCodec::ParseSectorNibbles (packet, gotTrack, gotSector, data);
            }
            else if (packet.command == CassoLinkCodec::kSectorBlank)
            {
                CassoLinkCodec::ParseSectorData (packet, gotTrack, gotSector, data);
                blanksReceived++;
            }
            else
            {
                CassoLinkCodec::ParseSectorData (packet, gotTrack, gotSector, data);
            }

            {
                std::lock_guard<std::mutex>  guard (lock);

                std::copy (data.begin(), data.end(), drives[(size_t) drive - 1].begin() + (ptrdiff_t) Index (track, physical));
            }

            sectorsWritten++;
        }

        trackWrites++;

        if (count == 16 && writeFailures > 0)
        {
            writeFailures--;
            SendPacket (line, CassoLinkCodec::kStatus, { 2, (Byte) drive, (Byte) track, 0, CassoLinkHost::kErrorVerify });
            return;
        }

        SendPacket (line, CassoLinkCodec::kStatus, { 2, (Byte) drive, (Byte) track, (Byte) done, CassoLinkHost::kErrorNone });
    }

    void  FormatTrack (Line & line, const std::vector<Byte> & request)
    {
        int  drive = request.at (0);
        int  track = request.at (1);

        {
            std::lock_guard<std::mutex>  guard (lock);
            auto                         at = drives[(size_t) drive - 1].begin() + (ptrdiff_t) (track * 16 * 256);

            std::fill (at, at + 16 * 256, (Byte) 0);
        }

        SendPacket (line, CassoLinkCodec::kStatus, { 3, (Byte) drive, (Byte) track, 1, CassoLinkHost::kErrorNone });
    }

    std::shared_ptr<InProcessByteStream>  m_end;
    std::jthread                          m_thread;
    std::recursive_mutex                  m_attachLock;
    std::mutex                            m_holdLock;
    std::condition_variable_any           m_holdChanged;
    bool                                  m_held          = false;
    std::vector<Byte>                     m_module;
    Byte                                  m_moduleId      = 0;
    Byte                                  m_moduleVersion = 0;
    bool                                  m_siderFailed   = false;
    std::atomic<bool>                     m_isRunning     { false };   // the program loaded into a shim, on the line opened after a Set speed
};





////////////////////////////////////////////////////////////////////////////////
//
//  FakeAppleFactory
//
//  Every TCP connection the session makes is a new in-process line whose
//  Apple end FakeApple serves. COM ports are listed from comPorts: a busy
//  one fails to open, a silent one is a line with no Apple on it, an Apple one is a line
//  FakeApple serves. A listener is a line no Apple connects to.
//
////////////////////////////////////////////////////////////////////////////////

class FakeAppleFactory : public IByteStreamFactory
{
public:
    explicit FakeAppleFactory (FakeApple & apple) : m_apple (apple) {}

    //  The lines' shared virtual time.
    uint64_t  GetTickMs () override { return m_clock->nowMs; }

    //  A wait with no line open costs nothing: the time moves on at once.
    void  WaitIdle (std::condition_variable_any &, std::unique_lock<std::mutex> &, std::stop_token stop, DWORD ms, const std::function<bool ()> & isReady) override
    {
        if (!stop.stop_requested() && !isReady())
        {
            m_clock->nowMs += ms;
        }
    }

    std::atomic<int>  connections { 0 };

    //  The Apple end of the last line, when answer was clear.
    std::shared_ptr<InProcessByteStream>  GetUnansweredEnd () const { std::lock_guard<std::mutex> lock (m_unansweredLock); return m_unanswered; }
    std::atomic<bool> answer      { true };

    //  Booted is an Apple that booted the CassoLink ProDOS disk: it doesn't
    //  answer Idle, and sends a virtual drive request on the line instead.
    enum class Port { Busy, Silent, Apple, Booted };

    std::map<std::wstring, Port>  comPorts;
    std::vector<std::wstring>     comOpened;
    std::vector<DWORD>            comBauds;

    //  The one speed an Apple port replies at; at any other it is silent.
    //  With zero, it replies at every speed. appleBaudAfterSpeed, when set,
    //  replaces it once a Set speed arrives, as a shim typed in at the
    //  bootstrap speed moves to the link's.
    DWORD                         appleBaud           = 0;
    DWORD                         appleBaudAfterSpeed = 0;

    //  Set when a COM port was opened while another was open.
    std::atomic<bool>             comOverlapped { false };

    //  The Apple's DTR as every line's DSR: 1 on, 0 off, -1 a cable without
    //  the line.
    std::atomic<int>              peerReady     { -1 };

    //  How many reads of DSR on a line just opened report it off, as a USB
    //  serial adapter does until its driver polls the line.
    int                           peerLagReads  = 0;

    //  The reads of DSR so far, and, when nonzero, every this many reads
    //  report it off for that one read, as the glitches a USB serial adapter
    //  reports.
    std::atomic<int>  peerReads       { 0 };
    int               peerGlitchEvery = 0;

    //  Waits for the session's reply to a Booted port's virtual drive request,
    //  and returns whether it arrived within kReplyMs of the lines' time. The
    //  session's next read after the reply ends the wait. By then the session's
    //  IsServingVirtualDrives returns true.
    bool  WaitForVirtualReply()
    {
        std::unique_lock<std::mutex>  guard (m_replyLock);



        m_replyChanged.wait (guard, [this] () { return m_isReplyOver; });

        return m_isReplied;
    }

    bool  ArePortsClosed() const
    {
        return std::all_of (m_ends.begin(), m_ends.end(), [] (const std::shared_ptr<InProcessByteStream> & end) { return end->IsClosed(); });
    }

    HRESULT  ListComPorts (std::vector<std::wstring> & outPorts) override
    {
        outPorts.clear();

        for (const auto & [name, kind] : comPorts)
        {
            outPorts.push_back (name);
        }

        return S_OK;
    }

    HRESULT  OpenComPort (const std::wstring & port, const ComSettings & settings, std::unique_ptr<IByteStream> & outStream) override
    {
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::shared_ptr<InProcessByteStream>  appleEnd;
        auto                                  found = comPorts.find (port);

        if (found == comPorts.end())
        {
            return HRESULT_FROM_WIN32 (ERROR_FILE_NOT_FOUND);
        }

        if (found->second == Port::Busy)
        {
            return HRESULT_FROM_WIN32 (ERROR_ACCESS_DENIED);
        }

        for (const std::shared_ptr<InProcessByteStream> & end : m_ends)
        {
            comOverlapped = comOverlapped || !end->IsClosed();
        }

        DWORD  replies  = (m_apple.speedSet && appleBaudAfterSpeed != 0) ? appleBaudAfterSpeed : appleBaud;
        bool   answered = found->second == Port::Apple && (replies == 0 || replies == settings.baud);

        //  A line with no Apple has no reader at its far end.
        CreateLine (pcEnd, appleEnd, !answered);
        comOpened.push_back (port);
        comBauds.push_back (settings.baud);
        m_ends.push_back (pcEnd);

        if (answered)
        {
            m_apple.Attach (appleEnd);
        }
        else
        {
            m_silent.push_back (appleEnd);
        }

        if (found->second == Port::Booted)
        {
            const Byte         block[] = { 1, CassoLinkCodec::kVirtualStatus, 0, 0 };
            std::vector<Byte>  request;

            CassoLinkCodec::Encode (CassoLinkCodec::kVirtualBlock, block, request);
            appleEnd->Write (request.data(), request.size());
        }

        outStream = std::make_unique<SharedStream> (pcEnd, peerReady, peerLagReads, peerReads, peerGlitchEvery, found->second == Port::Booted ? this : nullptr);
        return S_OK;
    }

    //  The transports of the listeners opened, each one a line nobody
    //  connects to.
    std::vector<LinkTransport>  listened;

    HRESULT  ListenTcp (uint16_t, LinkTransport transport, std::unique_ptr<IByteStream> & outStream) override
    {
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::shared_ptr<InProcessByteStream>  appleEnd;

        CreateLine (pcEnd, appleEnd, true);
        listened.push_back (transport);
        m_ends.push_back (pcEnd);
        m_silent.push_back (appleEnd);

        outStream = std::make_unique<SharedStream> (pcEnd, peerReady, peerLagReads, peerReads, peerGlitchEvery);
        return S_OK;
    }

    HRESULT  ConnectTcp (const std::string &, uint16_t, std::unique_ptr<IByteStream> & outStream) override
    {
        std::shared_ptr<InProcessByteStream>  pcEnd;
        std::shared_ptr<InProcessByteStream>  appleEnd;

        CreateLine (pcEnd, appleEnd, !answer);
        connections++;

        if (answer)
        {
            m_apple.Attach (appleEnd);
        }

        {
            std::lock_guard<std::mutex>  lock (m_unansweredLock);

            m_unanswered = appleEnd;
        }

        outStream = std::make_unique<SharedStream> (pcEnd, peerReady, peerLagReads, peerReads, peerGlitchEvery);
        return S_OK;
    }

private:
    void  CreateLine (std::shared_ptr<InProcessByteStream> & outPcEnd, std::shared_ptr<InProcessByteStream> & outAppleEnd, bool isUnanswered)
    {
        InProcessByteStream::CreateVirtualPair (outPcEnd, outAppleEnd, isUnanswered, m_clock);
    }

    //  How long WaitForVirtualReply waits, in the lines' time.
    static constexpr uint64_t  kReplyMs = 10'000;

    //  A write to a Booted port, and a read of one, from the session's thread.
    void  NoteBootedWrite (const Byte * data, size_t count)
    {
        static constexpr size_t  kCommandAt = 3;

        std::lock_guard<std::mutex>  guard (m_replyLock);



        m_isReplied = m_isReplied || (count > kCommandAt && data[0] == CassoLinkCodec::kStart && data[kCommandAt] == CassoLinkCodec::kVirtualBlock);
    }

    void  NoteBootedRead()
    {
        std::lock_guard<std::mutex>  guard (m_replyLock);



        m_isReplyOver = m_isReplied || m_clock->nowMs > InProcessByteStream::VirtualClock::kStartMs + kReplyMs;
        m_replyChanged.notify_all();
    }

    //  An owned handle on a shared in-process end. With `booted`, the end is a
    //  Booted port's of that factory.
    class SharedStream : public IByteStream
    {
    public:
        SharedStream (std::shared_ptr<InProcessByteStream> end, const std::atomic<int> & peerReady, int lagReads, std::atomic<int> & reads, const int & glitchEvery, FakeAppleFactory * booted = nullptr) : m_end (std::move (end)), m_peerReady (peerReady), m_lagReads (lagReads), m_reads (reads), m_glitchEvery (glitchEvery), m_booted (booted) {}

        HRESULT  Write            (const Byte * data, size_t count) override                          { if (m_booted != nullptr) { m_booted->NoteBootedWrite (data, count); } return m_end->Write (data, count); }
        HRESULT  Read             (Byte * buffer, size_t capacity, DWORD timeoutMs, size_t & outRead) override { if (m_booted != nullptr) { m_booted->NoteBootedRead(); } return m_end->Read (buffer, capacity, timeoutMs, outRead); }
        size_t   GetReadableCount () override                                                           { return m_end->GetReadableCount(); }
        bool     IsClosed         () const override                                                     { return m_end->IsClosed(); }
        void     Close            () override                                                           { m_end->Close(); }
        bool     TryGetPeerReady  (bool & outReady) override
        {
            int  read     = ++m_reads;
            bool glitched = m_glitchEvery > 0 && read % m_glitchEvery == 0;

            outReady = m_peerReady == 1 && m_lagReads <= 0 && !glitched;
            m_lagReads--;
            return m_peerReady >= 0;
        }

        uint64_t GetTickMs        () override                                                           { return m_end->GetTickMs(); }
        void     Pause            (uint64_t microseconds) override                                      { m_end->Pause (microseconds); }

    private:
        std::shared_ptr<InProcessByteStream>    m_end;
        const std::atomic<int>                & m_peerReady;
        int                                     m_lagReads    = 0;
        std::atomic<int>                      & m_reads;
        const int                             & m_glitchEvery;
        FakeAppleFactory                      * m_booted      = nullptr;
    };

    FakeApple                                           & m_apple;
    std::shared_ptr<InProcessByteStream::VirtualClock>    m_clock          = std::make_shared<InProcessByteStream::VirtualClock>();
    std::shared_ptr<InProcessByteStream>                  m_unanswered;
    mutable std::mutex                                    m_unansweredLock;
    std::mutex                                            m_replyLock;
    std::condition_variable                               m_replyChanged;
    bool                                                  m_isReplied      = false;
    bool                                                  m_isReplyOver    = false;
    std::vector<std::shared_ptr<InProcessByteStream>>     m_ends;
    std::vector<std::shared_ptr<InProcessByteStream>>     m_silent;
};
