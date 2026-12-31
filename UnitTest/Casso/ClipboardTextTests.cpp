#include "Pch.h"

#include "Shell/ClipboardManager.h"

#include "FakeHostClipboard.h"
#include "Core/MemoryBus.h"
#include "Core/MemoryDevice.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ClipboardTextTests
//
//  Covers ClipboardManager::BuildScreenText -- the pure text-scrape behind
//  Edit > Copy Text. The regression under test: 80-column screens interleave
//  auxiliary memory (even display columns) with main memory (odd columns), so a
//  scrape that reads only main RAM captures every other character. The fix reads
//  both banks when RD80VID ($C01F bit 7) says the 80-column display is on.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (ClipboardTextTests)
{
    // Minimal $C01F responder. The I/O range is device-routed on the bus (a RAM
    // page can't back it, and open bus reads as 0xFF), so the 80-column status
    // bit has to come from a real device.
    class Rd80VidStub : public MemoryDevice
    {
    public:
        explicit Rd80VidStub (bool on) : m_val (on ? 0x80 : 0x00) {}

        Byte Read (Word) override { return m_val; }
        bool TryPeekIo (Word, Byte & value) override { value = m_val; return true; }
        void Write (Word, Byte) override {}
        Word GetStart() const override { return 0xC01F; }
        Word GetEnd() const override { return 0xC01F; }
        void Reset() override {}

    private:
        Byte  m_val;
    };

    // Row 0 of the text screen lives at $0400; consecutive character cells map
    // to $0400, $0401, ... in each bank. Seed a distinctive interleave:
    //   aux[$0400]='A' main[$0400]='B' aux[$0401]='C' main[$0401]='D'
    // so an 80-column read yields "ABCD" and a main-only read yields "BD".
    static constexpr Word  kRow0  = 0x0400;
    static constexpr Byte  kBlank = 0xA0;   // a normal space; a zero byte is an inverse @ on screen

    static Byte  Screen (char c) { return static_cast<Byte> (c) | 0x80; }   // normal glyph

    static void  MapMainTextPages (MemoryBus & bus, std::vector<Byte> & main)
    {
        main.assign (0x10000, kBlank);
        for (int page = 0x04; page <= 0x07; ++page)
        {
            bus.SetReadPage (page, main.data() + page * 0x100);
        }

        main[kRow0 + 0] = Screen ('B');   // odd display column 1
        main[kRow0 + 1] = Screen ('D');   // odd display column 3
    }

    // The ClipboardManager keeps references to these; BuildScreenText never
    // reads them, but they must outlive the manager, so they live on the
    // (per-test) fixture rather than as shared statics.
    std::mutex             m_cmdMutex;
    std::mutex             m_framebufferMutex;
    std::string            m_pasteBuffer;
    std::vector<uint32_t>  m_uiFramebuffer;
    AppleKeyboard *        m_keyboardSlot = nullptr;

    FakeHostClipboard      m_clipboard;

    ClipboardManager  MakeClipboard (MemoryBus & bus)
    {
        return ClipboardManager (m_clipboard, bus, m_cmdMutex, m_pasteBuffer, m_framebufferMutex,
                                 m_uiFramebuffer, 0, 0, &m_keyboardSlot);
    }

    static std::wstring  FirstRow (const std::wstring & text)
    {
        size_t  nl = text.find (L"\r\n");
        return (nl == std::wstring::npos) ? text : text.substr (0, nl);
    }

    // The display status switches $C018 to $C01F. 80STORE, PAGE2 and
    // RD80VID read as set when the constructor sets them; the others read as clear.
    class StatusStub : public MemoryDevice
    {
    public:
        StatusStub (bool store80, bool page2, bool eighty) : m_store80 (store80), m_page2 (page2), m_eighty (eighty) {}

        Byte Read (Word address) override
        {
            bool  isSet = (address == 0xC018 && m_store80) || (address == 0xC01C && m_page2) || (address == 0xC01F && m_eighty);

            return isSet ? 0x80 : 0x00;
        }

        bool TryPeekIo (Word address, Byte & value) override { value = Read (address); return true; }
        void Write (Word, Byte) override {}
        Word GetStart() const override { return 0xC018; }
        Word GetEnd() const override { return 0xC01F; }
        void Reset() override {}

    private:
        bool  m_store80;
        bool  m_page2;
        bool  m_eighty;
    };

    static void  WriteRow0 (std::vector<Byte> & main, const char * text)
    {
        for (size_t i = 0; text[i] != 0; i++)
        {
            main[kRow0 + i] = Screen (text[i]);
        }
    }

public:

    TEST_METHOD (TypingSteps_TakeEachStepWhenItsTextAppears)
    {
        MemoryBus          bus;
        std::vector<Byte>  main (0x10000, 0xA0);
        ClipboardManager  clip = MakeClipboard (bus);

        clip.QueueTypingSteps ({ { L"ONE", "1", {} }, { L"TWO", "2", ClipboardManager::TypingStepAction::ClearInstallTurbo } });

        WriteRow0 (main, "ONE");
        clip.AdvanceTypingSteps (main.data(), nullptr, 100'000);
        Assert::AreEqual (std::string(), m_pasteBuffer, L"one sighting isn't enough");
        clip.AdvanceTypingSteps (main.data(), nullptr, 100'000);
        Assert::AreEqual (std::string ("1"), m_pasteBuffer);

        WriteRow0 (main, "TWO");
        clip.AdvanceTypingSteps (main.data(), nullptr, 100'000);
        Assert::IsTrue (clip.AdvanceTypingSteps (main.data(), nullptr, 100'000) == ClipboardManager::TypingStepAction::ClearInstallTurbo);
        Assert::AreEqual (std::string ("12"), m_pasteBuffer);
    }

    TEST_METHOD (TypingSteps_SkipAStepWhoseTextNeverAppears)
    {
        MemoryBus          bus;
        std::vector<Byte>  main (0x10000, 0xA0);
        ClipboardManager  clip = MakeClipboard (bus);

        clip.QueueTypingSteps ({ { L"ONE", "1", {} }, { L"TWO", "2", {} }, { L"END", "", ClipboardManager::TypingStepAction::ClearInstallTurbo } });

        WriteRow0 (main, "ONE");
        clip.AdvanceTypingSteps (main.data(), nullptr, 100'000);
        clip.AdvanceTypingSteps (main.data(), nullptr, 100'000);

        //  The program skips the question that TWO is typed for.
        WriteRow0 (main, "END");
        clip.AdvanceTypingSteps (main.data(), nullptr, 100'000);
        Assert::IsTrue (clip.AdvanceTypingSteps (main.data(), nullptr, 100'000) == ClipboardManager::TypingStepAction::ClearInstallTurbo);

        Assert::AreEqual (std::string ("1"), m_pasteBuffer, L"the skipped step's keys aren't typed");
    }

    TEST_METHOD (BuildScreenText_ReadsEveryUppercaseRange)
    {
        MemoryBus          bus;
        std::vector<Byte>  main (0x10000, 0xA0);
        ClipboardManager   clip = MakeClipboard (bus);

        //  'W' as normal $D7, normal $97, inverse $17 and flashing $57, then
        //  a normal lowercase 'h' and an inverse '?'.
        main[0x0400] = 0xD7;
        main[0x0401] = 0x97;
        main[0x0402] = 0x17;
        main[0x0403] = 0x57;
        main[0x0404] = 0xE8;
        main[0x0405] = 0x3F;

        Assert::AreEqual (std::wstring (L"WWWWh?"), FirstRow (clip.BuildScreenText (main.data(), nullptr)));
    }

    TEST_METHOD (BuildScreenText_Page2_ReadsTextPage2)
    {
        MemoryBus          bus;
        std::vector<Byte>  main (0x10000, 0xA0);
        std::vector<Byte>  aux  (0x10000, 0xA0);
        StatusStub         page2   (false, true, false);
        StatusStub         store80 (true,  true, false);
        ClipboardManager   clip = MakeClipboard (bus);

        main[0x0400] = Screen ('A');
        main[0x0800] = Screen ('B');

        bus.AddDevice (&page2);
        Assert::AreEqual (std::wstring (L"B"), FirstRow (clip.BuildScreenText (main.data(), aux.data())), L"PAGE2 shows text page 2");

        auto               bus2  = std::make_unique<MemoryBus>();
        ClipboardManager   clip2 = MakeClipboard (*bus2);

        bus2->AddDevice (&store80);
        Assert::AreEqual (std::wstring (L"A"), FirstRow (clip2.BuildScreenText (main.data(), aux.data())), L"with 80STORE on, PAGE2 selects aux memory, not page 2");
    }

    TEST_METHOD (BuildScreenText_EightyColumn_InterleavesAuxAndMain)
    {
        MemoryBus          bus;
        std::vector<Byte>  main;
        std::wstring       row;
        std::vector<Byte>  aux (0x10000, kBlank);
        Rd80VidStub        rd80 (/*on*/ true);
        // Construction only wires references; nothing is read until
        // BuildScreenText, so the manager can bind before the bus is set up.
        ClipboardManager   clip = MakeClipboard (bus);

        MapMainTextPages (bus, main);
        bus.AddDevice (&rd80);
        aux[kRow0 + 0] = Screen ('A');   // even display column 0
        aux[kRow0 + 1] = Screen ('C');   // even display column 2

        row = FirstRow (clip.BuildScreenText (nullptr, aux.data()));

        Assert::AreEqual (std::wstring (L"ABCD"), row,
                          L"80-column scrape must interleave aux(even)+main(odd)");
    }

    TEST_METHOD (BuildScreenText_FortyColumn_ReadsMainOnly)
    {
        MemoryBus          bus;
        std::vector<Byte>  main;
        std::wstring       row;
        Rd80VidStub        rd80 (/*on*/ false);
        ClipboardManager   clip = MakeClipboard (bus);

        MapMainTextPages (bus, main);
        bus.AddDevice (&rd80);

        // No aux bank (nullptr) => plain 40-column main-page read.
        row = FirstRow (clip.BuildScreenText (nullptr, nullptr));

        Assert::AreEqual (std::wstring (L"BD"), row,
                          L"40-column scrape reads the main text page unchanged");
    }

    TEST_METHOD (BuildScreenText_EightyOffButAuxPresent_StaysFortyColumn)
    {
        MemoryBus          bus;
        std::vector<Byte>  main;
        std::wstring       row;
        std::vector<Byte>  aux (0x10000, kBlank);
        Rd80VidStub        rd80 (/*on*/ false);
        ClipboardManager   clip = MakeClipboard (bus);

        // Aux bank is wired, but the 80-column display is OFF (RD80VID clear),
        // so the scrape must not fold aux memory in.
        MapMainTextPages (bus, main);
        bus.AddDevice (&rd80);
        aux[kRow0 + 0] = Screen ('A');
        aux[kRow0 + 1] = Screen ('C');

        row = FirstRow (clip.BuildScreenText (nullptr, aux.data()));

        Assert::AreEqual (std::wstring (L"BD"), row,
                          L"RD80VID clear must gate off the aux interleave");
    }

    // RAMRD, or 80STORE with PAGE2, re-points the bus's text page at aux. The
    // scrape reads main from the buffer it is given, not the bank the CPU is
    // reading.
    static void  BankTextPageToOther (MemoryBus & bus, std::vector<Byte> & other)
    {
        other.assign (0x10000, kBlank);
        other[kRow0 + 0] = Screen ('X');
        other[kRow0 + 1] = Screen ('Y');

        for (int page = 0x04; page <= 0x07; ++page)
        {
            bus.SetReadPage (page, other.data() + page * 0x100);
        }
    }

    TEST_METHOD (BuildScreenText_FortyColumn_ReadsMainBufferWhileTheBusServesAux)
    {
        MemoryBus          bus;
        std::vector<Byte>  main;
        std::vector<Byte>  banked;
        std::wstring       row;
        Rd80VidStub        rd80 (/*on*/ false);
        ClipboardManager   clip = MakeClipboard (bus);

        MapMainTextPages (bus, main);
        bus.AddDevice (&rd80);
        BankTextPageToOther (bus, banked);

        row = FirstRow (clip.BuildScreenText (main.data(), nullptr));

        Assert::AreEqual (std::wstring (L"BD"), row,
                          L"the 40-column scrape reads main, not the bank the CPU is reading");
    }

    TEST_METHOD (BuildScreenText_EightyColumn_ReadsMainBufferWhileTheBusServesAux)
    {
        MemoryBus          bus;
        std::vector<Byte>  main;
        std::vector<Byte>  banked;
        std::wstring       row;
        std::vector<Byte>  aux (0x10000, kBlank);
        Rd80VidStub        rd80 (/*on*/ true);
        ClipboardManager   clip = MakeClipboard (bus);

        MapMainTextPages (bus, main);
        bus.AddDevice (&rd80);
        BankTextPageToOther (bus, banked);
        aux[kRow0 + 0] = Screen ('A');
        aux[kRow0 + 1] = Screen ('C');

        row = FirstRow (clip.BuildScreenText (main.data(), aux.data()));

        Assert::AreEqual (std::wstring (L"ABCD"), row,
                          L"the odd 80-column cells come from main, not the bank the CPU is reading");
    }


    //  Inverse and flashing characters copy as the characters on screen,
    //  not blanks or other characters.
    TEST_METHOD (DecodeScreenByte_InverseAndFlashingAreTheCharactersShown)
    {
        Assert::AreEqual (L'A', ClipboardManager::DecodeScreenByte (0x01), L"inverse A");
        Assert::AreEqual (L'@', ClipboardManager::DecodeScreenByte (0x00), L"inverse @");
        Assert::AreEqual (L'1', ClipboardManager::DecodeScreenByte (0x31), L"inverse 1");
        Assert::AreEqual (L'A', ClipboardManager::DecodeScreenByte (0x41), L"flashing A");
        Assert::AreEqual (L'?', ClipboardManager::DecodeScreenByte (0x7F), L"flashing ?");
        Assert::AreEqual (L' ', ClipboardManager::DecodeScreenByte (0x60), L"flashing space");
        Assert::AreEqual (L'A', ClipboardManager::DecodeScreenByte (0x81), L"normal A at $81");
        Assert::AreEqual (L'A', ClipboardManager::DecodeScreenByte (0xC1), L"normal A");
        Assert::AreEqual (L'a', ClipboardManager::DecodeScreenByte (0xE1), L"normal a");
        Assert::AreEqual (L'!', ClipboardManager::DecodeScreenByte (0xA1), L"normal !");
    }



    //  The //e's alternate set: inverse lowercase where the primary set
    //  flashes, and MouseText, which copies as a space.
    TEST_METHOD (DecodeScreenByte_AlternateSetHasInverseLowercaseAndMouseText)
    {
        Assert::AreEqual (L'a', ClipboardManager::DecodeScreenByte (0x61, true), L"inverse a");
        Assert::AreEqual (L' ', ClipboardManager::DecodeScreenByte (0x41, true), L"MouseText");
        Assert::AreEqual (L'A', ClipboardManager::DecodeScreenByte (0x01, true), L"inverse A in either set");
    }
};
