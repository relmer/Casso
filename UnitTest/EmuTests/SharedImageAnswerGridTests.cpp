#include "Pch.h"

#include "../EhmTestHelper.h"
#include "DiskLossBench.h"

using namespace Microsoft::VisualStudio::CppUnitTestFramework;





////////////////////////////////////////////////////////////////////////////////
//
//  SharedImageAnswerGridTests
//
//  Every answer to every question about a disk, for each state the drive can
//  be in, with something else happening between the question and the answer.
//  The bench checks after every step that no guest write is lost and that
//  another program's version of the file is not written over.
//
////////////////////////////////////////////////////////////////////////////////

TEST_CLASS (SharedImageAnswerGridTests)
{
public:

    using enum BenchStep;

    static constexpr BenchDrive  kGuest   = BenchDrive::GuestDisk;
    static constexpr BenchDrive  kOutside = BenchDrive::OutsideDisk;
    static constexpr BenchDrive  kOther   = BenchDrive::OtherDisk;
    static constexpr BenchDrive  kEmpty   = BenchDrive::Empty;



    enum class Question
    {
        Version,
        LostFile,

        //  The save failed at an insert, or at an eject that the answer
        //  finishes.
        InsertFailed,
        EjectFailed,
    };

    //  Which of the things that happen before the answer a test is about.
    enum class Events
    {
        All,
        Running,
        MachineReset,
        DiskEjected,
        DiskReplaced,
    };

    //  A disk, a write to it before the answer, and a different write for the
    //  row that has one between the question and the answer.
    struct State
    {
        const wchar_t  *  label = L"";
        BenchDisk         disk  = BenchDisk::Dsk;
        BenchStep         write = Tick;
        BenchStep         later = Write;
    };



    static constexpr State  kClean     = { L"a clean disk",            BenchDisk::Dsk, Tick,               Write          };
    static constexpr State  kWritten   = { L"a write",                 BenchDisk::Dsk, Write,              Write          };
    static constexpr State  kOpen      = { L"an open write",           BenchDisk::Dsk, OpenWrite,          Write          };
    static constexpr State  kHalfTrack = { L"a half track on a .dsk",  BenchDisk::Dsk, HalfTrackWrite,     Write          };
    static constexpr State  kNib       = { L"a write to a .nib",       BenchDisk::Nib, Write,              Write          };
    static constexpr State  kNibOpen   = { L"an open write to a .nib", BenchDisk::Nib, OpenWrite,          Write          };
    static constexpr State  kFlux      = { L"a flux track",            BenchDisk::Woz, FluxWrite,          HalfTrackWrite };
    static constexpr State  kFluxOpen  = { L"an open flux write",      BenchDisk::Woz, OpenFluxWrite,      HalfTrackWrite };
    static constexpr State  kWozHalf   = { L"a half track on a .woz",  BenchDisk::Woz, HalfTrackWrite,     FluxWrite      };
    static constexpr State  kWozOpen   = { L"an open half track",      BenchDisk::Woz, OpenHalfTrackWrite, FluxWrite      };



    static vector<BenchStep> GetSteps (Question question, const State & state)
    {
        switch (question)
        {
            case Question::Version:      return { ChangeFile, Settle, state.write };
            case Question::LostFile:     return { DeleteFile, Settle, state.write };
            case Question::InsertFailed: return { SavesFail, state.write, InsertOther };
            default:                     return { SavesFail, state.write, Eject };
        }
    }



    static vector<std::pair<BenchStep, const wchar_t *>> GetAnswers (Question question)
    {
        switch (question)
        {
            case Question::Version:      return { { Insert, L"insert" },   { Keep,    L"keep"    }, { Dismiss, L"dismiss" } };
            case Question::LostFile:     return { { SaveAs, L"save as" },  { Discard, L"discard" } };
            case Question::InsertFailed: return { { SaveAs, L"save as" },  { Discard, L"discard" }, { Dismiss, L"dismiss" } };
            default:                     return { { SaveAs, L"save as" },  { Discard, L"discard" }, { Dismiss, L"dismiss" } };
        }
    }



    //  What the drive has at the end. The disk can go from the drive with the
    //  question open when its writes can be saved. The answer then has no
    //  question. Discarding the changes for an insert inserts the other disk.
    static BenchDrive GetDrive (Question question, BenchStep event, BenchStep answer)
    {
        bool        isSaveFailure = question == Question::InsertFailed || question == Question::EjectFailed;
        bool        isEjecting    = question == Question::EjectFailed || (isSaveFailure && event == Eject);
        BenchDrive  drive         = kGuest;



        if (!isSaveFailure && (event == Eject || event == InsertOther))
        {
            drive = (event == Eject) ? kEmpty : kOther;
        }
        else if (answer == Insert)
        {
            drive = kOutside;
        }
        else if (answer == Discard && !isEjecting && isSaveFailure)
        {
            drive = kOther;
        }
        else if (answer == Discard || (answer == SaveAs && isEjecting))
        {
            drive = kEmpty;
        }

        return drive;
    }



    static void RunGrid (Question question, const State & state, Events wanted = Events::All)
    {
        const std::pair<BenchStep, const wchar_t *>  events[] =
        {
            { Tick,        L"nothing"         },
            { Write,       L"a guest write"   },
            { Reset,       L"a reset"         },
            { Eject,       L"an eject"        },
            { InsertOther, L"another disk in" },
        };

        std::wstring  failures;



        for (const auto & [event, eventLabel] : events)
        {
            Events  kind = (event == Eject)       ? Events::DiskEjected
                         : (event == InsertOther) ? Events::DiskReplaced
                         : (event == Reset)       ? Events::MachineReset
                                                  : Events::Running;

            if (wanted != Events::All && wanted != kind)
            {
                continue;
            }

            for (const auto & [answer, answerLabel] : GetAnswers (question))
            {
                DiskLossRow   row;
                std::wstring  label = std::format (L"{}, {}, {}", state.label, eventLabel, answerLabel);

                row.label     = label.c_str();
                row.disk      = state.disk;
                row.steps     = GetSteps (question, state);
                row.drive     = GetDrive (question, event, answer);

                //  An eject's dialog replaces the infobar about the insert.
                row.questions = (question == Question::InsertFailed && event == Eject) ? 2 : 1;
                row.steps.push_back (event == Write ? state.later : event);
                row.steps.push_back (answer);
                row.steps.push_back (EndWrite);

                failures += DiskLossBench::RunRow (row);
            }
        }

        Assert::IsTrue (failures.empty(), failures.c_str());
    }



    TEST_METHOD (Version_CleanDisk)                  { RunGrid (Question::Version, kClean, Events::Running);            }
    TEST_METHOD (Version_CleanDisk_Reset)            { RunGrid (Question::Version, kClean, Events::MachineReset);       }
    TEST_METHOD (Version_CleanDisk_Ejected)          { RunGrid (Question::Version, kClean, Events::DiskEjected);        }
    TEST_METHOD (Version_CleanDisk_Replaced)         { RunGrid (Question::Version, kClean, Events::DiskReplaced);       }
    TEST_METHOD (Version_Write)                      { RunGrid (Question::Version, kWritten, Events::Running);          }
    TEST_METHOD (Version_Write_Reset)                { RunGrid (Question::Version, kWritten, Events::MachineReset);     }
    TEST_METHOD (Version_Write_Ejected)              { RunGrid (Question::Version, kWritten, Events::DiskEjected);      }
    TEST_METHOD (Version_Write_Replaced)             { RunGrid (Question::Version, kWritten, Events::DiskReplaced);     }
    TEST_METHOD (Version_OpenWrite)                  { RunGrid (Question::Version, kOpen, Events::Running);             }
    TEST_METHOD (Version_OpenWrite_Reset)            { RunGrid (Question::Version, kOpen, Events::MachineReset);        }
    TEST_METHOD (Version_OpenWrite_Ejected)          { RunGrid (Question::Version, kOpen, Events::DiskEjected);         }
    TEST_METHOD (Version_OpenWrite_Replaced)         { RunGrid (Question::Version, kOpen, Events::DiskReplaced);        }
    TEST_METHOD (Version_HalfTrackOnADsk)            { RunGrid (Question::Version, kHalfTrack, Events::Running);        }
    TEST_METHOD (Version_HalfTrackOnADsk_Reset)      { RunGrid (Question::Version, kHalfTrack, Events::MachineReset);   }
    TEST_METHOD (Version_HalfTrackOnADsk_Ejected)    { RunGrid (Question::Version, kHalfTrack, Events::DiskEjected);    }
    TEST_METHOD (Version_HalfTrackOnADsk_Replaced)   { RunGrid (Question::Version, kHalfTrack, Events::DiskReplaced);   }
    TEST_METHOD (Version_Nib)                        { RunGrid (Question::Version, kNib, Events::Running);              }
    TEST_METHOD (Version_Nib_Reset)                  { RunGrid (Question::Version, kNib, Events::MachineReset);         }
    TEST_METHOD (Version_Nib_Ejected)                { RunGrid (Question::Version, kNib, Events::DiskEjected);          }
    TEST_METHOD (Version_Nib_Replaced)               { RunGrid (Question::Version, kNib, Events::DiskReplaced);         }
    TEST_METHOD (Version_NibOpenWrite)               { RunGrid (Question::Version, kNibOpen, Events::Running);          }
    TEST_METHOD (Version_NibOpenWrite_Reset)         { RunGrid (Question::Version, kNibOpen, Events::MachineReset);     }
    TEST_METHOD (Version_NibOpenWrite_Ejected)       { RunGrid (Question::Version, kNibOpen, Events::DiskEjected);      }
    TEST_METHOD (Version_NibOpenWrite_Replaced)      { RunGrid (Question::Version, kNibOpen, Events::DiskReplaced);     }
    TEST_METHOD (Version_Flux)                       { RunGrid (Question::Version, kFlux);                              }
    TEST_METHOD (Version_FluxOpenWrite)              { RunGrid (Question::Version, kFluxOpen);                          }
    TEST_METHOD (Version_WozHalfTrack)               { RunGrid (Question::Version, kWozHalf);                           }
    TEST_METHOD (Version_WozHalfOpenWrite)           { RunGrid (Question::Version, kWozOpen);                           }

    TEST_METHOD (LostFile_CleanDisk)                 { RunGrid (Question::LostFile, kClean);                            }
    TEST_METHOD (LostFile_Write)                     { RunGrid (Question::LostFile, kWritten, Events::Running);         }
    TEST_METHOD (LostFile_Write_Reset)               { RunGrid (Question::LostFile, kWritten, Events::MachineReset);    }
    TEST_METHOD (LostFile_Write_Ejected)             { RunGrid (Question::LostFile, kWritten, Events::DiskEjected);     }
    TEST_METHOD (LostFile_Write_Replaced)            { RunGrid (Question::LostFile, kWritten, Events::DiskReplaced);    }
    TEST_METHOD (LostFile_OpenWrite)                 { RunGrid (Question::LostFile, kOpen, Events::Running);            }
    TEST_METHOD (LostFile_OpenWrite_Reset)           { RunGrid (Question::LostFile, kOpen, Events::MachineReset);       }
    TEST_METHOD (LostFile_OpenWrite_Ejected)         { RunGrid (Question::LostFile, kOpen, Events::DiskEjected);        }
    TEST_METHOD (LostFile_OpenWrite_Replaced)        { RunGrid (Question::LostFile, kOpen, Events::DiskReplaced);       }
    TEST_METHOD (LostFile_HalfTrackOnADsk)           { RunGrid (Question::LostFile, kHalfTrack);                        }
    TEST_METHOD (LostFile_Nib)                       { RunGrid (Question::LostFile, kNib);                              }
    TEST_METHOD (LostFile_NibOpenWrite)              { RunGrid (Question::LostFile, kNibOpen);                          }
    TEST_METHOD (LostFile_Flux)                      { RunGrid (Question::LostFile, kFlux);                             }
    TEST_METHOD (LostFile_FluxOpenWrite)             { RunGrid (Question::LostFile, kFluxOpen);                         }
    TEST_METHOD (LostFile_WozHalfTrack)              { RunGrid (Question::LostFile, kWozHalf);                          }
    TEST_METHOD (LostFile_WozHalfOpenWrite)          { RunGrid (Question::LostFile, kWozOpen);                          }

    //  A clean disk has nothing to save, and a half track on a .dsk is saved to
    //  a .woz, so neither one gets these questions.
    TEST_METHOD (InsertFailed_Write)                 { RunGrid (Question::InsertFailed, kWritten, Events::Running);     }
    TEST_METHOD (InsertFailed_Write_Reset)           { RunGrid (Question::InsertFailed, kWritten, Events::MachineReset); }
    TEST_METHOD (InsertFailed_Write_Ejected)         { RunGrid (Question::InsertFailed, kWritten, Events::DiskEjected); }
    TEST_METHOD (InsertFailed_Write_Replaced)        { RunGrid (Question::InsertFailed, kWritten, Events::DiskReplaced); }
    TEST_METHOD (InsertFailed_OpenWrite)             { RunGrid (Question::InsertFailed, kOpen, Events::Running);        }
    TEST_METHOD (InsertFailed_OpenWrite_Reset)       { RunGrid (Question::InsertFailed, kOpen, Events::MachineReset);   }
    TEST_METHOD (InsertFailed_OpenWrite_Ejected)     { RunGrid (Question::InsertFailed, kOpen, Events::DiskEjected);    }
    TEST_METHOD (InsertFailed_OpenWrite_Replaced)    { RunGrid (Question::InsertFailed, kOpen, Events::DiskReplaced);   }
    TEST_METHOD (InsertFailed_Nib)                   { RunGrid (Question::InsertFailed, kNib, Events::Running);         }
    TEST_METHOD (InsertFailed_Nib_Reset)             { RunGrid (Question::InsertFailed, kNib, Events::MachineReset);    }
    TEST_METHOD (InsertFailed_Nib_Ejected)           { RunGrid (Question::InsertFailed, kNib, Events::DiskEjected);     }
    TEST_METHOD (InsertFailed_Nib_Replaced)          { RunGrid (Question::InsertFailed, kNib, Events::DiskReplaced);    }
    TEST_METHOD (InsertFailed_Flux)                  { RunGrid (Question::InsertFailed, kFlux);                         }
    TEST_METHOD (InsertFailed_FluxOpenWrite)         { RunGrid (Question::InsertFailed, kFluxOpen);                     }
    TEST_METHOD (InsertFailed_WozHalfTrack)          { RunGrid (Question::InsertFailed, kWozHalf);                      }

    TEST_METHOD (EjectFailed_Write)                  { RunGrid (Question::EjectFailed, kWritten, Events::Running);      }
    TEST_METHOD (EjectFailed_Write_Reset)            { RunGrid (Question::EjectFailed, kWritten, Events::MachineReset); }
    TEST_METHOD (EjectFailed_Write_Ejected)          { RunGrid (Question::EjectFailed, kWritten, Events::DiskEjected);  }
    TEST_METHOD (EjectFailed_Write_Replaced)         { RunGrid (Question::EjectFailed, kWritten, Events::DiskReplaced); }
    TEST_METHOD (EjectFailed_OpenWrite)              { RunGrid (Question::EjectFailed, kOpen, Events::Running);         }
    TEST_METHOD (EjectFailed_OpenWrite_Reset)        { RunGrid (Question::EjectFailed, kOpen, Events::MachineReset);    }
    TEST_METHOD (EjectFailed_OpenWrite_Ejected)      { RunGrid (Question::EjectFailed, kOpen, Events::DiskEjected);     }
    TEST_METHOD (EjectFailed_OpenWrite_Replaced)     { RunGrid (Question::EjectFailed, kOpen, Events::DiskReplaced);    }
    TEST_METHOD (EjectFailed_Nib)                    { RunGrid (Question::EjectFailed, kNib, Events::Running);          }
    TEST_METHOD (EjectFailed_Nib_Reset)              { RunGrid (Question::EjectFailed, kNib, Events::MachineReset);     }
    TEST_METHOD (EjectFailed_Nib_Ejected)            { RunGrid (Question::EjectFailed, kNib, Events::DiskEjected);      }
    TEST_METHOD (EjectFailed_Nib_Replaced)           { RunGrid (Question::EjectFailed, kNib, Events::DiskReplaced);     }
    TEST_METHOD (EjectFailed_Flux)                   { RunGrid (Question::EjectFailed, kFlux);                          }
    TEST_METHOD (EjectFailed_FluxOpenWrite)          { RunGrid (Question::EjectFailed, kFluxOpen);                      }
    TEST_METHOD (EjectFailed_WozHalfTrack)           { RunGrid (Question::EjectFailed, kWozHalf);                       }
};





