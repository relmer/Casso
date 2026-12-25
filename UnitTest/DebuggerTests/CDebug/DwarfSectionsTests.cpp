#include "Pch.h"

#include "Debugger/CDebug/ByteCursor.h"
#include "Debugger/CDebug/DwarfAbbrev.h"
#include "Debugger/CDebug/DwarfConstants.h"
#include "Debugger/CDebug/DwarfSections.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  DwarfSectionsTests
//
//  The DWARF primitives: LEB128 numbers, string and address indexes through
//  their unit bases, abbreviation tables, and attribute values by form.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (DwarfSectionsTests)
    {
    public:

        TEST_METHOD (Uleb128ReadsTheStandardExample)
        {
            std::vector<Byte>  bytes  = { 0xe5, 0x8e, 0x26 };
            ByteCursor         cursor (bytes);



            Assert::AreEqual ((uint64_t) 624485, cursor.ReadUleb128());
            Assert::IsTrue   (cursor.IsAtEnd());
            Assert::IsFalse  (cursor.HasFailed());
        }



        TEST_METHOD (PaddedUleb128ReadsToTheSameValue)
        {
            std::vector<Byte>  bytes  = { 0x82, 0x80, 0x80, 0x00, 0x7f };
            ByteCursor         cursor (bytes);



            Assert::AreEqual ((uint64_t) 2,   cursor.ReadUleb128());
            Assert::AreEqual ((size_t) 4,     cursor.GetOffset(), L"all four bytes of the padded form are consumed");
            Assert::AreEqual ((uint64_t) 127, cursor.ReadUleb128());
        }



        TEST_METHOD (Sleb128ReadsNegativeAndPositiveValues)
        {
            std::vector<Byte>  bytes  = { 0xc0, 0xbb, 0x78, 0x7f, 0x3f, 0x80, 0x7f };
            ByteCursor         cursor (bytes);



            Assert::AreEqual ((int64_t) -123456, cursor.ReadSleb128());
            Assert::AreEqual ((int64_t) -1,      cursor.ReadSleb128());
            Assert::AreEqual ((int64_t) 63,      cursor.ReadSleb128());
            Assert::AreEqual ((int64_t) -128,    cursor.ReadSleb128());
        }



        TEST_METHOD (Uleb128CutShortFails)
        {
            std::vector<Byte>  bytes  = { 0x80, 0x80 };
            ByteCursor         cursor (bytes);



            Assert::AreEqual ((uint64_t) 0, cursor.ReadUleb128());
            Assert::IsTrue   (cursor.HasFailed());
        }



        TEST_METHOD (StrxGoesThroughTheStrOffsetsBase)
        {
            HRESULT                                    hr = S_OK;
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   built;
            DwarfSections                              sections;
            std::string                                text;



            builder.AddString ("calls.c");
            builder.AddString ("main");
            built = builder.BuildSections();
            DwarfImageBuilder::FillSections (built, sections);

            Assert::AreEqual (S_OK, sections.GetStringByIndex (1, DwarfImageBuilder::kStrOffsetsBase, text));
            Assert::AreEqual (std::string ("main"), text);

            Assert::AreEqual (S_OK, sections.GetStringByIndex (0, DwarfImageBuilder::kStrOffsetsBase, text));
            Assert::AreEqual (std::string ("calls.c"), text);

            Assert::AreEqual (S_OK, sections.GetStringByIndex (0, DwarfImageBuilder::kStrOffsetsBase + sizeof (uint32_t), text));
            Assert::AreEqual (std::string ("main"), text, L"a different base selects a different entry");

            hr = sections.GetStringByIndex (2, DwarfImageBuilder::kStrOffsetsBase, text);
            Assert::IsTrue (FAILED (hr));
        }



        TEST_METHOD (AddrxGoesThroughTheAddrBaseAtTheAddressSize)
        {
            HRESULT                                    hr      = S_OK;
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   built;
            DwarfSections                              sections;
            uint32_t                                   address = 0;



            builder.SetAddressSize (2);
            builder.AddAddress (0x2003);
            builder.AddAddress (0x2154);
            built = builder.BuildSections();
            DwarfImageBuilder::FillSections (built, sections);

            Assert::AreEqual (S_OK, sections.GetAddressByIndex (1, DwarfImageBuilder::kAddrBase, 2, address));
            Assert::AreEqual (0x2154u, address);
            hr = sections.GetAddressByIndex (2, DwarfImageBuilder::kAddrBase, 2, address);
            Assert::IsTrue (FAILED (hr));
        }



        TEST_METHOD (ListIndexGivesTheListOffset)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   built;
            DwarfSections                              sections;
            uint64_t                                   offset = 0;



            builder.AddRangeList ({ DW_RLE_end_of_list });
            builder.AddRangeList ({ DW_RLE_end_of_list });
            built = builder.BuildSections();
            DwarfImageBuilder::FillSections (built, sections);

            Assert::AreEqual (S_OK, sections.GetListOffset (sections.rnglists, DwarfImageBuilder::kListsBase, 1, offset));
            Assert::AreEqual ((uint64_t) (DwarfImageBuilder::kListsBase + 2 * sizeof (uint32_t) + 1), offset);
        }



        TEST_METHOD (AbbreviationTableDecodes)
        {
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   built;
            DwarfAbbrev                                table;
            std::string                                error;
            const DwarfAbbreviation                  * entry = nullptr;



            builder.AddAbbrev (1, DW_TAG_compile_unit, true, { { DW_AT_producer, DW_FORM_strx1 }, { DW_AT_language, DW_FORM_data2 } });
            builder.AddAbbrev (7, DW_TAG_member, false, { { DW_AT_name, DW_FORM_strx1 }, { DW_AT_decl_file, DW_FORM_implicit_const, -3 } });
            builder.AddAbbrev (1, DW_TAG_base_type, false, {});
            built = builder.BuildSections();

            Assert::AreEqual (S_OK, DwarfAbbrev::Parse (built[".debug_abbrev"], 0, table, error));
            Assert::AreEqual ((size_t) 2, table.GetCount(), L"the later entry replaces a repeated code");

            entry = table.Find (7);
            Assert::IsNotNull (entry);
            Assert::AreEqual ((uint32_t) DW_TAG_member, entry->tag);
            Assert::IsFalse  (entry->hasChildren);
            Assert::AreEqual ((size_t) 2, entry->attributes.size());
            Assert::AreEqual ((uint32_t) DW_FORM_implicit_const, entry->attributes[1].form);
            Assert::AreEqual ((int64_t) -3, entry->attributes[1].implicitConst);

            Assert::IsNull (table.Find (2));
        }



        TEST_METHOD (AbbreviationTableWithoutEndFails)
        {
            HRESULT            hr    = S_OK;
            std::vector<Byte>  bytes = { 1, DW_TAG_base_type, 0, DW_AT_name, DW_FORM_string };
            DwarfAbbrev        table;
            std::string        error;



            hr = DwarfAbbrev::Parse (bytes, 0, table, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsFalse (error.empty());
        }



        TEST_METHOD (EveryFormLlvmMosWritesReads)
        {
            //  The forms in the two llvm-mos fixtures' abbreviation tables.
            std::vector<Byte>  bytes = {
                0x34, 0x12, 0x00, 0x00,     // addr, address size 4
                0x05,                       // addrx
                0x7f,                       // data1
                0x34, 0x12,                 // data2
                0x78, 0x56, 0x34, 0x12,     // data4
                0x02, 0x50, 0x93,           // exprloc: reg0, piece
                0x09,                       // loclistx
                0x10, 0x00, 0x00, 0x00,     // ref4
                0x20, 0x00, 0x00, 0x00,     // ref_addr
                0x01,                       // rnglistx
                0x7d,                       // sdata, -3
                0x0c, 0x00, 0x00, 0x00,     // sec_offset
                0x03,                       // strx1
                0x81, 0x01,                 // udata, 129
            };
            static const uint32_t  s_kForms[] = {
                DW_FORM_addr, DW_FORM_addrx, DW_FORM_data1, DW_FORM_data2, DW_FORM_data4, DW_FORM_exprloc,
                DW_FORM_loclistx, DW_FORM_ref4, DW_FORM_ref_addr, DW_FORM_rnglistx, DW_FORM_sdata,
                DW_FORM_sec_offset, DW_FORM_strx1, DW_FORM_udata, DW_FORM_flag_present, DW_FORM_implicit_const,
            };
            ByteCursor                   cursor (bytes);
            std::vector<DwarfFormValue>  values;
            DwarfFormValue               value;
            DwarfAttributeSpec           spec;
            std::string                  error;



            for (uint32_t form : s_kForms)
            {
                spec               = DwarfAttributeSpec();
                spec.form          = form;
                spec.implicitConst = -9;
                Assert::AreEqual (S_OK, DwarfAbbrev::ReadValue (cursor, spec, 0x100, 4, value, error));
                values.push_back (value);
            }

            Assert::IsTrue   (cursor.IsAtEnd());
            Assert::AreEqual ((uint64_t) 0x1234,     values[0].unsignedValue);
            Assert::IsTrue   (values[1].kind == DwarfValueKind::AddressIndex);
            Assert::AreEqual ((uint64_t) 5,          values[1].unsignedValue);
            Assert::AreEqual ((uint64_t) 0x7f,       values[2].unsignedValue);
            Assert::AreEqual ((uint64_t) 0x1234,     values[3].unsignedValue);
            Assert::AreEqual ((uint64_t) 0x12345678, values[4].unsignedValue);
            Assert::AreEqual ((size_t) 2,            values[5].block.size());
            Assert::IsTrue   (values[6].kind == DwarfValueKind::LocationListIndex);
            Assert::AreEqual ((uint64_t) 0x110,      values[7].unsignedValue, L"ref4 is unit-relative");
            Assert::AreEqual ((uint64_t) 0x20,       values[8].unsignedValue, L"ref_addr is section-relative");
            Assert::IsTrue   (values[9].kind == DwarfValueKind::RangeListIndex);
            Assert::AreEqual ((int64_t) -3,          values[10].signedValue);
            Assert::IsTrue   (values[11].kind == DwarfValueKind::SectionOffset);
            Assert::IsTrue   (values[12].kind == DwarfValueKind::StringIndex);
            Assert::AreEqual ((uint64_t) 129,        values[13].unsignedValue);
            Assert::AreEqual ((uint64_t) 1,          values[14].unsignedValue);
            Assert::AreEqual ((int64_t) -9,          values[15].signedValue);
        }



        TEST_METHOD (UnknownFormFails)
        {
            HRESULT            hr    = S_OK;
            std::vector<Byte>  bytes = { 0 };
            ByteCursor          cursor (bytes);
            DwarfAttributeSpec  spec;
            DwarfFormValue      value;
            std::string         error;



            spec.form = 0x7e;

            hr = DwarfAbbrev::ReadValue (cursor, spec, 0, 4, value, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (error.find ("0x7e") != std::string::npos);
        }



        TEST_METHOD (LebPaddedPastSixtyFourBitsReadsToTheSameValue)
        {
            std::vector<Byte>  bytes (100, 0x80);
            ByteCursor         cursor;



            bytes[0]     = 0x82;
            bytes.back() = 0;
            cursor       = ByteCursor (bytes);

            Assert::AreEqual ((uint64_t) 2, cursor.ReadUleb128());
            Assert::IsTrue   (cursor.IsAtEnd());
        }



        TEST_METHOD (NumberWiderThanEightBytesFails)
        {
            std::vector<Byte>  bytes (16, 0xff);
            ByteCursor         cursor (bytes);



            Assert::AreEqual ((uint64_t) 0, cursor.ReadUnsigned (9));
            Assert::IsTrue   (cursor.HasFailed());
        }



        //  2^62 entries of four bytes is 2^64, which wraps to entry 0.
        TEST_METHOD (TableIndexThatWrapsFails)
        {
            constexpr uint64_t                         kWrappingIndex = (uint64_t) 1 << 62;
            HRESULT                                    hr             = S_OK;
            DwarfImageBuilder                          builder;
            std::map<std::string, std::vector<Byte>>   built;
            DwarfSections                              sections;
            std::string                                text;
            uint32_t                                   address        = 0;
            uint64_t                                   offset         = 0;



            builder.AddString ("main");
            builder.AddAddress (0x2003);
            builder.AddRangeList ({ DW_RLE_end_of_list });
            built = builder.BuildSections();
            DwarfImageBuilder::FillSections (built, sections);

            hr = sections.GetStringByIndex (kWrappingIndex, DwarfImageBuilder::kStrOffsetsBase, text);
            Assert::IsTrue (FAILED (hr), L"string index");

            hr = sections.GetAddressByIndex (kWrappingIndex, DwarfImageBuilder::kAddrBase, sizeof (uint32_t), address);
            Assert::IsTrue (FAILED (hr), L"address index");

            hr = sections.GetListOffset (sections.rnglists, DwarfImageBuilder::kListsBase, kWrappingIndex, offset);
            Assert::IsTrue (FAILED (hr), L"list index");
        }



        TEST_METHOD (ReferenceThatWrapsRefersToNoDie)
        {
            std::vector<Byte>   bytes  = { 0x0c, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
            ByteCursor          cursor (bytes);
            DwarfAttributeSpec  spec;
            DwarfFormValue      value;
            std::string         error;



            spec.form = DW_FORM_ref8;

            Assert::AreEqual (S_OK, DwarfAbbrev::ReadValue (cursor, spec, 0x100, sizeof (uint32_t), value, error));
            Assert::AreEqual (DwarfAbbrev::kNoReference, value.unsignedValue);
        }
    };
}
