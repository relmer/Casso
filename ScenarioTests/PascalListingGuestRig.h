#pragma once

#include "Debugger/Handlers/WatchHandlers.h"
#include "Debugger/Pascal/PascalSessionWatches.h"
#include "PascalGuestRig.h"





////////////////////////////////////////////////////////////////////////////////
//
//  PascalListingGuestRig
//
//  A fixture program on one version of Apple Pascal, with the compiler's listing
//  of it loaded.
//
////////////////////////////////////////////////////////////////////////////////

struct PascalListingGuestRig
{
    using Values = std::vector<std::pair<const char *, const char *>>;

    static constexpr const char  * kFile         = "program.lst";
    static constexpr uint64_t      kBudgetCycles = 400'000'000;

    PascalGuestRig            guest;
    WatchHandlers             watches;
    std::vector<std::string>  lines;

    PascalListingGuestRig (const PascalSystem & system, const char * program, std::span<const char * const> others = {}) : guest (system, program, others)
    {
        std::vector<Byte>  bytes = PascalGuestRig::ReadFixture (system, program, ".listing.txt");
        std::string        text (bytes.begin(), bytes.end());
        size_t             first = 0;
        size_t             end   = text.find ('\r');



        guest.rig.session.AddHandler (&watches);
        guest.rig.session.SetInstructionObserver (&guest.execution);
        guest.rig.session.SetBudget (kBudgetCycles);
        AssertSucceeded (guest.rig.files.WriteAllText (guest.rig.session.GetHostFiles().ResolvePath (kFile), text), L"the listing is not written");
        guest.rig.RunOk (std::string ("PASCAL LISTING ") + kFile);

        while (end != std::string::npos)
        {
            lines.push_back (text.substr (first, end - first));
            first = end + 1;
            end   = text.find ('\r', first);
        }
    }

    //  The listing's number of the line that has the text, or of one after it.
    int FindLine (const char * text, int after = 0) const
    {
        auto  found = std::ranges::find_if (lines, [text] (const std::string & line) { return line.contains (text); });



        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (found != lines.end(), TextEncoding::NarrowToWide (text).c_str());
        return std::stoi (*(found + after));
    }

    void RunTo (int line)
    {
        guest.rig.RunOk (std::format ("BP PASCAL {}:{}", kFile, line));
        guest.rig.RunOk ("G");
        guest.rig.RunOk ("BPC *");
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsTrue (guest.rig.session.GetLastStopReason() != StopReason::Budget, TextEncoding::NarrowToWide (guest.GetScreen()).c_str());
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (line, guest.rig.session.GetPascalView()->frames.front().line, TextEncoding::NarrowToWide (guest.GetScreen()).c_str());
    }

    std::string GetValue (const char * variable, size_t frame = 0)
    {
        return PascalSessionWatches::Evaluate (guest.rig.session, variable, frame).front().value;
    }

    void Check (const PascalSystem & system, const Values & values, size_t frame = 0)
    {
        Microsoft::VisualStudio::CppUnitTestFramework::Assert::IsFalse (values.empty());

        for (const auto & [variable, value] : values)
        {
            std::wstring  label = system.GetLabel() + L" " + TextEncoding::NarrowToWide (variable);



            Microsoft::VisualStudio::CppUnitTestFramework::Assert::AreEqual (std::string (value), GetValue (variable, frame), label.c_str());
        }
    }

    std::string GetText (const char * command)
    {
        std::string  text;



        for (const std::string & line : guest.rig.RunOk (command).text)
        {
            text += line + "\n";
        }

        return text;
    }
};
