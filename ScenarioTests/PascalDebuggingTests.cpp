#include "Pch.h"
#include "PascalGuestRig.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalDebuggingTests
//
//  Apple Pascal's interpreters running the fixture programs. Apple's disks
//  are fetched by scripts/FetchStockDisks.ps1, and a test whose disk is absent
//  fails.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (PascalDebuggingTests)
{
public:

    static void CheckProgramIsFound (const PascalSystem & system)
    {
        PascalGuestRig                    guest (system, "loops");
        PascalCodeImage                   image = PascalGuestRig::ReadCode (system, "loops");
        PascalCodeFiles                   files;
        std::vector<PascalLoadedSegment>  segments;
        int                               known = 0;



        guest.RunToProgram (image);

        Assert::IsTrue (guest.machine.GetInterpreter().version == system.version, system.GetLabel().c_str());
        Assert::AreEqual (system.disk128K != nullptr, guest.machine.GetInterpreter().is128K);

        PascalSegmentTable::Read (guest.machine, segments);
        files.Update (guest.rig.target);

        for (const PascalLoadedSegment & segment : segments)
        {
            const PascalCodeImage * file = files.FindSegment (segment.code.number, segment.code.hash);

            Logger::WriteMessage (std::format ("{} segment {} at {:04X} from {}\n", system.GetText(), segment.code.number, segment.last,
                                               (file != nullptr) ? file->GetId().file : "?").c_str());
            known += (file != nullptr && file->GetId().file == "SYSTEM.STARTUP") ? 1 : 0;
        }

        Assert::AreEqual (1, known, L"the program's segment is matched to its file");
        Assert::IsTrue   (segments.size() > 1, L"the operating system's segments are loaded too");
    }

    TEST_METHOD (TheRunningProgramIsFoundOnPascal10)     { CheckProgramIsFound (s_kPascalSystems[0]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal11)     { CheckProgramIsFound (s_kPascalSystems[1]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal12)     { CheckProgramIsFound (s_kPascalSystems[2]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal12128K) { CheckProgramIsFound (s_kPascalSystems[3]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal13)     { CheckProgramIsFound (s_kPascalSystems[4]); }
    TEST_METHOD (TheRunningProgramIsFoundOnPascal13128K) { CheckProgramIsFound (s_kPascalSystems[5]); }
};
