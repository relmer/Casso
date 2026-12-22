#include "Pch.h"

#include "Ca65Fixture.h"
#include "Ca65SubsetBoundary.h"
#include "Core/TextEncoding.h"



using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Ca65SubsetBoundaryTests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Ca65SubsetBoundaryTests
    //
    //  Constructs that need the ca65 linker, or a processor Casso does not have.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65SubsetBoundaryTests)
    {
    public:

        TEST_METHOD (EveryRowHasAnError)
        {
            static constexpr Example  kExamples[] =
            {
                { Ca65Construct::ImportedSymbol, ".import foo\n jsr foo\n",             "foo: "                 },
                { Ca65Construct::LinkerSegment,  ".segment \"HGR\"\n nop\n",            ".segment \"HGR\": "    },
                { Ca65Construct::LinkerTable,    "x1: nop\n.constructor x1\n",          ".constructor: "        },
                { Ca65Construct::ForcedImport,   ".forceimport foo\n",                  ".forceimport: "        },
                { Ca65Construct::BankNumber,     "x1: .byte .bank(x1)\n",               ".bank: "               },
                { Ca65Construct::Processor,      ".setcpu \"65816\"\n xce\n",           ".setcpu \"65816\": "   },
                { Ca65Construct::RegisterWidth,  ".a16\n",                              ".a16: "                },
                { Ca65Construct::MacroPackage,   ".macpack cbm\n",                      ".macpack cbm: "        },
            };
            size_t  count = 0;



            for (const Ca65BoundaryRow & row : Ca65SubsetBoundary::GetRows())
            {
                for (const Example & example : kExamples)
                {
                    if (example.construct == row.construct)
                    {
                        CheckExample (example, row);
                        count++;
                    }
                }
            }

            Assert::AreEqual (std::size (kExamples), count);
            Assert::AreEqual (Ca65SubsetBoundary::GetRows().size(), count);
        }



        TEST_METHOD (LinkerRowsLinkToTheLinkerIssue)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (".import foo\n jsr foo\n");



            Assert::AreEqual ((size_t) 1, result.errors.size());
            Assert::AreEqual (std::string ("foo: a symbol defined in another module is not supported (GitHub issue #112). "
                                           "Define the symbol in this source, or include the file that defines it."),
                              result.errors[0].message);
        }



        TEST_METHOD (OneRunReportsEveryUnsupportedConstruct)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (".import foo, bar\n jsr foo\n jsr bar\n.segment \"ONCE\"\n jmp foo\n");



            Assert::AreEqual ((size_t) 4, result.errors.size(), TextEncoding::Utf8ToWide (Ca65Fixture::FormatErrors (result)).c_str());
        }



        //  Its instructions are unknown, so errors about them would mislead.
        TEST_METHOD (AnUnsupportedProcessorHasOneError)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (".p816\n rep #$30\n lda [$12],y\n.a16\n");



            Assert::AreEqual ((size_t) 1, result.errors.size(), TextEncoding::Utf8ToWide (Ca65Fixture::FormatErrors (result)).c_str());
        }



        TEST_METHOD (SkippedSourceHasNoErrors)
        {
            Ca65Fixture::AssertBytes (".if 0\n.segment \"HGR\"\n.setcpu \"65816\"\n.endif\n rts\n", "60");
        }

    private:
        struct Example
        {
            Ca65Construct    construct;
            const char     * source;
            const char     * start;
        };



        static void CheckExample (const Example & example, const Ca65BoundaryRow & row)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (example.source);
            std::wstring    errors = TextEncoding::Utf8ToWide (Ca65Fixture::FormatErrors (result));



            Assert::AreEqual ((size_t) 1, result.errors.size(), errors.c_str());
            Assert::IsTrue   (result.errors[0].kind == DiagnosticKind::SubsetBoundary, errors.c_str());
            Assert::IsTrue   (result.errors[0].message.starts_with (example.start), errors.c_str());
            Assert::IsTrue   (result.errors[0].message.find (row.advice) != std::string::npos, errors.c_str());
        }
    };
}
