#pragma once

#include "Pch.h"
#include "Core/IMachineState.h"

struct DiagnosticsMeters;
struct DiagnosticsSnapshot;
struct DiagnosticsSoundPsg;





////////////////////////////////////////////////////////////////////////////////
//
//  AyVariant
//
//  The package. Both have the same sound generators and make the same sound.
//  The AY-3-8910 has two I/O ports. The AY-3-8913 doesn't have them, and what it
//  returns for the registers that control them is different.
//
////////////////////////////////////////////////////////////////////////////////

enum class AyVariant
{
    Ay8910,
    Ay8913,
};





////////////////////////////////////////////////////////////////////////////////
//
//  Ay8910
//
//  Clean-room General Instrument AY-3-8910 Programmable Sound Generator,
//  implemented from the datasheet. Three square-wave tone channels, a
//  17-bit-LFSR noise generator, and a 16-level envelope generator feed a
//  logarithmic DAC; the three channels are summed to one mono float32
//  stream. The chip is register-driven: the host latches a register
//  address then writes or reads data, exactly as the Mockingboard's 6522
//  drives the AY bus.
//
//  Synthesis is pull-based: GenerateSample() advances the chip by one
//  host-audio-sample's worth of clocks (via a fractional accumulator) and
//  returns the summed channel output. The internal engine is stepped in
//  "base ticks" of clock/8, chosen so a tone channel that toggles every
//  TP base ticks produces the datasheet output frequency clock/(16*TP);
//  noise steps its LFSR every 2*NP base ticks -> clock/(16*NP), and the
//  envelope advances one level every 2*EP base ticks -> a full 16-step
//  ramp repeats at clock/(256*EP).
//
//  The output is unipolar (0..sum-of-levels), matching the real DAC; the
//  DC component is removed downstream by the audio source's DC blocker.
//  Register-timed PCM tricks (rapid amplitude writes within one audio
//  frame) are out of scope and not resolved sub-frame.
//
//  SetVariant selects the AY-3-8913, which differs only in what ReadData
//  returns.
//
////////////////////////////////////////////////////////////////////////////////

class Ay8910 : public IMachineState
{
public:
    static constexpr Byte    kRegCount = 16;

    // The latched address while no register is selected.
    static constexpr Byte    kNoRegister = 0xFF;

    static constexpr Byte    kRegToneAFine   = 0;
    static constexpr Byte    kRegToneACoarse = 1;
    static constexpr Byte    kRegToneBFine   = 2;
    static constexpr Byte    kRegToneBCoarse = 3;
    static constexpr Byte    kRegToneCFine   = 4;
    static constexpr Byte    kRegToneCCoarse = 5;
    static constexpr Byte    kRegNoisePeriod = 6;
    static constexpr Byte    kRegMixer       = 7;
    static constexpr Byte    kRegAmpA        = 8;
    static constexpr Byte    kRegAmpB        = 9;
    static constexpr Byte    kRegAmpC        = 10;
    static constexpr Byte    kRegEnvFine     = 11;
    static constexpr Byte    kRegEnvCoarse   = 12;
    static constexpr Byte    kRegEnvShape    = 13;
    static constexpr Byte    kRegIoPortA     = 14;
    static constexpr Byte    kRegIoPortB     = 15;

    // Amplitude register: bits 0..3 select a fixed level, bit 4 selects
    // the envelope level instead.
    static constexpr Byte  kAmpLevelMask   = 0x0F;
    static constexpr Byte  kAmpUseEnvelope = 0x10;

    // Envelope shape (R13) control bits.
    static constexpr Byte    kEnvHold      = 0x01;
    static constexpr Byte    kEnvAlternate = 0x02;
    static constexpr Byte    kEnvAttack    = 0x04;
    static constexpr Byte    kEnvContinue  = 0x08;

    // The Apple II system clock, which is what a Mockingboard feeds the AY.
    // It stays here as the fallback for a chip nobody wires up, and it is
    // duplicated from MachineConfig's kAppleCpuClock on purpose: including
    // that header would tie this chip model to one machine, and the part ran
    // at other rates in other machines. MockingboardCard states the real rate
    // through SetClock, so the value below decides nothing in this tree.
    static constexpr double  kDefaultClockHz = 1020484.0;

    // Internal prescaler: the synthesis engine steps at clock / this.
    static constexpr int     kBaseTickDivisor = 8;

    // A tone or the noise has one cycle for this many clocks of its period.
    static constexpr double  kToneDivisor     = 16.0;

    static constexpr int     kMaxEnvLevel = 15;

    //  Four ramps of 16 steps, the span of the debugger's envelope picture.
    static constexpr int     kEnvHeldStepCap = 64;

    explicit Ay8910 (double clockHz = kDefaultClockHz);

    void    SetSampleRate (uint32_t sampleRate);
    void    SetClock      (double clockHz);
    void    SetVariant    (AyVariant variant) { m_variant = variant; }

    // Bus interface as driven by the 6522: latch an address, then write or
    // read the data register at that address.
    void    LatchAddress (Byte reg) { m_latched = reg; }
    void    WriteData    (Byte value);
    Byte    ReadData     () const;

    // Direct register access (used by the latch/data path and by tests).
    void    WriteRegister (Byte reg, Byte value);
    Byte    ReadRegister  (Byte reg) const;

    void    Reset ();

    // Advance the chip by one output sample and return the summed mono
    // output. Roughly [0, 3] before the caller's gain/DC-block stage.
    float   GenerateSample ();

    // Inspectors for tests.
    AyVariant GetVariant        () const { return m_variant; }
    Byte      GetLatchedAddress () const { return m_latched; }
    bool      TryGetToneState   (int channel) const { return m_toneState[channel] != 0; }
    uint32_t  GetNoiseLfsr      () const { return m_lfsr; }
    int       GetEnvLevel       () const { return m_envLevel; }
    bool      IsEnvHolding      () const { return m_envHolding; }

    // A debugger panel's rows for this chip, as one group, and each channel's
    // level from 0 to 1 for the panel's meters.
    void     AppendDiagnostics     (const std::string & title, DiagnosticsSnapshot & snapshot) const;
    void     AppendChannelLevels   (const std::string & title, DiagnosticsMeters & meters) const;

    // A sound board's view of this chip. Each call starts the scopes' capture
    // again for kScopeCaptureSeconds, so it stops after the panel closes.
    void     AppendSoundBoard      (DiagnosticsSoundPsg & out) const;
    bool     IsScopeCapturing      () const { return m_scopeSamplesLeft > 0; }
    uint32_t GetSampleRate         () const { return m_sampleRate; }

    // A mute takes a channel out of the output and nothing else: its generators
    // run and its scope has its signal. It is not part of the machine's state,
    // so it is not saved, and a reset of the chip by the guest does not clear it.
    void     SetChannelMuted       (int channel, bool isMuted);
    bool     IsChannelMuted        (int channel) const { return (m_muted >> channel) & 1; }

    static constexpr size_t  kScopeSamples        = 1024;
    static constexpr int     kScopeCaptureSeconds = 2;

    static float GetVolumeForLevel (int level);

    // IMachineState: the registers, the address latch, and the count and last
    // of the bus's writes; not the tone, noise and envelope generators, which
    // the host's audio thread advances (see SaveState). The clock and host
    // sample rate are configuration the machine builder sets, so they are not
    // saved.
    HRESULT  SaveState (StateWriter & writer) const override;
    HRESULT  LoadState (StateReader & reader) override;

    static constexpr uint32_t  kStateTag     = IMachineState::MakeTag ('P', 'S', 'G', ' ');
    static constexpr uint16_t  kStateVersion = 3;

private:
    float   GetChannelOutput (int channel) const;
    void    CaptureScope     ();
    void    AdvanceBaseTick  ();
    void    StepLfsr         ();
    void    StepEnvelope     ();
    void    RestartEnvelope  (Byte shape);
    float   GetCurrentOutput () const;
    bool    IsSilent         () const;

    int     GetTonePeriod  (int channel) const;
    double  GetToneHz      (int channel) const { return m_clockHz / (kToneDivisor * GetTonePeriod (channel)); }
    int     GetNoisePeriod () const;
    int     GetEnvPeriod   () const;

    // Logarithmic DAC: 16 levels, ~3 dB per step (sqrt(2) ratio),
    // level 0 == silence, level 15 == full scale. Derived from the
    // formula amp[L] = 2^((L-15)/2), a clean-room approximation of the
    // AY's non-linear volume curve.
    static constexpr float   kVolTable[16] =
    {
        0.00000000f, 0.00781250f, 0.01104854f, 0.01562500f,
        0.02209709f, 0.03125000f, 0.04419417f, 0.06250000f,
        0.08838835f, 0.12500000f, 0.17677670f, 0.25000000f,
        0.35355339f, 0.50000000f, 0.70710678f, 1.00000000f
    };

    AyVariant  m_variant = AyVariant::Ay8910;

    // The scopes, a ring of kScopeSamples per channel, made on first use since
    // only an open panel has a use for it.
    mutable std::vector<float>  m_scope;
    mutable int64_t             m_scopeSamplesLeft = 0;
    size_t                      m_scopeAt          = 0;
    Byte                        m_muted            = 0;

protected:
    Byte  m_regs[kRegCount] = {};
    Byte  m_latched         = kNoRegister;

    uint32_t m_writeCount     = 0;
    bool     m_hasLastWrite   = false;
    Byte     m_lastWriteReg   = 0;
    Byte     m_lastWriteValue = 0;

    double   m_clockHz        = kDefaultClockHz;
    uint32_t m_sampleRate     = 0;
    double   m_ticksPerSample = 0.0;
    double   m_tickAccum      = 0.0;

    // Tone generators.
    int      m_toneCounter[3] = { 1, 1, 1 };
    int      m_toneState[3]   = { 0, 0, 0 };

    // Noise generator (17-bit LFSR, seeded non-zero).
    int      m_noiseCounter = 1;
    uint32_t m_lfsr         = 1;

    // Envelope generator.
    int      m_envCounter = 1;
    int      m_envLevel   = 0;
    bool     m_envDirUp   = false;
    bool     m_envHolding = false;
    bool     m_envCont    = false;
    bool     m_envAttack  = false;
    bool     m_envAlt     = false;
    bool     m_envHold    = false;

    //  The ramps finished since R13 was written, and the steps since the
    //  envelope stopped at its last level, up to kEnvHeldStepCap, for the
    //  debugger's picture of the envelope only; not saved, since nothing the
    //  machine does depends on them.
    int      m_envRamps     = 0;
    int      m_envHeldSteps = 0;
};
