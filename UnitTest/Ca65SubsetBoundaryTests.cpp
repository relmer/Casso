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
    //  Constructs that Casso does not support, such as a processor it does not have.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Ca65SubsetBoundaryTests)
    {
    public:

        TEST_METHOD (EveryRowHasAnError)
        {
            static constexpr Example  kExamples[] =
            {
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



        TEST_METHOD (OneRunReportsEveryUnsupportedConstruct)
        {
            AssemblyResult  result = Ca65Fixture::Assemble (".macpack cbm\n nop\n.a16\n.macpack longbranch\n.setcpu \"65816\"\n");



            Assert::AreEqual ((size_t) 3, result.errors.size(), TextEncoding::Utf8ToWide (Ca65Fixture::FormatErrors (result)).c_str());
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
