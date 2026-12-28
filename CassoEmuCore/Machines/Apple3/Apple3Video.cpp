#include "Pch.h"

#include "Apple3Video.h"
#include "Apple3CharacterSet.h"
#include "Apple3Screen.h"
#include "Apple3SystemVias.h"
#include "Apple3TextCells.h"
#include "Core/StateReader.h"
#include "Debugger/DiagnosticsSnapshot.h"
#include "Core/StateWriter.h"





static constexpr int  s_kColorSwitch    = 0;
static constexpr int  s_k80ColumnSwitch = 1;
static constexpr int  s_kPage2Switch    = 2;
static constexpr int  s_kGraphicsSwitch = 3;
static constexpr int  s_kScrollMask     = 0x07;
static constexpr Word s_kGraphicsStart  = 0x2000;
static constexpr Word s_kGraphicsPage2  = 0x6000;
static constexpr Word s_kGraphicsEnd    = 0xA000;
static constexpr Word s_kHiResPage2     = 0x4000;
static constexpr Word s_kHiResEnd       = 0x6000;
static constexpr Word s_kTextEnd        = 0x0C00;
static constexpr Word s_kScreenBlock    = 0x7F;
static constexpr Word s_kFirstHole      = 0x78;

static constexpr uint32_t  s_kHashBasis = 2166136261u;
static constexpr uint32_t  s_kHashPrime = 16777619u;





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Video
//
////////////////////////////////////////////////////////////////////////////////

Apple3Video::Apple3Video (Apple3CharacterSet & characterSet)
    : m_characterSet (characterSet)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsSwitchAddress
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Video::IsSwitchAddress (Word address) const
{
    bool  isDisplay = address >= kFirstSwitch && address <= kLastSwitch;
    bool  isControl = address >= kSmoothScrollOff && address <= Apple3CharacterSet::kDownloadOn;



    return isDisplay || isControl;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HandleSwitch
//
//  Each display switch has an even address that clears it and an odd one
//  that sets it.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Video::HandleSwitch (Word address)
{
    bool  isOn = (address & 1) != 0;



    if (address >= kFirstSwitch && address <= kLastSwitch)
    {
        switch ((address - kFirstSwitch) >> 1)
        {
        case s_kColorSwitch:    m_isColor     = isOn; break;
        case s_k80ColumnSwitch: m_is80Columns = isOn; break;
        case s_kPage2Switch:    m_isPage2     = isOn; break;
        case s_kGraphicsSwitch: m_isGraphics  = isOn; break;
        default:                                      break;
        }
    }
    else if (address == kSmoothScrollOff || address == kSmoothScrollOn)
    {
        m_isSmoothScroll = isOn;
    }
    else if (address == Apple3CharacterSet::kDownloadOff || address == Apple3CharacterSet::kDownloadOn)
    {
        m_characterSet.SetDownloadEnabled (isOn);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  OnBeamLine
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Video::OnBeamLine (uint32_t line)
{
    bool  isBlank = line >= kDisplayedLines;



    m_beamLine = line;

    if (isBlank && !m_isVerticalBlank)
    {
        if (m_readSystem)
        {
            m_characterSet.OnVerticalBlank (m_readSystem);
        }

        m_flashFrames++;

        if (m_flashFrames >= kFlashFrames)
        {
            m_flashFrames = 0;
            m_isFlashOn   = !m_isFlashOn;
        }
    }

    if (isBlank != m_isVerticalBlank)
    {
        SetVerticalBlank (isBlank);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SetVerticalBlank
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Video::SetVerticalBlank (bool isBlank)
{
    m_isVerticalBlank = isBlank;

    if (m_vias != nullptr)
    {
        m_vias->GetE().SetCb1 (isBlank);
        m_vias->GetE().SetCb2 (isBlank);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetMode
//
//  The text, graphics, 40/80 and color switches select one of seven modes;
//  the 80-column text mode ignores the color switch. Under the Apple II
//  lockout this is black and white 40-column text; Apple3VideoOutput draws
//  the Apple II graphics modes.
//
////////////////////////////////////////////////////////////////////////////////

const IApple3VideoMode * Apple3Video::GetMode() const
{
    const IApple3VideoMode  * mode = nullptr;



    if (IsEmulationMode())
    {
        mode = &m_text40;
    }
    else if (!m_isGraphics)
    {
        mode = m_is80Columns ? static_cast<const IApple3VideoMode *> (&m_text80)
             : m_isColor     ? static_cast<const IApple3VideoMode *> (&m_color40)
             :                 static_cast<const IApple3VideoMode *> (&m_text40);
    }
    else
    {
        mode = (m_is80Columns && m_isColor) ? static_cast<const IApple3VideoMode *> (&m_color140)
             : m_is80Columns                ? static_cast<const IApple3VideoMode *> (&m_hires560)
             : m_isColor                    ? static_cast<const IApple3VideoMode *> (&m_colorHires)
             :                                static_cast<const IApple3VideoMode *> (&m_hires);
    }

    return mode;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsEmulationMode
//
////////////////////////////////////////////////////////////////////////////////

bool Apple3Video::IsEmulationMode() const
{
    return m_vias != nullptr && m_vias->IsLockedOut();
}





////////////////////////////////////////////////////////////////////////////////
//
//  PeekDisplay
//
////////////////////////////////////////////////////////////////////////////////

Byte Apple3Video::PeekDisplay (Word address) const
{
    Byte  value = 0;



    if (address >= s_kGraphicsStart)
    {
        value = m_readGraphics ? m_readGraphics (address) : 0;
    }
    else
    {
        value = m_readSystem ? m_readSystem (address) : 0;
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Render
//
//  With the video off the screen is black.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Video::Render (Apple3Screen & screen) const
{
    const IApple3VideoMode  * mode   = GetMode();
    int                       scroll = (m_isSmoothScroll && m_scrollSource) ? m_scrollSource() & s_kScrollMask : 0;
    Apple3VideoInput          input  { m_readSystem, m_characterSet, m_isPage2, m_isFlashOn, m_readGraphics ? &m_readGraphics : nullptr, scroll };
    bool                      isOn   = m_isScreenOn && mode != nullptr && m_readSystem;



    if (isOn)
    {
        mode->Decode (input, screen);
    }
    else
    {
        screen.Clear();
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetFrameSignature
//
//  A switch or a write through the bank registers can change the picture without
//  a write to a page the bus watches, so the picture's inputs are hashed.
//  Page 2 of an 8K picture is at $4000, and of a 16K one at $6000.
//
////////////////////////////////////////////////////////////////////////////////

uint32_t Apple3Video::GetFrameSignature() const
{
    bool      isEmulation = IsEmulationMode();
    bool      isPicture   = isEmulation ? !m_isColor && m_isGraphics : m_isGraphics;
    bool      isText      = isEmulation || !m_isGraphics;
    bool      is8K        = isEmulation || (!m_isColor && !m_is80Columns);
    int       scroll      = (m_isSmoothScroll && m_scrollSource) ? m_scrollSource() & s_kScrollMask : 0;
    uint32_t  hash        = s_kHashBasis;
    Word      first       = 0;
    Word      end         = 0;



    for (bool flag : { m_isColor, m_is80Columns, m_isPage2, m_isGraphics, m_isScreenOn, m_isFlashOn, isEmulation })
    {
        hash = (hash ^ (flag ? 1u : 0u)) * s_kHashPrime;
    }

    hash = (hash ^ (uint32_t) scroll) * s_kHashPrime;

    if (!m_isScreenOn)
    {
        return hash;
    }

    if (isPicture)
    {
        first = is8K ? (m_isPage2 ? s_kHiResPage2 : s_kGraphicsStart) : (m_isPage2 ? s_kGraphicsPage2 : s_kGraphicsStart);
        end   = is8K ? (m_isPage2 ? s_kHiResEnd   : s_kHiResPage2)    : (m_isPage2 ? s_kGraphicsEnd   : s_kGraphicsPage2);

        HashDisplay (first, end, hash);
    }

    if (isText)
    {
        HashDisplay (Apple3TextCells::kPage1, s_kTextEnd, hash);

        for (int code = 0; code < IGlyphSource::kCharacterCount; code++)
        {
            for (int row = 0; row < IGlyphSource::kRowCount; row++)
            {
                hash = (hash ^ m_characterSet.GetGlyphRow ((Byte) code, row)) * s_kHashPrime;
            }
        }
    }

    return hash;
}





////////////////////////////////////////////////////////////////////////////////
//
//  HashDisplay
//
//  The displayed bytes only: the last eight of each 128 are never drawn.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Video::HashDisplay (Word first, Word end, uint32_t & hash) const
{
    for (Word address = first; address < end; address++)
    {
        if ((address & s_kScreenBlock) < s_kFirstHole)
        {
            hash = (hash ^ PeekDisplay (address)) * s_kHashPrime;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  SaveState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3Video::SaveState (StateWriter & writer) const
{
    writer.BeginSection (kStateTag, kStateVersion);

    writer.WriteBool   (m_isColor);
    writer.WriteBool   (m_is80Columns);
    writer.WriteBool   (m_isPage2);
    writer.WriteBool   (m_isGraphics);
    writer.WriteBool   (m_isSmoothScroll);
    writer.WriteBool   (m_isScreenOn);
    writer.WriteBool   (m_isVerticalBlank);
    writer.WriteBool   (m_isFlashOn);
    writer.WriteUInt32 (m_flashFrames);

    return writer.EndSection();
}





////////////////////////////////////////////////////////////////////////////////
//
//  LoadState
//
////////////////////////////////////////////////////////////////////////////////

HRESULT Apple3Video::LoadState (StateReader & reader)
{
    HRESULT   hr      = S_OK;
    uint16_t  version = 0;



    hr = reader.BeginSection (kStateTag, kStateVersion, version);
    CHR (hr);

    reader.ReadBool   (m_isColor);
    reader.ReadBool   (m_is80Columns);
    reader.ReadBool   (m_isPage2);
    reader.ReadBool   (m_isGraphics);
    reader.ReadBool   (m_isSmoothScroll);
    reader.ReadBool   (m_isScreenOn);
    reader.ReadBool   (m_isVerticalBlank);
    reader.ReadBool   (m_isFlashOn);
    reader.ReadUInt32 (m_flashFrames);

    hr = reader.EndSection();
    CHR (hr);

    CBREx (m_flashFrames < kFlashFrames, HRESULT_FROM_WIN32 (ERROR_INVALID_DATA));

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Video::GetModeTitle
//
//  Under the Apple II lockout the mode is an Apple II's, with the text the
//  Apple II's Video panel has for it.
//
////////////////////////////////////////////////////////////////////////////////

std::string Apple3Video::GetModeTitle() const
{
    std::string  title;



    if (!IsEmulationMode())
    {
        title = GetMode()->GetTitle();
    }
    else if (IsApple2Text())
    {
        title = "text";
    }
    else
    {
        title  = IsApple2HiRes() ? "hi-res" : "lo-res";
        title += IsApple2Mixed() ? ", mixed" : "";
    }

    return title;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Apple3Video::GetDiagnostics
//
//  The mode the switches select, each switch, which page the display reads,
//  smooth scroll, whether the video is on, the interlace switch, and the
//  beam's line. Under the Apple II lockout the first three switches are the
//  Apple II's TEXT, MIXED, and HIRES.
//
////////////////////////////////////////////////////////////////////////////////

void Apple3Video::GetDiagnostics (DiagnosticsSnapshot & snapshot) const
{
    using P = IDiagnosticsProvider;

    bool              isApple2 = IsEmulationMode();
    DiagnosticsGroup  group    { "Video", {} };



    group.rows.push_back (P::MakeTextRow ("Mode",                                  GetModeTitle()));
    group.rows.push_back (P::MakeFlagRow (isApple2 ? "TEXT"  : "Color",            m_isColor));
    group.rows.push_back (P::MakeFlagRow (isApple2 ? "MIXED" : "80 columns",       m_is80Columns));
    group.rows.push_back (P::MakeFlagRow (isApple2 ? "HIRES" : "Graphics",         m_isGraphics));
    group.rows.push_back (P::MakeTextRow ("Display buffer",     m_isPage2 ? "Page 2" : "Page 1"));
    group.rows.push_back (P::MakeFlagRow ("Smooth scroll",      m_isSmoothScroll));
    group.rows.push_back (P::MakeFlagRow ("Video enable",       m_isScreenOn));
    group.rows.push_back (P::MakeFlagRow ("Apple II emulation", IsEmulationMode()));
    group.rows.push_back (P::MakeFlagRow ("Vertical blank",     m_isVerticalBlank));
    group.rows.push_back (P::MakeFlagRow ("Flash phase",        m_isFlashOn));
    group.rows.push_back (P::MakeFlagRow ("Interlace",          m_isInterlaced));
    group.rows.push_back (P::MakeTextRow ("Beam line",          std::format ("{}", m_beamLine)));

    snapshot.groups.push_back (std::move (group));
}
