#include "Pch.h"

#include "DiskCheck/BootProbe.h"
#include "Core/MachineConfig.h"
#include "Devices/BlockDevice/AppleScsiCard.h"
#include "Devices/BlockDevice/BlockDeviceCatalog.h"
#include "Devices/BlockDevice/BlockDeviceMedia.h"
#include "Devices/BlockDevice/ScsiHardDisk.h"
#include "Devices/Disk/DiskImageStore.h"
#include "DiskCheck/BootImage.h"
#include "Devices/Disk/MemoryImageFileIo.h"
#include "Core/EmuCpu.h"
#include "Core/TextEncoding.h"
#include "Disassembler.h"
#include "Devices/Floppy35/Apple2cPlusDiskPort.h"
#include "Devices/Floppy35/Sony35Drive.h"
#include "Devices/RamDevice.h"
#include "Machines/Apple2/Apple2e/Apple2eSoftSwitchBank.h"
#include "Machines/Apple2/Common/Apple80ColTextMode.h"
#include "Machines/Apple2/Common/AppleDoubleHiResMode.h"
#include "Machines/Apple2/Common/AppleHiResMode.h"
#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple2/Common/AppleTextMode.h"
#include "Machines/Apple2/Common/Disk2Controller.h"
#include "Machines/Apple2/Common/SectorDecodeReport.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "Machines/Apple2/Common/WozLoader.h"
#include "Machines/Apple3/Apple3DiskController.h"
#include "Machines/Apple3/Apple3System.h"
#include "Machines/Apple3/Apple3VideoOutput.h"
#include "Shell/ClipboardManager.h"
#include "Shell/MachineBuilder.h"
#include "Shell/MachineHost.h"
#include "Ui/Chrome/ChromeMetrics.h"
#include "Video/VideoFrameComposer.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Private data
//
//  Each probe's image is attached at a unique path. A 3.5-inch or hard disk
//  image path is reserved process-wide while attached, so two probes running
//  at once on one path would fail.
//
////////////////////////////////////////////////////////////////////////////////

static std::atomic<uint64_t>  s_probes { 0 };





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::Probe
//
//  The 3.5-inch drive and a hard disk read their image through the
//  in-memory file, so the image is ejected before the file goes away, on
//  every path out. A hard disk goes on the first SCSI card's drive.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT BootProbe::Probe (MachineHost & host, MachineBuilder & builder, const std::vector<Byte> & image, DiskFormat format, const Limits & limits, BootReport & outReport,
                          const std::atomic<bool> * stop, const SliceFn & onSlice)
{
    HRESULT                             hr           = S_OK;
    HRESULT                             hrEject      = S_OK;
    Trace                               trace;
    int                                 settled      = 0;
    bool                                is35         = IsThreeAndAHalf (image, format);
    bool                                isHard       = BootImage::IsHardDisk (image, format);
    std::string                         extension    = format == DiskFormat::Woz ? "woz" : isHard ? "hdv" : is35 ? "po" : "dsk";
    std::string                         path         = std::format ("probe-{}.{}", s_probes.fetch_add (1), extension);
    Apple2cPlusDiskPort               * port         = host.GetRefs().apple2cPlusDiskPort;
    Sony35Drive                       * drive35      = nullptr;
    BlockDeviceMedia                  * hardDisk     = nullptr;
    ScsiHardDisk                      * scsiTarget   = nullptr;
    uint64_t                            lastActivity = 0;
    std::unique_ptr<MemoryImageFileIo>  memory;
    std::wstring                        error;
    bool                                hasScsi      = !host.GetRefs().scsiCards.empty();
    bool                                isJammed     = false;
    int                                 ended        = 0;
    std::string                         endReason;
    std::string                         lastReason;



    outReport = BootReport();

    //  A probe never reads the instruction trace, and a Debug build's trace
    //  dump makes a probe of a disk that crashes run for hours.
    host.GetCpu()->EnableTrace (0);

    if (isHard)
    {
        CBREx (hasScsi, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

        memory     = std::make_unique<MemoryImageFileIo> (path, image);
        scsiTarget = &host.GetRefs().scsiCards.front()->GetTarget (FindScsiDrive (host.GetConfig()));
        hardDisk   = &scsiTarget->GetMedia();

        hr = hardDisk->Attach (*memory, path, (uint32_t) (BootImage::kMaxHardDiskBytes / BlockDeviceMedia::kBlockBytes), WriteProtectInfo(), error);
        CHR (hr);
    }

    //  A hard disk is attached before the power cycle, which starts the
    //  card's boot.
    host.PowerCycle();

    if (is35)
    {
        CBREx (port != nullptr, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

        memory = std::make_unique<MemoryImageFileIo> (path, image);

        hr = port->GetInternalDrive().Insert (*memory, path, WriteProtectInfo(), error);
        CHR (hr);

        drive35 = &port->GetInternalDrive();
    }
    else if (!isHard)
    {
        hr = host.GetDiskStore().MountFromBytes (kDiskSlot, kDiskDrive, path, format, image);
        CHR (hr);
    }

    for (int slice = 0; slice < limits.slices && settled < limits.bootedSlices && !isJammed && ended < limits.endedSlices; slice++)
    {
        Sample             sample;
        Disk2Controller  * drive     = host.GetRefs().diskController;
        bool               isStopped = stop != nullptr && stop->load();

        CBREx (!isStopped, E_ABORT);

        host.GetRunner().RunCycles (GetClocks (host, limits.sliceCycles));

        isJammed = host.GetCpu()->IsJammed();

        RenderFrame (host, builder, outReport.frame, outReport.width, outReport.height);

        sample.frameHash = HashFrame (outReport.frame);
        sample.pc        = host.GetCpu()->GetPC();

        if (hardDisk != nullptr)
        {
            //  A hard disk has no motor to watch, so a command in the slice,
            //  which lights the drive's lamp, stands for one that is on.
            uint64_t  activity = scsiTarget->GetLastActivityCycle();

            sample.isMotorOn = activity != lastActivity;
            lastActivity     = activity;
        }
        else if (drive35 != nullptr)
        {
            sample.quarterTrack = drive35->GetTrack() * s_kQuartersPerTrack;
            sample.isMotorOn    = drive35->IsMotorOn();
        }
        else
        {
            sample.quarterTrack = drive != nullptr ? drive->GetLines().GetQuarterTrack() : 0;
            sample.isMotorOn    = drive != nullptr && drive->GetLines().IsMotorOn();
        }

        trace.samples.push_back (sample);

        if (trace.driveStarted < 0 && sample.isMotorOn)
        {
            trace.driveStarted = slice;
        }

        settled = IsSettled (trace, limits) ? settled + 1 : 0;

        //  A failed boot's message, the same for endedSlices slices with the
        //  motor off, ends the run early.
        if (HasEndedAtMessage (host, trace, outReport.frame, limits, endReason))
        {
            ended      = (ended > 0 && endReason == lastReason) ? ended + 1 : 1;
            lastReason = endReason;
        }
        else
        {
            ended = 0;
        }

        if (onSlice)
        {
            onSlice (host, trace, outReport.frame);
        }
    }

    ReadLoop (host, limits, trace);

    outReport.endPcs = trace.endPcs;

    ReadScreen (host, outReport.frame, trace);

    outReport.rows       = trace.rows;
    outReport.isTextMode = trace.isTextMode;
    outReport.verdict    = Judge (trace, limits, outReport.reason);

    //  The report's frame and rows are from before the key, so the
    //  thumbnail is the screen the boot ended on, not one the key led to.
    if (outReport.verdict == BootVerdict::Unclear && !isJammed && trace.driveStarted >= 0 && DoesRespondToKey (host, builder, trace))
    {
        outReport.verdict = BootVerdict::Booted;
        outReport.reason  = "The program responded to a key press.";
    }

    //  A volume with nothing in block 0 has no boot loader for the card to
    //  start. The card passes over it, as it passes over an empty drive.
    if (isHard && outReport.verdict != BootVerdict::Booted && IsBlockZeroEmpty (image))
    {
        outReport.verdict = BootVerdict::NotBootable;
        outReport.reason  = kpszNoBootLoader;
    }
    else if (isHard && trace.driveStarted < 0)
    {
        outReport.reason = "The screen never changed after the hard disk was attached.";
    }

    //  A program that crashes at the same address as an empty boot sector.
    if (outReport.reason == kpszNoBootSector && !IsBootSectorEmpty (image, path))
    {
        outReport.verdict = BootVerdict::DidNotBoot;
        outReport.reason  = s_kpszAtMonitor;
    }

    //  A real 6502 stops at a JAM until a reset, so the disk didn't boot.
    if (isJammed)
    {
        outReport.verdict = BootVerdict::DidNotBoot;
        outReport.reason  = std::format ("The CPU halted on an invalid instruction at ${:04X}.", host.GetCpu()->GetPC());
    }

Error:
    //  The image's writes are committed and cleared first, so the eject has
    //  nothing to save. Otherwise a disk that writes while it boots is saved
    //  to a file at the probe's path in the current folder.
    if (drive35 == nullptr && hardDisk == nullptr)
    {
        DiskImage  * probed = host.GetDiskStore().GetImage (kDiskSlot, kDiskDrive);

        if (probed != nullptr)
        {
            probed->CommitPendingWrite();
            probed->ClearDirty();
        }

        host.GetDiskStore().Eject (kDiskSlot, kDiskDrive);
    }

    if (drive35 != nullptr)
    {
        hrEject = drive35->Eject();
        IGNORE_RETURN_VALUE (hrEject, S_OK);
    }

    if (hardDisk != nullptr)
    {
        hrEject = hardDisk->Detach();
        IGNORE_RETURN_VALUE (hrEject, S_OK);
    }

    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::FindScsiDrive
//
//  The SCSI ID of the first drive on the first SCSI card in the config, as
//  LaunchPlacement places one; 0 with none.
//
////////////////////////////////////////////////////////////////////////////////

int BootProbe::FindScsiDrive (const MachineConfig & config)
{
    for (const SlotConfig & slot : config.slots)
    {
        if (slot.device != kpszAppleScsiCardDevice)
        {
            continue;
        }

        for (size_t id = 0; id < slot.ports.size(); id++)
        {
            if (!slot.ports[id].device.empty())
            {
                return (int) id;
            }
        }
    }

    return 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsBlockZeroEmpty
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsBlockZeroEmpty (const std::vector<Byte> & image)
{
    size_t  bytes = std::min (image.size(), s_kBlockBytes);



    return std::all_of (image.begin(), image.begin() + (ptrdiff_t) bytes, [] (Byte each) { return each == 0; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsBootSectorEmpty
//
//  The disk's ROM loads the boot sector at $800 and jumps to $801.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsBootSectorEmpty (const std::vector<Byte> & image, const std::string & path)
{
    std::vector<Byte>   sectors;
    SectorDecodeReport  decoded;
    HRESULT             hr      = VolumeImage::Load (image, path, sectors, decoded);



    return FAILED (hr) || sectors.size() <= s_kBootEntry || sectors[s_kBootEntry] == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsThreeAndAHalf
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsThreeAndAHalf (const std::vector<Byte> & image, DiskFormat format)
{
    WozLoader::Description  about;
    bool                    is35 = false;



    if (format == DiskFormat::Woz)
    {
        WozLoader::Describe (image, about);
        is35 = about.isWoz && about.diskType == WozLoader::kDiskType35;
    }
    else
    {
        is35 = image.size() == s_kTwoSidedBytes || image.size() == s_kOneSidedBytes;
    }

    return is35;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsSettled
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsSettled (const Trace & trace, const Limits & limits)
{
    size_t  count   = trace.samples.size();
    size_t  window  = (size_t) std::max (limits.settledSlices, 1);
    bool    settled = trace.driveStarted >= 0 && count > (size_t) trace.driveStarted + window;



    if (settled)
    {
        settled = trace.samples.back().frameHash != trace.samples[(size_t) trace.driveStarted].frameHash;
    }

    for (size_t at = count - window; settled && at < count; at++)
    {
        settled = !trace.samples[at].isMotorOn;
    }

    return settled;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsHeadAtRest
//
//  Whether the head was on one track for the last settledSlices samples. A
//  program that runs with the drive's motor on, as Archon does, has the
//  head at rest; a loader that is reading has it moving.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsHeadAtRest (const Trace & trace, const Limits & limits)
{
    size_t  count  = trace.samples.size();
    size_t  window = (size_t) std::max (limits.settledSlices, 1);
    bool    atRest = count >= window;



    for (size_t at = count - window; atRest && at < count; at++)
    {
        atRest = trace.samples[at].quarterTrack == trace.samples.back().quarterTrack;
    }

    return atRest;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsMostlyIdle
//
//  Whether the motor was off for more than half the last settledSlices
//  samples, after the screen changed from the one when the drive started.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsMostlyIdle (const Trace & trace, const Limits & limits)
{
    size_t  count  = trace.samples.size();
    size_t  window = (size_t) std::max (limits.settledSlices, 1);
    size_t  off    = 0;
    bool    idle   = trace.driveStarted >= 0 && count > (size_t) trace.driveStarted + window;



    if (idle)
    {
        idle = trace.samples.back().frameHash != trace.samples[(size_t) trace.driveStarted].frameHash;
    }

    for (size_t at = count - window; idle && at < count; at++)
    {
        off += trace.samples[at].isMotorOn ? 0 : 1;
    }

    return idle && off * 2 > window;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::ReadLoop
//
//  The machine runs a quarter of a second more, sampled often. The settled
//  slices' samples are a second apart, so a program that is in one short
//  loop in all of them has been there for as long as the screen was settled.
//
////////////////////////////////////////////////////////////////////////////////

void BootProbe::ReadLoop (MachineHost & host, const Limits & limits, Trace & ioTrace)
{
    static constexpr Word        kIoSpace = 0xC000;
    size_t                       count    = ioTrace.samples.size();
    size_t                       window   = (std::min) (count, (size_t) (std::max) (limits.settledSlices, 1));
    Word                         lowest   = 0xFFFF;
    Word                         highest  = 0;
    std::vector<Word>            sampled;
    MemoryBus                  & bus      = host.GetMemoryBus();
    uint64_t                     io       = bus.GetIoAccessCount();
    uint64_t                     video    = bus.GetVideoWriteCount();
    EmuCpu                     * cpu      = host.GetCpu();
    Apple3System               * apple3   = host.GetApple3();
    uint32_t                     picture  = apple3 != nullptr ? apple3->GetVideo().GetFrameSignature() : 0;
    std::vector<CpuTraceStep>    steps;



    ioTrace.endPcs.clear();
    ioTrace.loopBytes.clear();

    cpu->EnableTrace (kEndTrace);

    for (int i = 0; i < kEndPcs; i++)
    {
        host.GetRunner().RunCycles (kEndCycles);
        ioTrace.endPcs.push_back (cpu->GetPC());
    }

    ioTrace.endIoAccesses  = bus.GetIoAccessCount() - io;
    ioTrace.endVideoWrites = bus.GetVideoWriteCount() - video;
    ioTrace.isAppleIII     = apple3 != nullptr;

    //  The bus doesn't count the Apple ///'s writes to its display.
    if (apple3 != nullptr && apple3->GetVideo().GetFrameSignature() != picture)
    {
        ioTrace.endVideoWrites++;
    }

    cpu->GetTraceSteps (steps);
    cpu->EnableTrace (0);

    CountCrashSigns (steps, [cpu] (Byte opcode) { return !Disassembler::IsUndocumented (cpu->GetInstructionSet(), opcode); }, ioTrace);

    for (Word pc : ioTrace.endPcs)
    {
        lowest  = (std::min) (lowest, pc);
        highest = (std::max) (highest, pc);
    }

    sampled = ioTrace.endPcs;

    for (size_t at = count - window; at < count; at++)
    {
        lowest  = (std::min) (lowest, ioTrace.samples[at].pc);
        highest = (std::max) (highest, ioTrace.samples[at].pc);
        sampled.push_back (ioTrace.samples[at].pc);
    }

    if (highest >= lowest && highest - lowest <= kLoopSpan && highest < kIoSpace - 2)
    {
        for (int address = lowest; address <= highest + 2; address++)
        {
            ioTrace.loopBytes.push_back (host.GetMemoryBus().ReadByte ((Word) address));
        }
    }
    else
    {
        ReadSteppedLoop (host, sampled, ioTrace);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::ReadSteppedLoop
//
//  A loop that spans more than kLoopSpan bytes, or runs in ROM, has no one
//  range to read. The machine runs kLoopSteps instructions, one at a time.
//  If every address in the second half is also in the first half, those
//  addresses are the loop. The bytes of their instructions are read when
//  every sampled address is in the loop too, so a program that was
//  elsewhere while the screen was settled is not in it.
//  A runaway program that executes zeros is such a loop: each zero is a
//  BRK, which goes through the monitor's IRQ routine and the BRK vector
//  back to address zero. An address in the I/O page is not read, since a
//  read there has an effect. The I/O page byte is used in its place.
//
////////////////////////////////////////////////////////////////////////////////

void BootProbe::ReadSteppedLoop (MachineHost & host, const std::vector<Word> & sampled, Trace & ioTrace)
{
    static constexpr Word  kIoSpace    = 0xC000;
    static constexpr Word  kIoEnd      = 0xC100;
    static constexpr Byte  kIoPage     = 0xC0;
    static constexpr int   kInstrBytes = 3;
    std::vector<Word>      pcs;
    std::set<Word>         firstHalf;
    bool                   isClosed    = true;



    for (int step = 0; step < kLoopSteps; step++)
    {
        pcs.push_back (host.GetCpu()->GetPC());
        host.GetRunner().RunCycles (1);
    }

    firstHalf.insert (pcs.begin(), pcs.begin() + kLoopSteps / 2);

    for (size_t at = kLoopSteps / 2; isClosed && at < pcs.size(); at++)
    {
        isClosed = firstHalf.contains (pcs[at]);
    }

    for (size_t at = 0; isClosed && at < sampled.size(); at++)
    {
        isClosed = firstHalf.contains (sampled[at]);
    }

    for (Word pc : firstHalf)
    {
        for (int offset = 0; isClosed && offset < kInstrBytes; offset++)
        {
            Word  address = (Word) (pc + offset);
            bool  isIo    = address >= kIoSpace && address < kIoEnd;

            ioTrace.loopBytes.push_back (isIo ? kIoPage : host.GetMemoryBus().ReadByte (address));
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsStuck
//
//  The accesses are counted on the bus while the end of the run is sampled,
//  so a loop that reads the keyboard, clicks the speaker, drives a card or
//  draws is alive, whether or not $C0 is in its code. A jump to itself
//  isn't stuck: a program that ran into data doesn't land on one, and a
//  demo that has finished, such as the Mockingboard speech demos, ends in
//  one.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsStuck (const Trace & trace)
{
    return !trace.loopBytes.empty() && !IsHalted (trace) && trace.endIoAccesses == 0 && trace.endVideoWrites == 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsHalted
//
//  Every sample is at one address, and the instruction there is JMP to that
//  address, or BRA or a conditional branch back to itself. A branch opcode
//  is $80, or $10 to $F0 with its low five bits zero.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsHalted (const Trace & trace)
{
    static constexpr Byte  kJmp        = 0x4C;
    static constexpr Byte  kBra        = 0x80;
    static constexpr Byte  kBranchMask = 0x1F;
    static constexpr Byte  kBranchLow  = 0x10;
    static constexpr Byte  kBranchSelf = 0xFE;
    Word                   at          = trace.endPcs.empty() ? 0 : trace.endPcs.front();
    bool                   isOneAddr   = !trace.endPcs.empty();
    bool                   isJmp       = false;
    bool                   isBranch    = false;
    Byte                   opcode      = trace.loopBytes.empty() ? 0 : trace.loopBytes[0];



    for (Word pc : trace.endPcs)
    {
        isOneAddr = isOneAddr && pc == at;
    }

    isJmp    = trace.loopBytes.size() >= 3 && opcode == kJmp &&
               trace.loopBytes[1] == (Byte) (at & 0xFF) && trace.loopBytes[2] == (Byte) (at >> 8);
    isBranch = trace.loopBytes.size() >= 2 && trace.loopBytes[1] == kBranchSelf &&
               (opcode == kBra || (opcode & kBranchMask) == kBranchLow);

    return isOneAddr && (isJmp || isBranch);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::DoesRespondToKey
//
//  A space is typed and the machine runs half a second more. The program
//  responded when it read the key, which clears the keyboard strobe, and
//  then changed the screen or left the loop it ended in.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::DoesRespondToKey (MachineHost & host, MachineBuilder & builder, const Trace & trace)
{
    static constexpr Byte      kSpace     = 0x20;
    static constexpr uint64_t  kKeyCycles = 500'000;
    AppleKeyboard            * keyboard   = host.GetRefs().keyboard;
    std::vector<uint32_t>      frame;
    int                        width      = 0;
    int                        height     = 0;
    uint64_t                   before     = 0;
    Word                       lowest     = 0xFFFF;
    Word                       highest    = 0;
    Word                       pc         = 0;
    bool                       isRead     = false;
    bool                       isChanged  = false;



    if (keyboard == nullptr || trace.endPcs.empty())
    {
        return false;
    }

    for (Word each : trace.endPcs)
    {
        lowest  = (std::min) (lowest, each);
        highest = (std::max) (highest, each);
    }

    RenderFrame (host, builder, frame, width, height);
    before = HashFrame (frame);

    keyboard->PressKey (kSpace);
    host.GetRunner().RunCycles (GetClocks (host, kKeyCycles));

    isRead = keyboard->IsStrobeClear();
    pc     = host.GetCpu()->GetPC();

    RenderFrame (host, builder, frame, width, height);
    isChanged = HashFrame (frame) != before || pc < lowest || pc > highest;

    return isRead && isChanged;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::CountCrashSigns
//
//  A wrap is a change of more than half the stack's size from one
//  instruction to the next, as a push at $00 or a pull at $FF makes. A boot
//  ROM entry is an instruction at $C100, $C200 and so on to $C700.
//
////////////////////////////////////////////////////////////////////////////////

void BootProbe::CountCrashSigns (const std::vector<CpuTraceStep> & steps, const std::function<bool (Byte)> & isLegal, Trace & ioTrace)
{
    static constexpr Word  kStackEnd     = 0x0200;
    static constexpr int   kHalfStack    = 0x80;
    static constexpr Word  kFirstBootRom = 0xC100;
    static constexpr Word  kLastBootRom  = 0xC700;
    static constexpr Word  kPageOffset   = 0x00FF;
    int                    lastSp        = -1;



    ioTrace.endSteps          = steps.size();
    ioTrace.endWildSteps      = 0;
    ioTrace.endStackWraps     = 0;
    ioTrace.endUndocumented   = 0;
    ioTrace.endBootRomEntries = 0;

    for (const CpuTraceStep & step : steps)
    {
        bool  isWild    = step.pc < kStackEnd || (step.pc >= s_kTextPage1 && step.pc < s_kTextPage2);
        bool  isBootRom = !ioTrace.isAppleIII && step.pc >= kFirstBootRom && step.pc <= kLastBootRom && (step.pc & kPageOffset) == 0;

        ioTrace.endWildSteps      += isWild ? 1 : 0;
        ioTrace.endBootRomEntries += isBootRom ? 1 : 0;
        ioTrace.endUndocumented   += isLegal (step.opcode) ? 0 : 1;
        ioTrace.endStackWraps     += (lastSp >= 0 && std::abs (step.sp - lastSp) > kHalfStack) ? 1 : 0;

        lastSp = step.sp;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::HasCrashed
//
//  A program that is running as written has none of these signs at this
//  rate: nine in ten instructions in zero page, the stack or the text
//  page; kOpcodes undocumented opcodes; the stack pointer wrapping kWraps
//  times with no I/O and nothing drawn; or the boot ROM started twice with
//  nothing drawn. Lode Runner wraps the stack and Arctic Fox starts the
//  boot ROM again as they run, and both draw.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::HasCrashed (const Trace & trace, std::string & outReason)
{
    static constexpr uint64_t  kWildTenths  = 9;
    static constexpr uint64_t  kTenths      = 10;
    static constexpr uint64_t  kBootRomRuns = 2;
    static constexpr uint64_t  kWraps       = 16;
    static constexpr uint64_t  kOpcodes     = 64;
    bool                       hasCrashed   = true;



    if (trace.endBootRomEntries >= kBootRomRuns && trace.endVideoWrites == 0)
    {
        outReason = "The machine restarted the boot over and over.";
    }
    else if (trace.endSteps > 0 && trace.endWildSteps * kTenths >= trace.endSteps * kWildTenths)
    {
        outReason = "The program was running in zero page, the stack or the text screen, which indicates a crash.";
    }
    else if (trace.endStackWraps >= kWraps && trace.endIoAccesses == 0 && trace.endVideoWrites == 0)
    {
        outReason = "The stack pointer wrapped around over and over, which indicates a crash.";
    }
    else if (trace.endUndocumented >= kOpcodes)
    {
        outReason = "The processor ran undocumented instructions over and over, which indicates a program running into data.";
    }
    else
    {
        hasCrashed = false;
    }

    return hasCrashed;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsBlank
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsBlank (const std::vector<std::string> & rows, bool isTextMode, const std::vector<uint32_t> & frame)
{
    std::string_view  prompts  = s_kPrompts;
    int               chars    = 0;
    bool              isPrompt = false;
    size_t            lit      = 0;



    for (const std::string & row : rows)
    {
        isPrompt = isPrompt || (!row.empty() && prompts.find (row[0]) != std::string_view::npos);
        chars   += (int) std::count_if (row.begin(), row.end(), [] (char c) { return c != ' '; });
    }

    for (uint32_t pixel : frame)
    {
        bool  isLit = (pixel & 0xFF) > s_kLitLevel || ((pixel >> 8) & 0xFF) > s_kLitLevel || ((pixel >> 16) & 0xFF) > s_kLitLevel;

        lit += isLit ? 1 : 0;
    }

    return isTextMode ? chars < s_kBlankChars && !isPrompt : lit * s_kBlankLitDivisor < frame.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::JudgeMessage
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::JudgeMessage (const Trace & trace, BootVerdict & outVerdict, std::string & outReason)
{
    std::string  last;
    bool         hasError   = HasRow (trace.rows, "ERR");
    bool         hasMessage = true;



    for (const std::string & row : trace.rows)
    {
        last = row.empty() ? last : row;
    }

    if (trace.hasZ80 && trace.isTextMode && IsCpmPrompt (last))
    {
        outVerdict = BootVerdict::Booted;
        outReason  = "CP/M booted to the A> prompt.";
    }
    else if (HasRow (trace.rows, "UNABLE TO LOAD PRODOS") || HasRow (trace.rows, "not a startup disk") || HasRow (trace.rows, "NOT A STARTUP DISK"))
    {
        //  The boot block of a disk with no PRODOS file prints the first; a
        //  later formatter's prints "This is a data disk, not a startup disk."
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk has a ProDOS file system but no boot files.";
    }
    else if (HasRow (trace.rows, "I/O ERROR"))
    {
        //  DOS couldn't read the disk: a bad disk, or a capture of one, ends
        //  at a prompt after DOS's message.
        outVerdict = BootVerdict::NotBootable;
        outReason  = "DOS reported an I/O error while loading from the disk.";
    }
    else if (HasRow (trace.rows, "HAS NO DOS TO BOOT"))
    {
        //  An Eamon adventure's disk is a data disk, run from the Eamon master,
        //  and its boot code prints "THIS DISK HAS NO DOS TO BOOT."
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk is a data disk with no DOS to boot.";
    }
    else if (HasRow (trace.rows, "BOOT FROM ANOTHER DISK") || HasRow (trace.rows, "THIS IS A PLAYER DISK"))
    {
        //  A game's data disk, such as Wizardry V's second disk or an Ultima
        //  III player disk, has boot code that prints one of these.
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk is a data disk. Its boot code prompts for another disk.";
    }
    else if (HasRow (trace.rows, "Check Disk Drive") || HasRow (trace.rows, "CHECK DISK DRIVE") || HasRow (trace.rows, "UNABLE TO FIND A BOOTABLE DISK"))
    {
        //  The //c ROM prints the first when the disk in its drive has no
        //  boot code it can load, a blank or a data disk, and the //c Plus
        //  ROM prints the last.
        outVerdict = BootVerdict::NotBootable;
        outReason  = kpszNoBootCode;
    }
    else if (HasRow (trace.rows, "REQUIRES APPLE IIGS"))
    {
        //  A GS/OS disk's boot code prints this and waits on a machine that
        //  isn't a IIgs.
        outVerdict = BootVerdict::NotTested;
        outReason  = kpszNoIIgs;
    }
    else if (trace.isTextMode && last.starts_with ("*") && (HasRow (trace.rows, "Z-80") || HasRow (trace.rows, "Z80") || HasRow (trace.rows, "CAN'T FIND STUPID CARD")))
    {
        //  A CP/M disk's loader looks for its Z80 card and stops at the
        //  monitor without one. The last message is Microsoft's. BootCheck
        //  runs the disk again on machines that have a card.
        outVerdict = BootVerdict::NotTested;
        outReason  = kpszNoZ80;
    }
    else if (trace.isTextMode && last.starts_with ("*") && HasRow (trace.rows, "0803-"))
    {
        //  A first sector of zeros is a BRK at $801, so the monitor prints
        //  the registers at $803: a blank or data disk with no boot code.
        outVerdict = BootVerdict::NotBootable;
        outReason  = kpszNoBootSector;
    }
    else if (trace.isTextMode && last.starts_with ("*"))
    {
        outVerdict = BootVerdict::DidNotBoot;
        outReason  = s_kpszAtMonitor;
    }
    else if (trace.isTextMode && HasMonitorError (trace.rows))
    {
        //  The monitor prints ERR when the 13-sector boot ROM can't find a
        //  boot sector, or when a crashed program jumps into it.
        outVerdict = BootVerdict::DidNotBoot;
        outReason  = "The machine stopped after the monitor's ERR message, usually indicating a crash.";
    }
    else if (trace.isTextMode && last.starts_with ("]") && hasError)
    {
        outVerdict = BootVerdict::DidNotBoot;
        outReason  = "The machine stopped at a BASIC prompt after an error.";
    }
    else if (IsBarePrompt (trace))
    {
        outVerdict = BootVerdict::DidNotBoot;
        outReason  = "The machine stopped at a BASIC prompt with nothing else on the screen. A load that failed, or a failed copy-protection check, often ends this way.";
    }
    else
    {
        hasMessage = false;
    }

    return hasMessage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::JudgeSosMessage
//
//  The loader in block 0 prints the first messages, and SOS prints the rest
//  as it starts. A program prints its errors too, such as Business BASIC's
//  FILE NOT FOUND ERROR, so each text here is one that only a failed boot
//  prints. The ROM prints RETRY when it can't read the first block.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::JudgeSosMessage (const Trace & trace, BootVerdict & outVerdict, std::string & outReason)
{
    bool  hasMessage = true;



    if (HasRow (trace.rows, "FILE 'SOS.KERNEL' NOT FOUND"))
    {
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk has a SOS file system but no SOS.KERNEL file.";
    }
    else if (HasRow (trace.rows, "INTERPRETER FILE NOT FOUND"))
    {
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk has SOS but no SOS.INTERP file.";
    }
    else if (HasRow (trace.rows, "DRIVER FILE NOT FOUND"))
    {
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk has SOS but no SOS.DRIVER file.";
    }
    else if (HasRow (trace.rows, "INVALID KERNEL FILE") || HasRow (trace.rows, "INVALID INTERPRETER FILE") ||
             HasRow (trace.rows, "INCOMPATIBLE INTERPRETER") || HasRow (trace.rows, "INVALID DRIVER FILE"))
    {
        outVerdict = BootVerdict::DidNotBoot;
        outReason  = "SOS reported that one of its startup files is invalid.";
    }
    else if (HasRow (trace.rows, "SYSTEM FAILURE = $"))
    {
        outVerdict = BootVerdict::DidNotBoot;
        outReason  = "SOS stopped with a system failure.";
    }
    else if (IsOnlyRow (trace.rows, "I/O ERROR"))
    {
        outVerdict = BootVerdict::NotBootable;
        outReason  = "SOS reported an I/O error while loading from the disk.";
    }
    else if (IsOnlyRow (trace.rows, "RETRY"))
    {
        outVerdict = BootVerdict::NotBootable;
        outReason  = "The disk has no boot code on it.";
    }
    else
    {
        hasMessage = false;
    }

    return hasMessage;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::Judge
//
////////////////////////////////////////////////////////////////////////////////

BootVerdict BootProbe::Judge (const Trace & trace, const Limits & limits, std::string & outReason)
{
    BootVerdict  verdict    = BootVerdict::Unclear;
    std::string  crash;
    bool         hasMessage = trace.isAppleIII ? JudgeSosMessage (trace, verdict, outReason) : JudgeMessage (trace, verdict, outReason);



    if (trace.samples.empty() || trace.driveStarted < 0)
    {
        verdict   = BootVerdict::Unclear;
        outReason = "The emulated machine never turned on the disk drive, which indicates a problem with its configuration.";
    }
    else if (hasMessage)
    {
        return verdict;
    }
    else if (HasCrashed (trace, crash))
    {
        verdict   = BootVerdict::DidNotBoot;
        outReason = crash;
    }
    else if (trace.samples.back().frameHash == trace.samples[(size_t) trace.driveStarted].frameHash)
    {
        verdict   = BootVerdict::DidNotBoot;
        outReason = s_kpszNothingAppeared;
    }
    else if ((IsSettled (trace, limits) || IsHeadAtRest (trace, limits)) && IsStuck (trace))
    {
        //  A short loop alone isn't proof of a crash: a program can wait on a
        //  timer or an interrupt that comes after the end of the run.
        outReason = "The program stopped in a short loop with no input or output, which often indicates a crash.";
    }
    else if ((IsSettled (trace, limits) || IsHeadAtRest (trace, limits)) && trace.isBlank)
    {
        outReason = "There was nothing significant on the screen at the end of the boot. A failed copy-protection check often ends this way.";
    }
    else if (IsSettled (trace, limits))
    {
        verdict   = BootVerdict::Booted;
        outReason = "Screen updates were detected and the drive returned to idle.";
    }
    else if (IsHeadAtRest (trace, limits))
    {
        verdict   = BootVerdict::Booted;
        outReason = "Screen updates were detected and the drive returned to idle.";
    }
    else if (!trace.isBlank && IsMostlyIdle (trace, limits))
    {
        //  A game whose title loads more now and then, as Tapper's attract
        //  mode does, has the motor off most of the time; a loader in the
        //  middle of a read has it on.
        verdict   = BootVerdict::Booted;
        outReason = "The screen changed, and the drive was idle most of the time at the end, loading now and then.";
    }
    else
    {
        outReason = "The screen changed, but the drive didn't stop before the time limit.";
    }

    return verdict;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::HasEndedAtMessage
//
//  Judge's verdict on the screen as it is now. A verdict of did not boot or
//  not bootable counts, but not the one for a screen unchanged since the
//  drive started, as a long load behind a blank screen reads the same way.
//  Measured on a corpus of 994 images, this stop changed no verdict.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::HasEndedAtMessage (MachineHost & host, const Trace & trace, const std::vector<uint32_t> & frame, const Limits & limits, std::string & outReason)
{
    Trace        now;
    BootVerdict  verdict = BootVerdict::Unclear;



    outReason.clear();

    if (trace.samples.empty() || trace.samples.back().isMotorOn)
    {
        return false;
    }

    now.samples      = trace.samples;
    now.driveStarted = trace.driveStarted;

    ReadScreen (host, frame, now);

    verdict = Judge (now, limits, outReason);

    return (verdict == BootVerdict::DidNotBoot || verdict == BootVerdict::NotBootable) && outReason != s_kpszNothingAppeared;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsBarePrompt
//
//  A screen of prompts alone. With DOS loaded, one prompt can be a boot
//  whose greeting program prints nothing, so it takes two: a command that
//  failed without a message, as Zork I's image ends.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsBarePrompt (const Trace & trace)
{
    int   prompts     = 0;
    bool  onlyPrompts = true;



    if (!trace.isTextMode)
    {
        return false;
    }

    for (const std::string & row : trace.rows)
    {
        size_t  first = row.find_first_not_of (' ');
        size_t  end   = row.find_last_not_of (' ');

        if (first == std::string::npos)
        {
            continue;
        }

        //  A prompt is ] and at most the cursor after it.
        prompts     += row[first] == ']' ? 1 : 0;
        onlyPrompts  = onlyPrompts && row[first] == ']' && end - first <= 1;
    }

    return onlyPrompts && prompts >= (trace.hasDos ? 2 : 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::GetVerdictName
//
////////////////////////////////////////////////////////////////////////////////

const char * BootProbe::GetVerdictName (BootVerdict verdict)
{
    switch (verdict)
    {
        case BootVerdict::Booted:      return "booted";
        case BootVerdict::DidNotBoot:  return "did-not-boot";
        case BootVerdict::NotBootable: return "not-bootable";
        case BootVerdict::NotTested:   return "not-tested";
        default:                       return "unclear";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::RenderFrame
//
//  As ShellRenderer::RenderFramebuffer draws a color monitor's frame. The
//  flash state is fixed, so two frames of one screen have one hash.
//
////////////////////////////////////////////////////////////////////////////////

void BootProbe::RenderFrame (MachineHost & host, MachineBuilder & builder, std::vector<uint32_t> & outFrame, int & outWidth, int & outHeight)
{
    MachineRefs  & refs = host.GetRefs();



    outWidth  = ChromeMetrics::kFramebufferWidthPx;
    outHeight = ChromeMetrics::kFramebufferHeightPx;

    outFrame.assign ((size_t) outWidth * (size_t) outHeight, 0xFF000000);

    if (refs.text40 == nullptr)
    {
        return;
    }

    refs.text40->SetOnColor    (s_kTextArgb);
    refs.text40->SetFlashState (true);
    refs.text40->InvalidateCache();

    if (refs.text80 != nullptr)
    {
        refs.text80->SetOnColor    (s_kTextArgb);
        refs.text80->SetFlashState (true);
        refs.text80->InvalidateCache();
    }

    if (refs.hiRes != nullptr)
    {
        refs.hiRes->SetMonochrome (false);
    }

    if (refs.doubleHiRes != nullptr)
    {
        refs.doubleHiRes->SetMonochrome (false);
    }

    if (refs.apple3Video != nullptr)
    {
        refs.apple3Video->SetMonochrome (false);
    }

    VideoFrameComposer::Compose (host, builder, outFrame.data(), outWidth, outHeight);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::ReadScreen
//
////////////////////////////////////////////////////////////////////////////////

void BootProbe::ReadScreen (MachineHost & host, const std::vector<uint32_t> & frame, Trace & ioTrace)
{
    Apple3System               * apple3 = host.GetApple3();
    std::vector<std::wstring>    rows;



    ioTrace.isAppleIII = apple3 != nullptr;

    if (apple3 != nullptr)
    {
        const Apple3Video  & video = apple3->GetVideo();

        ClipboardManager::ReadApple3Rows (video, rows);

        ioTrace.rows.clear();

        for (const std::wstring & row : rows)
        {
            ioTrace.rows.push_back (TextEncoding::WideToNarrow (row));
        }

        ioTrace.isTextMode = video.IsEmulationMode() ? video.IsApple2Text() : !video.IsGraphics();
    }
    else
    {
        ReadTextRows (host, ioTrace.rows);

        ioTrace.hasDos     = host.GetMemoryBus().ReadByte (s_kDosVector) == s_kJmp;
        ioTrace.hasZ80     = host.GetRefs().coprocessor != nullptr || host.GetRefs().parallelProcessor != nullptr;
        ioTrace.isTextMode = !host.GetSoftSwitchMirror().graphicsMode;
    }

    ioTrace.isBlank = IsBlank (ioTrace.rows, ioTrace.isTextMode, frame);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::GetClocks
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BootProbe::GetClocks (MachineHost & host, uint64_t cycles)
{
    return host.GetApple3() != nullptr ? cycles * Apple3DiskController::kTicksPerCycle : cycles;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::ReadTextRows
//
//  A row's first byte is at the page's base plus the standard interleave.
//  A screen byte is inverse, flashing or normal; its low seven bits are the
//  character, with the control range drawn as the letters above it. An
//  80-column row is page 1's bytes in auxiliary and main memory in turn,
//  the auxiliary byte first.
//
////////////////////////////////////////////////////////////////////////////////

void BootProbe::ReadTextRows (MachineHost & host, std::vector<std::string> & outRows)
{
    static constexpr Byte  kSevenBits = 0x7F;
    static constexpr Byte  kFirstText = 0x20;
    static constexpr Byte  kToLetters = 0x40;
    MachineRefs          & refs       = host.GetRefs();
    MemoryBus            & bus        = host.GetMemoryBus();
    const Byte           * aux        = refs.text80 != nullptr ? refs.text80->GetAuxMemory() : nullptr;
    const Byte           * main       = refs.mainRamDev != nullptr ? refs.mainRamDev->GetData() : nullptr;
    bool                   is80       = refs.iieSoftSwitches != nullptr && refs.iieSoftSwitches->Is80ColMode() && aux != nullptr && main != nullptr;
    Word                   page       = (!is80 && host.GetSoftSwitchMirror().page2) ? s_kTextPage2 : s_kTextPage1;
    int                    columns    = is80 ? kTextCols * 2 : kTextCols;



    outRows.clear();

    for (int row = 0; row < kTextRows; row++)
    {
        Word         base = (Word) (page + ((row & 7) << 7) + ((row >> 3) * kTextCols));
        std::string  text;

        for (int col = 0; col < columns; col++)
        {
            Word  at    = (Word) (base + (is80 ? col / 2 : col));
            Byte  value = (Byte) ((!is80 ? bus.ReadByte (at) : (col % 2 == 0) ? aux[at] : main[at]) & kSevenBits);

            text.push_back ((char) (value < kFirstText ? value + kToLetters : value));
        }

        text.erase (text.find_last_not_of (' ') + 1);
        outRows.push_back (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::HashFrame
//
//  FNV-1a over the pixels.
//
////////////////////////////////////////////////////////////////////////////////

uint64_t BootProbe::HashFrame (const std::vector<uint32_t> & frame)
{
    static constexpr uint64_t  kOffset = 14695981039346656037ULL;
    static constexpr uint64_t  kPrime  = 1099511628211ULL;
    uint64_t                   hash    = kOffset;



    for (uint32_t pixel : frame)
    {
        hash = (hash ^ pixel) * kPrime;
    }

    return hash;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::HasMonitorError
//
//  A row that is ERR, or begins with ERR and a space, as the monitor's
//  message does when it overwrites the start of a row. ERROR isn't one.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::HasMonitorError (const std::vector<std::string> & rows)
{
    return std::any_of (rows.begin(), rows.end(), [] (const std::string & row) { return row == "ERR" || row.starts_with ("ERR "); });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsCpmPrompt
//
//  A row with CP/M's prompt for drive A, and at most the cursor after it.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsCpmPrompt (const std::string & row)
{
    constexpr std::string_view  kPrompt = "A>";



    return row.starts_with (kPrompt) && row.size() <= kPrompt.size() + 1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::HasRow
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::HasRow (const std::vector<std::string> & rows, std::string_view text)
{
    return std::any_of (rows.begin(), rows.end(), [text] (const std::string & row) { return row.find (text) != std::string::npos; });
}





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe::IsOnlyRow
//
//  Whether the text is the one row on the screen that isn't blank, with any
//  spaces before it.
//
////////////////////////////////////////////////////////////////////////////////

bool BootProbe::IsOnlyRow (const std::vector<std::string> & rows, std::string_view text)
{
    int   used  = 0;
    bool  found = false;



    for (const std::string & row : rows)
    {
        size_t  first = row.find_first_not_of (' ');

        used  += first != std::string::npos ? 1 : 0;
        found  = found || (first != std::string::npos && std::string_view (row).substr (first) == text);
    }

    return found && used == 1;
}
