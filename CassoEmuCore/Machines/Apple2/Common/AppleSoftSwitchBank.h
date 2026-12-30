#pragma once

#include "Pch.h"
#include "Core/IMachineState.h"
#include "Core/MemoryDevice.h"
#include "Core/MemoryBus.h"
#include "Debugger/IDiagnosticsProvider.h"

class ScanlineSwitchTable;
class VideoScanner;
struct DeviceConfig;
struct MachineConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  AppleSoftSwitchBank
//
//  Video mode toggles at $C050-$C057 and annunciators AN0-AN2 at
//  $C058-$C05D. AN3 ($C05E/$C05F) is the //e's double hi-res switch and
//  belongs to Apple2eSoftSwitchBank.
//
////////////////////////////////////////////////////////////////////////////////

class AppleSoftSwitchBank : public MemoryDevice, public IDiagnosticsProvider, public IMachineState
{
public:
    AppleSoftSwitchBank ();

    Byte Read       (Word address) override;

    // Every switch here reads the floating bus; the peek throws none.
    bool TryPeekIo  (Word address, Byte & value) override { (void) address; value = ReadFloatingBus(); return true; }
    void Write      (Word address, Byte value) override;
    Word GetStart   () const override { return 0xC050; }
    Word GetEnd     () const override { return 0xC05F; }
    void Reset      () override;
    void SoftReset  () override;
    void PowerCycle (Prng & prng) override;

    // State accessors for video mode selection
    bool IsGraphicsMode () const { return m_graphicsMode; }
    bool IsMixedMode    () const { return m_mixedMode; }
    bool IsPage2        () const { return m_page2; }
    bool IsHiresMode    () const { return m_hiresMode; }

    // The video panel: the display switches and the mode they select.
    std::string  GetDiagnosticsId    () const override { return "video"; }
    std::string  GetDiagnosticsTitle () const override { return "Video"; }
    void         GetDiagnostics      (DiagnosticsSnapshot & snapshot) const override;

    // Annunciator output AN0-AN2 (index 0-2), as a program last set it.
    bool IsAnnunciatorOn (int index) const;

    static constexpr int  kAnnunciatorCount = 3;

    // What a read of these switches returns, since none drives the data bus:
    // the source's byte, or 0 with none wired.
    void SetFloatingBusSource (IFloatingBusSource * source) { m_floatingBusSource = source; }
    Byte ReadFloatingBus      ()                            { return (m_floatingBusSource != nullptr) ? m_floatingBusSource->GetFloatingBusByte() : 0; }

    // The table of each line's display state, and the scanner that times an
    // access. With no scanner, a change applies to the whole table.
    void AttachScanlineTable (ScanlineSwitchTable * table, const VideoScanner * scanner);

    // Puts the display state in the table, as of the current bus access.
    void ReportDisplayState  ();

    // The display switches, as ScanlineSwitchTable packs them.
    virtual Byte GetDisplayState () const;

    // IMachineState: the four display switches, the annunciators, and the
    // attached scanline table.
    HRESULT SaveState (StateWriter & writer) const override;
    HRESULT LoadState (StateReader & reader) override;

    //  Version 2 adds the scanline table.
    static constexpr uint32_t  kStateTag             = IMachineState::MakeTag ('S', 'S', 'W', ' ');
    static constexpr uint16_t  kStateVersion         = 2;
    static constexpr uint16_t  kScanlineTableVersion = 2;

    static unique_ptr<MemoryDevice> Create (const DeviceConfig & config, MemoryBus & bus);

protected:
    virtual std::string  GetModeName () const;

    // Whether page 2 is the page on the screen, and which banks a display
    // comes from, "" on a machine with one.
    virtual bool         IsPage2Shown    ()            const { return m_page2; }
    virtual const char * GetDisplayBanks (bool isText) const { (void) isText; return ""; }

    static constexpr Word  kwFirstAnnunciatorAddress = 0xC058;

    void AccessAnnunciator  (Word address);
    void ResetScanlineTable ();

    bool          m_graphicsMode  = false;
    bool          m_mixedMode     = false;
    bool          m_page2         = false;
    bool          m_hiresMode     = false;
    bool          m_isTableLoaded = false;   // the last LoadState restored the scanline table
    atomic<Byte>  m_annunciators  { 0 };

    IFloatingBusSource *   m_floatingBusSource = nullptr;
    ScanlineSwitchTable *  m_scanlineTable     = nullptr;
    const VideoScanner *   m_scanner           = nullptr;

private:
    std::string  GetDisplayedMemory () const;

    void    SaveScanlineTable (StateWriter & writer) const;
    HRESULT LoadScanlineTable (StateReader & reader, uint16_t version);
};
