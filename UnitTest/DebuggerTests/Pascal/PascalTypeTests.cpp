#include "Pch.h"
#include "Debugger/Pascal/PascalRecordLayout.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  PascalTypeTests
//
//  The sizes and the packing of the compiler, which the layouts fixture has too.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (PascalTypeTests)
    {
    public:

        using Kind = PascalType::Kind;

        static int GetSize (const PascalTypes & types, int type)
        {
            Assert::AreNotEqual (PascalTypes::kUnknown, type);
            return types.Get (type).size;
        }

        static const PascalPart & GetField (const PascalTypes & types, int record, const char * identifier)
        {
            const std::vector<PascalField>  & fields = types.Get (record).fields;
            auto                              found  = std::ranges::find (fields, identifier, &PascalField::identifier);



            Assert::IsTrue (found != fields.end(), TextEncoding::NarrowToWide (identifier).c_str());
            return found->part;
        }

        static void CheckField (const PascalTypes & types, int record, const char * identifier, int offset, int bitOffset, int bitWidth)
        {
            const PascalPart  & part  = GetField (types, record, identifier);
            std::wstring        label = TextEncoding::NarrowToWide (identifier);



            Assert::AreEqual (offset,    part.offset,    label.c_str());
            Assert::AreEqual (bitOffset, part.bitOffset, label.c_str());
            Assert::AreEqual (bitWidth,  part.bitWidth,  label.c_str());
        }

        TEST_METHOD (Each_type_has_its_size_in_words)
        {
            PascalTypes  types;
            int          digit = types.MakeSubrange (PascalTypes::kInteger, 0, 9);
            int          five  = types.MakeSubrange (PascalTypes::kInteger, 1, 5);
            int          color = types.MakeEnumeration ({ "RED", "GREEN", "BLUE", "WHITE" });



            Assert::AreEqual (1,   types.Get (PascalTypes::kInteger).size);
            Assert::AreEqual (2,   types.Get (PascalTypes::kReal).size);
            Assert::AreEqual (1,   types.Get (PascalTypes::kBoolean).size);
            Assert::AreEqual (1,   types.Get (PascalTypes::kChar).size);
            Assert::AreEqual (41,  types.Get (PascalTypes::kString).size);
            Assert::AreEqual (301, types.Get (PascalTypes::kText).size);
            Assert::AreEqual (1,   GetSize (types, digit));
            Assert::AreEqual (1,   GetSize (types, color));
            Assert::AreEqual (2,   GetSize (types, types.MakeLongInteger (4)));
            Assert::AreEqual (3,   GetSize (types, types.MakeLongInteger (5)));
            Assert::AreEqual (10,  GetSize (types, types.MakeLongInteger (36)));
            Assert::AreEqual (3,   GetSize (types, types.MakeString (5)));
            Assert::AreEqual (7,   GetSize (types, types.MakeString (12)));
            Assert::AreEqual (1,   GetSize (types, types.MakeSet (color)));
            Assert::AreEqual (16,  GetSize (types, types.MakeSet (PascalTypes::kChar)));
            Assert::AreEqual (7,   GetSize (types, types.MakeSet (types.MakeSubrange (PascalTypes::kInteger, 0, 100))));
            Assert::AreEqual (10,  GetSize (types, types.MakeArray (five, PascalTypes::kReal, false)));
            Assert::AreEqual (1,   GetSize (types, types.MakePointer (PascalTypes::kReal)));
            Assert::AreEqual (40,  GetSize (types, types.MakeFile (-1)));
            Assert::AreEqual (302, GetSize (types, types.MakeFile (PascalTypes::kReal)));
        }

        TEST_METHOD (A_packed_array_has_as_many_elements_in_a_word_as_fit)
        {
            PascalTypes  types;
            int          index = types.MakeSubrange (PascalTypes::kInteger, 1, 12);
            int          octal = types.MakeSubrange (PascalTypes::kInteger, 0, 7);
            int          wide  = types.MakeSubrange (PascalTypes::kInteger, 0, 4095);
            int          signs = types.MakeSubrange (PascalTypes::kInteger, -3, 3);
            int          five  = types.MakeArray (index, octal, true);



            Assert::AreEqual (3,  GetSize (types, five));
            Assert::AreEqual (6,  GetSize (types, types.MakeArray (index, PascalTypes::kChar, true)));
            Assert::AreEqual (1,  GetSize (types, types.MakeArray (index, PascalTypes::kBoolean, true)));
            Assert::AreEqual (12, GetSize (types, types.MakeArray (index, wide,  true)));
            Assert::AreEqual (12, GetSize (types, types.MakeArray (index, signs, true)));
            Assert::AreEqual (12, GetSize (types, types.MakeArray (index, octal, false)));

            Assert::IsTrue (types.GetElement (five, 1) == PascalPart { octal, 0, 0,  3 });
            Assert::IsTrue (types.GetElement (five, 5) == PascalPart { octal, 0, 12, 3 });
            Assert::IsTrue (types.GetElement (five, 6) == PascalPart { octal, 1, 0,  3 });
        }

        TEST_METHOD (A_list_of_fields_is_placed_from_its_last)
        {
            PascalTypes         types;
            PascalRecordLayout  layout (types, false);
            int                 record = 0;



            layout.AddFields ({ "X", "Y" }, PascalTypes::kInteger, "");
            layout.AddFields ({ "Z" },      PascalTypes::kReal,    "");
            record = types.MakeRecord (layout.TakeFields(), layout.GetSize(), false);

            Assert::AreEqual (4, GetSize (types, record));
            Assert::AreEqual (std::string ("X"), types.Get (record).fields[0].identifier);
            CheckField (types, record, "X", 1, 0, 0);
            CheckField (types, record, "Y", 0, 0, 0);
            CheckField (types, record, "Z", 2, 0, 0);
        }

        //  A word's last field gets the rest of the word, but for one that starts
        //  in the high byte, and but for the record's last word.
        TEST_METHOD (A_packed_record_has_its_fields_in_the_bits_of_a_word)
        {
            PascalTypes         types;
            PascalRecordLayout  layout (types, true);
            int                 octal  = types.MakeSubrange (PascalTypes::kInteger, 0, 7);
            int                 nibble = types.MakeSubrange (PascalTypes::kInteger, 0, 15);
            int                 byte   = types.MakeSubrange (PascalTypes::kInteger, 0, 255);
            int                 record = 0;



            layout.AddFields ({ "A" },      octal,                 "");
            layout.AddFields ({ "B" },      octal,                 "");
            layout.AddFields ({ "C" },      PascalTypes::kInteger, "");
            layout.AddFields ({ "D" },      byte,                  "");
            layout.AddFields ({ "E" },      nibble,                "");
            layout.AddFields ({ "F" },      PascalTypes::kBoolean, "");
            layout.AddFields ({ "G" },      PascalTypes::kReal,    "");
            layout.AddFields ({ "H" },      PascalTypes::kChar,    "");
            layout.AddFields ({ "I" },      PascalTypes::kInteger, "");
            layout.AddFields ({ "J", "K" }, octal,                 "");
            record = types.MakeRecord (layout.TakeFields(), layout.GetSize(), true);

            Assert::AreEqual (8, GetSize (types, record));
            CheckField (types, record, "A", 0, 0,  3);
            CheckField (types, record, "B", 0, 8,  8);
            CheckField (types, record, "C", 1, 0,  0);
            CheckField (types, record, "D", 2, 0,  8);
            CheckField (types, record, "E", 2, 8,  4);
            CheckField (types, record, "F", 2, 12, 1);
            CheckField (types, record, "G", 3, 0,  0);
            CheckField (types, record, "H", 5, 0,  0);
            CheckField (types, record, "I", 6, 0,  0);
            CheckField (types, record, "J", 7, 3,  3);
            CheckField (types, record, "K", 7, 0,  3);
        }

        TEST_METHOD (Variants_share_the_words_after_the_tag)
        {
            PascalTypes         types;
            PascalRecordLayout  layout (types, true);
            int                 octal  = types.MakeSubrange (PascalTypes::kInteger, 0, 7);
            int                 record = 0;



            layout.AddFields     ({ "A" },   octal,                 "");
            layout.AddFields     ({ "TAG" }, PascalTypes::kBoolean, "");
            layout.BeginVariants();
            layout.BeginVariant  ();
            layout.AddFields     ({ "B" },   octal,                 "TRUE");
            layout.AddFields     ({ "C" },   PascalTypes::kChar,    "TRUE");
            layout.BeginVariant  ();
            layout.AddFields     ({ "D" },   PascalTypes::kInteger, "FALSE");
            layout.AddFields     ({ "E" },   octal,                 "FALSE");
            layout.EndVariants   ();
            record = types.MakeRecord (layout.TakeFields(), layout.GetSize(), true);

            Assert::AreEqual (3, GetSize (types, record));
            CheckField (types, record, "TAG", 0, 3, 1);
            CheckField (types, record, "B",   0, 4, 3);
            CheckField (types, record, "C",   0, 7, 8);
            CheckField (types, record, "D",   1, 0, 0);
            CheckField (types, record, "E",   2, 0, 3);
        }

        TEST_METHOD (A_type_that_cannot_be_made_is_unknown)
        {
            PascalTypes  types;
            int          big   = types.MakeSubrange (PascalTypes::kInteger, 0, INT16_MAX);



            Assert::AreEqual (PascalTypes::kUnknown, types.MakeSubrange    (PascalTypes::kReal, 0, 1));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeSubrange    (PascalTypes::kInteger, 2, 1));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeSet         (PascalTypes::kInteger));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeString      (256));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeLongInteger (37));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeEnumeration ({}));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeArray       (big, types.MakeArray (big, PascalTypes::kReal, false), false));
            Assert::AreEqual (PascalTypes::kUnknown, types.MakeArray       (PascalTypes::kReal, PascalTypes::kReal, false));
        }

        TEST_METHOD (A_type_is_written_as_a_program_has_it)
        {
            PascalTypes  types;
            int          rows    = types.MakeSubrange (PascalTypes::kInteger, 0, 2);
            int          letters = types.MakeSubrange (PascalTypes::kChar, 'A', 'E');
            int          color   = types.MakeEnumeration ({ "RED", "BLUE" });
            int          grid    = types.MakeArray (rows, types.MakeArray (letters, PascalTypes::kInteger, false), false);
            int          node    = types.SetIdentifier (types.MakeRecord ({}, 1, false), "NODE");



            Assert::AreEqual (std::string ("ARRAY[0..2, 'A'..'E'] OF INTEGER"), types.GetText (grid));
            Assert::AreEqual (std::string ("(RED, BLUE)"),                      types.GetText (color));
            Assert::AreEqual (std::string ("SET OF (RED, BLUE)"),               types.GetText (types.MakeSet (color)));
            Assert::AreEqual (std::string ("STRING[12]"),                       types.GetText (types.MakeString (12)));
            Assert::AreEqual (std::string ("STRING"),                           types.GetText (PascalTypes::kString));
            Assert::AreEqual (std::string ("INTEGER[12]"),                      types.GetText (types.MakeLongInteger (12)));
            Assert::AreEqual (std::string ("^NODE"),                            types.GetText (types.MakePointer (node)));
            Assert::AreEqual (std::string ("FILE OF REAL"),                     types.GetText (types.MakeFile (PascalTypes::kReal)));
            Assert::AreEqual (std::string ("FILE"),                             types.GetText (types.MakeFile (-1)));
            Assert::AreEqual (std::string ("PACKED ARRAY[0..2] OF CHAR"),       types.GetText (types.MakeArray (rows, PascalTypes::kChar, true)));
            Assert::AreEqual (std::string ("WORD8"),                            types.GetText (types.SetIdentifier (grid, "WORD8")));
        }
    };
}
