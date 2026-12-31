#pragma once

#include "Pch.h"

struct AssemblerOptions;
class  FileReader;





////////////////////////////////////////////////////////////////////////////////
//
//  LinkChip
//
//  What the Apple side talks to the PC through: a 6551, the //c's or a Super
//  Serial Card's; an Uthernet II's W5100; an original Uthernet's CS8900A or
//  a LANceGS's LAN91C96, through the network shim's UDP; the cassette ports
//  of a ][+ or //e; or an Apple ///'s serial port, through SOS's .RS232
//  driver. Each has a build of the program, and the 6551, the W5100 and the
//  network also have builds of the shim. The cassette build is loaded from
//  tape by the monitor, with no shim, and the SOS build is SOS.INTERP on the
//  CassoLink SOS disk.
//
////////////////////////////////////////////////////////////////////////////////

enum class LinkChip
{
    Acia,
    W5100,
    Cassette,
    Sos,
    Network,
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkNetworkConfig
//
//  The W5100's own address, subnet mask, gateway and MAC address, and the TCP
//  port the shim listens on for Casso Explorer. The MAC address is a locally
//  administered one, or for an Uthernet II link, one made from the link's
//  address; a universal boot disk made for any other link has the first, and
//  an address from DHCP.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkNetworkConfig
{
    std::array<Byte, 4>  address = {};
    std::array<Byte, 4>  mask    = { 255, 255, 255, 0 };
    std::array<Byte, 4>  gateway = {};
    std::array<Byte, 6>  mac     = { 0x02, 'C', 'A', 'S', 'S', 0x01 };
    uint16_t             port    = 6502;

    //  The network shim's chip, LinkProgram::kNetChipCs8900a or
    //  kNetChipLan91c96, or 0 for a universal boot disk to find.
    Byte                 netChip = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkShimOptions
//
//  What the host writes into the shim. The speed and the dial command apply
//  to a 6551 and the network to a W5100; the slot to both.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkShimOptions
{
    LinkChip           chip    = LinkChip::Acia;
    DWORD              baud    = 115200;
    int                slot    = 2;
    std::string        dial;
    LinkNetworkConfig  network;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram
//
//  The Apple side of Casso's link, built from the 6502 sources compiled into
//  the core: the shim, resident at $3A00, and the program it loads at $0800.
//  Both are assembled here with CassoCore's assembler, in the AS65 dialect,
//  for the NMOS 6502.
//
//  The versions are defined here and nowhere else. Each assembly is given
//  PROGVER and SHIMVER ahead of its source, so the Ready packet the Apple
//  sends has these values and the host compares against the same ones.
//
////////////////////////////////////////////////////////////////////////////////

class LinkProgram
{
public:
    static constexpr Word    kProgramVersion    = 136;
    static constexpr Byte    kShimVersion       { 14 };
    static constexpr Word    kShimAddress       = 0x3A00;

    //  The first program version with the stream rules: heartbeats, escaped
    //  bytes, and one Ready for each return to its command loop.
    static constexpr Word    kStreamRulesVersion = 131;

    //  A IIgs's port alone runs at kIIgsBaud, at 2.8 MHz. Another interface
    //  sends a NAK for it, and the link runs at kFallbackBaud.
    static constexpr DWORD   kIIgsBaud          = 230400;
    static constexpr DWORD   kFallbackBaud      = 115200;
    static constexpr Word    kZeroPageSave      = 0x3900;   // the shim's copy of the machine's zero page, below it
    static constexpr Word    kProgramAddress    = 0x0800;
    static constexpr Word    kUpdateImage       = 0x0900;
    static constexpr size_t  kShimLimit         = 0xA00;   // $3A00-$43FF, the shim and its startup part
    static constexpr Word    kShimResidentEnd   = 0x4000;  // the program's tables, over the startup part

    //  Where the host writes the shim's starting speed: the 6551 control
    //  byte, and its text, padded with spaces.
    static constexpr size_t  kSpeedOffset       = 2;
    static constexpr size_t  kSpeedTextOffset   = 6;
    static constexpr size_t  kSpeedTextLength   = 6;

    //  A Wi-Fi modem's dial command, ending in a zero byte; empty for a
    //  serial or TCP link.
    static constexpr size_t  kDialOffset        = 12;
    static constexpr size_t  kDialLength        = 40;

    //  A W5100 shim's network, in the dial command's place: the address,
    //  mask and gateway, the MAC address, and the port, high byte first.
    static constexpr size_t  kNetAddressOffset  = 12;
    static constexpr size_t  kNetMaskOffset     = 16;
    static constexpr size_t  kNetGatewayOffset  = 20;
    static constexpr size_t  kNetMacOffset      = 24;
    static constexpr size_t  kNetPortOffset     = 30;

    //  The slot of the 6551 or the W5100: for a 6551 on a //c, the port.
    static constexpr size_t  kSlotOffset        = 0x38;

    //  Set by the W5100 builds, the cassette build and the SOS build in
    //  Ready's shim version byte.
    static constexpr Byte    kW5100ReadyFlag    = 0x80;
    static constexpr Byte    kCassetteReadyFlag = 0x40;
    static constexpr Byte    kNetworkReadyFlags = 0xC0;
    static constexpr Byte    kSosReadyFlag      = 0x20;

    //  The SOS build: its code from kSosAddress, then the 6551 control byte
    //  for the link's speed, then its buffers from kSosBufferBase to kSosEnd,
    //  all in the bytes SOS.INTERP loads.
    static constexpr Word    kSosAddress        = 0x8000;
    static constexpr Word    kSosBufferBase     = 0x9000;
    static constexpr Word    kSosEnd            = 0x9E00;

    //  The block module's id and version in its header. The SOS build
    //  reports them as loaded, as the block requests are in it.
    static constexpr Byte    kBlockModuleId      = 2;
    static constexpr Byte    kBlockModuleVersion { 10 };

    //  The Sider module's id and version in its header (Sider.s).
    static constexpr Byte    kSiderModuleId      = 5;
    static constexpr Byte    kSiderModuleVersion { 1 };

    //  The measure module's id and version in its header (Measure.s).
    static constexpr Byte    kMeasureModuleId      = 9;
    static constexpr Byte    kMeasureModuleVersion { 1 };

    //  The drive test module's id and version in its header (DriveTest.s).
    static constexpr Byte    kDriveTestModuleId      = 6;
    static constexpr Byte    kDriveTestModuleVersion = 9;

    //  The step test and disk scan modules' ids and versions in their headers
    //  (StepTest.s and DiskScan.s). Each has the drive test module's results
    //  area header and Send results.
    static constexpr Byte    kStepTestModuleId       = 7;
    static constexpr Byte    kStepTestModuleVersion  = 5;
    static constexpr Byte    kDiskScanModuleId       = 8;
    static constexpr Byte    kDiskScanModuleVersion  = 9;

    //  The capture module's id and version in its header (Capture.s), which
    //  selects how the PC decodes its marks. The build for a language card
    //  has the same id and kCaptureCardVersion; its reads are
    //  CassoLinkCodec::kCaptureCardPages long.
    static constexpr Byte    kCaptureModuleId      = 1;
    static constexpr Byte    kCaptureModuleVersion { 27 };
    static constexpr Byte    kCaptureCardVersion   { 28 };

    //  A version is one byte in a module's header, so the braces fail the
    //  build for a version past 255. The host tells the two capture builds
    //  apart by their versions alone.
    static_assert (kCaptureModuleVersion != kCaptureCardVersion);

    //  Ready's drive map bit for a language card that is present and free
    //  (Program.s, lccheck). A program before version 118 never sets it.
    static constexpr Byte    kReadyFreeCard     = 0x04;

    //  Ready's drive map bit while a Full Send's screen is up (Program.s,
    //  sendready). A program before version 127 never sets it.
    static constexpr Byte    kReadyFullSend     = 0x08;

    //  The universal boot disk's payload: the first stage, which finds the
    //  machine's interfaces and waits for the PC on all of them, then each
    //  shim as built for its own address, which the stage copies there.
    static constexpr Word    kUniversalAddress  = 0x2000;
    static constexpr size_t  kUniversalLimit    = 0xE00;
    static constexpr Word    kUniversalAcia     = 0x2E00;
    static constexpr Word    kUniversalW5100    = 0x4400;
    static constexpr Word    kUniversalNetwork  = 0x4A00;

    //  The UDP port a universal disk's W5100 broadcasts its announcements to.
    static constexpr uint16_t  kAnnouncePort  = 6510;

    //  The network shim, with its stack, from kNetShimAddress below its frames'
    //  end at $C000. The byte at kNetChipOffset is the chip:
    //  kNetChipCs8900a or kNetChipLan91c96.
    static constexpr Word    kNetShimAddress    = 0xB000;
    static constexpr size_t  kNetShimLimit      = 0x1000;
    static constexpr size_t  kNetChipOffset     = 0x39;
    static constexpr Byte    kNetChipCs8900a    = 1;
    static constexpr Byte    kNetChipLan91c96   = 2;

    //  The slot finder, which runs ahead of a 6551 shim typed in or read from
    //  tape, in the page the shim's copy of the zero page later fills.
    static constexpr Word    kSlotFinderAddress = 0x39A0;

    //  The seed of the XOR that Apple's monitor reads and writes a tape with.
    static constexpr Byte    kTapeChecksumSeed  = 0xFF;

    //  The slot finder built to read the shim from the 6551 itself, the only
    //  part of a serial bootstrap that is typed.
    static constexpr Word    kSerialLoaderAddress = 0x3950;

    static HRESULT      AssembleShim     (std::vector<Byte> & outBytes, std::string & outErrors, LinkChip chip = LinkChip::Acia);
    //  With faults, the build has the Fault command, for a Debug build's tests
    //  of how a link recovers.
    static HRESULT      AssembleProgram  (std::vector<Byte> & outBytes, std::string & outErrors, LinkChip chip = LinkChip::Acia, bool faults = false);

    //  A module for the program built for `chip`: its source is given each
    //  of the program's symbols as p_ and the name, and PROGVER, so it calls
    //  the program's routines and uses its zero page by name. It must start
    //  at kModuleAddress with the header in Program.s's notes, whose CRC is
    //  filled in here, and end below kModuleAddress + kModuleLimit.
    static HRESULT      AssembleModule   (const std::string & source, std::vector<Byte> & outBytes, std::string & outErrors, LinkChip chip = LinkChip::Acia, bool faults = false,
                                          std::unordered_map<std::string, Word> * outSymbols = nullptr);

    //  The program's and the block module's symbols, built for `chip`, for a
    //  profile of where the Apple's cycles go, and the serial shim's.
    static HRESULT      GetProgramSymbols     (LinkChip chip, std::unordered_map<std::string, Word> & outSymbols);
    static HRESULT      GetBlockModuleSymbols (LinkChip chip, std::unordered_map<std::string, Word> & outSymbols);
    static HRESULT      GetShimSymbols        (std::unordered_map<std::string, Word> & outSymbols);

    //  The capture, block and 13-sector modules, for the program built for
    //  `chip`. With `card`, the capture module's build for a machine with a
    //  free language card.
    static HRESULT      BuildCaptureModule        (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false, bool card = false);
    static HRESULT      BuildBlockModule          (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    static HRESULT      BuildThirteenSectorModule (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    static HRESULT      BuildRawWriteModule       (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    //  ERROR_NOT_SUPPORTED for LinkChip::Sos, whose build has no Sider module.
    static HRESULT      BuildSiderModule          (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    static HRESULT      BuildMeasureModule        (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    //  ERROR_NOT_SUPPORTED for LinkChip::Sos, whose build has no drive test module.
    static HRESULT      BuildDriveTestModule      (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    //  ERROR_NOT_SUPPORTED for LinkChip::Sos, as for the drive test module.
    static HRESULT      BuildStepTestModule       (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);
    static HRESULT      BuildDiskScanModule       (std::vector<Byte> & outModule, LinkChip chip = LinkChip::Acia, bool faults = false);

    //  True for the id and version of a module with the diagnostics results
    //  area: the drive test, step test and disk scan modules.
    static bool         IsDiagnosticsModule       (Byte id, Byte version);

    //  The CassoLink ProDOS disk's CASSOLINK file, loaded and run at
    //  kInstallerAddress: the installer, then a driver for a 6551 and one for
    //  a W5100, each as assembled at kDriverAddress, with the offset of each
    //  of its bytes with a high byte in it after it, two bytes each, low
    //  first. The installer installs the one for the connection it finds,
    //  and looks first for the options' chip. The 6551 runs at the options'
    //  speed and, with a dial command, dials a Wi-Fi modem first. The W5100
    //  uses the options' network, or DHCP when its address is 0.0.0.0. The
    //  options' slot is not used. Any other chip is ERROR_NOT_SUPPORTED.
    //  outErrors has the assembler's errors.
    static HRESULT      BuildVirtualDrive  (const LinkShimOptions & options, std::vector<Byte> & outFile, std::string & outErrors);

    //  The CassoLink SOS disk's SOS.INTERP, as SOS loads it: the header
    //  Apple's SOS Reference Manual specifies, then the SOS build, its speed
    //  and its buffers. speedControl is the 6551's control byte for the
    //  link's speed; ERROR_NOT_SUPPORTED for the external clock's rate,
    //  which .RS232 doesn't have.
    static HRESULT      BuildSosInterpreter (Byte speedControl, std::vector<Byte> & outFile, std::string & outErrors);

    static constexpr Word    kInstallerAddress = 0x2000;
    static constexpr Word    kDriverAddress    = 0x9200;
    static constexpr size_t  kDriverLimit      = 0x400;

    static constexpr Word    kModuleAddress   = 0x5000;
    static constexpr size_t  kModuleLimit     = 0x4000;
    static constexpr size_t  kModuleCrcOffset = 8;
    static constexpr size_t  kModuleCrcStart  = 10;
    static constexpr size_t  kModuleLength    = 6;

    //  The shim, starting at the given speed. A boot disk and an emulated
    //  link use the link's speed; the typed bootstrap uses its own.
    static HRESULT      BuildShim        (const LinkShimOptions & options, std::vector<Byte> & outShim);

    //  The program an older 6551 shim is sent in place of the program: the
    //  current shim, given the old one's settings and started over it. The
    //  updater is at kProgramAddress and the shim's image at kUpdateImage.
    static HRESULT      BuildShimUpdate  (std::vector<Byte> & outBytes);
    static HRESULT      BuildShim        (DWORD baud, std::vector<Byte> & outShim, const std::string & dial = std::string());

    //  A boot disk, as a .dsk's bytes, whose boot sector loads the shim at its
    //  address and runs it at the given speed. Nothing else is on
    //  the disk; the shim loads the program from the PC.
    static HRESULT      BuildBootDisk    (const LinkShimOptions & options, std::vector<Byte> & outDisk);
    static HRESULT      BuildBootDisk    (DWORD baud, std::vector<Byte> & outDisk, const std::string & dial = std::string());

    //  The universal boot disk: the stage and both shims, the 6551 shim at
    //  the options' speed and with their dial command, the W5100 shim with
    //  their network, whose address is used when no DHCP reply comes.
    //  The slot and the chip in the options are not used: the stage finds
    //  both.
    static HRESULT      AssembleUniversal      (std::vector<Byte> & outBytes, std::string & outErrors);
    static HRESULT      BuildUniversalBootDisk (const LinkShimOptions & options, std::vector<Byte> & outDisk);

    //  The universal boot disk for a block device, such as an 800K 3.5-inch
    //  drive, `blocks` blocks: block 0 loads the same payload.
    static HRESULT      BuildUniversalBlockBootDisk (const LinkShimOptions & options, size_t blocks, std::vector<Byte> & outDisk);

    //  The disk's payload, as it is loaded from kUniversalAddress.
    static HRESULT      BuildUniversalPayload  (const LinkShimOptions & options, std::vector<Byte> & outPayload);

    //  What a bootstrap loads, typed in or from tape, and where it starts:
    //  for a 6551, the slot finder at kSlotFinderAddress, zeros to the shim,
    //  then the shim, so the shim takes its slot from the Apple; for a
    //  W5100, the shim alone. A 6551's last byte before the shim makes the
    //  monitor's XOR of the whole, from kTapeChecksumSeed, end at 0, which
    //  the slot finder checks for before it runs.
    static HRESULT      AssembleSlotFinder     (std::vector<Byte> & outBytes, std::string & outErrors);
    static HRESULT      AssembleSerialLoader   (std::vector<Byte> & outBytes, std::string & outErrors);
    static HRESULT      AssembleSccLoader      (std::vector<Byte> & outBytes, std::string & outErrors);
    static HRESULT      BuildBootstrapImage    (const LinkShimOptions & options, std::vector<Byte> & outImage, Word & outStart);

    static std::string  GetShimSource                 ();
    static std::string  GetProgramSource              ();
    static std::string  GetNetStackSource             ();
    static std::string  GetUniversalSource            ();
    static std::string  GetSlotFinderSource           ();
    static std::string  GetCaptureModuleSource        ();
    static std::string  GetCaptureCardModuleSource    ();
    static std::string  GetBlockModuleSource          ();
    static std::string  GetThirteenSectorModuleSource ();
    static std::string  GetRawWriteModuleSource       ();
    static std::string  GetSiderModuleSource          ();
    static std::string  GetMeasureModuleSource        ();
    static std::string  GetDriveTestModuleSource      ();
    static std::string  GetStepTestModuleSource       ();
    static std::string  GetDiskScanModuleSource       ();
    static std::string  GetDiagCommonSource           ();
    static std::string  GetVirtualDriveSource         ();
    static std::string  GetW5100NetSource             ();
    static std::string  GetSosInterpSource            ();

    //  The 6551 control byte for a speed: 8 data bits, 1 stop bit and the
    //  rate. False for a speed the //c's port does not have.
    static bool         GetSpeedControl  (DWORD baud, Byte & outControl);

private:
    //  The virtual drives' driver for one chip, as assembled at
    //  kDriverAddress, the offsets of the bytes the installer relocates, two
    //  bytes each, low first, and the offset of its slot byte.
    struct VirtualDriver
    {
        std::vector<Byte>  bytes;
        std::vector<Byte>  relocations;
        Word               slotOffset = 0;
    };

    static std::string       GetCommandLines       ();
    static std::string       GetChipLines          (LinkChip chip);
    static void              MakeSosBlockModule    (std::vector<Byte> & outModule);
    static HRESULT           AssembleVirtualDriver (const LinkShimOptions & options, LinkChip chip, VirtualDriver & outDriver, std::string & outErrors);
    static HRESULT           Assemble              (const std::string & source, Word origin, LinkChip chip, std::vector<Byte> & outBytes, std::string & outErrors, bool faults = false, std::unordered_map<std::string, Word> * outSymbols = nullptr);
    static AssemblerOptions  MakeAssemblerOptions  (FileReader & reader);
};
