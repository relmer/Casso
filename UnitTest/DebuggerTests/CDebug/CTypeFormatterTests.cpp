#include "Pch.h"

#include "Debugger/CDebug/CDebugInfo.h"
#include "Debugger/CDebug/CTypeFormatter.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  CTypeFormatterTests
//
//  Types and values formatted by type, from types built in memory, and
//  values typed for an edit turned into bytes.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (CTypeFormatterTests)
    {
    public:

        static int AddType (CDebugInfo & info, CType type)
        {
            info.types.push_back (std::move (type));
            return (int) info.types.size() - 1;
        }


        static int AddBase (CDebugInfo & info, const char * name, uint32_t size, CBaseEncoding encoding)
        {
            return AddType (info, { .kind = CType::Kind::Base, .name = name, .byteSize = size, .encoding = encoding });
        }


        static int AddWrapper (CDebugInfo & info, CType::Kind kind, int target, const char * name = "")
        {
            return AddType (info, { .kind = kind, .name = name, .byteSize = 0, .target = target });
        }


        static CValueBytes MakeBytes (std::vector<Byte> bytes)
        {
            CValueBytes  value;



            value.states.assign (bytes.size(), CByteState::Available);
            value.bytes = std::move (bytes);
            return value;
        }


        static std::string Format (const CDebugInfo & info, int type, std::vector<Byte> bytes)
        {
            CTypeFormatter::SymbolLookup  lookup = [] (Word address, std::string & name)
            {
                name = address == 0x2010 ? "bounces" : address == 0x0A00 ? "add" : "";
                return !name.empty();
            };



            return CTypeFormatter::FormatValue (info, type, MakeBytes (std::move (bytes)), lookup);
        }


        static int AddBall (CDebugInfo & info)
        {
            int    u8   = AddWrapper (info, CType::Kind::Typedef, AddBase (info, "unsigned char", 1, CBaseEncoding::UnsignedChar), "uint8_t");
            int    s8   = AddWrapper (info, CType::Kind::Typedef, AddBase (info, "signed char",   1, CBaseEncoding::SignedChar),   "int8_t");
            CType  ball = { .kind = CType::Kind::Struct, .name = "ball", .byteSize = 4 };



            ball.members = { { "x", u8, 0 }, { "y", u8, 1 }, { "dx", s8, 2 }, { "dy", s8, 3 } };
            return AddType (info, ball);
        }



        TEST_METHOD (IntegersBySizeAndSign)
        {
            CDebugInfo  info;
            int         s8  = AddBase (info, "signed char", 1, CBaseEncoding::Signed);
            int         u8  = AddBase (info, "unsigned char", 1, CBaseEncoding::Unsigned);
            int         s16 = AddBase (info, "int", 2, CBaseEncoding::Signed);
            int         u16 = AddBase (info, "unsigned int", 2, CBaseEncoding::Unsigned);



            Assert::AreEqual (std::string ("-5"),    Format (info, s8,  { 0xFB }));
            Assert::AreEqual (std::string ("200"),   Format (info, u8,  { 0xC8 }));
            Assert::AreEqual (std::string ("-2"),    Format (info, s16, { 0xFE, 0xFF }));
            Assert::AreEqual (std::string ("65534"), Format (info, u16, { 0xFE, 0xFF }));
            Assert::AreEqual (std::string ("unsigned int"), CTypeFormatter::GetTypeName (info, u16));
        }



        TEST_METHOD (CharShowsItsCodeAndCharacter)
        {
            CDebugInfo  info;
            int         ch  = AddBase (info, "char", 1, CBaseEncoding::UnsignedChar);
            int         sch = AddBase (info, "signed char", 1, CBaseEncoding::SignedChar);



            Assert::AreEqual (std::string ("65 'A'"),      Format (info, ch,  { 0x41 }));
            Assert::AreEqual (std::string ("200 '\\xC8'"), Format (info, ch,  { 0xC8 }));
            Assert::AreEqual (std::string ("-1 '\\xFF'"),  Format (info, sch, { 0xFF }));
        }



        TEST_METHOD (CharTypedefShowsAsANumber)
        {
            CDebugInfo  info;
            int         u8 = AddWrapper (info, CType::Kind::Typedef, AddBase (info, "unsigned char", 1, CBaseEncoding::UnsignedChar), "uint8_t");



            Assert::AreEqual (std::string ("65"), Format (info, u8, { 0x41 }));
            Assert::AreEqual (std::string ("uint8_t"), CTypeFormatter::GetTypeName (info, u8));
        }



        TEST_METHOD (PointerShowsAddressAndSymbol)
        {
            CDebugInfo  info;
            int         uint  = AddBase (info, "unsigned int", 2, CBaseEncoding::Unsigned);
            int         ptr   = AddType (info, { .kind = CType::Kind::Pointer, .byteSize = 2, .target = uint });
            int         cch   = AddWrapper (info, CType::Kind::Const, AddBase (info, "char", 1, CBaseEncoding::UnsignedChar));
            int         cptr  = AddType (info, { .kind = CType::Kind::Pointer, .byteSize = 2, .target = cch });



            Assert::AreEqual (std::string ("$2010 bounces"), Format (info, ptr, { 0x10, 0x20 }));
            Assert::AreEqual (std::string ("$1234"),         Format (info, ptr, { 0x34, 0x12 }));
            Assert::AreEqual (std::string ("unsigned int *"), CTypeFormatter::GetTypeName (info, ptr));
            Assert::AreEqual (std::string ("const char *"),   CTypeFormatter::GetTypeName (info, cptr));
        }



        TEST_METHOD (FunctionPointerShowsTheFunctionsName)
        {
            CDebugInfo  info;
            int         sint = AddBase (info, "int", 2, CBaseEncoding::Signed);
            CType       fn   = { .kind = CType::Kind::Function, .target = sint };
            int         fnId = -1;
            int         ptr  = -1;
            int         op   = -1;



            fn.parameterTypes = { sint, sint };
            fnId = AddType (info, fn);
            ptr  = AddType (info, { .kind = CType::Kind::Pointer, .byteSize = 2, .target = fnId });
            op   = AddWrapper (info, CType::Kind::Typedef, ptr, "binaryOp");

            Assert::AreEqual (std::string ("$0A00 add"),         Format (info, op, { 0x00, 0x0A }));
            Assert::AreEqual (std::string ("int (*)(int, int)"), CTypeFormatter::GetTypeName (info, ptr));
            Assert::AreEqual (std::string ("binaryOp"),          CTypeFormatter::GetTypeName (info, op));
        }



        TEST_METHOD (EnumByEnumeratorOrNumber)
        {
            CDebugInfo  info;
            CType       color = { .kind = CType::Kind::Enum, .name = "color", .byteSize = 1 };
            int         id    = -1;



            color.enumerators = { { "RED", 0 }, { "GREEN", 1 }, { "BLUE", 2 } };
            id = AddType (info, color);

            Assert::AreEqual (std::string ("BLUE"),       Format (info, id, { 2 }));
            Assert::AreEqual (std::string ("7"),          Format (info, id, { 7 }));
            Assert::AreEqual (std::string ("enum color"), CTypeFormatter::GetTypeName (info, id));
        }



        TEST_METHOD (BitFieldsReadTheirBits)
        {
            CDebugInfo  info;
            int         u8     = AddBase (info, "unsigned char", 1, CBaseEncoding::Unsigned);
            CMember     low    = { "on",    u8, 0, 0, 1 };
            CMember     middle = { "mode",  u8, 0, 1, 3 };
            CMember     high   = { "level", u8, 0, 4, 4 };
            CValueBytes storage = MakeBytes ({ 0x5B });     // 0101 101 1



            Assert::AreEqual (std::string ("1"), CTypeFormatter::FormatBitField (info, low,    storage));
            Assert::AreEqual (std::string ("5"), CTypeFormatter::FormatBitField (info, middle, storage));
            Assert::AreEqual (std::string ("5"), CTypeFormatter::FormatBitField (info, high,   storage));
        }



        TEST_METHOD (StructSummaryListsItsMembers)
        {
            CDebugInfo   info;
            int          ball  = AddBall (info);
            int          ptr   = AddType (info, { .kind = CType::Kind::Pointer, .byteSize = 2, .target = ball });
            CValueBytes  value = MakeBytes ({ 5, 3, 0xFF, 1 });



            Assert::AreEqual (std::string ("{x=5, y=3, dx=-1, dy=1}"), Format (info, ball, { 5, 3, 0xFF, 1 }));
            Assert::AreEqual (std::string ("struct ball *"), CTypeFormatter::GetTypeName (info, ptr));

            value.states[1] = CByteState::OptimizedOut;
            Assert::AreEqual (std::string ("{x=5, y=<optimized out>, dx=-1, dy=1}"), CTypeFormatter::FormatValue (info, ball, value, nullptr));
            Assert::IsTrue (CTypeFormatter::IsExpandable (info, ball));
            Assert::IsTrue (CTypeFormatter::IsExpandable (info, ptr));
        }



        TEST_METHOD (UnionSummaryListsItsMembers)
        {
            CDebugInfo  info;
            int         u16  = AddBase (info, "unsigned int", 2, CBaseEncoding::Unsigned);
            int         u8   = AddBase (info, "unsigned char", 1, CBaseEncoding::Unsigned);
            CType       word = { .kind = CType::Kind::Union, .name = "word", .byteSize = 2 };
            int         id   = -1;



            word.members = { { "w", u16, 0 }, { "lo", u8, 0 } };
            id = AddType (info, word);

            Assert::AreEqual (std::string ("{w=4660, lo=52}"), Format (info, id, { 0x34, 0x12 }));
            Assert::AreEqual (std::string ("union word"),      CTypeFormatter::GetTypeName (info, id));
        }



        TEST_METHOD (ArraySummaryListsItsElements)
        {
            CDebugInfo  info;
            int         u16   = AddBase (info, "unsigned int", 2, CBaseEncoding::Unsigned);
            int         arr   = AddType (info, { .kind = CType::Kind::Array, .target = u16, .dimensions = { 3 } });
            int         u8    = AddBase (info, "unsigned char", 1, CBaseEncoding::Unsigned);
            int         big   = AddType (info, { .kind = CType::Kind::Array, .target = u8, .dimensions = { 10 } });
            uint32_t    count = 0;



            Assert::AreEqual (std::string ("{1024, 1152, 1280}"), Format (info, arr, { 0x00, 0x04, 0x80, 0x04, 0x00, 0x05 }));
            Assert::AreEqual (std::string ("{0, 1, 2, 3, 4, 5, 6, 7, ...}"), Format (info, big, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9 }));
            Assert::AreEqual (std::string ("unsigned int [3]"), CTypeFormatter::GetTypeName (info, arr));
            Assert::AreEqual ((uint32_t) 2, CTypeFormatter::GetElementSize (info, arr, count));
            Assert::AreEqual ((uint32_t) 3, count);
            Assert::AreEqual ((uint32_t) 6, CTypeFormatter::GetSize (info, arr));
        }



        //  An array of more than one dimension reads as its count of rows and
        //  the type of a row.
        TEST_METHOD (ATwoDimensionalArraySummaryHasItsRowType)
        {
            CDebugInfo  info;
            int         u8   = AddWrapper (info, CType::Kind::Typedef, AddBase (info, "unsigned char", 1, CBaseEncoding::UnsignedChar), "uint8_t");
            int         grid = AddType (info, { .kind = CType::Kind::Array, .target = u8, .dimensions = { 3, 4 } });



            Assert::AreEqual (std::string ("{3 x uint8_t[4]}"), Format (info, grid, std::vector<Byte> (12, 0)));
        }



        TEST_METHOD (UnsupportedShowsRawBytes)
        {
            CDebugInfo  info;
            int         real = AddType (info, { .kind = CType::Kind::Unsupported, .name = "float", .byteSize = 4 });
            int         flt  = AddBase (info, "double", 4, CBaseEncoding::Float);



            Assert::AreEqual (std::string ("00 00 80 3F"), Format (info, real, { 0x00, 0x00, 0x80, 0x3F }));
            Assert::AreEqual (std::string ("00 00 80 3F"), Format (info, flt,  { 0x00, 0x00, 0x80, 0x3F }));
            Assert::AreEqual (std::string ("float"),       CTypeFormatter::GetTypeName (info, real));
        }



        TEST_METHOD (MissingBytesReadAsTheirState)
        {
            CDebugInfo   info;
            int          u16   = AddBase (info, "unsigned int", 2, CBaseEncoding::Unsigned);
            CValueBytes  value = MakeBytes ({ 1, 2 });



            value.states[1] = CByteState::OptimizedOut;
            Assert::AreEqual (std::string ("<optimized out>"), CTypeFormatter::FormatValue (info, u16, value, nullptr));

            value.states[1] = CByteState::Available;
            value.states[0] = CByteState::NotAvailable;
            Assert::AreEqual (std::string ("not available"), CTypeFormatter::FormatValue (info, u16, value, nullptr));
        }



        TEST_METHOD (TypedValuesBecomeBytes)
        {
            CDebugInfo         info;
            int                s8    = AddBase (info, "signed char", 1, CBaseEncoding::Signed);
            int                u8    = AddBase (info, "unsigned char", 1, CBaseEncoding::Unsigned);
            int                ch    = AddBase (info, "char", 1, CBaseEncoding::UnsignedChar);
            int                ptr   = AddType (info, { .kind = CType::Kind::Pointer, .byteSize = 2, .target = u8 });
            CType              color = { .kind = CType::Kind::Enum, .name = "color", .byteSize = 1 };
            int                en    = -1;
            std::vector<Byte>  bytes;
            std::string        error;



            color.enumerators = { { "RED", 0 }, { "GREEN", 1 } };
            en = AddType (info, color);

            Assert::IsTrue (CTypeFormatter::TryParseValue (info, s8, "-3", bytes, error));
            Assert::AreEqual ((Byte) 0xFD, bytes[0]);
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, ch, "'A'", bytes, error));
            Assert::AreEqual ((Byte) 0x41, bytes[0]);
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, ptr, "$2010", bytes, error));
            Assert::AreEqual ((size_t) 2, bytes.size());
            Assert::AreEqual ((Byte) 0x10, bytes[0]);
            Assert::AreEqual ((Byte) 0x20, bytes[1]);
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, ptr, "0x30", bytes, error));
            Assert::AreEqual ((Byte) 0x30, bytes[0]);
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, en, "GREEN", bytes, error));
            Assert::AreEqual ((Byte) 1, bytes[0]);

            Assert::IsFalse (CTypeFormatter::TryParseValue (info, u8, "300", bytes, error));
            Assert::IsFalse (error.empty());
            Assert::IsFalse (CTypeFormatter::TryParseValue (info, u8, "-1", bytes, error));
            Assert::IsFalse (CTypeFormatter::TryParseValue (info, u8, "banana", bytes, error));
        }



        TEST_METHOD (BitsReadAndWriteInPlace)
        {
            std::vector<Byte>  storage = { 0xFF, 0x00 };



            CTypeFormatter::SetBits (storage, 6, 4, 0x5);
            Assert::AreEqual ((uint64_t) 0x5, CTypeFormatter::GetBits (storage, 6, 4));
            Assert::AreEqual ((Byte) 0x7F, storage[0]);
            Assert::AreEqual ((Byte) 0x01, storage[1]);
        }



        TEST_METHOD (TypeThatPointsToItselfHasAnUnknownName)
        {
            CDebugInfo  info;
            int         ptr   = AddType (info, { .kind = CType::Kind::Pointer, .byteSize = 2, .target = 0 });
            int         cycle = AddWrapper (info, CType::Kind::Const, 1);



            Assert::AreEqual (std::string ("<unknown>"), CTypeFormatter::GetTypeName (info, ptr));
            Assert::AreEqual (std::string ("<unknown>"), CTypeFormatter::GetTypeName (info, cycle));
            Assert::AreEqual (std::string ("$1234"),     Format (info, ptr, { 0x34, 0x12 }));
        }



        //  Each function type has two parameters of the next one, so the full
        //  name would have 2^40 parts.
        TEST_METHOD (NameThatDoublesAtEachLevelIsUnknown)
        {
            constexpr int  kLevels = 40;
            CDebugInfo     info;
            CType          fn      = { .kind = CType::Kind::Function, .target = -1 };



            for (int i = 0; i < kLevels; i++)
            {
                fn.parameterTypes = { i + 1, i + 1 };
                AddType (info, fn);
            }

            AddBase (info, "int", 2, CBaseEncoding::Signed);

            Assert::AreEqual (std::string ("<unknown>"), CTypeFormatter::GetTypeName (info, 0));
        }



        TEST_METHOD (NameWithManyParametersIsWhole)
        {
            constexpr size_t  kParameters = 127;
            CDebugInfo        info;
            int               sint        = AddBase (info, "int", 2, CBaseEncoding::Signed);
            CType             fn          = { .kind = CType::Kind::Function, .target = sint };
            std::string       expected    = "int (int";



            fn.parameterTypes.assign (kParameters, sint);

            for (size_t i = 1; i < kParameters; i++)
            {
                expected += ", int";
            }

            Assert::AreEqual (expected + ")", CTypeFormatter::GetTypeName (info, AddType (info, fn)));
        }



        TEST_METHOD (ArrayOfItselfHasNoSize)
        {
            CDebugInfo  info;
            int         arr   = AddType (info, { .kind = CType::Kind::Array, .target = 0, .dimensions = { 2 } });
            uint32_t    count = 0;



            Assert::AreEqual (0u, CTypeFormatter::GetSize (info, arr));
            Assert::AreEqual (0u, CTypeFormatter::GetElementSize (info, arr, count));
            Assert::AreEqual (std::string ("{...}"), Format (info, arr, { 1, 2 }));
        }



        TEST_METHOD (ArrayOfArraysHasTheProductOfItsDimensions)
        {
            CDebugInfo  info;
            int         u16   = AddBase (info, "unsigned int", 2, CBaseEncoding::Unsigned);
            int         row   = AddType (info, { .kind = CType::Kind::Array, .target = u16, .dimensions = { 3 } });
            int         alias = AddWrapper (info, CType::Kind::Typedef, row, "row_t");
            int         grid  = AddType (info, { .kind = CType::Kind::Array, .target = alias, .dimensions = { 4, 5 } });
            uint32_t    count = 0;



            Assert::AreEqual (120u, CTypeFormatter::GetSize (info, grid));
            Assert::AreEqual (30u,  CTypeFormatter::GetElementSize (info, grid, count));
            Assert::AreEqual (4u,   count);
        }



        TEST_METHOD (SizeIsCappedAtTheAddressSpace)
        {
            CDebugInfo  info;
            int         huge = AddBase (info, "huge", 0xffffffff, CBaseEncoding::Unsigned);
            int         arr  = AddType (info, { .kind = CType::Kind::Array, .target = huge, .dimensions = { 0xffffffff, 0xffffffff } });



            Assert::AreEqual (CValueBytes::kMaxSize, CTypeFormatter::GetSize (info, huge));
            Assert::AreEqual (CValueBytes::kMaxSize, CTypeFormatter::GetSize (info, arr));
        }



        TEST_METHOD (BitFieldOfACyclicConstTypeFormats)
        {
            CDebugInfo  info;
            int         cycle = AddWrapper (info, CType::Kind::Const, 0);
            CMember     field = { "f", cycle, 0, 0, 4 };



            Assert::AreEqual (std::string ("5"), CTypeFormatter::FormatBitField (info, field, MakeBytes ({ 0x05 })));
        }



        TEST_METHOD (StructThatContainsItselfHasAnEndedSummary)
        {
            CDebugInfo   info;
            CType        self = { .kind = CType::Kind::Struct, .name = "self", .byteSize = 1 };
            std::string  text;



            for (int i = 0; i < 8; i++)
            {
                self.members.push_back ({ "m", 0, 0 });
            }

            text = Format (info, AddType (info, self), { 1 });
            Assert::IsTrue (text.find ("{...}") != std::string::npos);
        }



        TEST_METHOD (NumberPastSixtyFourBitsIsOutOfRange)
        {
            CDebugInfo         info;
            int                sint  = AddBase (info, "int", 2, CBaseEncoding::Signed);
            std::vector<Byte>  bytes;
            std::string        error;



            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, sint, "99999999999999999999", bytes, error));
            Assert::AreEqual (std::string ("99999999999999999999 is out of range for int."), error);
            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, sint, "$FFFFFFFFFFFFFFFFF", bytes, error));
            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, sint, "$FFFFFFFFFFFFFFFF", bytes, error), L"2^64 - 1 is not -1");
        }



        TEST_METHOD (EightByteIntegersCanBeEdited)
        {
            CDebugInfo         info;
            int                s64     = AddBase (info, "long long", 8, CBaseEncoding::Signed);
            int                u64     = AddWrapper (info, CType::Kind::Typedef, AddBase (info, "unsigned long long", 8, CBaseEncoding::Unsigned), "uint64_t");
            int                s128    = AddBase (info, "__int128", 16, CBaseEncoding::Signed);
            std::vector<Byte>  ones (8, 0xff);
            std::vector<Byte>  lowest  = { 0, 0, 0, 0, 0, 0, 0, 0x80 };
            std::vector<Byte>  bytes;
            std::string        error;



            Assert::IsTrue (CTypeFormatter::TryParseValue (info, u64, "5", bytes, error));
            Assert::IsTrue (bytes == std::vector<Byte> { 5, 0, 0, 0, 0, 0, 0, 0 });
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, u64, "18446744073709551615", bytes, error));
            Assert::IsTrue (bytes == ones);
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, s64, "-1", bytes, error));
            Assert::IsTrue (bytes == ones);
            Assert::IsTrue (CTypeFormatter::TryParseValue (info, s64, "-9223372036854775808", bytes, error));
            Assert::IsTrue (bytes == lowest);

            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, s64, "9223372036854775808", bytes, error));
            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, s64, "-9223372036854775809", bytes, error));
            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, u64, "18446744073709551616", bytes, error));
            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, u64, "-1", bytes, error));
            Assert::AreEqual (std::string ("-1 is out of range for uint64_t."), error);
            Assert::IsFalse  (CTypeFormatter::TryParseValue (info, s128, "5", bytes, error));
        }



        TEST_METHOD (BitsPastSixtyFourAreIgnored)
        {
            std::vector<Byte>  storage = { 0, 0, 0, 0, 0, 0, 0, 0, 1 };



            Assert::AreEqual ((uint64_t) 0, CTypeFormatter::GetBits (storage, 0, 72));

            CTypeFormatter::SetBits (storage, 0, 72, 0);
            Assert::AreEqual ((Byte) 1, storage[8]);
        }
    };
}
