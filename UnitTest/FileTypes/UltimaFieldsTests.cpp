#include "Pch.h"
#include "../EhmTestHelper.h"
#include "Machines/Apple2/Common/UltimaFields.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;
using namespace UnitTestHelpers;





////////////////////////////////////////////////////////////////////////////////
//
//  UltimaFieldsTests
//
//  Each field is in the middle of a buffer whose other bytes are $A5, so a
//  write outside of the field changes one of them.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (UltimaFieldsTests)
{
public:

    using Encoding = UltimaField::Encoding;

    static constexpr Byte    kFill        = 0xA5;
    static constexpr size_t  kBufferBytes = 16;
    static constexpr size_t  kOffset      = 6;


    static UltimaField MakeField (Encoding encoding, int bit = 0)
    {
        UltimaField  field;

        field.encoding    = encoding;
        field.offset      = kOffset;
        field.bit         = bit;
        field.isConfirmed = true;

        return field;
    }


    static std::vector<Byte> MakeBuffer (std::initializer_list<Byte> bytes)
    {
        std::vector<Byte>  buffer (kBufferBytes, kFill);

        std::copy (bytes.begin(), bytes.end(), buffer.begin() + kOffset);

        return buffer;
    }


    //  The bytes are read as the value, and the value is written as the bytes
    //  with every other byte of the buffer as it was.
    static void AssertStored (const UltimaField & field, std::initializer_list<Byte> bytes, int64_t value)
    {
        std::vector<Byte>  expected = MakeBuffer (bytes);
        std::vector<Byte>  buffer   (kBufferBytes, kFill);
        int64_t            read     = -1;

        AssertSucceeded  (UltimaFields::Read (expected, field, read));
        Assert::AreEqual (value, read);

        AssertSucceeded (UltimaFields::Write (buffer, field, value));
        Assert::IsTrue  (buffer == expected, std::format (L"the bytes of {}", value).c_str());

        AssertSucceeded  (UltimaFields::Read (buffer, field, read));
        Assert::AreEqual (value, read);
    }


    //  Each value fails, and the buffer is as it was.
    static void AssertCannotStore (const UltimaField & field, std::initializer_list<int64_t> values)
    {
        const std::vector<Byte>  before (kBufferBytes, kFill);
        std::vector<Byte>        buffer = before;

        for (int64_t value : values)
        {
            Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW), UltimaFields::Write (buffer, field, value), std::to_wstring (value).c_str());
            Assert::IsTrue   (buffer == before);
        }
    }


    TEST_METHOD (AByteIs0To255)
    {
        UltimaField  field = MakeField (Encoding::Byte);

        AssertStored      (field, { 0x00 }, 0);
        AssertStored      (field, { 0x7B }, 123);
        AssertStored      (field, { 0xFF }, 255);
        AssertCannotStore (field, { -1, 256 });
    }


    TEST_METHOD (AWordHasItsLowByteFirst)
    {
        UltimaField  field = MakeField (Encoding::Word);

        AssertStored      (field, { 0x00, 0x00 }, 0);
        AssertStored      (field, { 0x0F, 0x27 }, 9999);
        AssertStored      (field, { 0xFF, 0xFF }, 65535);
        AssertCannotStore (field, { -1, 65536 });
    }


    TEST_METHOD (OneByteOfBcdIs0To99)
    {
        UltimaField  field = MakeField (Encoding::Bcd1);

        AssertStored      (field, { 0x00 }, 0);
        AssertStored      (field, { 0x42 }, 42);
        AssertStored      (field, { 0x99 }, 99);
        AssertCannotStore (field, { -1, 100 });
    }


    TEST_METHOD (TwoBytesOfBcdHaveTheHighByteFirst)
    {
        UltimaField  field = MakeField (Encoding::Bcd2);

        AssertStored      (field, { 0x00, 0x00 }, 0);
        AssertStored      (field, { 0x01, 0x23 }, 123);
        AssertStored      (field, { 0x40, 0x07 }, 4007);
        AssertStored      (field, { 0x99, 0x99 }, 9999);
        AssertCannotStore (field, { -1, 10000 });
    }


    //  The value is the one the save decoders display for the same bytes.
    TEST_METHOD (InvalidBcdFailsWithTheValueThePreviewDisplays)
    {
        int64_t  value = -1;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), UltimaFields::Read (MakeBuffer ({ 0x1A }), MakeField (Encoding::Bcd1), value));
        Assert::AreEqual ((int64_t) 20, value);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), UltimaFields::Read (MakeBuffer ({ 0xF0 }), MakeField (Encoding::Bcd1), value));
        Assert::AreEqual ((int64_t) 150, value);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), UltimaFields::Read (MakeBuffer ({ 0x0A, 0x05 }), MakeField (Encoding::Bcd2), value));
        Assert::AreEqual ((int64_t) 1005, value);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), UltimaFields::Read (MakeBuffer ({ 0x01, 0xFF }), MakeField (Encoding::Bcd2), value));
        Assert::AreEqual ((int64_t) 265, value);
    }


    TEST_METHOD (AFloatIsAWholeNumber)
    {
        UltimaField  field = MakeField (Encoding::Float);

        AssertStored      (field, { 0x00, 0x00, 0x00, 0x00, 0x00 }, 0);
        AssertStored      (field, { 0x81, 0x00, 0x00, 0x00, 0x00 }, 1);
        AssertStored      (field, { 0x91, 0x43, 0x4F, 0x80, 0x00 }, 99999);
        AssertStored      (field, { 0xA0, 0x7F, 0xFF, 0xFF, 0xFF }, 4294967295);
        AssertCannotStore (field, { -1, 4294967296 });
    }


    //  96.5 on the disk is 96, as on the game's screen.
    TEST_METHOD (TheFractionOfAFloatIsDropped)
    {
        int64_t  value = -1;

        AssertSucceeded  (UltimaFields::Read (MakeBuffer ({ 0x87, 0x41, 0x00, 0x00, 0x00 }), MakeField (Encoding::Float), value));
        Assert::AreEqual ((int64_t) 96, value);
    }


    TEST_METHOD (AFloatTooLargeForAWholeNumberFails)
    {
        int64_t  value = -1;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA), UltimaFields::Read (MakeBuffer ({ 0xFF, 0x7F, 0xFF, 0xFF, 0xFF }), MakeField (Encoding::Float), value));
        Assert::AreEqual ((int64_t) 0, value);
    }


    TEST_METHOD (ALetterHasItsHighBitSet)
    {
        UltimaField  field = MakeField (Encoding::Letter);

        AssertStored      (field, { 0xC7 }, 'G');
        AssertStored      (field, { 0xC4 }, 'D');
        AssertCannotStore (field, { -1, 0x80, 0xC7 });
    }


    TEST_METHOD (ABitIsWrittenWithoutTheRestOfItsByte)
    {
        constexpr int  kBits = 8;

        for (int bit = 0; bit < kBits; bit++)
        {
            for (Byte start : { (Byte) 0x00, (Byte) 0xFF, kFill })
            {
                UltimaField        field  = MakeField (Encoding::Bit, bit);
                Byte               mask   = (Byte) (1 << bit);
                std::vector<Byte>  buffer = MakeBuffer ({ start });
                int64_t            value  = -1;

                AssertSucceeded  (UltimaFields::Read (buffer, field, value));
                Assert::AreEqual ((int64_t) ((start & mask) != 0), value);

                AssertSucceeded (UltimaFields::Write (buffer, field, 1));
                Assert::IsTrue  (buffer == MakeBuffer ({ (Byte) (start | mask) }));
                AssertSucceeded  (UltimaFields::Read (buffer, field, value));
                Assert::AreEqual ((int64_t) 1, value);

                AssertSucceeded (UltimaFields::Write (buffer, field, 0));
                Assert::IsTrue  (buffer == MakeBuffer ({ (Byte) (start & ~mask) }));
                AssertSucceeded  (UltimaFields::Read (buffer, field, value));
                Assert::AreEqual ((int64_t) 0, value);
            }
        }

        AssertCannotStore (MakeField (Encoding::Bit, 3), { -1, 2 });
    }


    TEST_METHOD (ABitNumberPastItsByteFails)
    {
        std::vector<Byte>  before = MakeBuffer ({});
        std::vector<Byte>  buffer = before;
        int64_t            value  = -1;

        for (int bit : { -1, 8 })
        {
            ExpectedEhmAssert  expect;

            Assert::AreEqual (E_INVALIDARG, UltimaFields::Read  (buffer, MakeField (Encoding::Bit, bit), value));
            Assert::AreEqual (E_INVALIDARG, UltimaFields::Write (buffer, MakeField (Encoding::Bit, bit), 1));
            expect.RequireCount (2);
        }

        Assert::IsTrue (buffer == before);
    }


    TEST_METHOD (AnIndexIsOneByte)
    {
        UltimaField  field = MakeField (Encoding::Index);

        AssertStored      (field, { 0x00 }, 0);
        AssertStored      (field, { 0x0F }, 15);
        AssertStored      (field, { 0xFF }, 255);
        AssertCannotStore (field, { -1, 256 });
    }


    TEST_METHOD (AFieldPastTheBufferFails)
    {
        const std::pair<Encoding, size_t>  kSizes[] = { { Encoding::Byte,   1 }, { Encoding::Word, 2 }, { Encoding::Bcd1, 1 }, { Encoding::Bcd2,  2 },
                                                        { Encoding::Float,  5 }, { Encoding::Letter, 1 }, { Encoding::Bit, 1 }, { Encoding::Index, 1 } };
        const std::vector<Byte>            before   (kBufferBytes, 0);

        for (const auto & [encoding, bytes] : kSizes)
        {
            UltimaField        field  = MakeField (encoding);
            std::vector<Byte>  buffer = before;
            int64_t            value  = -1;

            field.offset = kBufferBytes - bytes;
            AssertSucceeded (UltimaFields::Read  (buffer, field, value));
            AssertSucceeded (UltimaFields::Write (buffer, field, 0));

            for (size_t offset : { kBufferBytes - bytes + 1, kBufferBytes, SIZE_MAX })
            {
                field.offset = offset;
                buffer       = before;

                Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF), UltimaFields::Read  (buffer, field, value));
                Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF), UltimaFields::Write (buffer, field, 1));
                Assert::IsTrue   (buffer == before);
            }
        }
    }


    TEST_METHOD (AnUnconfirmedFieldIsReadAndNotWritten)
    {
        std::vector<Byte>  before = MakeBuffer ({ 0x42 });
        std::vector<Byte>  buffer = before;
        UltimaField        field  = MakeField (Encoding::Bcd1);
        int64_t            value  = -1;

        field.isConfirmed = false;

        AssertSucceeded  (UltimaFields::Read (buffer, field, value));
        Assert::AreEqual ((int64_t) 42, value);

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED), UltimaFields::Write (buffer, field, 7));
        Assert::IsTrue   (buffer == before);
    }


    static UltimaField MakeText (Encoding encoding)
    {
        UltimaField  field = MakeField (encoding);

        field.id        = UltimaField::Id::Name;
        field.textBytes = 6;
        field.most      = 5;

        return field;
    }


    //  The bytes are read as the text, and the text is written as the bytes
    //  over a field of $A5.
    static void AssertTextStored (const UltimaField & field, std::initializer_list<Byte> bytes, const std::wstring & text)
    {
        std::vector<Byte>  expected = MakeBuffer (bytes);
        std::vector<Byte>  buffer   (kBufferBytes, kFill);
        std::wstring       read;

        AssertSucceeded  (UltimaFields::ReadText (expected, field, read));
        Assert::AreEqual (text, read);

        AssertSucceeded (UltimaFields::WriteText (buffer, field, text));
        Assert::IsTrue  (buffer == expected, text.c_str());
    }


    TEST_METHOD (TextHasZerosAfterItsLastCharacter)
    {
        AssertTextStored (MakeText (Encoding::Text),        { 'B',  'o',  'b',  0,    0,    0    }, L"Bob");
        AssertTextStored (MakeText (Encoding::HighText),    { 0xD2, 0xCF, 0xC2, 0,    0,    0    }, L"ROB");
        AssertTextStored (MakeText (Encoding::HighTextEnd), { 0xD2, 0xCF, 0x42, 0,    0,    0    }, L"ROB");
        AssertTextStored (MakeText (Encoding::Text),        { 'A',  'B',  'C',  'D',  'E',  'F'  }, L"ABCDEF");
        AssertTextStored (MakeText (Encoding::HighTextEnd), { 0xC1, 0xC2, 0xC3, 0xC4, 0xC5, 0x46 }, L"ABCDEF");
    }


    TEST_METHOD (BytesAfterTheEndOfTextAreNotRead)
    {
        std::wstring  text;

        AssertSucceeded  (UltimaFields::ReadText (MakeBuffer ({ 0xD2, 0x00, 0xC2 }), MakeText (Encoding::HighText), text));
        Assert::AreEqual (std::wstring (L"R"), text);

        AssertSucceeded  (UltimaFields::ReadText (MakeBuffer ({ 0xD2, 0x4F, 0xD8 }), MakeText (Encoding::HighTextEnd), text));
        Assert::AreEqual (std::wstring (L"RO"), text);
    }


    TEST_METHOD (TextThatCannotBeStoredIsNotWritten)
    {
        const std::vector<Byte>  before (kBufferBytes, kFill);
        std::vector<Byte>        buffer      = before;
        UltimaField              field       = MakeText (Encoding::HighText);
        UltimaField              unconfirmed = field;
        UltimaField              pastEnd     = field;

        unconfirmed.isConfirmed = false;
        pastEnd.offset          = kBufferBytes - 5;

        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_ARITHMETIC_OVERFLOW),  UltimaFields::WriteText (buffer, field,       L"SEVENTH"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_INVALID_DATA),         UltimaFields::WriteText (buffer, field,       L"R\u00D6B"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_NOT_SUPPORTED),        UltimaFields::WriteText (buffer, unconfirmed, L"ROB"));
        Assert::AreEqual (HRESULT_FROM_WIN32 (ERROR_HANDLE_EOF),           UltimaFields::WriteText (buffer, pastEnd,     L"ROB"));
        Assert::IsTrue   (buffer == before);
    }


    TEST_METHOD (TextIsNotReadOrWrittenAsANumber)
    {
        std::vector<Byte>  buffer (kBufferBytes, kFill);
        int64_t            value = 0;
        ExpectedEhmAssert  expect;

        Assert::AreEqual (E_INVALIDARG, UltimaFields::Read  (buffer, MakeText (Encoding::HighText), value));
        Assert::AreEqual (E_INVALIDARG, UltimaFields::Write (buffer, MakeText (Encoding::HighText), 1));
    }


    TEST_METHOD (AMaskIsTheFieldsBitsOfAByte)
    {
        HRESULT            hr    = S_OK;
        std::vector<Byte>  bytes = { 0xFF, 0xA5 };
        int64_t            value = 0;
        UltimaField        field;



        field.encoding    = UltimaField::Encoding::Mask;
        field.offset      = 1;
        field.mask        = 0x44;
        field.isConfirmed = true;

        AssertSucceeded  (UltimaFields::Read (bytes, field, value));
        Assert::AreEqual ((int64_t) 0x04, value);

        AssertSucceeded  (UltimaFields::Write (bytes, field, 0x44));
        Assert::AreEqual (0xE5, (int) bytes[1]);

        AssertSucceeded  (UltimaFields::Write (bytes, field, 0));
        Assert::AreEqual (0xA1, (int) bytes[1]);
        Assert::AreEqual (0xFF, (int) bytes[0]);

        hr = UltimaFields::Write (bytes, field, 0x01);
        Assert::IsTrue   (FAILED (hr), L"a bit outside of the mask");
        Assert::AreEqual (0xA1, (int) bytes[1]);
    }


    TEST_METHOD (AFlagIsAWholeByte)
    {
        std::vector<Byte>  bytes = { 0xA5, 0x01, 0xA5 };
        int64_t            value = 0;
        UltimaField        field;



        field.encoding    = UltimaField::Encoding::Flag;
        field.offset      = 1;
        field.isConfirmed = true;

        AssertSucceeded  (UltimaFields::Read (bytes, field, value));
        Assert::AreEqual ((int64_t) 1, value);

        AssertSucceeded  (UltimaFields::Write (bytes, field, 1));
        Assert::IsTrue   (bytes == std::vector<Byte> { 0xA5, 0xFF, 0xA5 });

        AssertSucceeded  (UltimaFields::Write (bytes, field, 0));
        Assert::IsTrue   (bytes == std::vector<Byte> { 0xA5, 0x00, 0xA5 });
    }
};
