#include "Pch.h"
#include "Debugger/Pascal/PascalRecordLayout.h"
#include "Debugger/Pascal/PascalValueText.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalValueTextTests
//
//  Values written as Pascal writes them, and such texts back to values.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalValueTextTests)
    {
    public:

        using Words = std::vector<Word>;

        static void CheckFormat (const PascalTypes & types, int type, const char * expected, const Words & value)
        {
            Assert::AreEqual (std::string (expected), PascalValueText::Format (types, type, value));
        }

        static void CheckReal (const char * expected, float number)
        {
            Words  value;



            PascalValueText::SetReal (number, value);
            CheckFormat (PascalTypes(), PascalTypes::kReal, expected, value);
        }

        //  The text is a value, with these words, and is written back the same.
        static void CheckParse (const PascalTypes & types, int type, const char * text, const Words & expected)
        {
            Words         value ((size_t) types.Get (type).size, 0);
            std::string   error;
            bool          isParsed = PascalValueText::TryParse (types, type, text, value, error);
            std::wstring  label    = TextEncoding::NarrowToWide (text);



            Assert::IsTrue   (isParsed, TextEncoding::NarrowToWide (error).c_str());
            Assert::IsTrue   (expected == value, label.c_str());
            Assert::AreEqual (std::string (text), PascalValueText::Format (types, type, value));
        }

        static void CheckRejected (const PascalTypes & types, int type, const char * text)
        {
            Words         value ((size_t) types.Get (type).size, 0x1234);
            Words         before   = value;
            std::string   error;
            bool          isParsed = PascalValueText::TryParse (types, type, text, value, error);
            std::wstring  label    = TextEncoding::NarrowToWide (text);



            Assert::IsFalse (isParsed, label.c_str());
            Assert::IsFalse (error.empty(), label.c_str());
            Assert::IsTrue  (before == value, label.c_str());
        }

        TEST_METHOD (Ordinals_are_written_as_constants)
        {
            PascalTypes  types;
            int          color = types.MakeEnumeration ({ "RED", "GREEN", "BLUE" });



            CheckFormat (types, PascalTypes::kInteger, "-1234",     { 0xFB2E });
            CheckFormat (types, PascalTypes::kBoolean, "TRUE",      { 1 });
            CheckFormat (types, PascalTypes::kBoolean, "FALSE",     { 0 });
            CheckFormat (types, PascalTypes::kBoolean, "FALSE (2)", { 2 });
            CheckFormat (types, PascalTypes::kChar,    "'Q'",       { 'Q' });
            CheckFormat (types, PascalTypes::kChar,    "''''",      { '\'' });
            CheckFormat (types, PascalTypes::kChar,    "CHR(13)",   { 13 });
            CheckFormat (types, color,                 "BLUE",      { 2 });
            CheckFormat (types, color,                 "7",         { 7 });
            CheckFormat (types, PascalTypes::kUnknown, "-2 ($FFFE)", { 0xFFFE });
        }

        //  The layouts fixture writes the same numbers with WRITELN.
        TEST_METHOD (A_real_is_written_as_WRITE_does)
        {
            CheckReal ("0.00000",      0.0f);
            CheckReal ("-1.50000",     -1.5f);
            CheckReal ("1.00000E10",   1.0E10f);
            CheckReal ("1.25000E-5",   1.25E-5f);
            CheckReal ("9.99995E4",    99999.5f);
            CheckReal ("1.00000E-1",   0.1f);
            CheckReal ("4.00000E1",    40.0f);
            CheckReal ("1.00000E1",    9.999996f);
            CheckReal ("-2.00000E-20", -2.0E-20f);
        }

        TEST_METHOD (A_long_integer_has_a_sign_and_decimal_digits)
        {
            PascalTypes  types;
            int          nine  = types.MakeLongInteger (9);



            CheckParse    (types, nine, "-987654321", { 0x00FF, 0x0900, 0x6587, 0x2143 });
            CheckParse    (types, nine, "0",          { 0, 0, 0, 0 });
            CheckParse    (types, types.MakeLongInteger (5), "12345", { 0, 0x0100, 0x4523 });
            CheckRejected (types, nine, "1234567890");
            CheckRejected (types, nine, "12.5");
            CheckRejected (types, nine, "-");
        }

        TEST_METHOD (A_string_is_in_quotes)
        {
            PascalTypes  types;
            int          five  = types.MakeString (5);



            CheckFormat   (types, five, "'KAY'",               { 0x4B03, 0x5941, 0x7777 });
            CheckFormat   (types, five, "'...''.' (length 9)", { 0x0109, 0x0101, 0x0127 });
            CheckParse    (types, five, "'O''K'",              { 0x4F03, 0x4B27, 0 });
            CheckParse    (types, five, "''",                  { 0, 0, 0 });
            CheckRejected (types, five, "'SIXSIX'");
            CheckRejected (types, five, "KAY");
            CheckRejected (types, five, "'A'B'");
        }

        TEST_METHOD (A_shorter_string_leaves_the_bytes_after_it)
        {
            PascalTypes  types;
            Words        value = { 0x4105, 0x4242, 0x4343 };
            std::string  error;



            Assert::IsTrue (PascalValueText::TryParse (types, types.MakeString (5), "'XY'", value, error));
            Assert::IsTrue (value == Words { 0x5802, 0x4259, 0x4343 });
        }

        TEST_METHOD (A_set_is_its_members_and_ranges)
        {
            PascalTypes  types;
            int          color   = types.MakeSet (types.MakeEnumeration ({ "RED", "GREEN", "BLUE", "WHITE" }));
            int          letters = types.MakeSet (PascalTypes::kChar);
            int          digits  = types.MakeSet (types.MakeSubrange (PascalTypes::kInteger, 3, 20));
            Words        some (16, 0);



            some[4] = 0x000E;
            some[5] = 0x0400;
            CheckParse    (types, color,   "[RED, BLUE]",     { 5 });
            CheckParse    (types, color,   "[GREEN..WHITE]",  { 14 });
            CheckParse    (types, color,   "[]",              { 0 });
            CheckParse    (types, letters, "['A'..'C', 'Z']", some);
            CheckParse    (types, digits,  "[4, 6, 16..19]",  { 0x0050, 0x000F });
            CheckRejected (types, color,   "[RED, PINK]");
            CheckRejected (types, color,   "[RED");
            CheckRejected (types, color,   "[RED,]");
            CheckRejected (types, color,   "[,RED]");
            CheckRejected (types, digits,  "[2]");
            CheckRejected (types, digits,  "[4 5]");
        }

        TEST_METHOD (An_array_and_a_record_list_their_parts)
        {
            PascalTypes         types;
            PascalRecordLayout  layout (types, true);
            int                 three  = types.MakeSubrange (PascalTypes::kInteger, 1, 3);
            int                 octal  = types.MakeSubrange (PascalTypes::kInteger, 0, 7);
            int                 name   = types.MakeArray (three, PascalTypes::kChar, true);
            int                 many   = types.MakeArray (types.MakeSubrange (PascalTypes::kInteger, 1, 100), PascalTypes::kInteger, false);
            int                 record = 0;



            layout.AddFields ({ "A", "B" }, octal,                 "");
            layout.AddFields ({ "C" },      PascalTypes::kInteger, "");
            record = types.MakeRecord (layout.TakeFields(), layout.GetSize(), true);

            CheckFormat   (types, types.MakeArray (three, PascalTypes::kInteger, false), "(10, 20, -1)", { 10, 20, 0xFFFF });
            CheckFormat   (types, types.MakeArray (three, octal, true),                  "(1, 2, 3)",    { 1 | (2 << 3) | (3 << 6) });
            CheckFormat   (types, record,                                                "(A: 5, B: 2, C: 9)", { 2 | (5 << 8), 9 });
            CheckParse    (types, name, "'ABC'", { 0x4241, 0x0043 });
            CheckRejected (types, name, "'AB'");
            CheckRejected (types, record, "(1, 2, 3)");
            Assert::IsTrue  (PascalValueText::Format (types, many, Words (100, 7)).ends_with (", ...)"));
            Assert::IsFalse (PascalValueText::IsEditable (types, many));
        }

        TEST_METHOD (A_pointer_is_NIL_or_an_address)
        {
            PascalTypes  types;
            int          link  = types.MakePointer (PascalTypes::kInteger);



            CheckParse    (types, link, "NIL",    { 0 });
            CheckParse    (types, link, "^$0972", { 0x0972 });
            CheckRejected (types, link, "0972");
            CheckRejected (types, link, "^$");
            CheckRejected (types, link, "^$12345");
        }

        TEST_METHOD (A_file_is_open_or_closed)
        {
            PascalTypes  types;
            Words        value (301, 0);



            CheckFormat (types, PascalTypes::kText, "closed", value);
            value[(size_t) types.GetFileOpen().offset] = 1;
            CheckFormat (types, PascalTypes::kText, "open", value);
        }

        TEST_METHOD (A_text_that_is_not_a_value_of_the_type_is_rejected)
        {
            PascalTypes  types;
            int          digit   = types.MakeSubrange (PascalTypes::kInteger, 0, 9);
            int          capital = types.MakeSubrange (PascalTypes::kChar, 'A', 'Z');
            int          color   = types.MakeEnumeration ({ "RED", "GREEN" });



            CheckParse    (types, PascalTypes::kInteger, "-32768",     { 0x8000 });
            CheckParse    (types, PascalTypes::kReal,    "2.50000",    { 0x0000, 0x4020 });
            CheckParse    (types, PascalTypes::kBoolean, "TRUE",       { 1 });
            CheckParse    (types, PascalTypes::kChar,    "CHR(7)",     { 7 });
            CheckParse    (types, capital,               "'Q'",        { 'Q' });
            CheckRejected (types, PascalTypes::kInteger, "32768");
            CheckRejected (types, PascalTypes::kInteger, "1.5");
            CheckRejected (types, PascalTypes::kInteger, "");
            CheckRejected (types, PascalTypes::kReal,    "1.0E99");
            CheckRejected (types, PascalTypes::kReal,    "nan");
            CheckRejected (types, PascalTypes::kBoolean, "YES");
            CheckRejected (types, PascalTypes::kChar,    "'AB'");
            CheckRejected (types, PascalTypes::kChar,    "65");
            CheckRejected (types, capital,               "'q'");
            CheckRejected (types, digit,                 "10");
            CheckRejected (types, color,                 "BLUE");
        }
    };
}
