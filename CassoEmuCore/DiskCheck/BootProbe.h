#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"

class MachineBuilder;
struct CpuTraceStep;
class MachineHost;
struct MachineConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  BootVerdict, BootReport
//
//  What booting a disk image on a machine with no window found: whether it
//  booted, the reason as a sentence for an activity list, the screen at the
//  end as BGRA pixels, and the text screen's rows.
//
////////////////////////////////////////////////////////////////////////////////

enum class BootVerdict
{
    Unclear,
    Booted,
    DidNotBoot,
    NotBootable,
    NotTested,                                        // the disk is for a machine or card Casso doesn't emulate; the reason indicates which
};

struct BootReport
{
    BootVerdict               verdict    = BootVerdict::Unclear;
    std::string               reason;
    std::vector<uint32_t>     frame;
    int                       width      = 0;
    int                       height     = 0;
    std::vector<std::string>  rows;
    bool                      isTextMode = true;
    std::vector<Word>         endPcs;                 // the program counter at short intervals once the boot ended
};





////////////////////////////////////////////////////////////////////////////////
//
//  BootProbe
//
//  A disk image booted in slot 6, drive 1 of a machine, in slices, with a
//  sample after each: a hash of the screen, the drive's quarter track and
//  motor, and the program counter.
//
//  Booted: the screen differs from the screen when the drive first started,
//  and the drive's motor was off for settledSlices slices, or at the limit
//  its head was on one track for that long: a loader that is reading has
//  the motor on and the head moving. Booted as well: at the limit, a screen
//  that isn't blank with the motor off for most of that long. Did not
//  boot: the screen is as it was when the drive started, at the limit; or
//  the machine is at the monitor's prompt, or at BASIC's after an error;
//  or the trace at the end has direct evidence of a crash. Not bootable:
//  the screen has ProDOS's message that it found no system file. Not
//  tested: the screen has a GS/OS or CP/M loader's message that the Apple
//  IIgs or the Z80 card it needs isn't there. On a machine with a Z80
//  card, CP/M's A> prompt is a boot. Any other end, such as a short loop
//  with no I/O, is unclear. The run ends once booted has been true for
//  bootedSlices slices.
//
//  On an Apple ///, the messages are those of SOS and its loader. Its CPU
//  clock is counted in ticks of 2 MHz, two for each of sliceCycles.
//
////////////////////////////////////////////////////////////////////////////////

class BootProbe
{
public:
    struct Limits
    {
        uint64_t  sliceCycles   = 1'000'000;
        int       slices        = 120;
        int       settledSlices = 20;
        int       bootedSlices  = 60;
        int       endedSlices   = 3;
        bool      isBackground  = false;
    };

    //  One slice's sample.
    struct Sample
    {
        uint64_t  frameHash    = 0;
        int       quarterTrack = 0;
        bool      isMotorOn    = false;
        Word      pc           = 0;
    };

    //  What Judge reads: the samples, the index of the first one with the
    //  drive's motor on, and the text screen at the end.
    struct Trace
    {
        std::vector<Sample>       samples;
        int                       driveStarted = -1;
        std::vector<std::string>  rows;
        bool                      isTextMode   = true;
        bool                      isBlank      = false;     // the screen at the end, by IsBlank
        bool                      hasDos       = true;      // $3D0 has the JMP that DOS 3.3 and BASIC.SYSTEM put there
        bool                      isAppleIII   = false;
        bool                      hasZ80       = false;     // the machine has a Z80 card

        //  The program counter at short intervals once the boot ended, and
        //  the memory from the lowest to the highest of them and of the
        //  settled slices', read when they are within kLoopSpan bytes below
        //  the I/O space: the loop a program that has stopped is in. A loop
        //  not in one such range is read an instruction at a time.
        std::vector<Word>         endPcs;
        std::vector<Byte>         loopBytes;

        //  Over the run that samples endPcs: reads and writes of the soft
        //  switches and writes to the slots' space, and writes that change a
        //  displayed byte.
        uint64_t                  endIoAccesses  = 0;
        uint64_t                  endVideoWrites = 0;

        //  Over the same run: the instructions, those in zero page, the
        //  stack or the text page, the times the stack pointer wrapped, the
        //  undocumented opcodes, and the entries to a slot's boot ROM at
        //  $Cn00.
        uint64_t                  endSteps          = 0;
        uint64_t                  endWildSteps      = 0;
        uint64_t                  endStackWraps     = 0;
        uint64_t                  endUndocumented   = 0;
        uint64_t                  endBootRomEntries = 0;
    };

    //  Called after each slice with the machine, the samples so far and the
    //  slice's frame. A harness records the boot through it.
    using SliceFn = std::function<void (MachineHost & host, const Trace & trace, const std::vector<uint32_t> & frame)>;

    static constexpr int  kDiskSlot  = 6;
    static constexpr int  kDiskDrive = 0;      // drive 1, as the disk store counts from 0
    static constexpr int  kTextRows  = 24;
    static constexpr int  kTextCols  = 40;
    static constexpr int  kLoopSpan  = 255;
    static constexpr int  kLoopSteps = 2048;
    static constexpr int  kEndPcs    = 256;
    static constexpr int  kEndCycles = 997;    // between two of them, a prime so a loop's period doesn't hide its instructions

    static constexpr size_t  kEndTrace = 131072;   // instructions traced while they are sampled, more than run

    //  The image mounted on the machine, which is power cycled first, then
    //  run to a verdict. The machine is the caller's, built by the builder.
    //  With a stop flag, the boot ends with E_ABORT once the flag is set,
    //  as another thread sets it when the result won't be used.
    //  A 3.5-inch image goes in the machine's internal 3.5-inch drive, as
    //  the //c Plus has, and every other in slot 6, drive 1.
    static HRESULT      Probe (MachineHost & host, MachineBuilder & builder, const std::vector<Byte> & image, DiskFormat format, const Limits & limits, BootReport & outReport,
                               const std::atomic<bool> * stop = nullptr, const SliceFn & onSlice = SliceFn());

    //  Whether an image is of a 3.5-inch disk: an 800K or 400K sector
    //  image, or a WOZ whose disk type is 3.5-inch.
    static bool         IsThreeAndAHalf (const std::vector<Byte> & image, DiskFormat format);

    //  Whether a block image's first block is all zeros, so it has no boot
    //  loader.
    static bool         IsBlockZeroEmpty (const std::vector<Byte> & image);

    //  Whether a 5.25-inch image's boot sector starts with a zero, which is a
    //  BRK. True for an image whose sectors can't be read, so the screen
    //  alone is judged.
    static bool         IsBootSectorEmpty (const std::vector<Byte> & image, const std::string & path);

    //  The SCSI ID of the first drive on the config's SCSI card.
    static int          FindScsiDrive    (const MachineConfig & config);

    static BootVerdict  Judge (const Trace & trace, const Limits & limits, std::string & outReason);

    //  Whether the program is in a short loop that didn't access I/O or
    //  write to the screen at the end, so with no key, button or paddle
    //  read and no sound, as a program that jumped into data is.
    static bool  IsStuck  (const Trace & trace);

    //  Whether the program, given a key at the end of the run, read it and
    //  then changed the screen or left its loop.
    static bool  DoesRespondToKey (MachineHost & host, MachineBuilder & builder, const Trace & trace);

    //  Counts the signs of a crash in the traced instructions into the
    //  trace's end counts. The Apple /// has no boot ROM at $Cn00: SOS and
    //  its drivers run there. isLegal is false for an undocumented
    //  opcode that real code rarely has.
    static void  CountCrashSigns (const std::vector<CpuTraceStep> & steps, const std::function<bool (Byte)> & isLegal, Trace & ioTrace);

    //  Whether the end counts are direct evidence of a crash, with the
    //  reason as a sentence.
    static bool  HasCrashed (const Trace & trace, std::string & outReason);

    //  Whether the program ended in a jump or branch to itself, as a
    //  program that has finished does.
    static bool  IsHalted (const Trace & trace);
    static void  ReadLoop (MachineHost & host, const Limits & limits, Trace & ioTrace);

    //  The loop's instructions, as ReadLoop reads them when the loop is
    //  not within one range of kLoopSpan bytes. sampled has the addresses
    //  ReadLoop sampled; the loop is read only when all of them are in it.
    static void  ReadSteppedLoop (MachineHost & host, const std::vector<Word> & sampled, Trace & ioTrace);

    //  Whether the samples so far are a boot: the screen differs from the
    //  one at driveStarted, and the motor was off for settledSlices.
    static bool         IsSettled    (const Trace & trace, const Limits & limits);

    //  Whether the boot so far has ended at the message shown after a failed
    //  boot, such as a monitor or BASIC prompt or a DOS error, and the drive's
    //  motor is off. outReason is the message's reason, so a caller can require the
    //  same one for several slices.
    static bool         HasEndedAtMessage (MachineHost & host, const Trace & trace, const std::vector<uint32_t> & frame, const Limits & limits, std::string & outReason);

    static bool         IsHeadAtRest (const Trace & trace, const Limits & limits);

    //  Whether the motor was off for more than half the last settledSlices
    //  samples, after the screen changed from the one when the drive started.
    static bool         IsMostlyIdle (const Trace & trace, const Limits & limits);

    //  Whether the screen is nearly blank: a text screen with fewer than
    //  s_kBlankChars characters and no row that begins with a prompt, or a
    //  graphics screen with less than 1 / s_kBlankLitDivisor of its pixels
    //  lit. A bare prompt is a boot to BASIC.
    static bool         IsBlank      (const std::vector<std::string> & rows, bool isTextMode, const std::vector<uint32_t> & frame);

    //  The verdict as the manifest has it: booted, did-not-boot,
    //  not-bootable, not-tested or unclear.
    static const char * GetVerdictName (BootVerdict verdict);

    //  The machine's screen as Casso draws it on a color monitor.
    static void         RenderFrame (MachineHost & host, MachineBuilder & builder, std::vector<uint32_t> & outFrame, int & outWidth, int & outHeight);

    //  The 40-column text screen's rows, through the processor's memory.
    static void         ReadTextRows (MachineHost & host, std::vector<std::string> & outRows);

    //  Whether a text screen has nothing but BASIC prompts with no DOS in
    //  memory: a load that failed and fell to the ROM's BASIC. A disk that
    //  boots to BASIC has DOS 3.3 or BASIC.SYSTEM, which set $3D0.
    static bool         IsBarePrompt (const Trace & trace);

    //  A not-tested verdict's reasons. The first is only in records from
    //  before the boot check had an Apple ///.
    static constexpr const char *  kpszNoApple3          = "Apple /// not available";
    static constexpr const char *  kpszNoIIgs            = "Apple IIgs not available";
    static constexpr const char *  kpszNoZ80             = "Z80 card not available";
    static constexpr const char *  kpszNoZ80Before       = "Z-80 card not available";    // in a record from before Casso had Z80 cards

    //  The reasons of a disk with no working boot code.
    static constexpr const char *  kpszNoBootCode   = "The disk has no boot code on it.";
    static constexpr const char *  kpszNoBootSector = "The disk has no boot code in its first sector.";
    static constexpr const char *  kpszNoBootLoader = "This hard disk has no boot loader in its first block.";
    static constexpr const char *  kpszCpmDataDisk  = "The disk is a CP/M data disk, with no system on tracks 0 to 2.";

private:
    //  Whether the screen has a message, a prompt, or a sign of a crash, and
    //  its verdict: for an Apple II, and for an Apple ///.
    static bool         JudgeMessage    (const Trace & trace, BootVerdict & outVerdict, std::string & outReason);
    static bool         JudgeSosMessage (const Trace & trace, BootVerdict & outVerdict, std::string & outReason);

    //  The trace's rows, and what else Judge reads from the screen.
    static void         ReadScreen      (MachineHost & host, const std::vector<uint32_t> & frame, Trace & ioTrace);

    //  The CPU's clocks in a count of 1 MHz cycles.
    static uint64_t     GetClocks       (MachineHost & host, uint64_t cycles);

    static uint64_t     HashFrame       (const std::vector<uint32_t> & frame);
    static bool         IsCpmPrompt     (const std::string & row);
    static bool         HasRow          (const std::vector<std::string> & rows, std::string_view text);
    static bool         HasMonitorError (const std::vector<std::string> & rows);
    static bool         IsOnlyRow       (const std::vector<std::string> & rows, std::string_view text);

    static constexpr const char *  s_kpszNothingAppeared = "Nothing appeared on the screen after the disk began to load.";
    static constexpr const char *  s_kpszAtMonitor       = "The machine stopped at the monitor prompt, usually indicating an error or crash.";

    static constexpr Word  s_kDosVector = 0x03D0;
    static constexpr Byte  s_kJmp       = 0x4C;

    //  A 3.5-inch disk's sector image, both sides and one, and its track as
    //  the Disk II's quarter tracks, so Judge reads the head's moves alike.
    static constexpr size_t  s_kTwoSidedBytes     = 1600 * 512;
    static constexpr size_t  s_kOneSidedBytes     = 800 * 512;
    static constexpr int     s_kQuartersPerTrack  = 4;
    static constexpr size_t  s_kBlockBytes        = 512;
    static constexpr size_t  s_kBootEntry         = 1;         // the first instruction's offset in the boot sector

    static constexpr uint32_t  s_kTextArgb         = 0xFFFFFFFF;
    static constexpr Word      s_kTextPage1        = 0x0400;
    static constexpr Word      s_kTextPage2        = 0x0800;
    static constexpr int       s_kBlankChars       = 4;
    static constexpr size_t    s_kBlankLitDivisor  = 200;
    static constexpr uint32_t  s_kLitLevel         = 0x40;     // a channel above this is lit
    static constexpr char      s_kPrompts[]        = "]>*";
};
