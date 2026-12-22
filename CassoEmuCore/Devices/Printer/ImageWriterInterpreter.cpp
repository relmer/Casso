#include "Pch.h"

#include "Devices/Printer/DraftFont.h"
#include "Devices/Printer/ImageWriterInterpreter.h"
#include "Devices/Printer/PrintRaster.h"




// Control codes (exact -- ASCII).
static constexpr Byte   s_kCR  = 0x0D;
static constexpr Byte   s_kLF  = 0x0A;
static constexpr Byte   s_kFF  = 0x0C;
static constexpr Byte   s_kEsc = 0x1B;

static constexpr Byte   s_kPrintableLo = 0x20;
static constexpr Byte   s_kPrintableHi = 0x7E;

// ESC command bytes. PROVISIONAL (pending T011 capture) except where noted;
// isolated here so the grammar is a one-line change once the capture lands.
static constexpr Byte   s_kCmdGraphics   = 'G';   // bit-image, 4 ASCII-digit count
static constexpr Byte   s_kCmdGraphicsBin = 'L';  // bit-image, 2 BINARY count bytes (LSB first)
static constexpr Byte   s_kCmdLineSpace  = 'T';   // n/144" line feed, 2 ASCII digits
static constexpr Byte   s_kCmdLineSpace72 = 'A';  // n/72" line feed, 1 BINARY byte (Print Shop capture)
static constexpr Byte   s_kCmd8Lpi       = 'B';   // 1/8" line feed
static constexpr Byte   s_kCmdColor      = 'K';   // seven-color select (acted on in US2)
static constexpr Byte   s_kCmdReset      = 'c';   // software reset
static constexpr Byte   s_kCmdQuality    = 'a';   // print quality, 1 ASCII digit: 0 standard, 1 draft, 2 near letter quality

// Recognized-but-inert preamble Print Shop sends before every graphics pass.
// ESC '>' / ESC '<' select uni/bidirectional print direction (moot for our
// deterministic column placement) and ESC 'P' selects the graphics pitch that
// already matches the 160-dpi native grid. Consumed so they don't surface as
// UnknownCommand -- confirmed against the Print Shop Color capture, which
// renders correctly treating them as no-ops.
static constexpr Byte   s_kCmdPrintDirFwd = '>';
static constexpr Byte   s_kCmdPrintDirRev = '<';
static constexpr Byte   s_kCmdGfxPitch    = 'P';

static constexpr int    s_kGraphicsDigits    = 4;
static constexpr int    s_kGraphicsBinParams = 2;
static constexpr int    s_kLineSpaceDigits   = 2;
static constexpr int    s_kLineSpace72Params = 1;
static constexpr int    s_kColorParams       = 1;
static constexpr int    s_kQualityParams     = 1;

// ESC L columns are 120 dpi (Print Shop capture: its full-page sign is 960
// columns across the 8" printable width), mapped onto the 160-dpi native
// grid as 4 dots per 3 columns. ESC G stays native 1:1 (its captures stream
// 1280 columns for the same width).
static constexpr int    s_kGfxBinDotsNum     = PrinterGrid::kDotsPerInchH;   // 160
static constexpr int    s_kGfxBinDotsDen     = 120;

// Defaults (data-model). 6 lpi over the 144 rows/inch native grid.
static constexpr int    s_kDefaultLineFeedRows  = PrinterGrid::kRowsPerInch / 6;   // 24
static constexpr int    s_kDefaultPitchDots      = PrinterGrid::kDotsPerInchH / 10;  // ~10 cpi (provisional)
static constexpr int    s_kGraphicsPins          = 8;
static constexpr int    s_kGraphicsRowsPerPin    = PrinterGrid::kRowsPerInch / 72;  // 2: pins sit 1/72" apart on the 144-row grid





////////////////////////////////////////////////////////////////////////////////
//
//  DecodeAsciiDigits
//
////////////////////////////////////////////////////////////////////////////////

static int DecodeAsciiDigits (const Byte * digits, int count)
{
    int   value = 0;
    int   i     = 0;



    for (i = 0; i < count; i++)
    {
        Byte   d = (Byte) (digits[i] & 0x7F);   // ASCII digits by definition: BASIC sends them high-bit set

        if (d >= '0' && d <= '9')
        {
            value = value * 10 + (d - '0');
        }
        else
        {
            value = value * 10;   // tolerate stray bytes as zero
        }
    }

    return value;
}





////////////////////////////////////////////////////////////////////////////////
//
//  PitchForCommand
//
////////////////////////////////////////////////////////////////////////////////

static int PitchForCommand (Byte cmd)
{
    // PROVISIONAL pitch selections (unused until the US6 draft font renders
    // text; stored only so the commands are consumed, not flagged unknown).
    // The divisor is characters per inch; 0 means "not a pitch command".
    int  dotsPerChar = 0;



    switch (cmd)
    {
    case 'n':   dotsPerChar = PrinterGrid::kDotsPerInchH /  9; break;
    case 'N':   dotsPerChar = PrinterGrid::kDotsPerInchH / 10; break;
    case 'E':   dotsPerChar = PrinterGrid::kDotsPerInchH / 12; break;
    case 'e':   dotsPerChar = PrinterGrid::kDotsPerInchH / 13; break;
    case 'q':   dotsPerChar = PrinterGrid::kDotsPerInchH / 15; break;
    case 'Q':   dotsPerChar = PrinterGrid::kDotsPerInchH / 17; break;
    default:                                                   break;
    }

    return dotsPerChar;
}





////////////////////////////////////////////////////////////////////////////////
//
//  IsPitchCommand
//
////////////////////////////////////////////////////////////////////////////////

static bool IsPitchCommand (Byte cmd)
{
    return cmd == 'n' || cmd == 'N' || cmd == 'E' || cmd == 'e' || cmd == 'q' || cmd == 'Q';
}





////////////////////////////////////////////////////////////////////////////////
//
//  ColorForCode
//
//  ESC K color select: one ASCII digit 0..6 per the ImageWriter II ribbon
//  table (0 black, 1 yellow, 2 red, 3 blue, 4 orange, 5 green, 6 purple). The
//  composites are the OR of their primaries, matching how two overprinted
//  passes accumulate in a cell -- Print Shop Color drives only the 1/2/3
//  primaries and lets overlap form the composites itself.
//
////////////////////////////////////////////////////////////////////////////////

static InkPrimary ColorForCode (Byte digit)
{
    Byte   yellow = (Byte) InkPrimary::Yellow;
    Byte   red    = (Byte) InkPrimary::Red;
    Byte   blue   = (Byte) InkPrimary::Blue;



    // Black is both code '0' and the safe fallback for an out-of-table digit.
    InkPrimary  ink = InkPrimary::Black;

    switch (digit)
    {
    case '0':   ink = InkPrimary::Black;                  break;
    case '1':   ink = InkPrimary::Yellow;                 break;
    case '2':   ink = InkPrimary::Red;                    break;
    case '3':   ink = InkPrimary::Blue;                   break;
    case '4':   ink = (InkPrimary) (yellow | red);        break;   // orange
    case '5':   ink = (InkPrimary) (yellow | blue);       break;   // green
    case '6':   ink = (InkPrimary) (red | blue);          break;   // purple
    default:                                              break;
    }

    return ink;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Reset
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::Reset()
{
    m_headColumnDots  = 0;
    m_lineFeedRows     = s_kDefaultLineFeedRows;
    m_pitchDotsPerChar = s_kDefaultPitchDots;
    m_color            = InkPrimary::Black;
    m_quality          = PrintQuality::Draft;

    m_state        = EscState::Idle;
    m_cmd          = 0;
    m_paramsNeeded = 0;
    m_paramsGot    = 0;

    m_gfxRemaining = 0;
    m_burstFromDot = -1;
    m_burstToDot   = -1;
    m_burstRow     = 0;

    m_textPassOpen = false;
    m_textFromDot  = 0;
    m_textRow      = 0;
    m_textInkTo    = -1;
}





////////////////////////////////////////////////////////////////////////////////
//
//  Consume
//
//  Feeds bytes through the ImageWriter escape-sequence state machine, one at a
//  time.
//
//  A STREAMING state machine rather than a buffer-and-parse design, because
//  the guest writes to the printer port a byte at a time over emulated seconds
//  and an escape sequence can straddle any number of those writes. There is no
//  point at which the whole command is available to look at.
//
//  Which is why every piece of partial state -- the current state, the
//  parameter bytes collected so far, how many are still expected -- lives in
//  the object rather than on the stack. A call may end mid-sequence and the
//  next one continues it.
//
//  The four states are the shape of the protocol: literal text, an escape
//  seen, collecting a known number of parameter bytes, and streaming graphics
//  data. Only the parameter case is handled inline, since it is pure counting;
//  the rest delegate.
//
//  Events are appended to the caller's vector rather than dispatched, so the
//  interpreter stays free of callbacks and is testable by feeding it bytes and
//  reading back what came out.
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::Consume (
    const Byte *            data,
    size_t                  count,
    PrintRaster &           raster,
    vector<PrinterEvent> &  outEvents)
{
    size_t   i = 0;



    for (i = 0; i < count; i++)
    {
        Byte   b = data[i];

        switch (m_state)
        {
        case EscState::Idle:
            ConsumeIdle (b, raster, outEvents);
            break;

        case EscState::Esc:
            ConsumeEsc (b, raster, outEvents);
            break;

        case EscState::Param:
            m_params[m_paramsGot++] = b;
            if (m_paramsGot >= m_paramsNeeded)
            {
                ExecuteParamCommand (raster, outEvents);
            }

            break;

        case EscState::GraphicsData:
            ConsumeGraphicsByte (b, raster, outEvents);
            break;
        }
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsumeIdle
//
//  Ground state: control codes act; ESC opens a command; printable ASCII
//  renders in the built-in draft font (US6); other control bytes are ignored.
//
//  The high data bit is masked here (and only here): Apple firmware output --
//  PR#1, LIST, CATALOG -- arrives as high-bit ASCII ($8D CR, $C1 'A'), and the
//  printer's documented default is to ignore the 8th data bit for text and
//  commands. Binary command parameters and bit-image data (the Param and
//  GraphicsData states) keep all 8 bits.
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::ConsumeIdle (Byte b, PrintRaster & raster, vector<PrinterEvent> & events)
{
    b &= 0x7F;

    if (b == s_kCR)
    {
        // Carriage return prints the line buffer (commits the pass), then homes
        // the head -- overprint follows if more text arrives before a feed.
        FlushTextPass (events);
        m_headColumnDots = 0;
    }
    else if (b == s_kLF)
    {
        PrinterEvent   ev;

        FlushTextPass (events);   // a bare LF still commits any pending line first
        raster.AdvanceRows (m_lineFeedRows);
        ev.type = PrinterEventType::LineFeed;
        ev.rows = m_lineFeedRows;
        events.push_back (ev);
    }
    else if (b == s_kFF)
    {
        PrinterEvent   ev;
        int            before = raster.GetPaperRow();

        FlushTextPass (events);
        raster.MarkFormFeed();
        m_headColumnDots = 0;
        ev.type = PrinterEventType::FormFeed;
        ev.rows = raster.GetPaperRow() - before;   // feed distance, for the presenter's slew
        events.push_back (ev);
    }
    else if (b == s_kEsc)
    {
        m_state = EscState::Esc;
    }
    else if (b >= s_kPrintableLo && b <= s_kPrintableHi)
    {
        RenderTextChar (b, raster, events);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  RenderTextChar
//
//  One printable character in the built-in draft font (US6) at the current
//  pitch. The glyph's 7 stored columns map onto the character cell exactly the
//  way ESC L's 120-dpi columns map onto the native grid: sub-column i spans
//  native dots [i*cell/8, (i+1)*cell/8), so every documented pitch density
//  lays down cleanly (the 8th sub-column is the inter-character gap). Set bits
//  strike pins top-down (bit 0 = top, like ESC G), each filling 2 native rows.
//  A character that would cross the right margin wraps first -- the real
//  machine prints its overflowing line buffer with an implicit CR + LF.
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::RenderTextChar (Byte ch, PrintRaster & raster, vector<PrinterEvent> & events)
{
    int   cellDots = m_pitchDotsPerChar;
    int   row      = 0;
    int   sub      = 0;
    int   bit      = 0;



    if (cellDots <= 0)
    {
        return;
    }

    if (m_headColumnDots + cellDots > PrinterGrid::kDotsPerRow)
    {
        PrinterEvent   ev;

        FlushTextPass (events);   // print the full line before the implicit new line
        raster.AdvanceRows (m_lineFeedRows);
        m_headColumnDots = 0;
        ev.type = PrinterEventType::LineFeed;
        ev.rows = m_lineFeedRows;
        events.push_back (ev);
    }

    if (!m_textPassOpen)
    {
        // First character of a line: the carriage pass starts here.
        m_textPassOpen = true;
        m_textFromDot  = m_headColumnDots;
        m_textRow      = raster.GetPaperRow();
        m_textInkTo    = -1;   // no ink laid on this line yet
    }

    row = raster.GetPaperRow();

    {
        const Byte *  glyph = DraftFont::kGlyphs[ch - DraftFont::kGlyphFirst];

        for (sub = 0; sub < DraftFont::kGlyphCols; sub++)
        {
            Byte   colBits = glyph[sub];
            int    dot0    = m_headColumnDots + (sub       * cellDots) / DraftFont::kCellSubCols;
            int    dot1    = m_headColumnDots + ((sub + 1) * cellDots) / DraftFont::kCellSubCols;

            if (colBits == 0)
            {
                continue;
            }

            if (dot1 - 1 > m_textInkTo)
            {
                m_textInkTo = dot1 - 1;   // rightmost inked column, for logic-seek sweep width
            }

            for (bit = 0; bit < s_kGraphicsPins; bit++)
            {
                if ((colBits & (0x01 << bit)) != 0)
                {
                    int   top = row + bit * s_kGraphicsRowsPerPin;

                    for (int r = 0; r < s_kGraphicsRowsPerPin; r++)
                    {
                        for (int d = dot0; d < dot1; d++)
                        {
                            raster.Strike (d, top + r, m_color);
                        }
                    }
                }
            }
        }
    }

    m_headColumnDots += cellDots;
}





////////////////////////////////////////////////////////////////////////////////
//
//  FlushTextPass
//
//  Commits the pending text line as one HeadBurst -- the carriage pass a real
//  line-buffered printer performs on carriage return. The struck extent is the
//  columns swept since the line began (m_textFromDot) to where the head now
//  sits. A no-op when no text is pending (e.g. after a graphics run, which
//  emits its own burst).
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::FlushTextPass (vector<PrinterEvent> & events)
{
    PrinterEvent   ev;
    bool           wasOpen = m_textPassOpen;



    // Closing the pass is unconditional once it was open -- an all-space line
    // still ends the line, it just does not emit a carriage pass (no ink to
    // sweep over, so no burst and no sound).
    m_textPassOpen = false;

    if (wasOpen && m_textInkTo >= m_textFromDot)
    {
        ev.type    = PrinterEventType::HeadBurst;
        ev.fromDot = m_textFromDot;
        ev.toDot   = m_textInkTo;         // logic seek to the last INKED column, not the trailing spaces
        ev.row     = m_textRow;
        ev.color   = m_color;             // the primary this pass laid (usually black text)
        events.push_back (ev);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsumeEsc
//
//  Dispatches the byte after ESC. Parametered commands arm the Param collector;
//  zero-parameter commands act immediately; anything unrecognised is consumed
//  and reported (FR-009).
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::ConsumeEsc (Byte b, PrintRaster & raster, vector<PrinterEvent> & events)
{
    UNREFERENCED_PARAMETER (raster);

    b &= 0x7F;   // command letters are ASCII; BASIC sends them high-bit set (see ConsumeIdle)

    m_cmd       = b;
    m_paramsGot = 0;

    if (b == s_kCmdGraphics)
    {
        m_paramsNeeded = s_kGraphicsDigits;
        m_state        = EscState::Param;
    }
    else if (b == s_kCmdGraphicsBin)
    {
        m_paramsNeeded = s_kGraphicsBinParams;
        m_state        = EscState::Param;
    }
    else if (b == s_kCmdLineSpace)
    {
        m_paramsNeeded = s_kLineSpaceDigits;
        m_state        = EscState::Param;
    }
    else if (b == s_kCmdColor)
    {
        m_paramsNeeded = s_kColorParams;
        m_state        = EscState::Param;
    }
    else if (b == s_kCmdLineSpace72)
    {
        m_paramsNeeded = s_kLineSpace72Params;
        m_state        = EscState::Param;
    }
    else if (b == s_kCmdQuality)
    {
        m_paramsNeeded = s_kQualityParams;
        m_state        = EscState::Param;
    }
    else if (b == s_kCmd8Lpi)
    {
        m_lineFeedRows = PrinterGrid::kRowsPerInch / 8;
        m_state        = EscState::Idle;
    }
    else if (b == s_kCmdReset)
    {
        EmitReset (events);
        m_state = EscState::Idle;
    }
    else if (IsPitchCommand (b))
    {
        m_pitchDotsPerChar = PitchForCommand (b);
        m_state            = EscState::Idle;
    }
    else if (b == s_kCmdPrintDirFwd || b == s_kCmdPrintDirRev || b == s_kCmdGfxPitch)
    {
        m_state = EscState::Idle;   // recognized no-op preamble (see command table)
    }
    else
    {
        PrinterEvent   ev;

        ev.type     = PrinterEventType::UnknownCommand;
        ev.leadByte = b;
        events.push_back (ev);
        m_state = EscState::Idle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ExecuteParamCommand
//
//  Applies an escape command once all its parameter bytes have arrived.
//
//  The parameter ENCODING is not uniform, which is the thing to know before
//  editing: some commands take ASCII decimal digits, others take raw binary,
//  and at least one takes binary least-significant byte first. Each arm
//  therefore decodes its own parameters rather than sharing one path.
//
//  Several behaviors here were LOCKED FROM CAPTURES of real output rather than
//  from documentation, because the documentation disagrees with the hardware:
//
//    ESC L  binary-count bit image whose MSB is the TOP pin -- the opposite
//           bit order from ESC G. Print Shop's welcome message prints upside
//           down under the documented reading
//    ESC A  takes ONE binary byte for an n/72" feed. The documented
//           parameterless "6 lpi" reading fed 24 rows per sign pass, a 1.7x
//           vertical stretch with visible banding
//
//  Graphics commands set up the streaming state and hand off to the
//  GraphicsData state rather than consuming data here, since the payload
//  arrives across later Consume calls.
//
//  A zero data count returns to Idle instead of entering the graphics state,
//  so a degenerate command cannot leave the machine waiting for bytes that
//  will never come and swallow the rest of the document.
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::ExecuteParamCommand (PrintRaster & raster, vector<PrinterEvent> & events)
{
    UNREFERENCED_PARAMETER (raster);

    if (m_cmd == s_kCmdGraphics)
    {
        int   dataCount = DecodeAsciiDigits (m_params, s_kGraphicsDigits);

        m_gfxRemaining = dataCount;
        m_gfxMsbTop    = false;
        m_burstFromDot = -1;
        m_burstToDot   = -1;
        m_state        = dataCount > 0 ? EscState::GraphicsData : EscState::Idle;
    }
    else if (m_cmd == s_kCmdGraphicsBin)
    {
        // Binary-count bit image, count LSB first. Locked from the Print
        // Shop printer-test capture (T011): its ImageWriter welcome message
        // arrives as ESC L $00 $02 followed by exactly 512 column bytes --
        // and prints upside down unless the MSB is the TOP pin, the
        // opposite bit order from ESC G. Columns are 120 dpi (4 native dots
        // per 3 columns), anchored at the head position where the burst
        // began.
        int   dataCount = m_params[0] | (m_params[1] << 8);

        m_gfxRemaining = dataCount;
        m_gfxMsbTop    = true;
        m_gfxColIndex  = 0;
        m_gfxStartDot  = m_headColumnDots;
        m_burstFromDot = -1;
        m_burstToDot   = -1;
        m_state        = dataCount > 0 ? EscState::GraphicsData : EscState::Idle;
    }
    else if (m_cmd == s_kCmdLineSpace)
    {
        int   n = DecodeAsciiDigits (m_params, s_kLineSpaceDigits);

        if (n > 0)
        {
            m_lineFeedRows = n;   // n/144" -> n native rows
        }

        m_state = EscState::Idle;
    }
    else if (m_cmd == s_kCmdLineSpace72)
    {
        // ESC A n: line feed of n/72" (ONE binary byte -- Print Shop capture:
        // its sign passes feed at ESC A $07 = 14 native rows, its text at
        // ESC A $0C = 1/6"). The documented parameterless "6 lpi" reading
        // fed 24 rows per sign pass -- a 1.7x vertical stretch with banding.
        int   n = m_params[0];

        if (n > 0)
        {
            m_lineFeedRows = n * (PrinterGrid::kRowsPerInch / 72);
        }

        m_state = EscState::Idle;
    }
    else if (m_cmd == s_kCmdColor)
    {
        PrinterEvent   ev;

        m_color  = ColorForCode ((Byte) (m_params[0] & 0x7F));   // ASCII digit param (see DecodeAsciiDigits)
        ev.type  = PrinterEventType::ColorChange;
        ev.color = m_color;
        events.push_back (ev);
        m_state  = EscState::Idle;
    }
    else if (m_cmd == s_kCmdQuality)
    {
        // ESC a n selects the print quality. Text is drawn in the draft font
        // at every quality; the selection drives the front panel lamps.
        switch (m_params[0] & 0x7F)
        {
            case '0':   m_quality = PrintQuality::Standard;    break;
            case '1':   m_quality = PrintQuality::Draft;       break;
            case '2':   m_quality = PrintQuality::NearLetter;  break;
            default:                                           break;
        }

        m_state = EscState::Idle;
    }
    else
    {
        m_state = EscState::Idle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ConsumeGraphicsByte
//
//  One bit-image column: eight vertical dots at the current head column.
//  Bit order confirmed against a real Print Shop Color capture: the LSB (bit 0)
//  is the TOP pin. The ImageWriter II's pins are spaced 1/72" apart, i.e. two
//  rows on the 144 rows/inch native grid, so each pin fills a 2-row-tall dot
//  (an 8-pin column spans 16 rows). Print Shop feeds ~14 rows between passes,
//  slightly overlapping the bands so there are no white gaps between lines; the
//  older 1-row-per-pin model left a 6-row blank stripe every line. A HeadBurst
//  summarising the run is emitted when it ends.
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::ConsumeGraphicsByte (Byte b, PrintRaster & raster, vector<PrinterEvent> & events)
{
    int   row   = raster.GetPaperRow();
    int   dot0  = m_headColumnDots;
    int   dot1  = m_headColumnDots + 1;
    int   bit   = 0;



    // ESC G columns are native 160-dpi dots. ESC L columns are 120 dpi:
    // column i of the burst spans native dots [i*4/3, (i+1)*4/3) from the
    // burst's start position (widths 1,1,2 repeating).
    if (m_gfxMsbTop)
    {
        dot0 = m_gfxStartDot + (m_gfxColIndex       * s_kGfxBinDotsNum) / s_kGfxBinDotsDen;
        dot1 = m_gfxStartDot + ((m_gfxColIndex + 1) * s_kGfxBinDotsNum) / s_kGfxBinDotsDen;
    }

    for (bit = 0; bit < s_kGraphicsPins; bit++)
    {
        if ((b & (0x01 << bit)) != 0)
        {
            // ESC G: bit 0 is the top pin. ESC L: bit 7 is (T011 capture).
            int   pin = m_gfxMsbTop ? (s_kGraphicsPins - 1 - bit) : bit;
            int   top = row + pin * s_kGraphicsRowsPerPin;

            for (int r = 0; r < s_kGraphicsRowsPerPin; r++)
            {
                for (int d = dot0; d < dot1; d++)
                {
                    raster.Strike (d, top + r, m_color);
                }
            }
        }
    }

    if (m_burstFromDot < 0)
    {
        m_burstFromDot = dot0;
        m_burstRow     = row;
    }

    m_burstToDot = dot1 - 1;

    m_headColumnDots = dot1;
    m_gfxColIndex++;
    m_gfxRemaining--;

    if (m_gfxRemaining <= 0)
    {
        PrinterEvent   ev;

        ev.type    = PrinterEventType::HeadBurst;
        ev.fromDot = m_burstFromDot;
        ev.toDot   = m_burstToDot;
        ev.row     = m_burstRow;
        ev.color   = m_color;   // the primary this pass laid, for the preview's per-pass reveal
        events.push_back (ev);
        m_state = EscState::Idle;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  EmitReset
//
//  Software reset returns the interpreter to power-on defaults (FR-010). The
//  paper strip is deliberately untouched -- reset is not an eject.
//
////////////////////////////////////////////////////////////////////////////////

void ImageWriterInterpreter::EmitReset (vector<PrinterEvent> & events)
{
    PrinterEvent   ev;



    Reset();
    ev.type = PrinterEventType::ResetSeen;
    events.push_back (ev);
}
