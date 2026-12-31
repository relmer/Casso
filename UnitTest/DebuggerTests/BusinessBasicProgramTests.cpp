#include "Pch.h"

#include "Debugger/Basic/BasicProgramFactory.h"
#include "Debugger/Basic/BasicStopMonitor.h"
#include "Debugger/Basic/BusinessBasicProgram.h"
#include "Debugger/Basic/BusinessBasicTokenizer.h"
#include "Debugger/BreakpointTable.h"
#include "DebuggerTests/MockExpressionContext.h"
#include "Ui/Debugger/Panes/BasicPanes.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  BusinessBasicProgramTests
//
//  The Business BASIC reader against memory images the tests build: a
//  ten-line program, its variable and array tables, its strings and a GOSUB
//  inside a FOR on the stack, at release 1.23's pointers (research R19).
//  The bytes are the ones the interpreter wrote for the program in a
//  scenario run. No image of the interpreter itself is used.
//
////////////////////////////////////////////////////////////////////////////////

namespace DebuggerTests
{
    TEST_CLASS (BusinessBasicProgramTests)
    {
    public:

        static constexpr size_t  kBanks = 3;

        using Linear = uint32_t;

        static const BusinessBasicRelease & GetRelease() { return BusinessBasicRelease::Get (BusinessBasicRelease::Version::Basic123); }

        struct Image
        {
            std::vector<Byte>               view   = std::vector<Byte> (0x10000);
            std::vector<std::vector<Byte>>  banks  = std::vector<std::vector<Byte>> (kBanks, std::vector<Byte> (0x8000));
            std::vector<Byte>               system = std::vector<Byte> (0x10000);

            void SetPointer (Byte offset, Byte extension, Word address)
            {
                view[BusinessBasicProgram::kZeroPage + offset]     = (Byte) address;
                view[BusinessBasicProgram::kZeroPage + offset + 1] = (Byte) (address >> 8);
                view[BusinessBasicProgram::kExtension + offset + 1] = extension;
            }

            void Put (size_t bank, Word at, std::initializer_list<Byte> bytes)
            {
                std::ranges::copy (bytes, banks[bank].begin() + at);
            }

            void Apply (const std::vector<BusinessBasicProgram::Write> & writes)
            {
                for (const BusinessBasicProgram::Write & write : writes)
                {
                    if (write.at.GetSpace() == DebugAddressSpace::Bank)
                    {
                        banks[write.at.GetBank()][write.at.GetAddress() - DebugAddress::kFirstBanked] = write.value;
                    }
                    else
                    {
                        view[write.at.GetAddress()]   = write.value;
                        system[write.at.GetAddress()] = write.value;
                    }
                }
            }

            Linear GetPointer (Byte offset) const
            {
                Word  address = (Word) (view[BusinessBasicProgram::kZeroPage + offset] | (view[BusinessBasicProgram::kZeroPage + offset + 1] << 8));

                return (Linear) (view[BusinessBasicProgram::kExtension + offset + 1] & 0x0F) * 0x8000 + address;
            }

            BusinessBasicProgram Program() const
            {
                return BusinessBasicProgram (GetRelease(),
                                             [this] (Word address) { return view[address]; },
                                             [this] (Byte bank, Word address, Byte & value)
                                             {
                                                 if (bank == BusinessBasicProgram::kSystemBank)
                                                 {
                                                     value = system[address];
                                                     return true;
                                                 }

                                                 value = (bank < kBanks) ? banks[bank][address] : 0;
                                                 return bank < kBanks;
                                             });
            }
        };


        //  10 A=1.5:B%=7  20 C&=123456789012  30 D$="HELLO"  40 DIM E(3),F$(2)
        //  50 FOR I=1 TO 3 STEP 1  60 E(I)=I*2  70 GOSUB 100  80 NEXT I
        //  90 END  100 PRINT TAB(2);A:GOTO 100, stopped at line 100's first
        //  statement in the first pass of the loop.
        static Image MakeProgram()
        {
            Image  image;



            image.Put (0, 0x0201, { 0x0E, 0x0A, 0x00, 'A', '=', '1', '.', '5', ':', 'B', '%', '=', '7', 0x00,
                                    0x13, 0x14, 0x00, 'C', '&', '=', '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '1', '2', 0x00,
                                    0x0E, 0x1E, 0x00, 'D', '$', '=', '"', 'H', 'E', 'L', 'L', 'O', '"', 0x00,
                                    0x0F, 0x28, 0x00, 0x85, 'E', '(', '3', ')', ',', 'F', '$', '(', '2', ')', 0x00,
                                    0x0E, 0x32, 0x00, 0x81, 'I', '=', '1', 0xFF, 0x81, '3', 0xFF, 0x87, '1', 0x00,
                                    0x0C, 0x3C, 0x00, 'E', '(', 'I', ')', '=', 'I', '*', '2', 0x00,
                                    0x08, 0x46, 0x00, 0xBE, '1', '0', '0', 0x00,
                                    0x06, 0x50, 0x00, 0x82, 'I', 0x00,
                                    0x05, 0x5A, 0x00, 0x80, 0x00,
                                    0x10, 0x64, 0x00, 0xD9, 0xFF, 0x80, '2', ')', ';', 'A', ':', 0xBA, '1', '0', '0', 0x00,
                                    0x00, 0x00, 0x00 });

            //  E(3) with E(1) = 2, then F$(2).
            image.Put (0, 0x027F, { 0x17, 0x00, 'E', 0x00, 0x01, 0x00, 0x04,
                                    0x00, 0x00, 0x00, 0x00, 0x82, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
                                    0x10, 0x00, 'F', 0xFF, 0x01, 0x00, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 });

            image.Put (0, 0x02A6, { 0x07, 'A', 0x00, 0x81, 0x40, 0x00, 0x00,
                                    0x05, 'B', 0x80, 0x00, 0x07,
                                    0x0B, 'C', 0x40, 0x00, 0x00, 0x00, 0x1C, 0xBE, 0x99, 0x1A, 0x14,
                                    0x06, 'D', 0xFF, 0x05, 0x08, 0x00,
                                    0x07, 'I', 0x00, 0x81, 0x00, 0x00, 0x00 });

            image.Put (1, 0x6FF8, { 'H', 'E', 'L', 'L', 'O' });

            image.SetPointer (BusinessBasicProgram::kTxtTab, 0x80, 0x0201);
            image.SetPointer (BusinessBasicProgram::kAryTab, 0x80, 0x027F);
            image.SetPointer (BusinessBasicProgram::kVarTab, 0x80, 0x02A6);
            image.SetPointer (BusinessBasicProgram::kStrEnd, 0x80, 0x02CA);
            image.SetPointer (BusinessBasicProgram::kMemSiz, 0x81, 0x7000);
            image.SetPointer (BusinessBasicProgram::kTxtPtr, 0x80, 0x026F);
            image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kCurLin]     = 100;
            image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kCurLin + 1] = 0;
            image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kRemStk]     = 0xE4;

            std::ranges::copy (std::initializer_list<Byte> { 0xBE, 0x46, 0x00, 0xFF, 0x80, 0x5F,
                                                             0x81, 0x00, 0xE0, 0xFF, 0x81, 0x80, 0x00, 0x00, 0x00, 0x01,
                                                             0x82, 0x40, 0x00, 0x00, 0x00, 0x32, 0x00, 0xFF, 0x80, 0x4B },
                               image.view.begin() + 0x1BE5);
            return image;
        }


        TEST_METHOD (Listing_IsAsListPrintsIt)
        {
            Image                     image = MakeProgram();
            std::vector<BasicLine>    lines;
            std::vector<std::string>  rows;



            Assert::IsTrue (image.Program().TryGetListing (lines));
            rows = BusinessBasicProgram::GetListRows (lines);

            Assert::AreEqual ((size_t) 10, rows.size());
            Assert::AreEqual (std::string (" 10   A=1.5:B%=7"),            rows[0]);
            Assert::AreEqual (std::string (" 30   D$=\"HELLO\""),          rows[2]);
            Assert::AreEqual (std::string (" 40   DIM E(3),F$(2)"),        rows[3]);
            Assert::AreEqual (std::string (" 50   FOR I=1 TO 3 STEP 1"),   rows[4]);
            Assert::AreEqual (std::string (" 70   GOSUB 100"),             rows[6]);
            Assert::AreEqual (std::string (" 100  PRINT TAB(2);A:GOTO 100"), rows[9]);
        }


        TEST_METHOD (Listing_SpacesWordsAsListDoes)
        {
            Image                   image = MakeProgram();
            std::vector<BasicLine>  lines;



            //  20 IF A>1 THEN PRINT"X";TAB(3);SIN(A) ELSE GOTO 10, as LIST
            //  printed it in the scenario run.
            image.Put (0, 0x0201, { 0x1C, 0x14, 0x00, 0xBB, 'A', '>', '1', 0xFF, 0x84, 0xD9, '"', 'X', '"', ';', 0xFF, 0x80, '3', ')', ';',
                                    0xFF, 0xB4, 'A', ')', 0xDB, 0xBA, '1', '0', 0x00, 0x00 });
            image.Program().TryGetListing (lines);

            Assert::AreEqual (std::string ("IF A>1 THEN PRINT\"X\"; TAB(3);SIN(A) ELSE GOTO 10"), lines[0].text);
        }


        TEST_METHOD (Line_IsTheLineBeingRun)
        {
            Image  image = MakeProgram();



            Assert::AreEqual (100, (int) image.Program().GetCurrentLine().value());
            Assert::IsTrue  (image.Program().IsAtLineStart (100));
            Assert::IsFalse (image.Program().IsAtPrompt (0xE4));
            Assert::AreEqual ((Word) 0x6E, image.Program().GetTextPointer (true));
        }


        TEST_METHOD (Line_DirectModeHasNone)
        {
            Image  image = MakeProgram();



            image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kCurLin + 1] = 0xFF;

            Assert::IsFalse (image.Program().GetCurrentLine().has_value());
            Assert::IsTrue  (image.Program().IsAtPrompt (0xE4));
        }


        TEST_METHOD (Variables_EveryTypeWithItsValue)
        {
            Image                       image = MakeProgram();
            std::vector<BasicVariable>  variables;



            image.Program().GetVariables (variables);

            Assert::AreEqual ((size_t) 5, variables.size());
            Assert::AreEqual (std::string ("A"),            variables[0].name);
            Assert::AreEqual (std::string ("1.5"),          variables[0].value);
            Assert::AreEqual (std::string ("B%"),           variables[1].name);
            Assert::AreEqual (std::string ("7"),            variables[1].value);
            Assert::AreEqual (std::string ("C&"),           variables[2].name);
            Assert::IsTrue   (variables[2].type == BasicType::LongInteger);
            Assert::AreEqual (std::string ("123456789012"), variables[2].value);
            Assert::AreEqual (std::string ("D$"),           variables[3].name);
            Assert::AreEqual (std::string ("HELLO"),        variables[3].value);
            Assert::AreEqual (std::string ("I"),            variables[4].name);
            Assert::AreEqual (std::string ("1"),            variables[4].value);
        }


        TEST_METHOD (Variables_LongNameAndNegativeLongInteger)
        {
            Image                       image = MakeProgram();
            std::vector<BasicVariable>  variables;



            image.Put (0, 0x02A6, { 0x13, 'L', 'O', 'N', 'G', '.', 'N', 'A', 'M', 'E', 0x40, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFB });
            image.SetPointer (BusinessBasicProgram::kStrEnd, 0x80, 0x02B9);
            image.Program().GetVariables (variables);

            Assert::AreEqual ((size_t) 1, variables.size());
            Assert::AreEqual (std::string ("LONG.NAME&"), variables[0].name);
            Assert::AreEqual (std::string ("-5"),         variables[0].value);
        }


        TEST_METHOD (Arrays_SizesAndElements)
        {
            Image                    image = MakeProgram();
            std::vector<BasicArray>  arrays;



            image.Program().GetArrays (arrays);

            Assert::AreEqual ((size_t) 2, arrays.size());
            Assert::AreEqual (std::string ("E"), arrays[0].name);
            Assert::AreEqual (4, arrays[0].sizes[0]);
            Assert::AreEqual ((size_t) 4, arrays[0].values.size());
            Assert::AreEqual (std::string ("2"), arrays[0].values[1]);
            Assert::AreEqual (std::string ("F$"), arrays[1].name);
            Assert::AreEqual ((size_t) 3, arrays[1].values.size());
        }


        TEST_METHOD (Frames_GosubInsideFor)
        {
            Image                    image = MakeProgram();
            std::vector<BasicFrame>  frames;



            image.Program().GetFrames (frames);

            Assert::AreEqual ((size_t) 2, frames.size());
            Assert::IsTrue   (frames[0].kind == BasicFrameKind::Gosub);
            Assert::AreEqual (70, (int) frames[0].line);
            Assert::IsTrue   (frames[1].kind == BasicFrameKind::For);
            Assert::AreEqual (50, (int) frames[1].line);
            Assert::AreEqual (std::string ("I"), frames[1].variable);
            Assert::AreEqual (std::string ("3"), frames[1].limit);
            Assert::AreEqual (std::string ("1"), frames[1].step);
        }


        TEST_METHOD (References_ValuesByName)
        {
            Image                 image   = MakeProgram();
            BusinessBasicProgram  program = image.Program();
            BasicReference        reference;



            Assert::IsTrue   (BusinessBasicProgram::TryParseReference ("e(1)", reference));
            Assert::AreEqual (std::string ("2"), program.GetValueText (reference));
            Assert::IsTrue   (BusinessBasicProgram::TryParseReference ("C&", reference));
            Assert::AreEqual (std::string ("123456789012"), program.GetValueText (reference));
            Assert::IsTrue   (BusinessBasicProgram::TryParseReference ("D$", reference));
            Assert::AreEqual (std::string ("HELLO"), program.GetValueText (reference));
            Assert::IsTrue   (BusinessBasicProgram::TryParseReference ("Z", reference));
            Assert::IsTrue   (program.GetValueBytes (reference).empty());
            Assert::IsFalse  (BusinessBasicProgram::TryParseReference ("1A", reference));
            Assert::IsFalse  (BusinessBasicProgram::TryParseReference ("A(", reference));
        }


        TEST_METHOD (Numbers_AsPrintWritesThem)
        {
            Assert::AreEqual (std::string ("1E+12"),        BusinessBasicProgram::FormatNumber (1e12));
            Assert::AreEqual (std::string ("-1.23457E-03"), BusinessBasicProgram::FormatNumber (-0.0012345678));
            Assert::AreEqual (std::string (".5"),           BusinessBasicProgram::FormatNumber (0.5));
            Assert::AreEqual (std::string ("123.456"),      BusinessBasicProgram::FormatNumber (123.456));
            Assert::AreEqual (std::string ("-2.5"),         BusinessBasicProgram::FormatNumber (-2.5));
            Assert::AreEqual (std::string ("0"),            BusinessBasicProgram::FormatNumber (0));
        }


        TEST_METHOD (Errors_HaveTheInterpretersText)
        {
            Image  image = MakeProgram();



            Assert::AreEqual (std::string ("TYPE MISMATCH"),       image.Program().GetErrorMessage (16));
            Assert::AreEqual (std::string ("UNDEF'D STATEMENT"),   image.Program().GetErrorMessage (8));
            Assert::AreEqual (std::string ("VARIABLE"),            image.Program().GetErrorMessage (21));
            Assert::AreEqual (std::string ("DEVICE DISCONNECTED"), image.Program().GetErrorMessage (37));
            Assert::AreEqual (std::string ("DUPLICATE VOLUME"),    image.Program().GetErrorMessage (40));
            Assert::AreEqual (std::string ("ERROR 41"),            image.Program().GetErrorMessage (41));
        }


        static std::string GetListing (const Image & image)
        {
            std::vector<BasicLine>  lines;
            std::string             listing;



            Assert::IsTrue (image.Program().TryGetListing (lines));

            for (const std::string & row : BusinessBasicProgram::GetListRows (lines))
            {
                listing += row + "\n";
            }

            return listing;
        }


        //  The program's bytes are the interpreter's, so its listing has to
        //  tokenize to them.
        TEST_METHOD (TheListing_TokenizesToTheBytesInMemory)
        {
            static constexpr Word  kStart = 0x0201;
            static constexpr Word  kEnd   = 0x027F;
            Image                  image  = MakeProgram();
            std::vector<Byte>      program;
            ApplesoftListingError  error;
            HRESULT                hr     = S_OK;



            hr = BusinessBasicTokenizer::Tokenize (GetListing (image), GetRelease(), program, error);
            Assert::IsTrue (SUCCEEDED (hr), TextEncoding::Utf8ToWide (error.reason).c_str());
            Assert::IsTrue (program == std::vector<Byte> (image.banks[0].begin() + kStart, image.banks[0].begin() + kEnd));
            Assert::IsTrue (program == image.Program().GetProgramBytes());
        }


        TEST_METHOD (LoadWrites_PutTheProgramAndEmptyTheTables)
        {
            Image                                     image     = MakeProgram();
            std::vector<Byte>                         program   = { 0x07, 0x0A, 0x00, 'A', '=', '6', 0x00, 0x00, 0x00, 0x00 };
            std::vector<BusinessBasicProgram::Write>  writes;
            std::vector<BasicLine>                    lines;
            std::vector<BasicVariable>                variables;
            Linear                                    end       = 0x0201 + (Linear) program.size();



            Assert::IsTrue (image.Program().TryMakeLoadWrites (program, writes));
            image.Apply (writes);

            Assert::IsTrue (image.Program().TryGetListing (lines));
            Assert::AreEqual ((size_t) 1, lines.size());
            Assert::AreEqual (std::string ("A=6"), lines[0].text);

            Assert::AreEqual (end, image.GetPointer (BusinessBasicProgram::kAryTab));
            Assert::AreEqual (end, image.GetPointer (BusinessBasicProgram::kVarTab));
            Assert::AreEqual (end, image.GetPointer (BusinessBasicProgram::kStrEnd));
            Assert::AreEqual (image.GetPointer (BusinessBasicProgram::kMemSiz), image.GetPointer (BusinessBasicProgram::kFreTop));

            image.Program().GetVariables (variables);
            Assert::IsTrue (variables.empty());
        }


        //  An extended pointer's page is from $02 up: an address in the
        //  first pages of bank 1 is written from bank 0.
        TEST_METHOD (LoadWrites_KeepAPointerAboveItsFirstPages)
        {
            Image                                     image   = MakeProgram();
            std::vector<Byte>                         program (0x8000 - 0x0201 + 0x10);
            std::vector<BusinessBasicProgram::Write>  writes;



            Assert::IsTrue (image.Program().TryMakeLoadWrites (program, writes));
            image.Apply (writes);

            Assert::AreEqual ((Byte) 0x80, image.view[BusinessBasicProgram::kExtension + BusinessBasicProgram::kVarTab + 1]);
            Assert::AreEqual ((Byte) 0x80, image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kVarTab + 1]);
            Assert::AreEqual ((Byte) 0x10, image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kVarTab]);
            Assert::AreEqual ((Byte) 0x00, image.banks[1][0x000F]);
        }


        TEST_METHOD (LoadWrites_AreNoneForAProgramThatReachesTheTop)
        {
            Image                                     image   = MakeProgram();
            std::vector<Byte>                         program (2 * 0x8000);
            std::vector<BusinessBasicProgram::Write>  writes;



            Assert::IsFalse (image.Program().TryMakeLoadWrites (program, writes));
            Assert::IsTrue (writes.empty());
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BusinessBasicStopTests
    //
    //  BasicStopMonitor over the same image: the line and variable
    //  breakpoints, the steps and the error stop, polled at release 1.23's
    //  addresses as the CPU would reach them.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (BusinessBasicStopTests)
    {
    public:

        class ImageContext : public MockExpressionContext
        {
        public:
            BusinessBasicProgramTests::Image  image = BusinessBasicProgramTests::MakeProgram();

            bool TryPeek (Word address, Byte & value) const override
            {
                value = image.view[address];
                return true;
            }

            bool TryPeekBank (Byte bank, Word address, Byte & value) const override
            {
                value = (bank < BusinessBasicProgramTests::kBanks) ? image.banks[bank][address] : 0;
                return bank < BusinessBasicProgramTests::kBanks;
            }
        };

        struct StopRig
        {
            int               nextId  = 0;
            BreakpointTable   table   { nextId };
            BasicStopMonitor  monitor { table };
            ImageContext      context;

            StopRig()
            {
                monitor.SetProgramSource ([] (const IDebugExpressionContext & from, std::string & reason) -> std::unique_ptr<IBasicProgram>
                {
                    (void) reason;
                    return std::make_unique<BusinessBasicProgram> (BusinessBasicProgramTests::GetRelease(),
                                                                   [&from] (Word address) { Byte value = 0; from.TryPeek (address, value); return value; },
                                                                   [&from] (Byte bank, Word address, Byte & value) { return from.TryPeekBank (bank, address, value); });
                });
            }

            //  TXTPTR on the token at `at` in bank 0, on line `line`.
            void MoveTo (Word line, Word at)
            {
                context.image.SetPointer (BusinessBasicProgram::kTxtPtr, 0x80, at);
                context.image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kCurLin]     = (Byte) line;
                context.image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kCurLin + 1] = (Byte) (line >> 8);
            }

            bool PollStatement() { return monitor.Poll (BusinessBasicProgramTests::GetRelease().GetStatementAddress(), context); }
        };


        TEST_METHOD (LineBreakpoint_StopsAsItsLineBegins)
        {
            StopRig  rig;



            rig.table.AddBasicLine (100);
            rig.MoveTo (100, 0x0277);
            Assert::IsFalse (rig.PollStatement(), L"GOTO 100 is line 100's second statement");

            rig.MoveTo (100, 0x026F);
            Assert::IsTrue   (rig.PollStatement(), L"line 100's first statement");
            Assert::IsTrue   (rig.monitor.GetStop().reason == StopReason::Breakpoint);
            Assert::AreEqual (100, (int) rig.monitor.GetStop().report.line.value_or (0));
        }


        TEST_METHOD (Steps_StatementAndLine)
        {
            StopRig      rig;
            std::string  error;



            Assert::IsTrue  (rig.monitor.TryBeginStep (BasicStepKind::Line, rig.context, error));
            rig.MoveTo (100, 0x0277);
            Assert::IsFalse (rig.PollStatement(), L"a line step passes a statement after a colon");
            rig.MoveTo (100, 0x026F);
            Assert::IsTrue  (rig.PollStatement(), L"and stops as a line begins");
            Assert::IsTrue  (rig.monitor.GetStop().reason == StopReason::BasicStep);

            rig.monitor.ClearStop();
            rig.monitor.EndStep();
            Assert::IsTrue  (rig.monitor.TryBeginStep (BasicStepKind::Statement, rig.context, error));
            rig.MoveTo (100, 0x0277);
            Assert::IsTrue  (rig.PollStatement(), L"a statement step stops at the next statement");
        }


        TEST_METHOD (StepOut_EndsOnceTheGosubReturns)
        {
            StopRig      rig;
            std::string  error;



            Assert::IsTrue  (rig.monitor.TryBeginStep (BasicStepKind::Out, rig.context, error));
            rig.MoveTo (100, 0x0277);
            Assert::IsFalse (rig.PollStatement(), L"the GOSUB frame is on the stack");

            rig.context.image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kRemStk] = 0xEA;
            rig.MoveTo (80, 0x0264);
            Assert::IsTrue  (rig.PollStatement(), L"RETURN took the frame off");
        }


        TEST_METHOD (VariableBreakpoint_StopsAfterTheChange)
        {
            StopRig  rig;



            rig.table.AddBasicVariable ("I");
            rig.MoveTo (60, 0x024F);
            rig.monitor.TakeValues (rig.context);

            rig.context.image.Put (0, 0x02C6, { 0x82, 0x00, 0x00, 0x00 });
            rig.MoveTo (70, 0x025C);

            Assert::IsTrue   (rig.PollStatement());
            Assert::AreEqual (std::string ("I"), rig.monitor.GetStop().report.variable);
            Assert::AreEqual (std::string ("1"), rig.monitor.GetStop().report.previous);
            Assert::AreEqual (std::string ("2"), rig.monitor.GetStop().report.value);
        }


        TEST_METHOD (ErrorStop_ReportsTheErrorAndLine)
        {
            StopRig  rig;



            rig.table.AddBasicError();
            rig.context.registers["X"] = 16;
            rig.context.image.view[BusinessBasicProgram::kZeroPage + BusinessBasicProgram::kErrFlg] = 0x80;

            Assert::IsTrue   (rig.monitor.Poll (BusinessBasicProgramTests::GetRelease().GetErrorAddress(), rig.context));
            Assert::IsTrue   (rig.monitor.GetStop().reason == StopReason::BasicError);
            Assert::AreEqual (std::string ("TYPE MISMATCH"), rig.monitor.GetStop().report.error);
            Assert::AreEqual (100, (int) rig.monitor.GetStop().report.line.value_or (0));
            Assert::IsTrue   (rig.monitor.GetStop().report.isHandled, L"ON ERR is set");
        }
    };




    ////////////////////////////////////////////////////////////////////////////////
    //
    //  BusinessBasicPaneTests
    //
    //  The BASIC program pane with a Business BASIC program: LIST's number
    //  column, and the note with no interpreter or no program.
    //
    ////////////////////////////////////////////////////////////////////////////////

    TEST_CLASS (BusinessBasicPaneTests)
    {
    public:

        TEST_METHOD (Rows_NumbersInListsColumn)
        {
            BusinessBasicProgramTests::Image    image = BusinessBasicProgramTests::MakeProgram();
            std::vector<BasicLine>              lines;
            std::vector<BasicProgramPane::Row>  rows;



            image.Program().TryGetListing (lines);
            rows = BasicProgramPane::GetRows (lines, BusinessBasicProgram::kListColumn);

            Assert::AreEqual (std::wstring (L" 10   A=1.5:B%=7"),              rows[0].text);
            Assert::AreEqual (std::wstring (L" 100  PRINT TAB(2);A:GOTO 100"), rows.back().text);
        }


        TEST_METHOD (Note_NoInterpreterAndNoProgram)
        {
            DebuggerViewSnapshot::BasicState  state;



            state.reason = BasicProgramFactory::kNoBusinessBasic;
            Assert::AreEqual (std::wstring (L"Business BASIC is not in memory."), BasicProgramPane::GetNote (state));

            state.isApplesoft = true;
            state.dialect     = "Business BASIC";
            Assert::AreEqual (std::wstring (L"No Business BASIC program is in memory."), BasicProgramPane::GetNote (state));
        }
    };
}
