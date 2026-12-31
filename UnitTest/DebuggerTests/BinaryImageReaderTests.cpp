#include "Pch.h"

#include "Core/AppleSingleCodec.h"
#include "Debugger/BinaryImageReader.h"
#include "Core/TextEncoding.h"
#include "Debugger/CDebug/ElfImage.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BinaryImageReaderTests
//
//  Intel HEX and S-records with their checksums and several segments,
//  AppleSingle with its aux type, DOS 3.3 binary and raw chosen explicitly,
//  an llvm-mos ELF's loadable segments and entry point, and detection that
//  never guesses a header.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BinaryImageReaderTests)
    {
    public:

        static std::vector<Byte> Bytes (const std::string & text)
        {
            return std::vector<Byte> (text.begin(), text.end());
        }

        static BinaryImage ReadOk (const std::vector<Byte> & content, std::optional<BinaryFormat> format, std::optional<Word> address)
        {
            BinaryImage  image;
            std::string  error;
            HRESULT      hr = BinaryImageReader::Read (content, format, address, image, error);



            Assert::AreEqual (S_OK, hr, TextEncoding::NarrowToWide (error).c_str());
            Assert::IsTrue   (!image.segments.empty(), L"an image has at least one segment");
            return image;
        }

        static void ReadFails (const std::vector<Byte> & content, std::optional<BinaryFormat> format, std::optional<Word> address, const char * fragment)
        {
            BinaryImage  image;
            std::string  error;
            HRESULT      hr = BinaryImageReader::Read (content, format, address, image, error);



            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (error.find (fragment) != std::string::npos, TextEncoding::NarrowToWide (error).c_str());
        }



        TEST_METHOD (IntelHex_Checksums_Segments_Entry)
        {
            //  Two data records that join, one apart, and a start address.
            static constexpr const char * kFile =
                ":03030000A94160B0\r\n"
                ":0103030060" "99" "\n"
                ":020400000102F7\n"
                ":0400000500000300F4\n"
                ":00000001FF\n";

            BinaryImage  image = ReadOk (Bytes (kFile), std::nullopt, std::nullopt);



            Assert::AreEqual ((int) BinaryFormat::IntelHex, (int) image.format);
            Assert::AreEqual ((size_t) 2,      image.segments.size());
            Assert::AreEqual ((Word) 0x0300,   image.segments[0].address);
            Assert::AreEqual ((size_t) 4,      image.segments[0].bytes.size(), L"$0300-$0303 joined into one segment");
            Assert::AreEqual ((Byte) 0x60,     image.segments[0].bytes[3]);
            Assert::AreEqual ((Word) 0x0400,   image.segments[1].address);
            Assert::AreEqual ((Byte) 0x02,     image.segments[1].bytes[1]);
            Assert::IsTrue   (image.entry.has_value());
            Assert::AreEqual ((Word) 0x0300,   *image.entry);

            ReadFails (Bytes (":03030000A94160B1\n"), BinaryFormat::IntelHex, std::nullopt, "checksum");
            ReadFails (Bytes (kFile), std::nullopt, (Word) 0x0300, "has its load addresses in it");
            Assert::AreEqual ((int) BinaryFormat::Raw, (int) ReadOk (Bytes (":03030000A94160B1\n"), std::nullopt, (Word) 0x0300).format,
                              L"a record whose checksum fails is not taken for Intel HEX");
        }



        //  Nothing after the end-of-file record is read: a DOS Ctrl-Z, or any
        //  padding a tool writes after it.
        TEST_METHOD (IntelHex_StopsAtTheEndOfFileRecord)
        {
            for (const char * file : { ":01030000EA12\n:00000001FF\n\x1A",
                                       ":01030000EA12\n:00000001FF\nnot a record\n" })
            {
                BinaryImage  image = ReadOk (Bytes (file), BinaryFormat::IntelHex, std::nullopt);



                Assert::AreEqual ((size_t) 1, image.segments.size());
                Assert::AreEqual ((Byte) 0xEA, image.segments[0].bytes[0]);
            }
        }



        TEST_METHOD (SRecord_Checksums_Segments_Entry)
        {
            static constexpr const char * kFile =
                "S00600004844521B\n"
                "S1060300A94160AC\n"
                "S10403036095\n"
                "S2060004000102F2\n"
                "S9030300F9\n";

            BinaryImage  image = ReadOk (Bytes (kFile), std::nullopt, std::nullopt);



            Assert::AreEqual ((int) BinaryFormat::SRecord, (int) image.format);
            Assert::AreEqual ((size_t) 2,    image.segments.size());
            Assert::AreEqual ((Word) 0x0300, image.segments[0].address);
            Assert::AreEqual ((size_t) 4,    image.segments[0].bytes.size());
            Assert::AreEqual ((Word) 0x0400, image.segments[1].address, L"an S2 record's 24-bit address");
            Assert::AreEqual ((Word) 0x0300, image.entry.value_or (0));

            ReadFails (Bytes ("S1060300A9416011\n"), BinaryFormat::SRecord, std::nullopt, "checksum");
        }



        //  A line with a valid count and checksum can be too short for
        //  what its type reads: an S-record for its address, an Intel HEX
        //  segment, linear or start record for its two or four bytes.
        TEST_METHOD (ARecordTooShortForItsTypeFails)
        {
            ReadFails (Bytes ("S2030000FC\n"),  BinaryFormat::SRecord,  std::nullopt, "too short");
            ReadFails (Bytes ("S3030000FC\n"),  BinaryFormat::SRecord,  std::nullopt, "too short");
            ReadFails (Bytes ("S7030000FC\n"),  BinaryFormat::SRecord,  std::nullopt, "too short");
            ReadFails (Bytes (":00000002FE\n"), BinaryFormat::IntelHex, std::nullopt, "data bytes");
            ReadFails (Bytes (":00000004FC\n"), BinaryFormat::IntelHex, std::nullopt, "data bytes");
            ReadFails (Bytes (":00000003FD\n"), BinaryFormat::IntelHex, std::nullopt, "data bytes");
            ReadFails (Bytes (":00000005FB\n"), BinaryFormat::IntelHex, std::nullopt, "data bytes");
        }



        TEST_METHOD (AppleSingle_AddressFromAuxType_OrGiven)
        {
            AppleSingleFile    file;
            std::vector<Byte>  bytes;
            BinaryImage        image;



            file.data          = { 0xA9, 0x41, 0x60 };
            file.hasProDosInfo = true;
            file.fileType      = 0x06;
            file.auxType       = 0x2000;
            AppleSingleCodec::Encode (file, bytes);

            image = ReadOk (bytes, std::nullopt, std::nullopt);
            Assert::AreEqual ((int) BinaryFormat::AppleSingle, (int) image.format);
            Assert::AreEqual ((Word) 0x2000, image.segments.at (0).address, L"the aux type is the load address");
            Assert::AreEqual ((size_t) 3,    image.segments[0].bytes.size());

            image = ReadOk (bytes, std::nullopt, (Word) 0x0300);
            Assert::AreEqual ((Word) 0x0300, image.segments.at (0).address, L"a given address overrides it");

            file.hasProDosInfo = false;
            AppleSingleCodec::Encode (file, bytes);
            ReadFails (bytes, std::nullopt, std::nullopt, "AppleSingle file has no load address");
            Assert::AreEqual ((Word) 0x0400, ReadOk (bytes, std::nullopt, (Word) 0x0400).segments.at (0).address);
        }



        TEST_METHOD (Dos33AndRaw_ExplicitOnly_NeverGuessed)
        {
            std::vector<Byte>  dos = { 0x00, 0x03, 0x03, 0x00, 0xA9, 0x41, 0x60 };
            BinaryImage        image;



            image = ReadOk (dos, BinaryFormat::Dos33Binary, std::nullopt);
            Assert::AreEqual ((Word) 0x0300, image.segments.at (0).address);
            Assert::AreEqual ((size_t) 3,    image.segments[0].bytes.size());
            Assert::AreEqual ((Byte) 0xA9,   image.segments[0].bytes[0]);

            image = ReadOk (dos, BinaryFormat::Dos33Binary, (Word) 0x0800);
            Assert::AreEqual ((Word) 0x0800, image.segments.at (0).address, L"a given address overrides the header");

            image = ReadOk (dos, std::nullopt, (Word) 0x0300);
            Assert::AreEqual ((int) BinaryFormat::Raw, (int) image.format, L"a header is never guessed");
            Assert::AreEqual ((size_t) 7,    image.segments.at (0).bytes.size());

            ReadFails (dos, std::nullopt, std::nullopt, "Type the address");
            ReadFails (std::vector<Byte> { 0x00, 0x03, 0x10, 0x00, 0xA9 }, BinaryFormat::Dos33Binary, std::nullopt, "header's length");
            ReadFails (std::vector<Byte>(), std::nullopt, (Word) 0x0300, "empty");
        }



        TEST_METHOD (FormatWords)
        {
            BinaryFormat  format = BinaryFormat::Raw;



            Assert::IsTrue   (BinaryImageReader::TryGetFormatName ("dos", format));
            Assert::AreEqual ((int) BinaryFormat::Dos33Binary, (int) format);
            Assert::IsTrue   (BinaryImageReader::TryGetFormatName ("HEX", format));
            Assert::AreEqual ((int) BinaryFormat::IntelHex, (int) format);
            Assert::IsFalse  (BinaryImageReader::TryGetFormatName ("BIN", format));
            Assert::AreEqual (std::string ("DOS 3.3 binary"), std::string (BinaryImageReader::GetFormatName (BinaryFormat::Dos33Binary)));
        }
    

        //  Code at $2000 and data at $2100 with file bytes, and .bss at $2200
        //  with none; the entry point is $2003.
        TEST_METHOD (AnElfLoadsItsSegmentsWithFileBytesAndItsEntry)
        {
            DwarfImageBuilder  builder;
            BinaryImage        image;



            builder.SetEntry   (0x2003);
            builder.AddSegment (0x2000, { 0x4C, 0x03, 0x20, 0x60 }, 4, ElfImage::kSegmentRead | ElfImage::kSegmentExecute);
            builder.AddSegment (0x2100, { 0x01, 0x02 },             2, ElfImage::kSegmentRead | ElfImage::kSegmentWrite);
            builder.AddSegment (0x2200, {},                         8, ElfImage::kSegmentRead | ElfImage::kSegmentWrite);

            image = ReadOk (builder.Build(), std::nullopt, std::nullopt);

            Assert::AreEqual ((int) BinaryFormat::Elf, (int) image.format, L"an ELF is known by its magic");
            Assert::AreEqual ((size_t) 2,      image.segments.size(), L"a segment without file bytes loads nothing");
            Assert::AreEqual ((Word) 0x2000,   image.segments[0].address);
            Assert::AreEqual ((size_t) 4,      image.segments[0].bytes.size());
            Assert::AreEqual ((Word) 0x2100,   image.segments[1].address);
            Assert::AreEqual ((Word) 0x2003,   image.entry.value_or (0));

            ReadFails (builder.Build(), std::nullopt, (Word) 0x0300, "without an address");
        }
    };
}
