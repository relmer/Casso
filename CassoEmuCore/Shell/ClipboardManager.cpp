#include "Pch.h"

#include "ClipboardManager.h"

#include "Machines/Apple2/Common/AppleKeyboard.h"
#include "Machines/Apple3/Apple3TextCells.h"
#include "Machines/Apple3/Apple3Video.h"
#include "Shell/Input/CapsLockTracker.h"
#include "Capture/CapturedImage.h"
#include "Core/MemoryBus.h"
#include "Seams/IHostClipboard.h"





////////////////////////////////////////////////////////////////////////////////
//
//  Anonymous helpers
//
////////////////////////////////////////////////////////////////////////////////





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager
//
////////////////////////////////////////////////////////////////////////////////

ClipboardManager::ClipboardManager (
    IHostClipboard           & clipboard,
    MemoryBus                & memoryBus,
    std::mutex               & cmdMutex,
    std::string              & pasteBuffer,
    std::mutex               & framebufferMutex,
    std::vector<uint32_t>    & uiFramebuffer,
    int                        framebufferWidth,
    int                        framebufferHeight,
    AppleKeyboard          * * pKeyboardSlot)
    : m_clipboard          (clipboard),
      m_memoryBus          (memoryBus),
      m_cmdMutex           (cmdMutex),
      m_pasteBuffer        (pasteBuffer),
      m_framebufferMutex   (framebufferMutex),
      m_uiFramebuffer      (uiFramebuffer),
      m_pKeyboardSlot      (pKeyboardSlot),
      m_framebufferWidth   (framebufferWidth),
      m_framebufferHeight  (framebufferHeight)
{
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::DecodeScreenByte
//
//  The character on screen for a text-screen byte, whatever its video. Each
//  $40-byte quarter of the primary set has the same 64 characters, @-_ and
//  space-?, inverse at $00-$3F, flashing at $40-$7F, normal at $80-$BF, and
//  normal again at $C0-$FF with lowercase at $E0-$FF on a //e. The //e's
//  alternate set has MouseText at $40-$5F, which has no character to copy
//  and copies as a space, and inverse lowercase at $60-$7F.
//
////////////////////////////////////////////////////////////////////////////////

wchar_t ClipboardManager::DecodeScreenByte (Byte ch, bool isAltCharset)
{
    constexpr Byte  kQuarter      = 0x40;
    constexpr Byte  kHalfQuarter  = 0x20;
    constexpr Byte  kFlashing     = 0x40;
    constexpr Byte  kLowercase    = 0x60;
    Byte            shown         = 0;



    if (ch >= kHighBitMask)
    {
        shown = static_cast<Byte> (ch - kHighBitMask);
    }
    else if (isAltCharset && ch >= kLowercase)
    {
        shown = ch;
    }
    else if (isAltCharset && ch >= kFlashing)
    {
        shown = ' ';
    }
    else
    {
        shown = static_cast<Byte> (ch % kQuarter);
    }

    //  The first half of a quarter is @-_, the second space-?.
    if (shown < kHalfQuarter)
    {
        shown = static_cast<Byte> (shown + kQuarter);
    }

    if (shown < kPrintableLow || shown > kPrintableHigh)
    {
        shown = ' ';
    }

    return static_cast<wchar_t> (shown);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildScreenText
//
//  Read the 24-row text screen as Unicode, 40 or 80 columns wide. Trailing
//  spaces are trimmed per row and rows are CRLF-terminated to match Windows
//  clipboard conventions. Pure (no clipboard/HWND) so it is unit testable.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ClipboardManager::BuildScreenText (const Byte * mainRam, const Byte * auxRam, const Apple3Video * apple3) const
{
    constexpr int   kTextRows          = 24;
    constexpr int   kTextCols          = 40;
    constexpr Word  kTextPage1         = 0x0400;
    constexpr Word  kTextPage2         = 0x0800;
    constexpr Word  kRowGroupStride    = 0x28;
    constexpr Word  kRowSubgroupStride = 0x80;
    constexpr int   kRowsPerGroup      = 8;
    constexpr int   kTextCols80        = 80;
    int             cols               = 0;



    std::wstring  text;

    if (apple3 != nullptr)
    {
        return BuildApple3ScreenText (*apple3);
    }

    // 80-column text interleaves auxiliary memory (even display columns) with
    // main memory (odd columns). That layout is live only on a machine that
    // has an aux bank AND currently has the 80-column display switched on
    // (RD80VID, $C01F bit 7); otherwise the plain 40-column main page is read.
    bool  eighty = IsEightyColumns (auxRam);

    // The //e's alternate character set (RDALTCHAR, $C01E bit 7), read where
    // there is an aux bank, as RD80VID is.
    bool  isAlt  = (auxRam != nullptr)
                && ((PeekSwitch (kRdAltChar) & kHighBitMask) != 0);

    cols = eighty ? kTextCols80 : kTextCols;

    // The displayed page: PAGE2 selects text page 2 unless 80STORE is on,
    // when PAGE2 selects aux memory instead. Only a machine with an aux bank
    // has the status switches to read; any other is read at page 1.
    bool  page2 = (auxRam != nullptr)
               && ((PeekSwitch (kRdPage2)   & kHighBitMask) != 0)
               && ((PeekSwitch (kRd80Store) & kHighBitMask) == 0);
    Word  textBase = page2 ? kTextPage2 : kTextPage1;



    for (int row = 0; row < kTextRows; row++)
    {
        Word  base = static_cast<Word> (textBase
                                        + (row / kRowsPerGroup) * kRowGroupStride
                                        + (row % kRowsPerGroup) * kRowSubgroupStride);

        for (int col = 0; col < cols; col++)
        {
            Byte  ch   = 0;
            Word  addr = static_cast<Word> (eighty ? base + col / 2 : base + col);

            // Even 80-column columns come from aux memory; everything else is
            // main. Main is read from its buffer when there is one, because
            // the bus follows the CPU's banking: under RAMRD, or 80STORE with
            // PAGE2, the text page it serves is aux.
            if (eighty && (col & 1) == 0 && auxRam != nullptr)
            {
                ch = auxRam[addr];
            }
            else
            {
                ch = (mainRam != nullptr) ? mainRam[addr] : m_memoryBus.ReadByte (addr);
            }

            text += DecodeScreenByte (ch, isAlt);
        }

        while (!text.empty() && text.back() == L' ')
        {
            text.pop_back();
        }

        text += L"\r\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::BuildApple3ScreenText
//
////////////////////////////////////////////////////////////////////////////////

std::wstring ClipboardManager::BuildApple3ScreenText (const Apple3Video & video)
{
    std::vector<std::wstring>  rows;
    std::wstring               text;



    ReadApple3Rows (video, rows);

    for (const std::wstring & row : rows)
    {
        text += row + L"\r\n";
    }

    return text;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::ReadApple3Rows
//
//  The 24 rows as the Apple ///'s text modes lay them out in the system bank.
//  80 columns alternate between the two text pages, the even columns from the
//  displayed one. A native character is its code's low seven bits, and a code
//  below $20 is a character software drew, which copies as a space. Under the
//  Apple II lockout the bytes are an Apple II's.
//
////////////////////////////////////////////////////////////////////////////////

void ClipboardManager::ReadApple3Rows (const Apple3Video & video, std::vector<std::wstring> & outRows)
{
    constexpr Byte  kCodeMask   = 0x7F;
    bool            isEmulation = video.IsEmulationMode();
    bool            is80        = !isEmulation && video.Is80Columns();
    int             cols        = is80 ? Apple3TextCells::kColumns * 2 : Apple3TextCells::kColumns;
    Word            evenPage    = video.IsPage2() ? Apple3TextCells::kPage2 : Apple3TextCells::kPage1;
    Word            oddPage     = video.IsPage2() ? Apple3TextCells::kPage1 : Apple3TextCells::kPage2;



    outRows.clear();

    for (int row = 0; row < Apple3TextCells::kRows; row++)
    {
        std::wstring  text;

        for (int col = 0; col < cols; col++)
        {
            bool  isOdd   = is80 && (col & 1) != 0;
            Word  address = Apple3TextCells::GetRowAddress (row, isOdd ? oddPage : evenPage);
            Byte  ch      = video.PeekDisplay ((Word) (address + (is80 ? col / 2 : col)));
            Byte  code    = (Byte) (ch & kCodeMask);
            bool  isShown = code >= kPrintableLow && code <= kPrintableHigh;



            if (isEmulation)
            {
                text += DecodeScreenByte (ch, false);
            }
            else
            {
                text += isShown ? (wchar_t) code : L' ';
            }
        }

        text.erase (text.find_last_not_of (L' ') + 1);
        outRows.push_back (text);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  CopyScreenText
//
//  Scrape the emulated text screen (BuildScreenText) and hand it to the host
//  clipboard as Unicode. Main is read from the MMU's buffer when one is given,
//  and through the memory bus otherwise -- never the CPU's internal memory[]
//  buffer: on the //e the MMU owns its own RAM device(s), so firmware writes
//  land in the bus-side buffer while the CPU mirror stays uninitialized.
//
////////////////////////////////////////////////////////////////////////////////

void ClipboardManager::CopyScreenText (HWND hwnd, const Byte * mainRam, const Byte * auxRam, const Apple3Video * apple3) const
{
    bool  placed = m_clipboard.SetText (hwnd, BuildScreenText (mainRam, auxRam, apple3));



    // Another process can hold the clipboard; a failed placement is not an
    // error worth surfacing, the copy just does not happen.
    IGNORE_RETURN_VALUE (placed, true);
}





////////////////////////////////////////////////////////////////////////////////
//
//  CopyScreenshot
//
//  Copies an already-captured image to the clipboard as a CF_DIB.
//
//  CF_DIB is chosen over CF_BITMAP because it is device-independent: the
//  bytes are self-describing and every paste target understands them, with no
//  GDI object to create or leak.
//
//  NO CONVERSION HAPPENS HERE. A 32bpp BI_RGB DIB is BGRA, which is what a
//  CapturedImage already holds -- that is the whole reason it holds BGRA
//  rather than RGBA, and the PNG encoder pays the one conversion instead.
//
//  Rows go out in REVERSE. A DIB with positive height is bottom-up by
//  definition, while a capture is stored top-down, so copying it straight
//  through pastes the screen upside down.
//
//  Once the clipboard is open it MUST be closed on every path, which is why
//  the two allocation failures fall through to the close rather than returning
//  -- leaving the clipboard open locks it for the entire desktop.
//
////////////////////////////////////////////////////////////////////////////////

bool ClipboardManager::CopyScreenshot (HWND hwnd, const CapturedImage & image)
{
    std::vector<Byte>  dib;



    if (!image.IsValid())
    {
        return false;
    }

    BuildDib (image, dib);

    return m_clipboard.SetDib (hwnd, dib);
}





////////////////////////////////////////////////////////////////////////////////
//
//  BuildDib
//
//  CF_DIB is chosen over CF_BITMAP because it is device-independent: the
//  pixels go across as bytes, with no HBITMAP tied to a device context. A
//  DIB stores its rows bottom-up, so the capture's top row is written last.
//
////////////////////////////////////////////////////////////////////////////////

void ClipboardManager::BuildDib (const CapturedImage & image, std::vector<Byte> & outDib)
{
    constexpr WORD    kDibBitCount = 32;
    BITMAPINFOHEADER  bih          = {};
    size_t            rowBytes     = static_cast<size_t> (image.widthPx) * CapturedImage::kBytesPerPixel;
    size_t            dataSize     = rowBytes * image.heightPx;
    Byte *            pDest        = nullptr;
    int               y            = 0;



    bih.biSize        = sizeof (bih);
    bih.biWidth       = image.widthPx;
    bih.biHeight      = image.heightPx;
    bih.biPlanes      = 1;
    bih.biBitCount    = kDibBitCount;
    bih.biCompression = BI_RGB;
    bih.biSizeImage   = static_cast<DWORD> (dataSize);

    outDib.resize (sizeof (bih) + dataSize);
    pDest = outDib.data();

    memcpy (pDest, &bih, sizeof (bih));
    pDest += sizeof (bih);

    for (y = image.heightPx - 1; y >= 0; y--)
    {
        memcpy (pDest, &image.bgra[static_cast<size_t> (y) * rowBytes], rowBytes);
        pDest += rowBytes;
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  PasteFromClipboard
//
//  Queues clipboard text for delivery to the guest keyboard, translating it
//  to what an Apple II can actually receive.
//
//  Three translations happen, all of them necessary:
//
//    LF dropped     the Apple II line terminator is CR alone, so a Windows
//                   CRLF would deliver a spurious extra keystroke
//    CR mapped      to $0D, the code the keyboard latch expects
//    non-ASCII      dropped entirely -- there is no key for a character the
//                   machine has no encoding for, and passing one through
//                   would land as an arbitrary control code
//
//  Text is queued rather than typed. The guest reads the keyboard latch at its
//  own pace, so delivery is paced by DrainPasteBuffer against the strobe; this
//  function only fills the buffer.
//
//  Caps Lock applies as it would to the same text typed: with it down, a
//  lower-case letter goes in upper case. Returns true when that changed at
//  least one letter, so the caller can say why the paste differs from the
//  clipboard.
//
//  The buffer is filled under the command mutex because it is drained on the
//  CPU thread.
//
////////////////////////////////////////////////////////////////////////////////

bool ClipboardManager::PasteFromClipboard (HWND hwnd, bool capsLockOn)
{
    std::wstring  text;
    bool          raisedLetters = false;



    if (!m_clipboard.GetText (hwnd, text))
    {
        return false;
    }

    raisedLetters = PasteText (text, capsLockOn);

    return raisedLetters;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::PasteText
//
////////////////////////////////////////////////////////////////////////////////

bool ClipboardManager::PasteText (const std::wstring & text, bool capsLockOn)
{
    std::lock_guard<std::mutex>  lock (m_cmdMutex);



    return AppendPasteText (text, capsLockOn, m_pasteBuffer);
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::IsEightyColumns
//
////////////////////////////////////////////////////////////////////////////////

bool ClipboardManager::IsEightyColumns (const Byte * auxRam, const Apple3Video * apple3) const
{
    if (apple3 != nullptr)
    {
        return apple3->Is80Columns() && !apple3->IsEmulationMode();
    }

    return auxRam != nullptr && (PeekSwitch (kRd80Vid) & kHighBitMask) != 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::PeekSwitch
//
//  A status switch as the debugger reads one, with no side effect. This runs
//  on the window thread, and a guest read there would go to the trace and
//  to a read breakpoint from the wrong thread.
//
////////////////////////////////////////////////////////////////////////////////

Byte ClipboardManager::PeekSwitch (Word address) const
{
    Byte  value = 0;



    return m_memoryBus.TryPeekIo (address, value) ? value : (Byte) 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  AppendPasteText
//
////////////////////////////////////////////////////////////////////////////////

bool ClipboardManager::AppendPasteText (const std::wstring & text, bool capsLockOn, std::string & pasteBuffer)
{
    constexpr Byte     kCarriageReturn = 0x0D;
    constexpr wchar_t  kNewline        = L'\n';
    constexpr wchar_t  kReturn         = L'\r';
    bool               raisedLetters   = false;
    Byte               typed           = 0;
    Byte               delivered       = 0;



    for (wchar_t ch : text)
    {
        if (ch == kNewline)
        {
            continue;
        }

        if (ch == kReturn)
        {
            pasteBuffer += static_cast<char> (kCarriageReturn);
        }
        else if (ch >= kPrintableLow && ch < (wchar_t) (kPrintableHigh + 1))
        {
            typed         = static_cast<Byte> (ch);
            delivered     = CapsLockTracker::ApplyCapsLock (typed, capsLockOn);
            raisedLetters = raisedLetters || delivered != typed;
            pasteBuffer  += static_cast<char> (delivered);
        }
    }

    return raisedLetters;
}





////////////////////////////////////////////////////////////////////////////////
//
//  DrainPasteBuffer
//
//  Feeds ONE queued character to the guest keyboard, and only once the guest
//  has consumed the previous one AND settled back into its keyboard poll.
//
//  The strobe is the handshake, and it is what makes paste work at all. The
//  Apple II keyboard latch holds a single character; writing a second before
//  the guest has read the first simply overwrites it, so a paste that ignored
//  the strobe would deliver a few random characters out of a whole paragraph.
//
//  Strobe-clear ALONE is not enough, though: the guest clears the strobe the
//  moment it grabs a key, then may flush the keyboard again while processing
//  it -- the firmware's screen-wrap and scroll paths do, and DOS's boot
//  flushes wholesale -- so a character sent on the first clear reading races
//  into that window and is silently discarded (pastes used to lose a couple
//  of characters at every 40-column wrap). The settle threshold requires the
//  strobe to stay clear for a stretch of GUEST TIME comfortably longer than
//  a full-screen scroll, so the send lands only once the guest is genuinely
//  polling.
//
//  Called once per execution slice with that slice's cycle budget, so it is
//  deliberately cheap: a null check, a strobe read, an accumulate, and a
//  lock taken only when a send is due.
//
//  A zero character doubles as "nothing to send" -- the paste path never
//  queues a NUL, so it needs no separate empty flag. The character sent is
//  returned, 0 for none, so the caller can journal it.
//
////////////////////////////////////////////////////////////////////////////////

Byte ClipboardManager::DrainPasteBuffer (uint32_t cyclesElapsed)
{
    // 20k cycles = 20 ms of emulated 1 MHz time: longer than a worst-case
    // 24-row text scroll (~15k cycles), short enough that a whole-line paste
    // lands in a couple of seconds.
    constexpr uint32_t   kStrobeSettleCycles = 20000;



    AppleKeyboard      * keyboard = nullptr;
    Byte                 ch       = 0;



    keyboard = (m_pKeyboardSlot != nullptr) ? *m_pKeyboardSlot : nullptr;

    if (keyboard == nullptr)
    {
        return 0;
    }

    if (!keyboard->IsStrobeClear())
    {
        m_strobeClearCycles = 0;
        return 0;
    }

    if (m_strobeClearCycles < kStrobeSettleCycles)
    {
        m_strobeClearCycles += cyclesElapsed;
        return 0;
    }

    {
        std::lock_guard<std::mutex>  lock (m_cmdMutex);

        if (!m_pasteBuffer.empty())
        {
            ch = static_cast<Byte> (m_pasteBuffer[0]);
            m_pasteBuffer.erase (m_pasteBuffer.begin());
        }

        keyboard->SetPasteRemaining (m_pasteBuffer.size());
    }

    // ch stays 0 for an empty buffer; 0 is not a key the paste path ever
    // queues, so it doubles as "nothing to send".
    if (ch != 0)
    {
        keyboard->PressKeyOnCpuThread (ch);
        m_strobeClearCycles = 0;
    }

    return ch;
}





////////////////////////////////////////////////////////////////////////////////
//
//  GetPasteLength
//
////////////////////////////////////////////////////////////////////////////////

size_t ClipboardManager::GetPasteLength (Byte & outFirst) const
{
    std::lock_guard<std::mutex>  lock (m_cmdMutex);



    outFirst = m_pasteBuffer.empty() ? 0 : static_cast<Byte> (m_pasteBuffer[0]);

    return m_pasteBuffer.size();
}





////////////////////////////////////////////////////////////////////////////////
//
//  TruncatePaste
//
////////////////////////////////////////////////////////////////////////////////

void ClipboardManager::TruncatePaste (size_t length)
{
    std::lock_guard<std::mutex>  lock (m_cmdMutex);



    if (length < m_pasteBuffer.size())
    {
        m_pasteBuffer.resize (length);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::QueueTypingSteps
//
////////////////////////////////////////////////////////////////////////////////

void ClipboardManager::QueueTypingSteps (std::vector<TypingStep> steps)
{
    std::lock_guard<std::mutex>  lock (m_cmdMutex);



    m_typingSteps.assign (std::make_move_iterator (steps.begin()), std::make_move_iterator (steps.end()));
    m_typingCycles      = 0;
    m_typingSightings   = 0;
    m_typingSightedStep = 0;
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::CancelTypingSteps
//
////////////////////////////////////////////////////////////////////////////////

void ClipboardManager::CancelTypingSteps()
{
    QueueTypingSteps ({});
}





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager::AdvanceTypingSteps
//
////////////////////////////////////////////////////////////////////////////////

ClipboardManager::TypingStepAction ClipboardManager::AdvanceTypingSteps (const Byte * mainRam, const Byte * auxRam, uint32_t cyclesElapsed, const Apple3Video * apple3)
{
    constexpr uint32_t  kCheckCycles = 100'000;



    std::vector<std::wstring>  waitFors;
    std::wstring               screen;
    TypingStepAction           action  = TypingStepAction::None;
    size_t                     sighted = 0;



    {
        std::lock_guard<std::mutex>  lock (m_cmdMutex);

        if (m_typingSteps.empty())
        {
            goto Exit;
        }

        m_typingCycles += cyclesElapsed;

        if (m_typingCycles < kCheckCycles)
        {
            goto Exit;
        }

        m_typingCycles = 0;

        for (const TypingStep & step : m_typingSteps)
        {
            waitFors.push_back (step.waitFor);
        }
    }

    //  The first step whose text is on the screen.
    screen = BuildScreenText (mainRam, auxRam, apple3);

    while (sighted < waitFors.size() && screen.find (waitFors[sighted]) == std::wstring::npos)
    {
        sighted++;
    }

    if (sighted == waitFors.size())
    {
        m_typingSightings = 0;
        goto Exit;
    }

    if (sighted != m_typingSightedStep)
    {
        m_typingSightedStep = sighted;
        m_typingSightings   = 0;
    }

    if (++m_typingSightings < 2)
    {
        goto Exit;
    }

    {
        std::lock_guard<std::mutex>  lock (m_cmdMutex);

        if (sighted < m_typingSteps.size() && m_typingSteps[sighted].waitFor == waitFors[sighted])
        {
            m_typingSteps.erase (m_typingSteps.begin(), m_typingSteps.begin() + (ptrdiff_t) sighted);
            m_pasteBuffer      += m_typingSteps.front().keys;
            action              = m_typingSteps.front().action;
            m_typingSightings   = 0;
            m_typingSightedStep = 0;
            m_typingSteps.pop_front();
        }
    }

Exit:
    return action;
}


