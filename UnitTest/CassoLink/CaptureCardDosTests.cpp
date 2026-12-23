#include "Pch.h"

#include "../EmuTests/GuestProgramRig.h"
#include "../EmuTests/GuestRun.h"
#include "../EmuTests/GuestSession.h"
#include "../EmuTests/TestMachine.h"
#include "Machines/Apple2/Common/LanguageCard.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CaptureCardDosTests
//
//  DOS 3.3 on a ][ Plus with a language card, after the card's capture
//  module stores a turn in it: $D100 to $FEFF written with bytes whose top
//  bit is set, as cpstore writes them, so $E000 is neither JSR nor JMP. INT
//  then prints LANGUAGE NOT AVAILABLE and returns to the prompt. The DOS is
//  the one on the committed Merlin Pro disk.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (CaptureCardDosTests)
{
public:

    static constexpr Word  kRoutine = 0x0300;

    //  LDA $C081 twice (the ROM read, bank 2 written), then each byte from
    //  $D100 to $FEFF its offset on the page with the top bit set, then
    //  LDA $C082 (the ROM read, the card not written) and RTS.
    static constexpr Byte  kFill[] =
    {
        0xAD, 0x81, 0xC0,       // LDA $C081
        0xAD, 0x81, 0xC0,       // LDA $C081
        0xA9, 0xD1,             // LDA #$D1
        0x85, 0x07,             // STA $07
        0xA0, 0x00,             // LDY #0
        0x84, 0x06,             // STY $06
        0x98,                   // TYA
        0x09, 0x80,             // ORA #$80
        0x91, 0x06,             // STA ($06),Y
        0xC8,                   // INY
        0xD0, 0xF8,             // BNE the TYA
        0xE6, 0x07,             // INC $07
        0xA5, 0x07,             // LDA $07
        0xC9, 0xFF,             // CMP #$FF
        0xD0, 0xF0,             // BNE the TYA
        0xAD, 0x82, 0xC0,       // LDA $C082
        0x60,                   // RTS
    };


    TEST_METHOD (Int_AfterAStoredTurn_IsNotAvailable_AndReturnsToThePrompt)
    {
        TestMachine                machine ("Apple2Plus");
        std::vector<Byte>          disk  = GuestProgramRig::MakeDos33Disk();
        LanguageCard             * card  = nullptr;
        std::vector<std::string>   rows;



        card = machine.GetRefs().languageCard;
        Assert::IsNotNull (card, L"the ][ Plus has a language card");

        GuestProgramRig::WriteDos33Basic (disk, "HELLO", std::format ("10 {}\n", GuestProgramRig::kSign));
        GuestProgramRig::StartDos33 (machine, disk);
        GuestProgramRig::RunUntilSigned (machine, L"DOS runs the greeting");
        GuestRun::RunUntil (machine, [&machine] () { return GuestSession::IsAtBarePrompt (machine); }, GuestProgramRig::kBootCap, L"the ] prompt");

        for (size_t at = 0; at < std::size (kFill); at++)
        {
            machine.GetMemoryBus().WriteByte ((Word) (kRoutine + at), kFill[at]);
        }

        GuestSession::TypeAndCollect (machine, "CALL 768");

        Assert::IsFalse (card->IsReadRam() || card->IsWriteRam(), L"the ROM read and the card not written");
        Assert::IsTrue  (card->IsBank2(), L"bank 2 selected");

        for (Word page : { (Word) 0xD100, (Word) 0xE000, (Word) 0xFE00 })
        {
            Assert::AreEqual ((Byte) 0x80, card->ReadRam (page),                  L"the page's first byte is the one stored");
            Assert::AreEqual ((Byte) 0xA5, card->ReadRam ((Word) (page + 0x25)), L"and a byte further on it");
        }

        rows = GuestSession::TypeAndCollect (machine, "INT");

        Assert::IsTrue (GuestSession::AnyRowContains (rows, "LANGUAGE NOT AVAILABLE"), L"INT prints LANGUAGE NOT AVAILABLE");
        Assert::IsTrue (GuestSession::IsAtBarePrompt (machine), L"and the ] prompt returns");

        rows = GuestSession::TypeAndCollect (machine, "PRINT 6*7");
        Assert::IsTrue (GuestSession::AnyRowIs (rows, "42"), L"Applesoft runs after it");
    }
};
