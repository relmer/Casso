#include "Pch.h"

#include "MockDxuiPainter.h"
#include "MockDxuiTextRenderer.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  Ipv4InputTests
//
//  The IPv4 address field's mask, keys and paste. The tests pass text to
//  PasteText and don't use the clipboard.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (Ipv4InputTests)
{
public:

    static constexpr const wchar_t *  kpszAddress = L"192.168.1.50";

    static void  Type (DxuiIpv4Input & input, const std::wstring & text)
    {
        input.SetFocused (true);

        for (wchar_t ch : text)
        {
            Assert::IsTrue (input.OnChar (ch), L"the field consumes every character");
        }
    }


    static void  CheckText (const DxuiIpv4Input & input, const wchar_t * text, size_t caret)
    {
        Assert::AreEqual (text, input.GetText().c_str());
        Assert::AreEqual (caret, input.GetCaret());
    }


    static void  Press (DxuiIpv4Input & input, WPARAM vk)
    {
        IDxuiControl & control = input;



        Assert::IsTrue (control.OnKey (DxuiInputState::MakeKeyEvent (DxuiKeyEventKind::Down, vk)));
    }


    TEST_METHOD (Typing_PeriodMovesToTheNextOctet)
    {
        DxuiIpv4Input  input;

        Type (input, L"10.");
        CheckText (input, L"10...", 3);

        Type (input, L".");
        CheckText (input, L"10...", 3);

        Type (input, L"0.0.5");
        CheckText (input, L"10.0.0.5", 8);
        Assert::IsTrue (input.IsComplete());

        Type (input, L".");
        CheckText (input, L"10.0.0.5", 8);
    }


    TEST_METHOD (Typing_TheThirdDigitMovesToTheNextOctet)
    {
        DxuiIpv4Input  dotted;
        DxuiIpv4Input  plain;

        Type (dotted, L"192.168.100.200");
        CheckText (dotted, L"192.168.100.200", 15);

        Type (plain, L"192168100200");
        CheckText (plain, L"192.168.100.200", 15);

        Type (plain, L"1");
        CheckText (plain, L"192.168.100.200", 15);
    }


    TEST_METHOD (Typing_IgnoresOtherCharactersAndOctetsOver255)
    {
        DxuiIpv4Input  input;
        int            changes = 0;

        input.SetOnChange ([&changes] (const std::wstring &) { changes++; });

        Type (input, L". a:-");
        CheckText (input, L"", 0);
        Assert::AreEqual (0, changes);

        Type (input, L"256");
        CheckText (input, L"25...", 2);
        Assert::AreEqual (2, changes);

        Type (input, L"5");
        CheckText (input, L"255...", 4);
    }


    TEST_METHOD (Typing_RemovesLeadingZeros)
    {
        DxuiIpv4Input  input;

        Type (input, L"010.00.");
        CheckText (input, L"10.0..", 5);
    }


    TEST_METHOD (Typing_PeriodSelectsTheNextOctet_AndTypingReplacesIt)
    {
        DxuiIpv4Input  input;

        input.SetText (kpszAddress);
        input.SetFocused (true);
        Press (input, VK_HOME);

        input.SetSelection (0, 3);
        Type (input, L"10.");
        CheckText (input, L"10.168.1.50", 6);
        Assert::AreEqual ((size_t) 3, input.GetSelectionStart());

        Type (input, L"0.0.5");
        CheckText (input, L"10.0.0.5", 8);
    }


    TEST_METHOD (Typing_ReplacesTheWholeSelection_AndARejectedDigitChangesNothing)
    {
        DxuiIpv4Input  input;

        input.SetText (kpszAddress);
        input.SelectAll();
        Type (input, L"1");
        CheckText (input, L"1...", 1);

        input.SetText      (L"25.1.1.255");
        input.SetSelection (9, 10);
        Type (input, L"9");
        CheckText (input, L"25.1.1.255", 10);
        Assert::AreEqual ((size_t) 9, input.GetSelectionStart());
    }


    TEST_METHOD (Backspace_CrossesAPeriod_AndTheLastDigitEmptiesTheField)
    {
        DxuiIpv4Input  input;

        Type (input, L"192.1");
        Press (input, VK_BACK);
        CheckText (input, L"192...", 4);

        Press (input, VK_BACK);
        CheckText (input, L"19...", 2);

        Press (input, VK_BACK);
        Press (input, VK_BACK);
        CheckText (input, L"", 0);

        Press (input, VK_BACK);
        CheckText (input, L"", 0);
    }


    TEST_METHOD (Backspace_CrossesAnEmptyOctet)
    {
        DxuiIpv4Input  input;

        input.SetText      (L"10..1.50");
        input.SetFocused   (true);
        input.SetSelection (4, 4);

        Press (input, VK_BACK);
        CheckText (input, L"10..1.50", 3);

        Press (input, VK_BACK);
        CheckText (input, L"1..1.50", 1);
    }


    TEST_METHOD (Delete_RemovesTheNextDigit_OrTheSelectedDigits)
    {
        DxuiIpv4Input  input;

        input.SetText      (kpszAddress);
        input.SetFocused   (true);
        input.SetSelection (3, 3);

        Press (input, VK_DELETE);
        CheckText (input, L"192.68.1.50", 4);

        input.SetSelection (2, 8);
        Press (input, VK_DELETE);
        CheckText (input, L"19...50", 2);

        input.SelectAll();
        Press (input, VK_DELETE);
        CheckText (input, L"", 0);
    }


    TEST_METHOD (Arrows_HomeAndEnd_MoveTheCaret)
    {
        DxuiIpv4Input  input;

        input.SetText    (kpszAddress);
        input.SetFocused (true);

        Press (input, VK_END);
        Assert::AreEqual ((size_t) 12, input.GetCaret());

        Press (input, VK_LEFT);
        Assert::AreEqual ((size_t) 11, input.GetCaret());

        Press (input, VK_HOME);
        Assert::AreEqual ((size_t) 0, input.GetCaret());

        Press (input, VK_RIGHT);
        Assert::AreEqual ((size_t) 1, input.GetCaret());

        Type (input, L"0");
        CheckText (input, kpszAddress, 1);
    }


    TEST_METHOD (Overstrike_ReplacesDigits_AndLeavingTheFieldRestoresInsert)
    {
        DxuiIpv4Input  input;

        input.SetText    (kpszAddress);
        input.SetFocused (true);

        Press (input, VK_INSERT);
        Assert::IsTrue (input.IsOverstrike());

        Type (input, L"17");
        CheckText (input, L"172.168.1.50", 2);

        Press (input, VK_HOME);
        Type (input, L"200");
        CheckText (input, L"200.168.1.50", 7);
        Assert::AreEqual ((size_t) 4, input.GetSelectionStart());

        Press (input, VK_INSERT);
        Assert::IsFalse (input.IsOverstrike());

        Press (input, VK_INSERT);
        input.OnFocusChanged (false);
        Assert::IsFalse (input.IsOverstrike());
    }


    TEST_METHOD (Paste_AWholeAddress_ReplacesTheText)
    {
        DxuiIpv4Input  input;

        input.SetFocused (true);
        input.SetText    (L"10.0.0.5");
        input.PasteText  (L"  192.168.001.050\r\n");
        CheckText (input, kpszAddress, 12);

        Press (input, VK_HOME);
        Assert::IsTrue (input.InvokeCommand (DxuiStandardCommand::Undo));
        CheckText (input, L"10.0.0.5", 0);
    }


    TEST_METHOD (Paste_AnAddressWithAPort_ReportsThePort)
    {
        DxuiIpv4Input  input;
        std::wstring   port;

        input.SetFocused      (true);
        input.SetOnPortPasted ([&port] (const std::wstring & text) { port = text; });
        input.PasteText       (L"192.168.1.50:6502");

        CheckText (input, kpszAddress, 12);
        Assert::AreEqual (L"6502", port.c_str());
    }


    TEST_METHOD (Paste_PartOfAnAddress_GoesInAtTheCaret)
    {
        DxuiIpv4Input  input;

        Type (input, L"192.");
        input.PasteText (L"168.1");
        CheckText (input, L"192.168.1.", 9);

        Assert::IsTrue (input.InvokeCommand (DxuiStandardCommand::Undo));
        CheckText (input, L"192...", 4);
    }


    TEST_METHOD (Paste_IgnoresAnythingElse)
    {
        DxuiIpv4Input  input;

        input.SetFocused (true);
        input.SetText    (kpszAddress);

        for (const wchar_t * text : { L"apple.local", L"1.2.3.256", L"1.2.3.4.5", L"1.2.3.4:x", L"1.2.3.4:70000", L"10.0.0.5/24", L"...", L" ", L"" })
        {
            input.PasteText (text);
            Assert::AreEqual (kpszAddress, input.GetText().c_str(), text);
        }
    }


    TEST_METHOD (CutAndCopy_RequireASelection_AndCutLeavesThePeriods)
    {
        CutProbe  input;
        bool      isEnabled = true;

        input.SetText    (kpszAddress);
        input.SetFocused (true);

        Assert::IsTrue  (input.QueryCommand (DxuiStandardCommand::Cut, isEnabled));
        Assert::IsFalse (isEnabled);

        input.SetSelection (4, 7);
        Assert::IsTrue (input.QueryCommand (DxuiStandardCommand::Cut, isEnabled));
        Assert::IsTrue (isEnabled);
        Assert::IsTrue (input.QueryCommand (DxuiStandardCommand::Copy, isEnabled));
        Assert::IsTrue (isEnabled);

        input.DeleteSelection();
        CheckText (input, L"192..1.50", 4);
    }


    TEST_METHOD (Undo_RestoresARunOfTypingAcrossPeriods)
    {
        DxuiIpv4Input  input;

        Type (input, L"10.0.0.5");
        Assert::IsTrue (input.InvokeCommand (DxuiStandardCommand::Undo));
        CheckText (input, L"", 0);

        Assert::IsTrue (input.InvokeCommand (DxuiStandardCommand::Redo));
        Assert::AreEqual (L"10.0.0.5", input.GetText().c_str());
    }


    TEST_METHOD (SetText_TakesPartOfAnAddress_AndEmptiesForAHostName)
    {
        DxuiIpv4Input  input;

        input.SetText (L"192.168");
        Assert::AreEqual (L"192.168..", input.GetText().c_str());
        Assert::IsFalse  (input.IsComplete());

        input.SetText (L"apple.local");
        Assert::IsTrue (input.GetText().empty());
    }


    static std::wstring  PaintText (DxuiIpv4Input & input)
    {
        MockDxuiPainter       painter;
        MockDxuiTextRenderer  text;
        std::wstring          drawn;

        input.SetRect (RECT { 0, 0, 200, 30 });
        static_cast<const DxuiIpv4Input &> (input).Paint (painter, text);

        for (const RecordedTextCall & call : text.Calls())
        {
            drawn += (call.kind == RecordedTextKind::DrawString) ? call.text : std::wstring();
        }

        return drawn;
    }


    TEST_METHOD (Paint_DrawsUnderscoresForEmptyOctets)
    {
        DxuiIpv4Input  input;

        Assert::AreEqual (L"___.___.___.___", PaintText (input).c_str());

        input.SetText (L"192");
        Assert::AreEqual (L"192.___.___.___", PaintText (input).c_str());

        input.SetText (L"192..1.50");
        Assert::AreEqual (L"192.___.1.50", PaintText (input).c_str());
    }


    //  The mask's underscores are not in the text, so a click past them maps
    //  to the character drawn there.
    TEST_METHOD (Click_PastTheMask_PlacesTheCaretUnderThePointer)
    {
        DxuiIpv4Input         input;
        MockDxuiTextRenderer  text;
        float                 width  = 0.0f;
        float                 height = 0.0f;

        input.SetRect         (RECT { 0, 0, 400, 30 });
        input.SetTextRenderer (&text);
        input.SetText         (L"192..1.50");

        Assert::AreEqual (S_OK, text.MeasureString (L"192.___.1.", 13.0f, L"Segoe UI", width, height));
        Assert::IsTrue   (input.OnLButtonDown ((int) width + 6, 10));
        CheckText (input, L"192..1.50", 7);
    }


private:
    class CutProbe : public DxuiIpv4Input
    {
    public:
        using DxuiIpv4Input::DeleteSelection;
    };
};
