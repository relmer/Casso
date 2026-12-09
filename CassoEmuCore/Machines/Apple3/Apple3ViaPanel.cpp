#include "Pch.h"

#include "Apple3ViaPanel.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Devices/Via6522.h"





using BitNames = std::array<const char *, 8>;

static constexpr BitNames  s_kPortABitsD     = { "1 MHz", "I/O on", "Video on", "Reset key on", "Write protect", "Primary stack", "ROM select 2", "ROM select 1" };
static constexpr BitNames  s_kPortBBitsD     = { "Zero page 7", "Zero page 6", "Zero page 5", "Zero page 4", "Zero page 3", "Zero page 2", "Zero page 1", "Zero page 0" };
static constexpr BitNames  s_kPortABitsE     = { "IRQ line", "Apple II lockout", "Slot 3 IRQ line", "Slot 4 IRQ line", "Bank 3", "Bank 2", "Bank 1", "Bank 0" };
static constexpr BitNames  s_kPortBBitsE     = { "NMI line", "Blanking", "DAC 5", "DAC 4", "DAC 3", "DAC 2", "DAC 1", "DAC 0" };
static constexpr BitNames  s_kFlagBitsD      = { "IRQ", "T1", "T2", "SCO (CB1)", "SER (CB2)", "SR", "Any slot IRQ (CA1)", "SW1 (CA2)" };
static constexpr BitNames  s_kFlagBitsE      = { "IRQ", "T1", "T2", "Blanking (CB1)", "Blanking (CB2)", "SR", "Clock (CA1)", "Keyboard (CA2)" };
static constexpr BitNames  s_kEnableBitsD    = { "", "T1", "T2", "SCO (CB1)", "SER (CB2)", "SR", "Any slot IRQ (CA1)", "SW1 (CA2)" };
static constexpr BitNames  s_kEnableBitsE    = { "", "T1", "T2", "Blanking (CB1)", "Blanking (CB2)", "SR", "Clock (CA1)", "Keyboard (CA2)" };
static constexpr int       s_kByteBits       = 8;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ViaPanel::Apple3ViaPanel
//
////////////////////////////////////////////////////////////////////////////////

Apple3ViaPanel::Apple3ViaPanel (const Via6522 & via, Kind kind) :
    m_via  (via),
    m_kind (kind)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ViaPanel::GetDiagnosticsId
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3ViaPanel::GetDiagnosticsId() const
{
    return (m_kind == Kind::D) ? "apple3.via.d" : "apple3.via.e";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ViaPanel::GetDiagnosticsTitle
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3ViaPanel::GetDiagnosticsTitle() const
{
    return (m_kind == Kind::D) ? "VIA D" : "VIA E";
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3ViaPanel::GetDiagnostics
//
//  The ports as the pins read, with each bit labeled by its function, the
//  data direction registers, both timers, the shift register, the control
//  registers, and the interrupt flags and enables. The enables exclude bit 7,
//  which is the set or clear control of a write and not an enable. The timers'
//  remaining counts are the panel's meters.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3ViaPanel::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    bool               isD       = m_kind == Kind::D;
    Word               t1Latch   = (Word) ((m_via.PeekRegister (Via6522::kRegT1LH) << s_kByteBits) | m_via.PeekRegister (Via6522::kRegT1LL));
    Byte               enables   = (Byte) (m_via.GetIer() & ~Via6522::kIrqAny);
    DiagnosticsGroup   group     { GetDiagnosticsTitle(), {} };
    DiagnosticsMeters  meters;



    group.rows.push_back (P::MakeByteRow ("Port A",          m_via.GetPortA(),                           isD ? s_kPortABitsD : s_kPortABitsE));
    group.rows.push_back (P::MakeByteRow ("Port B",          m_via.GetPortB(),                           isD ? s_kPortBBitsD : s_kPortBBitsE));
    group.rows.push_back (P::MakeHexRow  ("DDR A",           m_via.GetDdra(),                            P::kByteDigits));
    group.rows.push_back (P::MakeHexRow  ("DDR B",           m_via.GetDdrb(),                            P::kByteDigits));
    group.rows.push_back (P::MakeHexRow  ("Timer 1",         m_via.GetTimer1(),                          P::kWordDigits));
    group.rows.push_back (P::MakeHexRow  ("Timer 1 latch",   t1Latch,                                    P::kWordDigits));
    group.rows.push_back (P::MakeHexRow  ("Timer 2",         m_via.GetTimer2(),                          P::kWordDigits));
    group.rows.push_back (P::MakeHexRow  ("Shift register",  m_via.PeekRegister (Via6522::kRegSr),       P::kByteDigits));
    group.rows.push_back (P::MakeHexRow  ("ACR",             m_via.PeekRegister (Via6522::kRegAcr),      P::kByteDigits));
    group.rows.push_back (P::MakeHexRow  ("PCR",             m_via.PeekRegister (Via6522::kRegPcr),      P::kByteDigits));
    group.rows.push_back (P::MakeByteRow ("IFR",             m_via.GetIfr(),                             isD ? s_kFlagBitsD : s_kFlagBitsE));
    group.rows.push_back (P::MakeByteRow ("IER",             enables,                                    isD ? s_kEnableBitsD : s_kEnableBitsE));

    m_via.AppendTimerLevels (GetDiagnosticsTitle(), meters);

    snapshot.groups.push_back (std::move (group));
    snapshot.visual = std::move (meters);
}
