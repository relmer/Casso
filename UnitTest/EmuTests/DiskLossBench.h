#pragma once

#include "Pch.h"

#include "Devices/Disk/DiskImage.h"
#include "Devices/Disk/IDiskIoQueue.h"
#include "Machines/Apple2/Common/Disk2NibbleEngine.h"
#include "SharedImageRig.h"





//  The disk a row starts with. The WOZ has a flux track and a half track, and
//  no sectors.
enum class BenchDisk
{
    Dsk,
    Nib,
    Woz,
};



enum class BenchStep
{
    //  The guest. Each write goes to a different track, except on the WOZ. An
    //  open write has all of its cells on the way to the disk, with the drive
    //  in write mode. A partial one is a sector with some of its nibbles
    //  written, and EndWrite writes the rest, ends any open write, and then
    //  does a Tick.
    Write,
    OpenWrite,
    HalfTrackWrite,
    OpenHalfTrackWrite,
    FluxWrite,
    OpenFluxWrite,
    OpenPartialWrite,
    EndWrite,

    //  Another program, and the pickup of its change.
    ChangeFile,
    DeleteFile,
    Settle,

    //  A change with a stated intent, before its quiet period is over, and the
    //  end of the quiet period.
    StateReload,
    StateRestart,
    Tick,

    //  Writes to the disk's file, and writes to any other file.
    SavesFail,
    SavesWork,
    CopiesFail,
    CopiesWork,

    //  Whether a window is up to put a question in.
    NobodyIsThere,
    SomebodyIsThere,

    //  The machine and the user.
    MotorStop,
    Eject,
    InsertOther,
    InsertSame,
    Reset,
    PowerCycle,
    ProtectImage,
    ProtectDrive,
    ShutDown,

    //  Answers to the question.
    Insert,
    Keep,
    SaveAs,
    Discard,
    Dismiss,

    //  The dialog of the first question, once a later question is open.
    LateInsert,
    LateDiscard,
};



enum class BenchDrive
{
    //  The disk the guest wrote to, with every write that was not discarded.
    GuestDisk,
    OutsideDisk,
    OtherDisk,
    Empty,
};



//  A row that is expected to fail, and why. The bench reports a marked row
//  that passes, so its mark is removed with the fix.
enum class RowMark
{
    None,

    //  The disk is taken out of the drive in the middle of a guest write.
    DefectA,

    //  A save in the middle of a sector has half of it.
    DefectB,

    //  Write protection is turned on in the middle of a guest write.
    DefectC,

    //  A half track write is dropped.
    DefectD,

    //  Save as writes over the file of the disk in the other drive.
    DefectE,

    //  The path saved for the next launch is out of date.
    DefectG,

    //  An answer saves a half track to a .dsk, which has no place for it.
    HalfTrack,

    //  Write protecting a disk with no writes doesn't find that its file
    //  changed.
    ProtectClean,

    //  A save finds the change before the stated reload or restart.
    StatedIntent,

    //  An answer to an earlier question is applied to a later one.
    EarlierQuestion,

    //  A question that nobody got is not put again.
    UnputQuestion,

    //  Waiting for the owner: whether an insert, a reset or a power cycle
    //  over a disk that can't be saved is a question or a decline. A lost
    //  write fails the row.
    Owner,
};





struct DiskLossRow
{
    const wchar_t      *  label     = L"";
    BenchDisk             disk      = BenchDisk::Dsk;
    vector<BenchStep>     steps;
    BenchDrive            drive     = BenchDrive::GuestDisk;
    size_t                questions = 0;
    RowMark               mark      = RowMark::None;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskLossBench
//
//  A SharedImageRig with a drive that writes to its disk, and a check after
//  every step: each guest write is in a file, in the drive, or was explicitly
//  discarded, and another program's version of the file was not written over.
//
////////////////////////////////////////////////////////////////////////////////

class DiskLossBench
{
public:
    static constexpr const char *  kOtherPath = "C:\\work\\Other.dsk";

    //  With `isThreaded`, the store's file work runs on its I/O thread.
    explicit DiskLossBench (BenchDisk disk, bool isThreaded = false);
    ~DiskLossBench         ();

    //  Fails with every row that does not end as it should, and with every
    //  marked row that does. The result of each row goes to the test log. A
    //  row with an answer that the open question does not have is not portable
    //  to this store, and does not fail.
    static void          RunRows              (const vector<DiskLossRow> & rows, bool isThreaded = false);
    static std::wstring  RunRow               (const DiskLossRow & row, bool isThreaded = false);

    //  The failure text for a row's problem, or an empty string.
    static std::wstring  JudgeRow             (const wchar_t * label, RowMark mark, const std::wstring & problem, bool isLoss = false);

    void                 Do                   (BenchStep step);

    //  Runs the completions of the store's file work until none is left.
    void                 WaitForFileWork      ();

    //  What is wrong, or an empty string.
    std::wstring         FindLoss             ();
    std::wstring         FindDriveMismatch    (BenchDrive expected);

    size_t               CountCopies          (const std::string & text) const;
    std::string          GetSavePath          () const;

    SharedImageRig       rig;
    Disk2NibbleEngine    drive;

private:
    static constexpr Byte  kGuestFill   = 0xFF;
    static constexpr Byte  kOutsideFill = 0xAA;
    static constexpr Byte  kOtherFill   = 0x44;
    static constexpr Byte  kWriteFill   = 0xA1;

    //  How much of a sector an OpenPartialWrite writes.
    static constexpr size_t  kPartialNibbles = 100;

    //  `cells` is for the WOZ. A write to any other disk is a sector.
    struct GuestWrite
    {
        int           quarterTrack = 0;
        Byte          sector       = 0;
        Byte          fill         = 0;
        vector<Byte>  cells;
    };

    struct DecodedFile
    {
        vector<Byte>           bytes;
        unique_ptr<DiskImage>  image;
    };

    static const wchar_t * GetMarkText (RowMark mark);

    static vector<Byte>  MakeDisk        (BenchDisk disk, Byte fill);
    static DiskFormat    GetFormat       (const std::string & path);
    static vector<Byte>  GetTrackData    (const DiskImage & image, int quarterTrack);
    static bool          HasWrite        (const DiskImage & image, const GuestWrite & write);

    void                 WriteSector     (bool isHalfTrack, bool isLeftOpen, size_t nibbleCount);
    void                 EndWrite        ();
    void                 WriteWozCells   (int quarterTrack, bool isLeftOpen);
    void                 DoGuestStep     (BenchStep step);
    void                 DoOutsideStep   (BenchStep step);
    void                 DoMachineStep   (BenchStep step);
    void                 DoAnswer        (BenchStep step);
    void                 Remount         ();
    void                 ConnectDrive    ();
    const DiskImage    & GetDecoded      (const std::string & path, const vector<Byte> & bytes);

    std::unique_ptr<IDiskIoQueue>                 m_queue;
    BenchDisk                                     m_disk;
    vector<GuestWrite>                            m_writes;
    int                                           m_writeCount  = 0;
    bool                                          m_isWriteOpen = false;

    //  Whether a step was an answer that its question does not have.
    bool                                          m_isAnswerMissing = false;

    //  The sector of a partial write, until the rest of it is written.
    vector<Byte>                                  m_partial;
    vector<Byte>                                  m_outside;
    std::unordered_map<std::string, DecodedFile>  m_decoded;
};
