#include "Pch.h"

#include "Cc65/Cc65ByteReader.h"
#include "Cc65/Cc65ByteWriter.h"
#include "Cc65/Cc65ExprCodec.h"
#include "Cc65/Cc65ObjectReader.h"
#include "Cc65/Cc65ObjectWriter.h"
#include "Cc65SampleObjects.h"
#include "Core/TextEncoding.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





namespace Cc65Tests
{
    ////////////////////////////////////////////////////////////////////////////////
    //
    //  Cc65ObjectTests
    //
    //  cc65 object files are read and written back with the same bytes, and a
    //  damaged file is an error.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (Cc65ObjectTests)
    {
    public:

        TEST_METHOD (VariableLengthNumbersRoundTrip)
        {
            const uint32_t  kValues[] = { 0, 1, 0x7F, 0x80, 0x3FFF, 0x4000, 0x12345678, 0xFFFFFFFF };
            Cc65ByteWriter  writer;



            for (uint32_t value : kValues)
            {
                writer.WriteVar (value);
            }

            Cc65ByteReader  reader (writer.GetBytes());

            for (uint32_t value : kValues)
            {
                Assert::AreEqual (value, reader.ReadVar());
            }

            Assert::IsFalse (reader.HasFailed());
            Assert::AreEqual ((size_t) 0, reader.GetRemaining());
        }



        TEST_METHOD (ASmallNumberIsOneByte)
        {
            Cc65ByteWriter  writer;



            writer.WriteVar (0x7F);
            writer.WriteVar (0x80);

            Assert::IsTrue (std::vector<Byte> { 0x7F, 0x80, 0x01 } == writer.GetBytes());
        }



        TEST_METHOD (AReadPastTheEndFails)
        {
            const Byte      kBytes[] = { 0x01 };
            Cc65ByteReader  reader (kBytes);



            reader.Read32();

            Assert::IsTrue (reader.HasFailed());
        }



        TEST_METHOD (ANumberThatNeverEndsFails)
        {
            const Byte      kBytes[] = { 0x80, 0x80, 0x80, 0x80, 0x80, 0x80, 0x01 };
            Cc65ByteReader  reader (kBytes);



            reader.ReadVar();

            Assert::IsTrue (reader.HasFailed());
        }



        TEST_METHOD (AStringLongerThanTheFileFails)
        {
            const Byte      kBytes[] = { 0x05, 'A', 'B' };
            Cc65ByteReader  reader (kBytes);



            Assert::IsTrue (reader.ReadString().empty());
            Assert::IsTrue (reader.HasFailed());
        }



        TEST_METHOD (AnExpressionRoundTrips)
        {
            //  (import 3 + 5), with a null right operand under a unary node.
            const Byte      kBytes[] = { 0x01, 0x82, 0x03, 0x41, 0x81, 0x05, 0x00, 0x00, 0x00, 0x00 };
            Cc65ByteReader  reader (kBytes);
            Cc65ByteWriter  writer;
            Cc65Object      object;
            int32_t         root = Cc65ExprCodec::Read (reader, object);



            Assert::IsFalse (reader.HasFailed());
            Assert::AreEqual ((size_t) 4, object.exprs.size());
            Assert::AreEqual ((Byte) 0x01, object.exprs[(size_t) root].op);

            Cc65ExprCodec::Write (writer, object, root);

            Assert::IsTrue (std::vector<Byte> (std::begin (kBytes), std::end (kBytes)) == writer.GetBytes());
        }



        TEST_METHOD (AnExpressionThatIsTooDeepFails)
        {
            std::vector<Byte>  bytes (5000, (Byte) 0x41);
            Cc65ByteReader     reader (bytes);
            Cc65Object         object;



            Assert::AreEqual (Cc65ExprNode::kNone, Cc65ExprCodec::Read (reader, object));
            Assert::IsTrue (reader.HasFailed());
        }



        TEST_METHOD (APlainObjectIsRead)
        {
            Cc65Object   object;
            std::string  error;



            Assert::IsTrue (Cc65ObjectReader::TryRead (Cc65SampleObjects::kPlain, object, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::IsFalse (object.HasDebugInfo());
            Assert::AreEqual ((size_t) 6, object.sections.size());
            Assert::AreEqual (std::string ("CODE"), object.GetString (object.sections[0].name));
            Assert::AreEqual ((uint32_t) 15, object.sections[0].size);
            Assert::AreEqual ((size_t) 1, object.imports.size());
            Assert::AreEqual (std::string ("cout"), object.GetString (object.imports[0].name));
            Assert::AreEqual ((size_t) 1, object.exports.size());
            Assert::AreEqual (std::string ("start"), object.GetString (object.exports[0].name));
            Assert::AreEqual (std::string ("plain.s"), object.GetString (object.files[0].name));
        }



        TEST_METHOD (AnObjectWithDebugInfoIsRead)
        {
            Cc65Object   object;
            std::string  error;



            Assert::IsTrue (Cc65ObjectReader::TryRead (Cc65SampleObjects::kFull, object, error), TextEncoding::NarrowToWide (error).c_str());
            Assert::IsTrue (object.HasDebugInfo());
            Assert::AreEqual ((size_t) 3, object.imports.size());
            Assert::AreEqual (Cc65Format::kAddressZeroPage, object.imports[2].addressSize);
            Assert::AreEqual ((size_t) 4, object.exports.size());
            Assert::AreEqual (std::string ("init"), object.GetString (object.exports[0].name));
            Assert::AreEqual ((size_t) 1, object.exports[0].condes.size());
            Assert::AreEqual (std::string ("limit"), object.GetString (object.exports[2].name));
            Assert::AreEqual ((uint32_t) 0x1234, object.exports[2].value);
            Assert::AreEqual ((uint32_t) 4, object.sections[1].alignment);
            Assert::AreEqual ((size_t) 2, object.scopes.size());
            Assert::AreEqual (std::string ("start"), object.GetString (object.scopes[1].name));
            //  The `jmp (table + 2)` has an assertion too, for the page boundary.
            Assert::AreEqual ((size_t) 2, object.assertions.size());
            Assert::AreEqual (std::string ("too big"), object.GetString (object.assertions[1].message));
            Assert::IsFalse (object.debugSymbols.empty());
            Assert::IsFalse (object.spans.empty());
        }



        TEST_METHOD (AnObjectIsWrittenBackWithTheSameBytes)
        {
            AssertRoundTrip (Cc65SampleObjects::kPlain);
            AssertRoundTrip (Cc65SampleObjects::kFull);
        }



        TEST_METHOD (AFileThatIsNotAnObjectIsAnError)
        {
            std::vector<Byte>  bytes (std::begin (Cc65SampleObjects::kPlain), std::end (Cc65SampleObjects::kPlain));
            Cc65Object         object;
            std::string        error;



            bytes[0] ^= 0xFF;

            Assert::IsFalse (Cc65ObjectReader::TryRead (bytes, object, error));
            Assert::AreEqual (std::string ("The file is not a cc65 object file"), error);
        }



        TEST_METHOD (AnEmptyFileIsAnError)
        {
            Cc65Object   object;
            std::string  error;



            Assert::IsFalse (Cc65ObjectReader::TryRead ({}, object, error));
            Assert::AreEqual (std::string ("The file is not a cc65 object file"), error);
        }



        TEST_METHOD (AnotherFormatVersionIsAnError)
        {
            std::vector<Byte>  bytes (std::begin (Cc65SampleObjects::kPlain), std::end (Cc65SampleObjects::kPlain));
            Cc65Object         object;
            std::string        error;



            bytes[4] = 0x10;

            Assert::IsFalse (Cc65ObjectReader::TryRead (bytes, object, error));
            Assert::AreEqual (std::string ("The object file has format version 16, and Casso reads version 17"), error);
        }



        TEST_METHOD (ATruncatedObjectIsAnError)
        {
            std::span<const Byte>  whole  = Cc65SampleObjects::kFull;
            size_t                 length = 0;



            for (length = 0; length < whole.size(); length++)
            {
                Cc65Object   object;
                std::string  error;

                Assert::IsFalse (Cc65ObjectReader::TryRead (whole.first (length), object, error), std::to_wstring (length).c_str());
                Assert::IsFalse (error.empty());
            }
        }



        //  The bytes of the file are changed one at a time, with the changes in
        //  turn. The reader returns an object or an error, and an object it
        //  returns can be written.
        TEST_METHOD (AChangedByteNeverBreaksTheReader)
        {
            const Byte         kChanges[] = { 0x01, 0x80, 0xFF };
            std::vector<Byte>  bytes (std::begin (Cc65SampleObjects::kFull), std::end (Cc65SampleObjects::kFull));
            size_t             changed  = 0;
            size_t             accepted = 0;



            for (size_t offset : Cc65SampleObjects::GetOffsetsToDamage (Cc65SampleObjects::kFull))
            {
                Byte         change = kChanges[changed % std::size (kChanges)];
                Cc65Object   object;
                std::string  error;

                bytes[offset] ^= change;

                if (Cc65ObjectReader::TryRead (bytes, object, error))
                {
                    Assert::IsFalse (Cc65ObjectWriter::Write (object).empty());
                    accepted++;
                }
                else
                {
                    Assert::IsFalse (error.empty());
                }

                bytes[offset] ^= change;
                changed++;
            }

            Assert::IsTrue (accepted > 0 && accepted < changed);
        }

    private:

        static void AssertRoundTrip (std::span<const Byte> bytes)
        {
            Cc65Object         object;
            std::string        error;
            std::vector<Byte>  written;



            Assert::IsTrue (Cc65ObjectReader::TryRead (bytes, object, error), TextEncoding::NarrowToWide (error).c_str());

            written = Cc65ObjectWriter::Write (object);

            Assert::AreEqual (bytes.size(), written.size());
            Assert::IsTrue (std::equal (bytes.begin(), bytes.end(), written.begin()));
        }
    };
}
