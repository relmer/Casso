#pragma once

#include "Pch.h"

class Apple3Video;
class AppleKeyboard;
class MemoryBus;
struct CapturedImage;
class IHostClipboard;





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardManager
//
//  Owner of the host-OS clipboard interactions: copying the Apple II
//  text screen as Unicode text, copying the rendered framebuffer as a
//  DIB, and feeding host-paste data into the CPU-side paste buffer for
//  later draining onto the emulated keyboard.
//
//  The class holds references to the shared state it operates on
//  (memory bus, paste-buffer + its mutex, framebuffer + its mutex) and
//  takes the active keyboard via a pointer-to-pointer so machine
//  switches in EmulatorShell do not require re-wiring the manager.
//
////////////////////////////////////////////////////////////////////////////////

class ClipboardManager
{
public:
    ClipboardManager  (IHostClipboard           & clipboard,
                       MemoryBus                & memoryBus,
                       std::mutex               & cmdMutex,
                       std::string              & pasteBuffer,
                       std::mutex               & framebufferMutex,
                       std::vector<uint32_t>    & uiFramebuffer,
                       int                        framebufferWidth,
                       int                        framebufferHeight,
                       AppleKeyboard          * * pKeyboardSlot);
    ~ClipboardManager () = default;

    // mainRam and auxRam are the //e/c main and auxiliary banks (both nullptr
    // on ][/][+, where main is read through the bus). With aux present AND the
    // 80-column display on (RD80VID), the text screen is read as 80
    // interleaved columns (aux = even, main = odd); otherwise the plain
    // 40-column main page is read.
    // On an Apple ///, apple3 is its display, and both banks are nullptr.
    void  CopyScreenText     (HWND hwnd, const Byte * mainRam, const Byte * auxRam, const Apple3Video * apple3 = nullptr) const;

    // Puts an already-captured image on the clipboard as a CF_DIB. The pixels
    // come IN rather than being read from the framebuffer here, because what a
    // screenshot contains is now a user setting -- this class copies what it
    // is given and no longer decides what that is.
    //
    // Returns false when the clipboard could not be opened or filled, which
    // the caller records: a clipboard failure must not cost the file.
    bool  CopyScreenshot     (HWND hwnd, const CapturedImage & image);

    // Queues the clipboard's text, with lower-case letters raised when
    // `capsLockOn`. True when that raised at least one letter.
    bool  PasteFromClipboard (HWND hwnd, bool capsLockOn);

    // Queues the text as PasteFromClipboard queues the clipboard's.
    bool  PasteText          (const std::wstring & text, bool capsLockOn);

    // `cyclesElapsed` is the emulated-cycle budget of the slice about to run
    // -- the settle pacing below is measured in guest time.
    Byte  DrainPasteBuffer   (uint32_t cyclesElapsed);

    // The queued text's length and, when there is any, the character it
    // types first; and the queue cut back to a length it had before, which
    // drops what was pasted since.
    size_t  GetPasteLength    (Byte & outFirst) const;
    void    TruncatePaste     (size_t length);

    //  Keys typed when a text appears on the screen, for a program the user
    //  is walked into. A step is plain data, so a history of the steps can
    //  be saved and replayed. `action` is returned to the caller when the
    //  text appears. When a later step's text appears first, the steps
    //  before it are dropped: a program can skip a question it already has
    //  the answer to.
    enum class TypingStepAction
    {
        None,
        ClearInstallTurbo,
    };

    struct TypingStep
    {
        std::wstring      waitFor;
        std::string       keys;
        TypingStepAction  action = TypingStepAction::None;
    };

    //  Replaces any steps not yet typed.
    void  QueueTypingSteps   (std::vector<TypingStep> steps);

    //  Removes every step not yet typed, without returning its action.
    void  CancelTypingSteps  ();

    //  On the CPU thread, before the paste buffer drains: queues the next
    //  step's keys once its text has been on the screen for two checks in a
    //  row, so the program has finished drawing it. Returns that step's
    //  action, or None when no step was taken.
    TypingStepAction  AdvanceTypingSteps (const Byte * mainRam, const Byte * auxRam, uint32_t cyclesElapsed, const Apple3Video * apple3 = nullptr);

    // Screen-text scrape, factored out of CopyScreenText so it can be unit
    // tested without the Win32 clipboard. Returns CRLF-terminated rows with
    // trailing spaces trimmed.
    std::wstring  BuildScreenText (const Byte * mainRam, const Byte * auxRam, const Apple3Video * apple3 = nullptr) const;

    // The Apple ///'s text screen, in the format BuildScreenText returns.
    static std::wstring  BuildApple3ScreenText (const Apple3Video & video);

    //  The Apple ///'s text screen, a string for each row with no trailing
    //  spaces.
    static void          ReadApple3Rows        (const Apple3Video & video, std::vector<std::wstring> & outRows);

    // Whether the text screen is 80 columns: the machine has an aux bank and
    // the 80-column display is on (RD80VID, $C01F bit 7), or it is an Apple
    // /// in native mode with the 80-column switch set.
    bool          IsEightyColumns (const Byte * auxRam, const Apple3Video * apple3 = nullptr) const;
    Byte          PeekSwitch      (Word address) const;

    // The CF_DIB payload for a captured image: a BITMAPINFOHEADER and the
    // rows bottom-up, which is the order a DIB stores them. Built here rather
    // than at the clipboard so what is placed can be read back by a test.
    static void  BuildDib (const CapturedImage & image, std::vector<Byte> & outDib);

    // Pasted text reduced to what the Apple II keyboard can take: a return
    // becomes the CR the guest expects, a newline is dropped so CRLF is one
    // return, and anything outside printable ASCII is left out. With
    // `capsLockOn`, lower-case letters go in upper case; the return is true
    // when any did.
    static bool  AppendPasteText (const std::wstring & text, bool capsLockOn, std::string & pasteBuffer);

    // The character on screen for a text-screen byte, inverse and flashing
    // ones included; with the //e's alternate set, MouseText copies as a space.
    static wchar_t  DecodeScreenByte (Byte ch, bool isAltCharset = false);

private:
    static constexpr Byte  kHighBitMask      = 0x80;
    static constexpr Byte  kPrintableLow     = 0x20;
    static constexpr Byte  kPrintableHigh    = 0x7E;
    static constexpr int   kBitsPerByte      = 8;
    static constexpr Word  kRd80Store        = 0xC018;   // 80STORE status
    static constexpr Word  kRdPage2          = 0xC01C;   // PAGE2 status
    static constexpr Word  kRd80Vid          = 0xC01F;   // 80-column display status
    static constexpr Word  kRdAltChar        = 0xC01E;   // alternate character set status

    IHostClipboard         & m_clipboard;
    MemoryBus              & m_memoryBus;
    std::mutex             & m_cmdMutex;
    std::string            & m_pasteBuffer;
    std::mutex             & m_framebufferMutex;
    std::vector<uint32_t>  & m_uiFramebuffer;
    AppleKeyboard *        * m_pKeyboardSlot     = nullptr;
    int                      m_framebufferWidth  = 0;
    int                      m_framebufferHeight = 0;

    // Emulated cycles the strobe has stayed clear. A character is sent only
    // once this reaches the settle threshold: the guest clears the strobe
    // the moment it grabs a key, but may flush the keyboard again while
    // processing it (screen-wrap and scroll paths do), so a send fired on
    // the first clear reading races into that window and gets discarded.
    uint32_t                 m_strobeClearCycles = 0;

    //  The typing steps, guarded by m_cmdMutex, and the cycles and sightings
    //  since the screen was last checked for the first one.
    std::deque<TypingStep>   m_typingSteps;
    uint32_t                 m_typingCycles      = 0;
    int                      m_typingSightings   = 0;
    size_t                   m_typingSightedStep = 0;
};
