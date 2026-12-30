#include "Pch.h"

#include "Debugger/BreakpointTable.h"
#include "Debugger/Pascal/PascalBreakSpec.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalBreakpointTests
//
//  The text of a Pascal breakpoint, and its entry in the table.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalBreakpointTests)
    {
    public:

        static PascalBreakSpec Parse (const std::string & text)
        {
            PascalBreakSpec  spec;
            std::string      error;



            Assert::IsTrue (PascalBreakSpec::TryParse (text, spec, error), TextEncoding::NarrowToWide (text).c_str());

            return spec;
        }

        TEST_METHOD (Each_form_is_parsed)
        {
            PascalBreakSpec  code   = Parse ("1.3+14");
            PascalBreakSpec  entry  = Parse ("demo.3");
            PascalBreakSpec  line   = Parse ("DEMO.TEXT:12");
            PascalBreakSpec  change = Parse ("CHANGE rec.name");
            PascalBreakSpec  error  = Parse ("ERROR 5");



            Assert::IsTrue   (code.kind == PascalBreakSpec::Kind::Code);
            Assert::IsTrue   (code.hasPosition);
            Assert::AreEqual (1,  code.position.segment);
            Assert::AreEqual (3,  code.position.procedure);
            Assert::AreEqual (14, code.position.offset);

            Assert::AreEqual (std::string ("DEMO"), entry.segmentName);
            Assert::AreEqual (0, entry.position.offset);

            Assert::IsTrue   (line.kind == PascalBreakSpec::Kind::Line);
            Assert::AreEqual (std::string ("DEMO.TEXT"), line.file);
            Assert::AreEqual (12, line.line);

            Assert::IsTrue   (change.kind == PascalBreakSpec::Kind::Change);
            Assert::AreEqual (std::string ("rec.name"), change.expression);

            Assert::IsTrue   (error.kind == PascalBreakSpec::Kind::Error);
            Assert::AreEqual (5, error.error.value_or (-1));
            Assert::IsFalse  (Parse ("ERROR").error.has_value());
        }

        TEST_METHOD (The_text_of_each_form_sets_the_same_breakpoint)
        {
            std::vector<PascalBreakSpec>  specs = { Parse ("1.3+14"), Parse ("1.3"), Parse ("DEMO.TEXT:12"), Parse ("CHANGE a[3]"), Parse ("CHANGE ch in ['a'..'z'] AT 1.2"), Parse ("ERROR"), Parse ("ERROR 5") };



            specs[0].position.segmentHash = "0123456789abcdef";
            specs[2].hasPosition          = true;
            specs[2].position             = specs[0].position;

            for (const PascalBreakSpec & spec : specs)
            {
                std::string  text = spec.Format();

                Assert::IsTrue (spec == Parse (text), TextEncoding::NarrowToWide (text).c_str());
            }
        }

        TEST_METHOD (A_change_has_the_procedure_of_its_variable)
        {
            PascalBreakSpec  spec = Parse ("CHANGE a in [1..3] AT 7.2 IN 0123456789abcdef");



            Assert::AreEqual (std::string ("a in [1..3]"), spec.expression);
            Assert::AreEqual (7, spec.position.segment);
            Assert::AreEqual (2, spec.position.procedure);
            Assert::AreEqual (std::string ("0123456789abcdef"), spec.position.segmentHash);
            Assert::IsTrue   (spec == Parse (spec.Format()));
        }

        TEST_METHOD (Bad_text_has_an_error)
        {
            const char  * kTexts[] = { "", "1", "1.", "1.3+", "1.3+x", "DEMO.TEXT:0", "DEMO.TEXT:x", "CHANGE", "CHANGE x AT y", "ERROR x", "1.3 14" };



            for (const char * text : kTexts)
            {
                PascalBreakSpec  spec;
                std::string      error;

                Assert::IsFalse (PascalBreakSpec::TryParse (text, spec, error), std::wstring (text, text + strlen (text)).c_str());
                Assert::IsFalse (error.empty());
            }
        }

        TEST_METHOD (Each_kind_has_its_entry_in_the_table)
        {
            std::pair<const char *, BreakpointKind>  kKinds[] = { { "1.3", BreakpointKind::PascalCode }, { "A.TEXT:2", BreakpointKind::PascalLine },
                                                                  { "CHANGE x", BreakpointKind::PascalChange }, { "ERROR", BreakpointKind::PascalError } };
            int                                      nextId   = 0;
            BreakpointTable                          table (nextId);



            for (const auto & [text, kind] : kKinds)
            {
                Breakpoint  entry;
                int         id = table.AddPascal (Parse (text));

                Assert::IsTrue (table.TryFind (id, entry));
                Assert::IsTrue (entry.kind == kind);
                Assert::IsTrue (entry.IsPascal());
                Assert::IsTrue (entry.enabled);
            }
        }
    };
}
