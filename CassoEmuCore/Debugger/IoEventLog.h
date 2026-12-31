#pragma once

#include "Pch.h"

#include "Debugger/Events/DebugEventCache.h"

struct SoftSwitch;





////////////////////////////////////////////////////////////////////////////////
//
//  IoEvent
//
//  One entry in one of the I/O logs (IoLogKind): the machine's cycle count at
//  the access, the beam position then, and what happened. A video
//  entry has the mode bits that went on and off; a Mockingboard entry the
//  card's slot, the chip, the register and the byte written. A sound entry
//  has the instruction's address in `block`.
//
//  A serial entry has the port in `chip`, its 6551's base in `address`, the
//  byte in `value`, and the control and command registers and the line
//  levels (the kLine bits) as they were. A byte sent is stamped where its
//  start bit begins, and a byte received where its stop bit ends, with its
//  receive errors in `reg`. A connection entry has 1 in `value` when an
//  attachment's connection opened and 0 when it closed, and the far end's
//  address as text in the cache entry's bytes. A network
//  entry has the socket in `chip`; a state change the new status in `value`
//  and the old in `reg`, and data sent or received its length in `length`,
//  the bytes in the cache entry. Fixed in size, so an event cache stores
//  them without allocating.
//
//  The fields of the other kinds:
//
//      NetworkRegister   the W5100 register's address in `block`, the byte
//                        in `value`, the socket in `chip` or kNoSocket
//      NetworkCommand    the socket in `chip`, the command in `value`, the
//                        protocol in `reg`, and the far end's address in
//                        `block` and port in `length`; for an open or a
//                        listen, the socket's port alone
//      NetworkDhcp       the DHCP message type in `value`, the address
//                        requested or given in `block`
//      BlockDrive        a hard disk's operation (BlockDeviceOp) in `reg`,
//                        its kind (BlockDeviceKind) in `control`, the unit
//                        in `chip`, the first block in `block`, the count in
//                        `length`, and the device's error, 0 for none, in
//                        `value`
//      Floppy35          a 3.5-inch drive's operation (Floppy35Op) in `reg`,
//                        the drive in `chip`, the track in `value`, the side
//                        in `lines`, and the sector in `command`
//      ProDosCall        the call number in `command`, the caller's address in
//                        `address`, the reference number or unit in `reg`,
//                        the block or byte count in `block`, and the path in
//                        the cache entry's bytes
//                        For a call made by DOS or BASIC.SYSTEM, `turnedOn`
//                        is the address of the program's call to it. The same
//                        is so of the DOS 3.3 calls below
//      ProDosError       the same call's number and address, the error in
//                        `value`
//      DosFileCall       a DOS file manager call's number in `command`,
//                        its subcall in `reg`, the drive in `chip`, the byte
//                        count in `block`, and the file's name in the cache
//                        entry's bytes
//      DosFileError      the same call's number, the error in `value`
//      DosSectorCall     an RWTS call's command in `command`, the drive in
//                        `chip`, the track in `reg`, the sector in `lines`
//      DosSectorError    the same call, the error in `value`
//      DosData           what a DOS call wrote or read, in the cache entry's
//                        bytes: the call's kind (IoEventKind) in `control`,
//                        with its number and address. A write's is after the
//                        call and a read's after its return
//      DosReturn         the end of a DOS call that worked and read nothing:
//                        the call's kind in `control`, with its number and
//                        address, and for a ProDOS OPEN the reference number
//                        in `reg`
//      MemorySwitch      the memory map's bits (kMap*) that went on and off,
//                        every bit after the access in `length`, and the
//                        instruction's address in `block`
//      InterruptOn, InterruptOff
//                        the source (IrqDevice) in `chip` and its number, a
//                        slot or a port, in `reg`; for the end of a request,
//                        the instruction's address in `block`; for a mouse
//                        movement's request, a bit for each direction in
//                        `value`, 1 << kMouse*. The end has in `length` how
//                        many times the timer ran out during the request
//      InterruptMissed   the timer of a request ran out again before the
//                        request ended, the first time only; the rest as
//                        InterruptOn
//      InterruptTaken    the address the CPU was at in `address`; `value` is
//                        1 for an NMI; the CPU's vector in `turnedOn`, and in
//                        `turnedOff` the program's handler that the ROM jumps
//                        to, or 0; the stack pointer before it in `reg`, the
//                        count of devices with a request in `chip`, the memory
//                        map's bits in `length`, and the beam's place
//      InterruptBreak    a BRK, with its address in `address` and the vector,
//                        handler, and stack pointer as in InterruptTaken
//      InterruptHandler  the ROM's jump to the program's handler: the
//                        handler's address in `address`, the jump's cycles in
//                        `length`, and the beam's place
//      InterruptReturn   an RTI: the address returned to in `address`, the
//                        RTI's in `block`, the stack pointer after it in
//                        `reg`, and in `length` the most bytes the handler had
//                        on the stack, or 0 for unknown
//      InterruptMask     an instruction other than an RTI turned interrupts on
//                        or off; its address in `block`
//                        Each kind from InterruptTaken to this one has 1 in
//                        `control` if interrupts were disabled before it, and 1
//                        in `lines` if they are after it
//      PrinterByte       the byte in `value`, and the instruction's address
//                        in `block`
//      MouseMoved        the direction in `value` (kMouse*)
//      MouseInterrupts   movement in `reg` 0 or VBL in `reg` 1, on when
//                        `value` is 1
//      TapeOut, TapeIn   the level in `value`, and for TapeOut the
//                        instruction's address in `block`
//      ClockRead         the clock in `chip` (kClock*), the time as text in
//                        the cache entry's bytes
//      VideoMode         the switches that went on and off, every mode bit
//                        after the access in `length`, the instruction's
//                        address in `block`, and `control` 1 for a write
//      VblRead           a read of $C019 whose bit 7 differs from the read
//                        before, the byte in `value`, and the rest as
//                        VideoMode
//      BusRead           a display switch read a second time by the same
//                        instruction within a scanline and no mode change, as
//                        a loop on the floating bus does; once for the loop.
//                        The byte is in `value`, and the rest as VideoMode
//      Apple3Register    an Apple /// memory register (ChangedRegister) in
//                        `chip`, its new value in `value` and the one before
//                        it in `reg`
//      DacLevel          the Apple ///'s DAC level in `value`
//      Beeper            the Apple ///'s beeper started
//
////////////////////////////////////////////////////////////////////////////////

enum class IoEventKind : uint8_t
{
    VideoMode,
    Speaker,
    ViaWrite,
    AyWrite,
    SpeechWrite,
    SerialSettings,
    SerialLines,
    SerialSent,
    SerialReceived,
    SerialOverrun,
    SerialConnection,
    SocketState,
    SocketSent,
    SocketReceived,
    NetworkRegister,
    NetworkCommand,
    NetworkDhcp,
    ProDosCall,
    ProDosError,
    DosFileCall,
    DosFileError,
    DosSectorCall,
    DosSectorError,
    MemorySwitch,
    InterruptOn,
    InterruptOff,
    InterruptTaken,
    PrinterByte,
    MouseMoved,
    MouseInterrupts,
    TapeOut,
    TapeIn,
    ClockRead,
    DosData,
    VblRead,
    BusRead,
    DosReturn,
    InterruptMissed,
    InterruptBreak,
    InterruptHandler,
    InterruptReturn,
    InterruptMask,
    Apple3Register,
    DacLevel,
    Beeper,
};





////////////////////////////////////////////////////////////////////////////////
//
//  IrqDevice
//
//  What an interrupt request is from, in an InterruptOn or InterruptOff
//  entry.
//
////////////////////////////////////////////////////////////////////////////////

enum class IrqDevice : Byte
{
    Unknown,
    Serial,
    Mockingboard,
    MouseMovement,
    MouseVbl,
    Network,
    SystemVia,      // the Apple ///'s, 1 for VIA D and 2 for VIA E
};





////////////////////////////////////////////////////////////////////////////////
//
//  IoLogKind
//
//  The logs of IoEvents, each with its cache, its rebuild and its pane.
//
////////////////////////////////////////////////////////////////////////////////

enum class IoLogKind
{
    Video,
    Sound,
    Serial,
    Network,
    Dos,
    Memory,
    Interrupt,
    Device,
};

static constexpr size_t  kIoLogCount = 8;

struct IoEvent
{
    uint64_t     cycle        = 0;
    uint32_t     cycleInFrame = 0;
    uint32_t     scanline     = 0;
    uint32_t     cycleInLine  = 0;
    IoEventKind  kind         = IoEventKind::Speaker;
    Word         address      = 0;
    uint16_t     turnedOn     = 0;
    uint16_t     turnedOff    = 0;
    Byte         slot         = 0;     // the card's; 0 for an entry with no card
    Byte         chip         = 0;
    Byte         reg          = 0;
    Byte         value        = 0;
    Byte         control      = 0;
    Byte         command      = 0;
    Byte         lines        = 0;

    //  The bytes at the address of the instruction the CPU was at, for the kinds
    //  that have one; all 0 for the others.
    std::array<Byte, 3>  code = {};

    uint16_t     length       = 0;
    uint32_t     baud         = 0;     // a serial port's rate; 0 for a 6551, whose control register has it
    uint32_t     block        = 0;
    bool         isApple2Mode = false; // on an Apple ///, a video switch accessed in Apple II mode

    bool  operator== (const IoEvent & other) const = default;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IoEventLog
//
//  What the video and sound logs have in common: which accesses they take,
//  the video mode as bits, and the text VIDEOLOG and SOUNDLOG list and save.
//
//  The video mode is the set of display soft switches that are on, as bits
//  (see GetVideoModeBits).
//
////////////////////////////////////////////////////////////////////////////////

class IoEventLog
{
public:
    struct VideoModeName
    {
        uint16_t      bit;
        const char  * name;
    };

    //  Video mode bits, in the order the soft switch list gives them.
    static constexpr uint16_t  kText       = 0x01;
    static constexpr uint16_t  kMixed      = 0x02;
    static constexpr uint16_t  kPage2      = 0x04;
    static constexpr uint16_t  kHires      = 0x08;
    static constexpr uint16_t  k80Col      = 0x10;
    static constexpr uint16_t  kDhires     = 0x20;
    static constexpr uint16_t  kAltCharset = 0x40;
    static constexpr uint16_t  k80Store    = 0x80;
    static constexpr uint16_t  kColor      = 0x100;    // the Apple ///'s
    static constexpr uint16_t  kScroll     = 0x200;

    //  A serial entry's line levels, each bit set while that line is on.
    static constexpr Byte  kLineDtr = 0x01;
    static constexpr Byte  kLineRts = 0x02;
    static constexpr Byte  kLineCts = 0x04;
    static constexpr Byte  kLineDsr = 0x08;
    static constexpr Byte  kLineDcd = 0x10;
    static constexpr Byte  kLineIrq = 0x20;

    //  The memory map's bits, in a MemorySwitch entry. With 80STORE on, PAGE2
    //  switches the text page, and the hi-res page with HIRES on.
    static constexpr uint16_t  kMap80Store   = 0x0001;
    static constexpr uint16_t  kMapRamRd     = 0x0002;
    static constexpr uint16_t  kMapRamWrt    = 0x0004;
    static constexpr uint16_t  kMapIntCxRom  = 0x0008;
    static constexpr uint16_t  kMapAltZp     = 0x0010;
    static constexpr uint16_t  kMapSlotC3Rom = 0x0020;
    static constexpr uint16_t  kMapAuxText   = 0x0040;
    static constexpr uint16_t  kMapAuxHires  = 0x0080;
    static constexpr uint16_t  kMapLcRead    = 0x0100;
    static constexpr uint16_t  kMapLcWrite   = 0x0200;
    static constexpr uint16_t  kMapLcBank2   = 0x0400;
    static constexpr uint16_t  kMapAltRom    = 0x0800;

    //  A MouseMoved entry's direction, and a ClockRead entry's clock.
    static constexpr Byte  kMouseRight   = 0;
    static constexpr Byte  kMouseLeft    = 1;
    static constexpr Byte  kMouseDown    = 2;
    static constexpr Byte  kMouseUp      = 3;
    static constexpr Byte  kNoSlotClock  = 0;
    static constexpr Byte  kThunderClock = 1;
    static constexpr Byte  kZRamClock    = 2;

    //  A network entry's `chip` for a register of the whole chip.
    static constexpr Byte  kNoSocket     = 0xFF;

    //  The log an entry of a kind goes to.
    static IoLogKind  GetLog (IoEventKind kind);

    //  The accesses that can change the video mode: any access to
    //  $C050-$C05F (the display switches and, on the //e, double hi-res with
    //  annunciator 3), and a write to $C000-$C00F (80STORE, 80COL and
    //  ALTCHARSET); reads there are the keyboard. Any access to $C030-$C03F
    //  toggles the speaker.
    static constexpr Word  kIieFirst     = 0xC000;
    static constexpr Word  kIieLast      = 0xC00F;
    static constexpr Word  kSpeakerFirst = 0xC030;
    static constexpr Word  kSpeakerLast  = 0xC03F;
    static constexpr Word  kDisplayFirst = 0xC050;
    static constexpr Word  kDisplayLast  = 0xC05F;
    static constexpr Word  kVblSwitch    = 0xC019;
    static constexpr Byte  kVblBit       = 0x80;

    //  The language card's switches, and the //c's ROM bank switch, whose
    //  accesses can change the memory map as the switches above can.
    static constexpr Word  kLcFirst       = 0xC080;
    static constexpr Word  kLcLast        = 0xC08F;
    static constexpr Word  kRomBankSwitch = 0xC028;

    //  An access that can change the memory map: any that can change the video
    //  mode, and the switches above.
    static bool  IsMapSwitch (Word address, bool isWrite)
    {
        return (isWrite && address >= kIieFirst && address <= kIieLast) ||
               (address >= kDisplayFirst && address <= kDisplayLast)    ||
               (address >= kLcFirst && address <= kLcLast)              ||
               address == kRomBankSwitch;
    }

    static uint16_t  GetVideoModeBits (const std::vector<SoftSwitch> & switches);

    static bool  IsVideoSwitch (Word address, bool isWrite)
    {
        return (address >= kDisplayFirst && address <= kDisplayLast) || (isWrite && address >= kIieFirst && address <= kIieLast);
    }

    static bool  IsSpeaker (Word address)
    {
        return address >= kSpeakerFirst && address <= kSpeakerLast;
    }

    //  A line for each entry, oldest first, a video entry under a line for
    //  the frame it fell in.
    static void      FormatEntries    (const std::vector<DebugEventEntry<IoEvent>> & entries, std::vector<std::string> & lines);

    //  What one entry did, as its line in a listing ends: the modes a video
    //  switch turned on and off, "Speaker toggled", or a Mockingboard register
    //  write after its chip. An entry with a path, a name or a time takes it
    //  from its bytes.
    static std::string  FormatEvent   (const IoEvent & entry, std::span<const Byte> bytes = {});

    //  A sound entry's source ("Speaker", "6522 1", "AY 2" or "SSI-263") and
    //  what the access did without it ("Toggled", "ORA = $07"). The number is
    //  the 6522 and AY pair on one card.
    static std::string  GetSoundSource    (const IoEvent & entry);
    static std::string  FormatSoundAction (const IoEvent & entry);

    //  "CTS DSR DCD" for the kLine bits set, or "none"; and ", framing
    //  error" or ", parity and framing errors" for a received byte's
    //  receive errors, empty for none.
    static std::string  FormatSerialLines   (Byte lines);
    static std::string  FormatReceiveErrors (Byte errors);

    //  A serial entry's port: "Slot 2" for a card, "Port 1" for one of the
    //  //c's built-in ports.
    static std::string  GetSerialPortName   (Byte port);

private:
    static constexpr Byte  kRegisterMask = 0x0F;

    static bool  IsSameFrame    (const IoEvent & previous, const IoEvent & event);
    static void  FormatEntry    (const IoEvent & entry, uint64_t since, bool hasSince, std::string & line);
    static void  FormatModeBits (uint16_t bits, const char * state, std::string & text);

    static std::string  FormatSpeechWrite (const IoEvent & entry);
};
