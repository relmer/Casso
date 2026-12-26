#pragma once

#include "Pch.h"

#include "IDiskImage.h"
#include "Core/IMachineState.h"
#include "FluxTrack.h"
#include "Machines/Apple2/Common/WozMetadata.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TrackKind
//
//  How a storage slot holds its track. A bit track is a loop of equal-length
//  cells; a flux track is a timeline of transitions that keeps how long each
//  cell actually was. A WOZ 2.1 image can hold both.
//
////////////////////////////////////////////////////////////////////////////////

enum class TrackKind
{
    Bits,
    Flux,
};





////////////////////////////////////////////////////////////////////////////////
//
//  DamageReason / DamagedTrack
//
//  Why a track could not be read from its file. The image still mounts, read
//  only, with the track blank, and the mount report lists it.
//
////////////////////////////////////////////////////////////////////////////////

enum class DamageReason
{
    OutsideFile,           // the track's blocks lie outside the file
    CountExceedsBlocks,    // its bit or byte count is more than its blocks have room for
    TruncatedRun,          // flux data ending in a 255 with nothing to end the run
    V1RecordPastTrks,      // a WOZ 1 track record past the end of TRKS
    RecordLocationMissing, // a count above zero with a start block or block count of zero
    RecordInHeader,        // a start block inside the file's header (below block 3)
    MapEntryOutOfRange,    // a TMAP or FLUX entry from 160 to 254, which names no record
};


struct DamagedTrack
{
    int           trkIndex = 0;
    bool          isFlux   = false;
    DamageReason  reason   = DamageReason::OutsideFile;
};


//  A map entry that points at no record. It belongs to a quarter track, not a
//  record, so it is kept apart from DamagedTrack.
struct DamagedQuarterTrack
{
    int           quarterTrack = 0;
    bool          isFlux       = false;
    Byte          entry        = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  IPendingWriteOwner
//
//  A drive partway through a write to this image. Some of the write's changes
//  are made only when it ends: the cells of a flux track, and the erased
//  stretch of the tracks beside it. A flush ends the write first, or the image
//  would be saved without them.
//
////////////////////////////////////////////////////////////////////////////////

class IPendingWriteOwner
{
public:
    virtual       ~IPendingWriteOwner () = default;

    //  Puts the changes so far in the image, for a save. The write goes on, and
    //  its end makes the same image as with no save.
    virtual void  CommitPendingWrite  () = 0;

    //  Ends the write, before the image is freed or its contents are replaced.
    virtual void  EndPendingWrite     () = 0;
};





////////////////////////////////////////////////////////////////////////////////
//
//  DiskImage
//
//  Concrete IDiskImage. Holds up to 40 variable-length per-track bit
//  streams plus per-track dirty bits and a single image-level write-
//  protect flag. Tracks are bit-packed: 8 bits per byte, MSB-first.
//
//  Phase 9 scope: bit-stream storage + the soft sector-level Load that
//  preserves Phase 8 runtime behavior (.dsk → 6+2 nibblization → packed
//  bit stream). The full WOZ / .DO / .PO loaders + true round-trip
//  Serialize land in Phase 10 (Nibblizer / WozLoader).
//
////////////////////////////////////////////////////////////////////////////////

class DiskImage : public IDiskImage, public IMachineState
{
public:
    static constexpr int     kMaxTracks                  = 40;
    static constexpr int     kDefaultTrackCount          = 35;
    static constexpr size_t  kDefaultTrackByteSize       = 6400;
    static constexpr size_t  kDos33ImageSize             = 143360;
    static constexpr int     kQuarterTrackCount          = 160;
    static constexpr int     kQuarterTracksPerWholeTrack = 4;

    // A quarter-track index as a track: "17", "17.25", "17.5" or "17.75".
    static std::string  FormatQuarterTrack (int quarterTrack);

    DiskImage ();

    int           GetTrackCount     () const override;
    size_t        GetTrackBitCount  (int track) const override;
    uint8_t       ReadBit           (int track, size_t bitIndex) const override;
    void          WriteBit          (int track, size_t bitIndex, uint8_t bit) override;
    bool          IsDirty           () const override;
    bool          IsWriteProtected  () const override;
    DiskFormat    GetSourceFormat   () const override;
    HRESULT       Serialize         (vector<Byte> & outBytes) const override;

    // Backward-compat / lifecycle surface used by Disk2Controller and tests.
    HRESULT          Load                (const string & filePath);
    void             Eject               ();
    HRESULT          Flush               ();
    bool             IsLoaded            () const { return m_loaded; }

    // Write-protect sources. The image flag comes from the loaded image
    // (WOZ INFO chunk); the user flag from the Settings / menu toggle;
    // the file-state flags from the host filesystem probe at mount. Any
    // one of them protects the disk (IsWriteProtected == OR of all four).
    // SetWriteProtected is retained as an alias for the image flag so the
    // WOZ loader and legacy tests keep working.
    void             SetWriteProtected      (bool wp) { m_imageWriteProtected = wp; }
    void             SetImageWriteProtected (bool wp) { m_imageWriteProtected = wp; }
    void             SetUserWriteProtected  (bool wp) { m_userWriteProtected  = wp; }
    void             SetFileWriteProtect    (bool readOnly, bool noPermission)
    {
        m_fileReadOnly     = readOnly;
        m_fileNoPermission = noPermission;
    }

    // A WOZ whose stored CRC did not match its contents at load. The image
    // still loads -- a damaged preservation dump is exactly what a user needs
    // to be able to open -- but re-serializing it stamps a freshly computed
    // CRC, which would leave the damage undetectable. The flag rides along so
    // a flush can say so before it does that, and clears once the file has
    // been rewritten and its stored CRC is valid again.
    void             SetSourceCrcMismatch   (bool bad) { m_sourceCrcMismatch = bad; }
    bool             HasSourceCrcMismatch   () const { return m_sourceCrcMismatch; }

    // Tracks that could not be read from the file at load. Like a checksum
    // mismatch, any of them holds the image read-only: rewriting the file
    // would replace the damaged tracks with blank ones and hide the damage.
    void                         AddDamagedTrack     (const DamagedTrack & track) { m_damagedTracks.push_back (track); }
    const vector<DamagedTrack> & GetDamagedTracks    () const { return m_damagedTracks; }
    bool                         HasDamagedTracks    () const { return !m_damagedTracks.empty() || !m_damagedQuarterTracks.empty(); }

    void                                 AddDamagedQuarterTrack        (const DamagedQuarterTrack & entry) { m_damagedQuarterTracks.push_back (entry); }
    const vector<DamagedQuarterTrack>  & GetDamagedQuarterTrackEntries () const { return m_damagedQuarterTracks; }

    // Either kind of damage: what read-only enforcement, salvage and the
    // mount report all key off.
    bool                         IsDamaged           () const { return m_sourceCrcMismatch || HasDamagedTracks(); }

    // The parts of a source WOZ the track model cannot express -- the INFO
    // chunk's non-geometry fields and every chunk Casso does not parse (META
    // above all). The writer rebuilds INFO/TMAP/TRKS from the live tracks,
    // which is what makes guest writes survive, so anything the model does
    // not hold has to be retained here or the first flush drops it. Empty
    // for a synthesized image, which is also how the writer tells a disk
    // Casso authored from one it merely edited.
    void                  SetWozMetadata         (const WozMetadata & meta) { m_wozMetadata = meta; }
    const WozMetadata &   GetWozMetadata         () const { return m_wozMetadata; }

    bool             IsImageWriteProtected  () const { return m_imageWriteProtected; }
    bool             IsUserWriteProtected   () const { return m_userWriteProtected;  }
    WriteProtectInfo GetWriteProtectInfo    () const;

    const string &   GetFilePath         () const { return m_filePath; }
    void             SetSourceFormat     (DiskFormat fmt) { m_format = fmt; }
    bool             IsTrackDirty        (int track) const;
    void             ClearDirty          ();

    //  The bytes Serialize produced are now what the file has: they become
    //  the source a serializer copies clean tracks from, and the image is
    //  clean. When only the dirty bits are cleared, the next save copies clean
    //  tracks from the file as it was at mount.
    void             MarkSaved           (const vector<Byte> & savedBytes);

    //  Makes this a WOZ disk, for one whose format can't store its tracks. The
    //  tracks are as they were.
    void             ConvertToWoz        ();

    //  A save wrote an earlier or later version of the disk than the image has,
    //  so GetSourceBytes isn't the file until the next MarkSaved.
    void             SetSourceOutdated   () { m_isSourceCurrent = false; }
    bool             IsSourceCurrent     () const { return m_isSourceCurrent; }

    //  Makes a dirty image clean when it serializes to the file's bytes, as
    //  after reverse execution went back past a saved write and returned.
    void             ClearDirtyIfSaved   ();

    //  Nibbles the guest loaded into the write latch over each record since
    //  the disk was inserted or reloaded; a save leaves them.
    void             CountGuestWrite     (int slot);
    uint64_t         GetGuestWriteCount  (int slot) const;

    //  Times the store wrote the disk to a file since it was inserted or
    //  reloaded, for the inspector's Image tab (FR-071).
    void             NoteSaved           () { m_saveCount++; }
    uint64_t         GetSaveCount        () const { return m_saveCount; }

    //  The file's bytes as last read or saved.
    const vector<Byte> &  GetSourceBytes () const { return m_rawSourceBytes; }

    //  The file's bytes as the disk was inserted or last reloaded, for the
    //  inspector's "As inserted" comparison (FR-117). Saves don't change them.
    const vector<Byte> &  GetInsertedBytes () const { return m_insertedBytes.has_value() ? *m_insertedBytes : m_rawSourceBytes; }

    //  True for a disk loaded from a 2IMG file, which it is saved back into.
    bool             IsTwoImg            () const { return m_isTwoImg; }

    //  Records that a track's bits were replaced wholesale, which the bulk
    //  writers below must do because they bypass WriteBit and so bypass the
    //  bookkeeping it does. A consumer that copies clean tracks and re-derives
    //  dirty ones otherwise sees a rewritten track as untouched.
    void             MarkTrackDirty      (int track);

    // Marks the image as changed when no track did, as after its WOZ
    // metadata is replaced, so the next flush writes it.
    void             MarkDirty           () { m_dirty = true; }

    //  A slot the shared sector writer changed, apart from guest writes
    //  through the drive. A save clears both. A slot only the writer changed
    //  can be saved in place where a guest-written one is rebuilt.
    void  MarkTrackChangedByWriter   (int slot);
    bool  IsTrackChangedOnlyByWriter (int slot) const;
    void  ResizeTrack                (int track, size_t bitCount);

    // Quarter-track addressing. The head physically steps in quarter-track
    // increments (0..159); ResolveQuarterTrack maps a head position to the
    // backing storage slot that holds its bit stream (-1 == unformatted /
    // no data). Standard sector images map every quarter-track to its whole
    // track (qt / 4); WOZ images install an explicit map from the TMAP so
    // half/quarter-track-formatted protections resolve to distinct streams.
    int              ResolveQuarterTrack (int quarterTrack) const;

    // The slot a head reads at a quarter track after its last step went up
    // (`step` 1) or down (-1), or 0 for a head that hasn't moved. It is the
    // quarter track's slot, except where a write in this drive removed all
    // of its flux. The arm stops about a quarter track short of where it is
    // sent, so there the head reads the quarter track before it on its way: a
    // track written at 5.5 between erased tracks reads at 5 from above and at
    // 6 from below. An image with no writes since it was loaded reads by its
    // map alone.
    int              ResolveHeadSlot     (int quarterTrack, int step) const;

    // The slot a saved WOZ's map has for a quarter track. A WOZ has no step
    // direction, so a whole track that reads from one side only
    // (ResolveHeadSlot) is mapped to what it reads there, as a disk with one
    // wide track is imaged. Between two different tracks it stays erased.
    int              ResolveSavedSlot    (int quarterTrack) const;

    // The slot whole track N plays: what the map gives quarter track 4N. A
    // file's records need not be in track order, so slot N is not track N.
    int              ResolveWholeTrack   (int track) const;

    // The slot the map gives a quarter track, whether or not that slot holds
    // data -- which a report about tracks that failed to load needs, since a
    // damaged slot resolves to nothing.
    int              GetMappedSlot       (int quarterTrack) const;

    // Returns the slot for a write at a quarter track, called as the write
    // starts. A head writes a band about as wide as a whole track, so the
    // write gets a new slot when its slot is also mapped from a quarter track
    // two or more away, and the quarter tracks on either side are mapped to
    // it, except one a write was centered on. The new slot starts as a copy
    // of the old one, or blank, `blankBitCount` bits, where the position had
    // no data. Returns -1 for a quarter track outside the map.
    int              PrepareQuarterTrackWrite (int quarterTrack, size_t blankBitCount);

    // Erases the stretch a write at a quarter track trims from the data
    // centered two quarter tracks to either side: `share` of a turn from
    // `start`, both parts of a turn. Called as the write ends.
    void             TrimNeighborBands        (int quarterTrack, double start, double share);

    // Whether a guest wrote data between the tracks of a file format or past
    // the last, so that no track of the file can store it. The file has
    // `trackCount` tracks, one every `quarterTracksPerTrack` quarter tracks
    // from 0.
    bool             HasWriteOutsideTracks    (int trackCount, int quarterTracksPerTrack) const;

    // Flux slots. A slot is a flux track when the image's FLUX map refers to
    // it; its bit buffer then stays empty and every bit-level accessor sees
    // no data, so only code that asks for the flux reads it.
    TrackKind           GetTrackKind         (int slot) const;
    void                SetFluxTrack         (int slot, const vector<Byte> & fluxBytes);
    const FluxTrack  &  GetFluxTrack         (int slot) const { return m_fluxTracks[slot]; }
    bool                HasFluxTracks        () const;

    // Puts a write into a flux track at the controller's cell timing and
    // marks the track dirty. Does nothing on a write-protected image. The
    // start is where FluxTrack::SpliceWrite takes it.
    void                SpliceFluxWrite      (int slot, uint64_t startUnits, const vector<uint8_t> & bits);

    // The bulk-writer counterpart, for sector edits made to an image in
    // memory. Like GetTrackBitsForWrite, it bypasses write-protect.
    void                SpliceFluxBulk       (int slot, uint64_t startUnits, const vector<uint8_t> & bits);

    // Changes whenever what a quarter track resolves to, or a flux track's
    // bytes, may have changed. A reader that caches a resolved slot or a
    // flux cursor compares it to know when to look again.
    uint64_t            GetLayoutGeneration  () const { return m_layoutGeneration; }

    // Set by a drive at the first cell of a write, and cleared when the write
    // ends. Flush and Eject end it first.
    void  SetPendingWriteOwner (IPendingWriteOwner * owner) { m_pendingWriteOwner = owner; }
    void  CommitPendingWrite   ();
    void  EndPendingWrite      ();
    void  ClearQuarterTrackMap ();
    void  SetQuarterTrackSlot  (int quarterTrack, int slot);
    void  EnsureTrackSlots     (int slotCount);
    void  SetTrackSlotCount    (int slotCount);

    // Direct bit-buffer access for bulk writers (Nibblizer, WozLoader).
    // ResizeTrack must be called first; the returned buffer length matches the
    // packed-byte size for the track. Bypasses write-protect.
    vector<Byte> &   GetTrackBitsForWrite (int track) { TouchTrack (track); return m_trackBits[track]; }

    // Const counterpart for read-only serializers (WozLoader::Serialize).
    // Returns the packed MSB-first bit bytes backing a track slot.
    const vector<Byte>  & GetTrackBits     (int track) const { return m_trackBits[track]; }
    void                  SetTrackBitCount (int track, size_t bitCount);
    void                  LoadFromBytes    (DiskFormat fmt, const vector<Byte> & raw, const string & sourcePath);

    // Test-only injection. Marks the image as loaded/dirty without touching
    // the host filesystem so reset-semantics tests don't need a real disk
    // file. Track bit streams remain whatever the caller has put there.
    void  SetLoadedForTest (bool loaded, bool dirty);

    // Change tracking for DiskTrackSnapshot. The identity is unique per loaded
    // medium (renewed on construction, load and eject); a track's generation
    // changes on every write to its bits or length. A snapshot can share a
    // track buffer with an earlier one exactly when both match.
    uint64_t         GetImageId          () const { return m_imageId; }
    uint64_t         GetTrackGeneration  (int track) const;

    // Saved history refers to media by id: a medium loaded with a state's
    // history is given back the id it had when saved, and later ids start
    // past it.
    void             SetImageId          (uint64_t id);

    // Every track's generation, in track order: equal for two moments exactly
    // when no track of this medium was written between them.
    const vector<uint64_t> &  GetTrackGenerations () const { return m_trackGeneration; }

    // IMachineState: the guest-visible media, that is every track's bits and
    // length or its flux, and the image and user write-protect flags. The
    // file path, format, metadata and quarter-track map come from the file and
    // are wiring: the loading machine must have the same medium mounted, and a
    // mismatch in loaded state or track count fails.
    HRESULT          SaveState           (StateWriter & writer) const override;
    HRESULT          LoadState           (StateReader & reader) override;

    static constexpr uint32_t  kStateTag           = IMachineState::MakeTag ('D', 'I', 'S', 'K');
    static constexpr uint16_t  kStateVersion       = 7;
    static constexpr uint16_t  kIndexStateVersion  = 7;   // the first with each flux track's index tick
    static constexpr uint16_t  kOldestStateVersion = 3;   // versions 1 and 2 were never released
    static constexpr uint32_t  kMaxStateTrackSize  = 0x100000;

private:
    friend class DiskTrackSnapshot;

    // A track's bits and flux bytes as immutable buffers, kept while its
    // generation holds, for a sharing StateWriter.
    struct SharedTrack
    {
        uint64_t                        generation = 0;
        shared_ptr<const vector<Byte>>  bits;
        shared_ptr<const vector<Byte>>  flux;
    };

    const SharedTrack & GetSharedTrack (size_t track) const;

    static void  MakeTrackHeader (uint64_t bitCount, uint32_t byteCount, Byte * outHeader);

    static HRESULT  ReadStateTrack   (StateReader   & reader,
                                      uint16_t        version,
                                      vector<Byte>  & outBits,
                                      size_t        & outBitCount,
                                      TrackKind     & outKind,
                                      FluxTrack     & outFlux);
    void            CommitStateTrack (int                   track,
                                      const vector<Byte>  & bits,
                                      size_t                bitCount,
                                      TrackKind             kind,
                                      const FluxTrack     & flux);

    void     TouchTrack        (int track);
    void     RenewIdentity     ();
    HRESULT  LoadDsk           (const vector<Byte> & raw);

    //  The disk in its source format, without the 2IMG container. `source` is
    //  the same disk as it was last loaded or saved.
    HRESULT  SerializeDisk     (const vector<Byte> & source, vector<Byte> & outBytes) const;
    HRESULT  SerializeTwoImg   (const vector<Byte> & source, vector<Byte> & outBytes) const;
    void     InitWholeTrackMap ();

    // Back to 35 empty tracks, with no guest writes and no unsaved changes.
    void     ClearTracks       ();

    // Splits a bit index into the byte offset and shift that address it
    // within `track`'s stream, wrapping around the track length because the
    // head runs in a circle. False when the track holds no data at all, in
    // which case neither out-parameter is meaningful.
    bool     TryLocateBit     (int track, size_t bitIndex, size_t & byteIdx, int & shift) const;

    // Returns the quarter track a write to `slot` was centered on, or with no
    // such write, the whole track that maps to it, else the half track, else
    // the middle of the quarter tracks that map to it. -1 for none.
    int      GetSlotCenter    (int slot) const;

    // Whether every quarter track that maps to `slot` is within one of
    // `quarterTrack`, so a write there overwrites all of them.
    bool     IsSlotWithinBand (int slot, int quarterTrack) const;

    bool     HasFlux          (int slot) const;

    // Whether a write in this drive removed the slot's last flux.
    bool     IsErasedByWrite  (int slot) const;

    // The point of a track of `length` nearest a part of a turn.
    static uint64_t  GetNearestPoint (double turns, uint64_t length);

    // Returns a slot for a write at `quarterTrack`, with a copy of `fromSlot`,
    // or a blank one where it is -1.
    int      CreateWriteSlot  (int quarterTrack, int fromSlot, size_t blankBitCount);

    // Returns a slot that no quarter track except `quarterTrack` maps to, one
    // with no data if there is one. -1 for none.
    int      FindFreeSlot     (int quarterTrack) const;

    string                         m_filePath;
    vector<vector<Byte>>           m_trackBits;
    vector<size_t>                 m_trackBitCounts;
    vector<bool>                   m_trackDirty;
    vector<bool>                   m_trackChangedByWriter;
    vector<bool>                   m_trackGuestWritten;
    vector<bool>                   m_isWrittenByDrive;    // since the load; a save doesn't clear it
    vector<uint64_t>               m_guestWriteCounts;
    uint64_t                       m_saveCount            = 0;
    vector<int>                    m_quarterTrackMap;
    vector<bool>                   m_isWriteCenter;
    vector<TrackKind>              m_slotKind;
    vector<FluxTrack>              m_fluxTracks;
    uint64_t                       m_layoutGeneration     = 0;
    IPendingWriteOwner           * m_pendingWriteOwner    = nullptr;
    vector<DamagedTrack>           m_damagedTracks;
    vector<DamagedQuarterTrack>    m_damagedQuarterTracks;
    DiskFormat                     m_format               = DiskFormat::Dsk;
    bool                           m_loaded               = false;
    bool                           m_dirty                = false;
    bool                           m_imageWriteProtected  = false;
    bool                           m_userWriteProtected   = false;
    bool                           m_fileReadOnly         = false;
    bool                           m_fileNoPermission     = false;
    bool                           m_sourceCrcMismatch    = false;
    bool                           m_isTwoImg             = false;
    vector<Byte>                   m_rawSourceBytes;
    bool                           m_isSourceCurrent      = true;

    //  Set by the first save after the disk is inserted or reloaded. Without
    //  a value, m_rawSourceBytes has the bytes as inserted.
    std::optional<vector<Byte>>    m_insertedBytes;
    WozMetadata                    m_wozMetadata;
    vector<uint64_t>               m_trackGeneration;
    uint64_t                       m_imageId              = 0;
    uint64_t                       m_lastGeneration       = 0;

    // Filled by SaveState into a sharing writer, on the thread that runs the
    // machine; a plain save never touches it.
    mutable vector<SharedTrack>    m_sharedTracks;
    mutable uint64_t               m_sharedImageId        = 0;
};
