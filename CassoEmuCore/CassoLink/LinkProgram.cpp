#include "Pch.h"

#include "CassoLink/LinkProgram.h"
#include "CassoLink/CassoLinkCodec.h"
#include "CassoLink/LinkSourceReader.h"
#include "Machines/Apple2/Common/BlockBootBuilder.h"
#include "Machines/Apple2/Common/DirectBootBuilder.h"
#include "Assembler.h"
#include "Cpu.h"
#include "InstructionSetProvider.h"

#include "Shim.s.h"
#include "Program.s.h"
#include "Universal.s.h"
#include "SlotFinder.s.h"
#include "Capture.s.h"
#include "Block.s.h"
#include "RawWrite.s.h"
#include "ThirteenSector.s.h"
#include "Sider.s.h"
#include "Measure.s.h"
#include "DriveTest.s.h"
#include "StepTest.s.h"
#include "DiskScan.s.h"
#include "DiagCommon.s.h"
#include "VirtualDrive.s.h"
#include "W5100Net.s.h"
#include "SosInterp.s.h"
#include "NetStack.s.h"





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleShim
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleShim (std::vector<Byte> & outBytes, std::string & outErrors, LinkChip chip)
{
    HRESULT                                hr       = S_OK;
    std::unordered_map<std::string, Word>  symbols;
    size_t                                 resident = 0;
    bool                                   fits     = false;



    //  The network build is the shim with the stack after it, at $B000,
    //  below $C000.
    if (chip == LinkChip::Network)
    {
        hr = Assemble (GetShimSource() + GetNetStackSource(), kNetShimAddress, chip, outBytes, outErrors);
        CHR (hr);

        fits = outBytes.size() <= kNetShimLimit;
    }
    else
    {
        hr = Assemble (GetShimSource(), kShimAddress, chip, outBytes, outErrors, false, &symbols);
        CHR (hr);

        //  The resident code ends where the startup part begins, or with the
        //  shim for a build with no startup part.
        resident = symbols.contains ("startup") ? (size_t) (symbols["startup"] - kShimAddress) : outBytes.size();
        fits     = outBytes.size() <= kShimLimit && kShimAddress + resident <= kShimResidentEnd;
    }

    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleProgram
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleProgram (std::vector<Byte> & outBytes, std::string & outErrors, LinkChip chip, bool faults)
{
    HRESULT      hr     = S_OK;
    bool         sos    = chip == LinkChip::Sos;
    std::string  source = sos ? GetSosInterpSource() : GetProgramSource();
    Word         origin = sos ? kSosAddress : kProgramAddress;
    bool         fits   = false;



    hr = Assemble (source, origin, chip, outBytes, outErrors, faults);
    CHR (hr);

    //  The program ends below the shim's copy of the zero page, and the shim,
    //  which it returns to. The SOS build ends with room for its speed's byte
    //  below its buffers.
    fits = sos ? kSosAddress + outBytes.size() < kSosBufferBase
               : kProgramAddress + outBytes.size() <= kZeroPageSave;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildShimUpdate
//
//  A boot disk works after the shim changes: an older shim loads this in
//  place of the program, as it loads any program. The 6551 shim has been
//  at $3D00 with the saved zero page at $3C00, at $3B00 with it at $3A00,
//  and at $3A00 with it at $3900. The updater finds the old shim at one of
//  those, by its first bytes (SEI, LDA #, JMP) and its saved-state flag.
//  From it, the updater copies the 6551 control byte at +$02, and the
//  speed's text, the dial command, the saved state, the reset vector and
//  the slot from +$06 to +$38, which are the same in each. The firmware
//  flag at +$39 is copied from the two later ones, and a IIgs's speed
//  register at +$43 from the latest. The saved zero page is copied to
//  $3900. The image is then copied over the old shim and started. The new
//  shim finds its saved state set, so it doesn't save the zero page again.
//  With no old shim found, the image starts with the settings it was built
//  with.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildShimUpdate (std::vector<Byte> & outBytes)
{
    static constexpr const char *  kSource =
        "SHIM     = $3A00\n"
        "ZPNEW    = $3900\n"
        "IMAGE    = $0900\n"
        "OLD      = $06\n"
        "        .org $0800\n"
        "        jmp entry\n"
        "        .word 0\n"
        "entry:  sei\n"
        "        cld\n"
        "        lda #0\n"
        "        sta OLD\n"
        "        ldx #0\n"
        "find:   lda bases,x\n"
        "        beq start\n"
        "        sta OLD+1\n"
        "        ldy #0\n"
        "        lda (OLD),y\n"
        "        cmp #$78\n"
        "        bne next\n"
        "        iny\n"
        "        lda (OLD),y\n"
        "        cmp #$A9\n"
        "        bne next\n"
        "        ldy #3\n"
        "        lda (OLD),y\n"
        "        cmp #$4C\n"
        "        beq found\n"
        "next:   inx\n"
        "        bne find\n"
        "found:  ldy #$02\n"
        "        lda (OLD),y\n"
        "        sta IMAGE+$02\n"
        "        ldy #$06\n"
        "keep:   lda (OLD),y\n"
        "        sta IMAGE,y\n"
        "        iny\n"
        "        cpy #$39\n"
        "        bne keep\n"
        "        lda OLD+1\n"
        "        cmp #$3D\n"
        "        beq zp\n"
        "        lda (OLD),y\n"
        "        sta IMAGE+$39\n"
        "        lda OLD+1\n"
        "        cmp #>SHIM\n"
        "        bne zp\n"
        "        ldy #$43\n"
        "        lda (OLD),y\n"
        "        sta IMAGE+$43\n"
        "zp:     dec OLD+1\n"
        "        lda OLD+1\n"
        "        cmp #>ZPNEW\n"
        "        beq start\n"
        "        ldy #0\n"
        "zpcopy: lda (OLD),y\n"
        "        sta ZPNEW,y\n"
        "        iny\n"
        "        bne zpcopy\n"
        "start:  ldx #0\n"
        "copy:   lda IMAGE,x\n"
        "        sta SHIM,x\n"
        "        lda IMAGE+$100,x\n"
        "        sta SHIM+$100,x\n"
        "        lda IMAGE+$200,x\n"
        "        sta SHIM+$200,x\n"
        "        lda IMAGE+$300,x\n"
        "        sta SHIM+$300,x\n"
        "        lda IMAGE+$400,x\n"
        "        sta SHIM+$400,x\n"
        "        lda IMAGE+$500,x\n"
        "        sta SHIM+$500,x\n"
        "        lda IMAGE+$600,x\n"
        "        sta SHIM+$600,x\n"
        "        lda IMAGE+$700,x\n"
        "        sta SHIM+$700,x\n"
        "        lda IMAGE+$800,x\n"
        "        sta SHIM+$800,x\n"
        "        lda IMAGE+$900,x\n"
        "        sta SHIM+$900,x\n"
        "        inx\n"
        "        bne copy\n"
        "        jmp SHIM\n"
        "bases:  .byte $3A, $3B, $3D, 0\n";



    HRESULT            hr     = S_OK;
    std::vector<Byte>  shim;
    std::string        errors;
    LinkShimOptions    options;
    bool               fits   = false;



    hr = Assemble (kSource, kProgramAddress, LinkChip::Acia, outBytes, errors);
    CHR (hr);

    hr = BuildShim (options, shim);
    CHR (hr);

    fits = outBytes.size() <= (size_t) (kUpdateImage - kProgramAddress) && shim.size() <= kShimLimit;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_BUFFER_OVERFLOW));

    outBytes.resize (kUpdateImage - kProgramAddress, 0);
    outBytes.insert (outBytes.end(), shim.begin(), shim.end());

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildShim
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildShim (const LinkShimOptions & options, std::vector<Byte> & outShim)
{
    HRESULT                    hr      = S_OK;
    std::string                errors;
    std::string                text    = std::to_string (options.baud);
    Byte                       control = 0;
    bool                       acia    = options.chip == LinkChip::Acia;
    bool                       known   = !acia || GetSpeedControl (options.baud, control);
    bool                       fits    = options.dial.size() < kDialLength;
    bool                       slotted = options.slot >= 1 && options.slot <= 7;
    const LinkNetworkConfig  & network = options.network;



    CBREx (known, E_INVALIDARG);
    CBREx (fits, E_INVALIDARG);
    CBREx (slotted, E_INVALIDARG);

    hr = AssembleShim (outShim, errors, options.chip);
    CHR (hr);

    outShim[kSlotOffset] = (Byte) options.slot;

    if (acia)
    {
        text.resize (kSpeedTextLength, ' ');

        outShim[kSpeedOffset] = control;
        std::copy (text.begin(), text.end(), outShim.begin() + kSpeedTextOffset);
        std::copy (options.dial.begin(), options.dial.end(), outShim.begin() + kDialOffset);
    }
    else
    {
        std::copy (network.address.begin(), network.address.end(), outShim.begin() + kNetAddressOffset);
        std::copy (network.mask.begin(),    network.mask.end(),    outShim.begin() + kNetMaskOffset);
        std::copy (network.gateway.begin(), network.gateway.end(), outShim.begin() + kNetGatewayOffset);
        std::copy (network.mac.begin(),     network.mac.end(),     outShim.begin() + kNetMacOffset);

        outShim[kNetPortOffset]     = (Byte) (network.port >> 8);
        outShim[kNetPortOffset + 1] = (Byte) network.port;

        if (options.chip == LinkChip::Network)
        {
            outShim[kNetChipOffset] = network.netChip;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildShim
//
//  A 6551 shim for the //c's port 2.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildShim (DWORD baud, std::vector<Byte> & outShim, const std::string & dial)
{
    LinkShimOptions  options;



    options.baud = baud;
    options.dial = dial;

    return BuildShim (options, outShim);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildBootDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildBootDisk (const LinkShimOptions & options, std::vector<Byte> & outDisk)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  shim;
    DirectBootSpec     spec;
    std::string        refusal;



    hr = BuildShim (options, shim);
    CHR (hr);

    spec.loadAddress  = kShimAddress;
    spec.entryAddress = kShimAddress;

    hr = DirectBootBuilder::Build (shim, spec, outDisk, refusal);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildBootDisk
//
//  A boot disk for the //c's port 2.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildBootDisk (DWORD baud, std::vector<Byte> & outDisk, const std::string & dial)
{
    LinkShimOptions  options;



    options.baud = baud;
    options.dial = dial;

    return BuildBootDisk (options, outDisk);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleUniversal
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleUniversal (std::vector<Byte> & outBytes, std::string & outErrors)
{
    HRESULT  hr   = S_OK;
    bool     fits = false;



    hr = Assemble (GetUniversalSource() + GetW5100NetSource(), kUniversalAddress, LinkChip::Acia, outBytes, outErrors);
    CHR (hr);

    fits = outBytes.size() <= kUniversalLimit;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildUniversalBootDisk
//
//  The stage, the 6551 shim and the W5100 shim, each padded to the next's
//  address, loaded together at the stage's. The disk boots from a Disk II, and
//  in ProDOS block order from a block device.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildUniversalBootDisk (const LinkShimOptions & options, std::vector<Byte> & outDisk)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  payload;
    std::string        refusal;
    DirectBootSpec     spec;



    hr = BuildUniversalPayload (options, payload);
    CHR (hr);

    spec.loadAddress  = kUniversalAddress;
    spec.entryAddress = kUniversalAddress;

    hr = DirectBootBuilder::Build (payload, spec, outDisk, refusal);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildUniversalBlockBootDisk
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildUniversalBlockBootDisk (const LinkShimOptions & options, size_t blocks, std::vector<Byte> & outDisk)
{
    HRESULT            hr = S_OK;
    std::vector<Byte>  payload;
    std::string        refusal;
    DirectBootSpec     spec;



    hr = BuildUniversalPayload (options, payload);
    CHR (hr);

    spec.loadAddress  = kUniversalAddress;
    spec.entryAddress = kUniversalAddress;

    hr = BlockBootBuilder::Build (payload, spec, blocks, outDisk, refusal);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildUniversalPayload
//
//  The stage at kUniversalAddress, then the 6551, W5100 and network shims at
//  kUniversalAcia, kUniversalW5100 and kUniversalNetwork, as the boot disk
//  loads them.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildUniversalPayload (const LinkShimOptions & options, std::vector<Byte> & outPayload)
{
    HRESULT            hr      = S_OK;
    LinkShimOptions    acia    = options;
    LinkShimOptions    w5100   = options;
    LinkShimOptions    network = options;
    std::vector<Byte>  payload;
    std::vector<Byte>  shim;
    std::string        errors;



    acia.chip  = LinkChip::Acia;
    acia.slot  = 2;
    w5100.chip = LinkChip::W5100;
    w5100.slot = 3;

    //  The stage writes the network card's slot and chip when it finds one.
    network.chip            = LinkChip::Network;
    network.slot            = 1;
    network.network.netChip = 0;

    hr = AssembleUniversal (payload, errors);
    CHR (hr);

    payload.resize (kUniversalAcia - kUniversalAddress, 0);

    hr = BuildShim (acia, shim);
    CHR (hr);

    payload.insert (payload.end(), shim.begin(), shim.end());
    payload.resize (kUniversalW5100 - kUniversalAddress, 0);

    hr = BuildShim (w5100, shim);
    CHR (hr);

    payload.insert (payload.end(), shim.begin(), shim.end());
    payload.resize (kUniversalNetwork - kUniversalAddress, 0);

    hr = BuildShim (network, shim);
    CHR (hr);

    payload.insert (payload.end(), shim.begin(), shim.end());
    payload.resize (kUniversalNetwork - kUniversalAddress + kNetShimLimit, 0);

    outPayload = std::move (payload);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetShimSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetShimSource()
{
    return std::string (reinterpret_cast<const char *> (s_kShimSource), sizeof (s_kShimSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetProgramSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetNetStackSource()
{
    return std::string (reinterpret_cast<const char *> (s_kNetStackSource), sizeof (s_kNetStackSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetProgramSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetProgramSource()
{
    return std::string (reinterpret_cast<const char *> (s_kProgramSource), sizeof (s_kProgramSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetUniversalSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetUniversalSource()
{
    return std::string (reinterpret_cast<const char *> (s_kUniversalSource), sizeof (s_kUniversalSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetCaptureModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetCaptureModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kCaptureModuleSource), sizeof (s_kCaptureModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetCaptureCardModuleSource
//
//  The same source, with CARD defined ahead of it.
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetCaptureCardModuleSource()
{
    return "CARD = 1\n" + GetCaptureModuleSource();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildCaptureModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildCaptureModule (std::vector<Byte> & outModule, LinkChip chip, bool faults, bool card)
{
    std::string  errors;



    return AssembleModule (card ? GetCaptureCardModuleSource() : GetCaptureModuleSource(), outModule, errors, chip, faults);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetBlockModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetBlockModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kBlockModuleSource), sizeof (s_kBlockModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildBlockModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildBlockModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    HRESULT      hr = S_OK;
    std::string  errors;



    if (chip == LinkChip::Sos)
    {
        MakeSosBlockModule (outModule);
        BAIL_OUT_IF (true, S_OK);
    }

    hr = AssembleModule (GetBlockModuleSource(), outModule, errors, chip, faults);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::MakeSosBlockModule
//
//  The SOS build has the block requests in it, so its block module is the
//  header alone, with no requests: the id and version the SOS build reports
//  as loaded, so the host never sends it.
//
////////////////////////////////////////////////////////////////////////////////

void LinkProgram::MakeSosBlockModule (std::vector<Byte> & outModule)
{
    static constexpr Byte  kMagic[] = { 'C', 'M' };
    Word                   crc      = 0;



    outModule.assign (kModuleCrcStart + 1, 0);

    outModule[0]                 = kMagic[0];
    outModule[1]                 = kMagic[1];
    outModule[2]                 = kBlockModuleId;
    outModule[3]                 = kBlockModuleVersion;
    outModule[kModuleLength - 2] = (Byte) (kProgramVersion & 0xFF);
    outModule[kModuleLength - 1] = (Byte) (kProgramVersion >> 8);
    outModule[kModuleLength]     = (Byte) outModule.size();

    crc = CassoLinkCodec::ComputeCrc (std::span<const Byte> (outModule).subspan (kModuleCrcStart));

    outModule[kModuleCrcOffset]     = (Byte) (crc & 0xFF);
    outModule[kModuleCrcOffset + 1] = (Byte) (crc >> 8);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetRawWriteModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetRawWriteModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kRawWriteModuleSource), sizeof (s_kRawWriteModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildRawWriteModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildRawWriteModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    std::string  errors;



    return AssembleModule (GetRawWriteModuleSource(), outModule, errors, chip, faults);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetMeasureModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetMeasureModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kMeasureModuleSource), sizeof (s_kMeasureModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildMeasureModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildMeasureModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    std::string  errors;



    return AssembleModule (GetMeasureModuleSource(), outModule, errors, chip, faults);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetSiderModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetSiderModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kSiderModuleSource), sizeof (s_kSiderModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildSiderModule
//
//  The SOS build doesn't load modules, so it has no Sider module.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildSiderModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    HRESULT      hr = S_OK;
    std::string  errors;



    CBREx (chip != LinkChip::Sos, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    hr = AssembleModule (GetSiderModuleSource(), outModule, errors, chip, faults);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetDriveTestModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetDriveTestModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kDriveTestModuleSource), sizeof (s_kDriveTestModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildDriveTestModule
//
//  The SOS build doesn't load modules, so it has no drive test module.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildDriveTestModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    HRESULT      hr = S_OK;
    std::string  errors;



    CBREx (chip != LinkChip::Sos, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    hr = AssembleModule (GetDriveTestModuleSource(), outModule, errors, chip, faults);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetStepTestModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetStepTestModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kStepTestModuleSource), sizeof (s_kStepTestModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildStepTestModule
//
//  The SOS build doesn't load modules, so it has no step test module.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildStepTestModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    HRESULT      hr = S_OK;
    std::string  errors;



    CBREx (chip != LinkChip::Sos, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    hr = AssembleModule (GetStepTestModuleSource(), outModule, errors, chip, faults);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetDiskScanModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetDiskScanModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kDiskScanModuleSource), sizeof (s_kDiskScanModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildDiskScanModule
//
//  The SOS build doesn't load modules, so it has no disk scan module.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildDiskScanModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    HRESULT      hr = S_OK;
    std::string  errors;



    CBREx (chip != LinkChip::Sos, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    hr = AssembleModule (GetDiskScanModuleSource(), outModule, errors, chip, faults);
    CHR (hr);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetDiagCommonSource
//
//  The code every diagnostics module includes, through LinkSourceReader.
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetDiagCommonSource()
{
    return std::string (reinterpret_cast<const char *> (s_kDiagCommonSource), sizeof (s_kDiagCommonSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::IsDiagnosticsModule
//
////////////////////////////////////////////////////////////////////////////////

bool LinkProgram::IsDiagnosticsModule (Byte id, Byte version)
{
    bool  isDriveTest = id == kDriveTestModuleId && version == kDriveTestModuleVersion;
    bool  isStepTest  = id == kStepTestModuleId  && version == kStepTestModuleVersion;
    bool  isDiskScan  = id == kDiskScanModuleId  && version == kDiskScanModuleVersion;



    return isDriveTest || isStepTest || isDiskScan;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetThirteenSectorModuleSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetThirteenSectorModuleSource()
{
    return std::string (reinterpret_cast<const char *> (s_kThirteenSectorModuleSource), sizeof (s_kThirteenSectorModuleSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildThirteenSectorModule
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildThirteenSectorModule (std::vector<Byte> & outModule, LinkChip chip, bool faults)
{
    std::string  errors;



    return AssembleModule (GetThirteenSectorModuleSource(), outModule, errors, chip, faults);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetVirtualDriveSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetVirtualDriveSource()
{
    return std::string (reinterpret_cast<const char *> (s_kVirtualDriveSource), sizeof (s_kVirtualDriveSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetSosInterpSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetSosInterpSource()
{
    return std::string (reinterpret_cast<const char *> (s_kSosInterpSource), sizeof (s_kSosInterpSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildSosInterpreter
//
//  The header is the label "SOS NTRP", no optional header, the loading
//  address and the code's length. The code is the SOS build, the control
//  byte after it, and zeros over the buffers, so SOS loads it all and the
//  memory is the interpreter's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildSosInterpreter (Byte speedControl, std::vector<Byte> & outFile, std::string & outErrors)
{
    static constexpr char  kLabel[] = "SOS NTRP";
    HRESULT                hr       = S_OK;
    std::vector<Byte>      program;
    Word                   length   = kSosEnd - kSosAddress;



    outFile.clear();
    outErrors.clear();

    hr = AssembleProgram (program, outErrors, LinkChip::Sos);
    CHR (hr);

    outFile.assign (kLabel, kLabel + sizeof (kLabel) - 1);
    outFile.insert (outFile.end(), { 0, 0,
                                     (Byte) (kSosAddress & 0xFF), (Byte) (kSosAddress >> 8),
                                     (Byte) (length & 0xFF),      (Byte) (length >> 8) });
    outFile.insert (outFile.end(), program.begin(), program.end());
    outFile.push_back (speedControl);
    outFile.resize (outFile.size() + length - program.size() - 1, 0);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetW5100NetSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetW5100NetSource()
{
    return std::string (reinterpret_cast<const char *> (s_kW5100NetSource), sizeof (s_kW5100NetSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleVirtualDriver
//
//  The driver is assembled a page apart, and a byte that differs is a high
//  byte of one of its addresses, which the installer relocates. Both
//  assemblies have zeros for the dial command, which is copied in after.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleVirtualDriver (const LinkShimOptions & options, LinkChip chip, VirtualDriver & outDriver, std::string & outErrors)
{
    HRESULT                                 hr      = S_OK;
    std::string                             source  = GetVirtualDriveSource();
    std::string                             lines;
    std::vector<Byte>                       raised;
    std::unordered_map<std::string, Word>   symbols;
    bool                                    dials   = chip == LinkChip::Acia && !options.dial.empty();
    bool                                    sized   = false;
    bool                                    fits    = false;
    bool                                    shifted = true;
    bool                                    placed  = false;
    size_t                                  dialAt  = 0;



    outDriver = VirtualDriver();

    if (chip == LinkChip::W5100)
    {
        lines = std::format ("NETPORT = {}\n", options.network.port);
    }
    else if (dials)
    {
        lines = std::format ("DIALLEN = {}\n", options.dial.size() + 1);
    }

    hr = Assemble (std::format ("DRIVER = 1\nDRVORG = ${:04X}\n", kDriverAddress) + lines + source, kDriverAddress, chip, outDriver.bytes, outErrors, false, &symbols);
    CHR (hr);

    hr = Assemble (std::format ("DRIVER = 1\nDRVORG = ${:04X}\n", kDriverAddress + 0x100) + lines + source, (Word) (kDriverAddress + 0x100), chip, raised, outErrors);
    CHR (hr);

    sized = outDriver.bytes.size() == raised.size();
    CBREx (sized, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    fits = raised.size() <= kDriverLimit && symbols.contains ("sltx");
    outErrors = fits ? "" : std::format ("The driver is {} bytes, past its {}, or has no sltx.", raised.size(), kDriverLimit);
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    for (size_t at = 0; at < raised.size(); at++)
    {
        if (outDriver.bytes[at] != raised[at])
        {
            shifted = shifted && raised[at] == (Byte) (outDriver.bytes[at] + 1);
            outDriver.relocations.push_back ((Byte) (at & 0xFF));
            outDriver.relocations.push_back ((Byte) (at >> 8));
        }
    }

    outErrors = shifted ? "" : "A byte of the driver assembled a page higher isn't one more.";
    CBREx (shifted, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    if (dials)
    {
        dialAt = (size_t) (symbols["dvdial"] - kDriverAddress);
        placed = dialAt + options.dial.size() < raised.size();
        CBREx (placed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

        std::copy (options.dial.begin(), options.dial.end(), outDriver.bytes.begin() + (ptrdiff_t) dialAt);
    }

    outDriver.slotOffset = (Word) (symbols["sltx"] - kDriverAddress);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildVirtualDrive
//
//  The installer is assembled with zeros for the network settings, which are
//  copied in after. Its last label, drvimg, is where the drivers go.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildVirtualDrive (const LinkShimOptions & options, std::vector<Byte> & outFile, std::string & outErrors)
{
    HRESULT                                 hr         = S_OK;
    std::string                             lines;
    VirtualDriver                           acia;
    VirtualDriver                           w5100;
    std::vector<Byte>                       installer;
    std::vector<Byte>                       netcfg;
    std::unordered_map<std::string, Word>   symbols;
    const LinkNetworkConfig               & network    = options.network;
    bool                                    w5100First = options.chip == LinkChip::W5100;
    bool                                    supported  = w5100First || options.chip == LinkChip::Acia;
    bool                                    dialFits   = options.dial.size() < kDialLength;
    bool                                    known      = false;
    bool                                    placed     = false;
    Byte                                    control    = 0;
    size_t                                  netcfgAt   = 0;



    outFile.clear();
    outErrors.clear();

    CBREx (supported, HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED));

    //  A W5100 has no speed, so any the options have is no error for its disk.
    known = GetSpeedControl (options.baud, control) || (w5100First && GetSpeedControl (kFallbackBaud, control));
    CBREx (known,    E_INVALIDARG);
    CBREx (dialFits, E_INVALIDARG);

    hr = AssembleVirtualDriver (options, LinkChip::Acia, acia, outErrors);
    CHR (hr);

    hr = AssembleVirtualDriver (options, LinkChip::W5100, w5100, outErrors);
    CHR (hr);

    lines  = std::format ("SPEED = ${:02X}\nW5FIRST = {}\n", control, w5100First ? 1 : 0);
    lines += std::format ("ACLEN = {}\nACRELN = {}\nACSLTX = {}\n", acia.bytes.size(), acia.relocations.size() / 2, acia.slotOffset);
    lines += std::format ("WZLEN = {}\nWZRELN = {}\nWZSLTX = {}\n", w5100.bytes.size(), w5100.relocations.size() / 2, w5100.slotOffset);

    hr = Assemble (lines + GetVirtualDriveSource() + GetW5100NetSource() + "drvimg:\n", kInstallerAddress, LinkChip::Acia, installer, outErrors, false, &symbols);
    CHR (hr);

    //  W5100Net.s's network block: the address, mask, gateway, MAC address
    //  and port, high byte first.
    netcfg.insert (netcfg.end(), network.address.begin(), network.address.end());
    netcfg.insert (netcfg.end(), network.mask.begin(),    network.mask.end());
    netcfg.insert (netcfg.end(), network.gateway.begin(), network.gateway.end());
    netcfg.insert (netcfg.end(), network.mac.begin(),     network.mac.end());
    netcfg.push_back ((Byte) (network.port >> 8));
    netcfg.push_back ((Byte) (network.port & 0xFF));

    placed = symbols.contains ("W5NET");
    CBREx (placed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    netcfgAt = (size_t) (symbols["W5NET"] - kInstallerAddress);
    placed   = netcfgAt + netcfg.size() <= installer.size();
    CBREx (placed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    std::copy (netcfg.begin(), netcfg.end(), installer.begin() + (ptrdiff_t) netcfgAt);

    outFile = installer;

    for (const VirtualDriver * driver : { &acia, &w5100 })
    {
        outFile.insert (outFile.end(), driver->bytes.begin(),       driver->bytes.end());
        outFile.insert (outFile.end(), driver->relocations.begin(), driver->relocations.end());
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetSlotFinderSource
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetSlotFinderSource()
{
    return std::string (reinterpret_cast<const char *> (s_kSlotFinderSource), sizeof (s_kSlotFinderSource) - 1);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleSlotFinder
//
//  The finder must end before the shim starts.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleSlotFinder (std::vector<Byte> & outBytes, std::string & outErrors)
{
    HRESULT  hr   = S_OK;
    bool     fits = false;



    hr = Assemble (GetSlotFinderSource(), kSlotFinderAddress, LinkChip::Acia, outBytes, outErrors);
    CHR (hr);

    //  The last byte before the shim is the tape's balance.
    fits = outBytes.size() < (size_t) (kShimAddress - kSlotFinderAddress);
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleSerialLoader
//
//  The loader must end before the shim starts.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleSerialLoader (std::vector<Byte> & outBytes, std::string & outErrors)
{
    HRESULT  hr   = S_OK;
    bool     fits = false;



    hr = Assemble ("SERIALLOAD = 1\n" + GetSlotFinderSource(), kSerialLoaderAddress, LinkChip::Acia, outBytes, outErrors);
    CHR (hr);

    fits = outBytes.size() <= (size_t) (kShimAddress - kSerialLoaderAddress);
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleSccLoader
//
//  The serial loader for a IIgs's modem port, which reads the shim from the
//  port's 8530. The loader must end before the shim starts.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleSccLoader (std::vector<Byte> & outBytes, std::string & outErrors)
{
    HRESULT  hr   = S_OK;
    bool     fits = false;



    hr = Assemble ("SERIALLOAD = 1\nSCCLOAD = 1\n" + GetSlotFinderSource(), kSerialLoaderAddress, LinkChip::Acia, outBytes, outErrors);
    CHR (hr);

    fits = outBytes.size() <= (size_t) (kShimAddress - kSerialLoaderAddress);
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::BuildBootstrapImage
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::BuildBootstrapImage (const LinkShimOptions & options, std::vector<Byte> & outImage, Word & outStart)
{
    HRESULT            hr      = S_OK;
    std::vector<Byte>  shim;
    std::string        errors;
    Byte               balance = kTapeChecksumSeed;



    outImage.clear();
    outStart = kShimAddress;

    hr = BuildShim (options, shim);
    CHR (hr);

    if (options.chip == LinkChip::Acia)
    {
        hr = AssembleSlotFinder (outImage, errors);
        CHR (hr);

        outImage.resize (kShimAddress - kSlotFinderAddress, 0);
        outStart = kSlotFinderAddress;
    }

    outImage.insert (outImage.end(), shim.begin(), shim.end());

    if (options.chip == LinkChip::Acia)
    {
        for (Byte value : outImage)
        {
            balance ^= value;
        }

        outImage[kShimAddress - kSlotFinderAddress - 1] = balance;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetSpeedControl
//
//  Rate 0 is the 6551's 16x external clock, 115,200 baud on the //c. Rate 1,
//  50 baud on a 6551, indicates 230,400 on a IIgs's port.
//
////////////////////////////////////////////////////////////////////////////////

bool LinkProgram::GetSpeedControl (DWORD baud, Byte & outControl)
{
    static constexpr std::pair<DWORD, Byte>  s_kRates[] =
    {
        { 230400, 0x01 }, { 115200, 0x00 }, { 19200, 0x0F }, { 9600, 0x0E }, { 4800, 0x0C }, { 2400, 0x0A }, { 1200, 0x08 },
    };
    static constexpr Byte  kEightBitsOneStop = 0x10;
    bool                   found             = false;



    for (const auto & [rate, bits] : s_kRates)
    {
        if (rate == baud)
        {
            outControl = (Byte) (kEightBitsOneStop | bits);
            found      = true;
        }
    }

    return found;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetCommandLines
//
//  An assignment for each command of CassoLinkCodec::kCommands with an
//  assembler name, as CMDREADY = $D2.
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetCommandLines()
{
    std::string  lines;



    for (const CassoLinkCodec::Command & command : CassoLinkCodec::kCommands)
    {
        lines += (command.symbol != nullptr) ? std::format ("{} = ${:02X}\n", command.symbol, command.value) : std::string();
    }

    return lines;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetChipLines
//
//  W5100, CASSETTE or ACIA for an Apple II build. The SOS build is given
//  SOS, and the values it shares with the host: the Ready flag, the block
//  module's id and version, and its addresses.
//
////////////////////////////////////////////////////////////////////////////////

std::string LinkProgram::GetChipLines (LinkChip chip)
{
    switch (chip)
    {
        case LinkChip::W5100:     return "W5100 = 1\n";
        case LinkChip::Cassette:  return "CASSETTE = 1\n";
        case LinkChip::Network:   return "NETWORK = 1\n";
        case LinkChip::Sos:       return std::format ("SOS = 1\nSOSFLAG = ${:02X}\nBLKMODID = {}\nBLKMODVER = {}\nSOSORG = ${:04X}\nBUFBASE = ${:04X}\n",
                                                      kSosReadyFlag, kBlockModuleId, kBlockModuleVersion, kSosAddress, kSosBufferBase);
        default:                  return "ACIA = 1\n";
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::Assemble
//
//  The source starts with its own .org; the result must begin at `origin`,
//  so a source edited to load elsewhere fails here rather than on the Apple.
//  Each build is given its chip's lines ahead of the source (GetChipLines),
//  and the source selects each one's code with ifdef; a build with faults
//  is given FAULTS the same way.
//  The commands' numbers are given ahead of it too, from GetCommandLines.
//  An error's line is the source's, after the lines put ahead of it.
//  An .include is read from the sources compiled into the core
//  (LinkSourceReader).
//
//  Each text assembled is cached, so a program loaded again, or built again
//  for its symbols, isn't assembled again.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::Assemble (const std::string & source, Word origin, LinkChip chip, std::vector<Byte> & outBytes, std::string & outErrors, bool faults, std::unordered_map<std::string, Word> * outSymbols)
{
    static const Cpu                                                               s_cpu;
    static std::mutex                                                              s_cacheLock;
    static std::unordered_map<std::string, std::shared_ptr<const AssemblyResult>>  s_cache;
    HRESULT                                                                        hr        = S_OK;
    std::string                                                                    chipLine  = GetChipLines (chip);
    std::string                                                                    faultLine = faults ? "FAULTS = 1\n" : "";
    std::string                                                                    prefix    = std::format ("PROGVER = {}\nSHIMVER = {}\n", kProgramVersion, kShimVersion) + chipLine + faultLine + GetCommandLines();
    std::string                                                                    text      = prefix + source;
    int                                                                            ahead     = (int) std::count (prefix.begin(), prefix.end(), '\n');
    std::shared_ptr<const AssemblyResult>                                          result;
    bool                                                                           placed    = false;



    {
        std::lock_guard<std::mutex>  guard (s_cacheLock);
        auto                         found = s_cache.find (text);

        result = (found != s_cache.end()) ? found->second : nullptr;
    }

    if (result == nullptr)
    {
        LinkSourceReader  reader;
        AssemblerOptions  options   = MakeAssemblerOptions (reader);
        Assembler         assembler (InstructionSetProvider (s_cpu.GetInstructionSet()), options);




        result = std::make_shared<const AssemblyResult> (assembler.Assemble (text));

        std::lock_guard<std::mutex>  guard (s_cacheLock);

        s_cache.emplace (text, result);
    }

    outBytes.clear();
    outErrors.clear();

    for (const AssemblyError & error : result->errors)
    {
        outErrors += std::format ("line {}: {}\n", error.lineNumber - ahead, error.message);
    }

    CBREx (result->success, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    placed = result->startAddress == origin;
    CBREx (placed, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    outBytes = result->bytes;

    if (outSymbols != nullptr)
    {
        *outSymbols = result->symbols;
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::MakeAssemblerOptions
//
////////////////////////////////////////////////////////////////////////////////

AssemblerOptions LinkProgram::MakeAssemblerOptions (FileReader & reader)
{
    AssemblerOptions  options;



    options.fileReader = &reader;

    return options;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::AssembleModule
//
//  The program is assembled first for its symbols. The module's length in
//  its header must be its size, and the CRC covers the bytes after the CRC.
//
//  Each module built is cached, since a disk read builds its module again for
//  every track. A build for the symbols isn't taken from the cache.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::AssembleModule (const std::string & source, std::vector<Byte> & outBytes, std::string & outErrors, LinkChip chip, bool faults,
                                     std::unordered_map<std::string, Word> * outSymbols)
{
    static std::mutex                                          s_moduleLock;
    static std::unordered_map<std::string, std::vector<Byte>>  s_modules;
    HRESULT                                                    hr       = S_OK;
    std::string                                                key      = std::format ("{} {}\n", (int) chip, faults) + source;
    std::vector<Byte>                                          program;
    std::unordered_map<std::string, Word>                      symbols;
    std::vector<std::string>                                   exported;
    std::string                                                imports;
    Word                                                       crc      = 0;
    bool                                                       fits     = false;
    bool                                                       sized    = false;
    bool                                                       isCached = false;



    outBytes.clear();

    if (outSymbols == nullptr)
    {
        std::lock_guard<std::mutex>  guard (s_moduleLock);
        auto                         found = s_modules.find (key);

        if (found != s_modules.end())
        {
            outBytes = found->second;
            isCached = true;
            outErrors.clear();
        }
    }

    BAIL_OUT_IF (isCached, S_OK);

    hr = Assemble (GetProgramSource(), kProgramAddress, chip, program, outErrors, faults, &symbols);
    CHR (hr);

    for (const auto & [name, value] : symbols)
    {
        bool  plain = !name.empty() && (isalpha ((unsigned char) name[0]) || name[0] == '_')
                   && std::all_of (name.begin(), name.end(), [] (char c) { return isalnum ((unsigned char) c) || c == '_'; });

        if (plain && name != "PROGVER" && name != "SHIMVER")
        {
            exported.push_back (name);
        }
    }

    std::sort (exported.begin(), exported.end());

    for (const std::string & name : exported)
    {
        imports += std::format ("p_{} = ${:04X}\n", name, symbols[name]);
    }

    hr = Assemble (imports + source, kModuleAddress, chip, outBytes, outErrors, faults, outSymbols);
    CHR (hr);

    fits  = outBytes.size() > kModuleCrcStart && outBytes.size() <= kModuleLimit;
    CBREx (fits, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    sized = (size_t) (outBytes[kModuleLength] | (outBytes[kModuleLength + 1] << 8)) == outBytes.size();
    CBREx (sized, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

    crc = CassoLinkCodec::ComputeCrc (std::span<const Byte> (outBytes).subspan (kModuleCrcStart));

    outBytes[kModuleCrcOffset]     = (Byte) (crc & 0xFF);
    outBytes[kModuleCrcOffset + 1] = (Byte) (crc >> 8);

    {
        std::lock_guard<std::mutex>  guard (s_moduleLock);

        s_modules.emplace (std::move (key), outBytes);
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetProgramSymbols
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::GetProgramSymbols (LinkChip chip, std::unordered_map<std::string, Word> & outSymbols)
{
    std::vector<Byte>  bytes;
    std::string        errors;



    outSymbols.clear();
    return Assemble (GetProgramSource(), kProgramAddress, chip, bytes, errors, false, &outSymbols);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetShimSymbols
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::GetShimSymbols (std::unordered_map<std::string, Word> & outSymbols)
{
    std::vector<Byte>  bytes;
    std::string        errors;



    outSymbols.clear();
    return Assemble (GetShimSource(), kShimAddress, LinkChip::Acia, bytes, errors, false, &outSymbols);
}





////////////////////////////////////////////////////////////////////////////////
//
//  LinkProgram::GetBlockModuleSymbols
//
//  The module's source has each program symbol with p_ ahead of it, so the
//  symbols include those too.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT LinkProgram::GetBlockModuleSymbols (LinkChip chip, std::unordered_map<std::string, Word> & outSymbols)
{
    std::vector<Byte>  bytes;
    std::string        errors;



    outSymbols.clear();
    return AssembleModule (GetBlockModuleSource(), bytes, errors, chip, false, &outSymbols);
}