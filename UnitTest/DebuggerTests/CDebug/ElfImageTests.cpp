#include "Pch.h"

#include "Debugger/CDebug/ElfImage.h"
#include "DebuggerTests/CDebug/DwarfImageBuilder.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  ElfImageTests
//
//  ELF32 images built in memory: the entry point, PT_LOAD segments with and
//  without file bytes, sections by name, symbols, and the images that fail
//  Parse with a reason.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    static constexpr Byte  s_kSymbolFunction = 2;
    static constexpr Byte  s_kSymbolObject   = 1;
    static constexpr Byte  s_kSymbolNoType   = 0;
    static constexpr Byte  s_kBindGlobal     = 1;
    static constexpr Byte  s_kBindLocal      = 0;



    TEST_CLASS (ElfImageTests)
    {
    public:

        static std::vector<Byte> BuildProgram()
        {
            DwarfImageBuilder  builder;



            builder.SetEntry (0x2003);
            builder.AddSegment (0x2000, { 0x4c, 0x03, 0x20 }, 3, ElfImage::kSegmentRead | ElfImage::kSegmentExecute);
            builder.AddSegment (0x0060, {}, 0x12, ElfImage::kSegmentRead | ElfImage::kSegmentWrite);
            builder.AddSection (".text", { 0xa9, 0x00, 0x60 });
            builder.AddSection (".debug_info", { 1, 2, 3, 4 });
            builder.AddSymbol ("main",  0x2154, 260, s_kSymbolFunction, s_kBindGlobal);
            builder.AddSymbol ("count", 0x0060, 2,   s_kSymbolObject,   s_kBindLocal);
            builder.AddSymbol ("__rc0", 0x0000, 0,   s_kSymbolNoType,   s_kBindGlobal);
            return builder.Build();
        }



        TEST_METHOD (EntryIsTheHeaderEntry)
        {
            std::vector<Byte>  bytes = BuildProgram();
            ElfImage           image;
            std::string        error;



            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));
            Assert::AreEqual (0x2003u, image.GetEntry());
        }



        TEST_METHOD (LoadSegmentsHaveTheirAddressFlagsAndBytes)
        {
            std::vector<Byte>  bytes = BuildProgram();
            ElfImage           image;
            std::string        error;



            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));
            Assert::AreEqual ((size_t) 2, image.GetSegments().size());

            Assert::AreEqual (0x2000u, image.GetSegments()[0].physicalAddress);
            Assert::AreEqual (3u,      image.GetSegments()[0].memorySize);
            Assert::AreEqual (ElfImage::kSegmentRead | ElfImage::kSegmentExecute, image.GetSegments()[0].flags);
            Assert::IsTrue (image.GetSegments()[0].fileBytes == std::vector<Byte> { 0x4c, 0x03, 0x20 });
        }



        TEST_METHOD (SegmentWithNoFileBytesHasOnlyAMemorySize)
        {
            std::vector<Byte>  bytes = BuildProgram();
            ElfImage           image;
            std::string        error;



            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));
            Assert::AreEqual (0x60u, image.GetSegments()[1].physicalAddress);
            Assert::AreEqual (0x12u, image.GetSegments()[1].memorySize);
            Assert::IsTrue   (image.GetSegments()[1].fileBytes.empty());
        }



        TEST_METHOD (SectionsAreFoundByName)
        {
            std::vector<Byte>       bytes = BuildProgram();
            ElfImage                image;
            std::string             error;
            std::span<const Byte>   text;



            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));

            text = image.GetSectionBytes (".text");
            Assert::IsTrue  (std::vector<Byte> (text.begin(), text.end()) == std::vector<Byte> { 0xa9, 0x00, 0x60 });
            Assert::IsTrue  (image.HasSection (".debug_info"));
            Assert::IsFalse (image.HasSection (".debug_frame"));
            Assert::IsTrue  (image.GetSectionBytes (".debug_frame").empty());
        }



        TEST_METHOD (SymbolsHaveNameValueSizeAndKind)
        {
            std::vector<Byte>   bytes  = BuildProgram();
            ElfImage            image;
            std::string         error;
            const ElfSymbol   * main   = nullptr;
            const ElfSymbol   * count  = nullptr;
            const ElfSymbol   * rc0    = nullptr;



            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));
            Assert::AreEqual ((size_t) 3, image.GetSymbols().size(), L"the null symbol is not listed");

            main  = image.FindSymbol ("main");
            count = image.FindSymbol ("count");
            rc0   = image.FindSymbol ("__rc0");

            Assert::IsNotNull (main);
            Assert::IsNotNull (count);
            Assert::IsNotNull (rc0);
            Assert::AreEqual (0x2154u, main->value);
            Assert::AreEqual (260u,    main->size);
            Assert::IsTrue   (main->kind == ElfSymbolKind::Function);
            Assert::IsTrue   (main->isGlobal);
            Assert::IsTrue   (count->kind == ElfSymbolKind::Object);
            Assert::IsFalse  (count->isGlobal);
            Assert::IsTrue   (rc0->kind == ElfSymbolKind::Other);
            Assert::IsNull   (image.FindSymbol ("absent"));
        }



        TEST_METHOD (BadMagicFailsWithAReason)
        {
            HRESULT            hr    = S_OK;
            std::vector<Byte>  bytes = BuildProgram();
            ElfImage           image;
            std::string        error;



            bytes[1] = 'X';

            hr = ElfImage::Parse (bytes, image, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsFalse (ElfImage::IsElf (bytes));
            Assert::IsTrue  (error.find ("magic") != std::string::npos);
        }



        TEST_METHOD (SixtyFourBitClassFails)
        {
            HRESULT            hr      = S_OK;
            DwarfImageBuilder  builder;
            std::vector<Byte>  bytes;
            ElfImage           image;
            std::string        error;



            builder.SetElfClass (2);
            bytes = builder.Build();

            hr = ElfImage::Parse (bytes, image, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (error.find ("class 2") != std::string::npos);
        }



        TEST_METHOD (WrongMachineFails)
        {
            HRESULT            hr      = S_OK;
            DwarfImageBuilder  builder;
            std::vector<Byte>  bytes;
            ElfImage           image;
            std::string        error;



            builder.SetMachine (0x3e);
            bytes = builder.Build();

            hr = ElfImage::Parse (bytes, image, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (error.find ("machine 62") != std::string::npos);
        }



        TEST_METHOD (TruncatedSectionFails)
        {
            HRESULT            hr    = S_OK;
            std::vector<Byte>  bytes = BuildProgram();
            ElfImage           image;
            std::string        error;



            bytes.resize (bytes.size() - 1);

            hr = ElfImage::Parse (bytes, image, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsTrue (error.find ("past the end") != std::string::npos);
            Assert::IsTrue (image.GetSections().empty(), L"the image is empty after a failed parse");
        }



        TEST_METHOD (TruncatedHeaderFails)
        {
            HRESULT            hr    = S_OK;
            std::vector<Byte>  bytes = { 0x7f, 'E', 'L', 'F', 1, 1, 1 };
            ElfImage           image;
            std::string        error;



            hr = ElfImage::Parse (bytes, image, error);
            Assert::IsTrue (FAILED (hr));
            Assert::IsFalse (error.empty());
        }



        //  The section name table changed to a SHT_NOBITS section whose file
        //  offset is past the end of the file.
        TEST_METHOD (NoBitsSectionPastTheEndOfTheFileIsEmpty)
        {
            constexpr size_t    kSectionTableField = 32;
            constexpr size_t    kNameIndexField    = 50;
            constexpr size_t    kSectionHeaderSize = 40;
            constexpr size_t    kTypeField         = 4;
            constexpr size_t    kOffsetField       = 16;
            constexpr Byte      kNoBits            = 8;
            std::vector<Byte>   bytes              = BuildProgram();
            ElfImage            image;
            std::string         error;
            size_t              header             = 0;



            for (size_t i = 0; i < sizeof (uint32_t); i++)
            {
                header |= (size_t) bytes[kSectionTableField + i] << (i * 8);
            }

            header += bytes[kNameIndexField] * kSectionHeaderSize;
            bytes[header + kTypeField] = kNoBits;
            std::fill_n (bytes.begin() + header + kOffsetField, sizeof (uint32_t), (Byte) 0xff);

            Assert::AreEqual (S_OK, ElfImage::Parse (bytes, image, error));
            Assert::IsFalse  (image.GetSections().empty());
            Assert::IsTrue   (image.GetSections()[1].name.empty(), L"no name table, so no names");
            Assert::IsTrue   (image.GetSectionBytes ("").empty());
        }
    };
}
