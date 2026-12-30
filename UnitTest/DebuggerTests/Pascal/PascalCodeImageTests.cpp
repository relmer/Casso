#include "Pch.h"

#include "Core/TextEncoding.h"
#include "Debugger/Pascal/PascalCodeImage.h"
#include "DebuggerTests/Pascal/PascalImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalCodeImageTests
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalCodeImageTests)
    {
    public:

        static std::vector<BuiltSegment> MakeSegments (Byte constant)
        {
            BuiltSegment  program;
            BuiltSegment  unit;



            program.number     = 1;
            program.name       = "LOOPS";
            program.procedures = { PascalImageBuilder::MakeProcedure (0), PascalImageBuilder::MakeProcedure (1) };
            unit.number        = 22;
            unit.name          = "TOOLS";
            unit.procedures    = { PascalImageBuilder::MakeProcedure (0) };

            program.procedures[1].code[1]        = constant;
            program.procedures[1].parameterBytes = 6;
            program.procedures[1].dataBytes      = 20;

            return { program, unit };
        }

        static PascalCodeImage Read (const std::vector<Byte> & bytes)
        {
            PascalCodeImage  image;
            std::string      error;
            HRESULT          hr = PascalCodeImage::Read (bytes, image, error);



            Assert::AreEqual (S_OK, hr, TextEncoding::NarrowToWide (error).c_str());

            return image;
        }

        TEST_METHOD (Segments_and_procedures_have_their_sizes)
        {
            std::vector<BuiltSegment>    segments = MakeSegments (5);
            PascalCodeImage              image    = Read (PascalImageBuilder::MakeCodeFile (segments));
            const PascalCodeSegment    * program  = image.FindSegment (1);
            const PascalCodeProcedure  * second   = nullptr;



            Assert::AreEqual ((size_t) 2, image.GetSegments().size());
            Assert::IsNotNull (program);
            Assert::IsNotNull (image.FindSegment (22));
            Assert::IsNull    (image.FindSegment (2));
            Assert::AreEqual  (std::string ("LOOPS"), program->name);
            Assert::AreEqual  ((size_t) 2, program->procedures.size());

            second = program->FindProcedure (2);

            Assert::IsNotNull (second);
            Assert::IsNull    (program->FindProcedure (3));
            Assert::IsNull    (program->FindProcedure (0));
            Assert::IsFalse   (second->isAssembly);
            Assert::IsFalse   (second->isDamaged);
            Assert::AreEqual  (1,  second->lexLevel);
            Assert::AreEqual  (6,  second->parameterBytes);
            Assert::AreEqual  (20, second->dataBytes);
            Assert::AreEqual  (segments[0].procedures[1].code.size() - 2, second->exit - second->enter);
            Assert::AreEqual  (Byte ((int) PCodeOp::Sldl), program->bytes[second->enter]);
        }

        TEST_METHOD (An_assembly_procedure_is_not_in_the_hash)
        {
            std::vector<BuiltSegment>  segments = MakeSegments (5);
            std::vector<BuiltSegment>  moved;
            BuiltProcedure             assembly;
            PascalCodeImage            image;
            PascalCodeImage            other;



            assembly.isAssembly = true;
            assembly.code       = { 0xAD, 0x00, 0x20, 0x60 };
            segments[0].procedures.push_back (assembly);
            moved                               = segments;
            moved[0].procedures[2].code[2]      = 0x44;

            image = Read (PascalImageBuilder::MakeCodeFile (segments));
            other = Read (PascalImageBuilder::MakeCodeFile (moved));

            Assert::IsTrue   (image.FindSegment (1)->FindProcedure (3)->isAssembly);
            Assert::AreEqual (image.FindSegment (1)->hash, other.FindSegment (1)->hash);
            Assert::IsTrue   (image.GetId() == other.GetId());
        }

        TEST_METHOD (The_hash_is_of_the_code_and_not_of_the_file_name)
        {
            PascalCodeImage  image   = Read (PascalImageBuilder::MakeCodeFile (MakeSegments (5)));
            PascalCodeImage  renamed = Read (PascalImageBuilder::MakeCodeFile (MakeSegments (5)));
            PascalCodeImage  changed = Read (PascalImageBuilder::MakeCodeFile (MakeSegments (6)));



            image.SetSource   ("WORK", "A.CODE");
            renamed.SetSource ("PLAY", "B.CODE");

            Assert::IsFalse  (image.GetId().IsEmpty());
            Assert::IsTrue   (image.GetId() == renamed.GetId());
            Assert::IsFalse  (image.GetId() == changed.GetId());
            Assert::AreEqual (image.FindSegment (22)->hash, changed.FindSegment (22)->hash, L"the unit is the same code");
        }

        TEST_METHOD (A_truncated_file_is_an_error)
        {
            std::vector<Byte>  bytes = PascalImageBuilder::MakeCodeFile (MakeSegments (5));
            PascalCodeImage    image;
            std::string        error;



            for (size_t size : { (size_t) 0, (size_t) 100, (size_t) 512, (size_t) 520 })
            {
                HRESULT  hr = S_OK;

                error.clear();
                hr = PascalCodeImage::Read (std::span (bytes).first (size), image, error);
                Assert::IsTrue  (FAILED (hr));
                Assert::IsFalse (error.empty());
                Assert::IsFalse (PascalCodeImage::IsCodeFile (std::span (bytes).first (size)));
            }

            Assert::IsTrue (PascalCodeImage::IsCodeFile (bytes));
        }

        TEST_METHOD (Damaged_bytes_never_read_outside_the_segment)
        {
            std::vector<Byte>  bytes   = PascalImageBuilder::MakeSegment (MakeSegments (5)[0]);
            int                damaged = 0;



            for (size_t at = 0; at < bytes.size(); at++)
            {
                for (Byte value : { (Byte) 0, (Byte) 0x7F, (Byte) 0xFF })
                {
                    std::vector<Byte>  changed = bytes;
                    PascalCodeSegment  segment;

                    changed[at] = value;

                    if (!PascalCodeImage::TryReadSegment (changed, segment))
                    {
                        damaged++;
                        continue;
                    }

                    for (const PascalCodeProcedure & procedure : segment.procedures)
                    {
                        damaged += procedure.isDamaged ? 1 : 0;
                        Assert::IsTrue (!procedure.isPresent || procedure.isDamaged || procedure.end <= changed.size());
                    }
                }
            }

            Assert::IsTrue (damaged > 0);
        }
    };
}
