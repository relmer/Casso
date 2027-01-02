#pragma once

#include "Pch.h"

#include "Config/IFileSystem.h"
#include "Config/GlobalUserPrefs.h"
#include "Config/TemporaryPrefs.h"

#include "Core/JsonValue.h"
#include "Core/MachineCards.h"

struct MachineConfig;





////////////////////////////////////////////////////////////////////////////////
//
//  UserConfigStore
//
//  Unified user preferences store. Operates at the JsonValue layer for
//  per-machine overrides — the caller passes parsed default-config JSON
//  in, gets parsed merged-config JSON back, and re-runs
//  MachineConfigLoader on the result if it needs a typed MachineConfig.
//
//  Merge rules (FR-014, FR-017):
//      * Objects deep-merge — only keys present in the user file
//        override the default.
//      * Arrays replace wholesale.
//      * Scalars in the user file always win.
//
//  Diff rules (SaveDelta):
//      * Only keys whose effective value differs from the default are
//        written out.
//      * `$cassoMachineVersion` is always written.
//      * If no other keys differ, the on-disk file contains just the
//        version stamp (still a legal user file).
//
//  Migration:
//      * On Load, if a machine entry's `$cassoMachineVersion` is less
//        than the default's, MachineConfigUpgrade::MigrateUserConfig runs
//        and the upgraded result is written back via WriteAllText.
//      * Legacy `$cassoDefault` is accepted as an alias during migration
//        reads only. Any alias usage is rewritten to canonical
//        `$cassoMachineVersion` before merge/persist.
//
//  Several running Cassos share the file:
//      * A save reads the file again under IFileSystem::RunLocked and writes
//        only the keys this store changed since it last loaded or saved them.
//      * A save with nothing to change writes nothing.
//
//  All I/O is funnelled through `IFileSystem` — no direct file APIs.
//
////////////////////////////////////////////////////////////////////////////////

class UserConfigStore
{
public:
    explicit UserConfigStore (const std::wstring & userDir);

    // What a load left behind. Four outcomes have to be told apart before the
    // caller can say anything true about the user's file, and a bare HRESULT
    // tells them apart from nothing: the file parsed; it did not parse and was
    // moved aside; it did not parse and could not be moved; there was no file
    // and the migration that would have made one did not finish.
    struct LoadReport
    {
        // Where the parse broke ("line 12, column 5: ..."). Empty unless the
        // file exists and will not parse.
        std::wstring                 parseDetail;

        // Where the unreadable file was moved to. A non-empty path holds every
        // byte the file had and the original is gone, so saving works normally
        // from here. Empty beside a failed load means the file was not moved.
        std::wstring                 preservedPath;

        // Legacy files the migration could not read and deliberately left on
        // disk. Non-empty beside a SUCCEEDED load: what came across came
        // across, and these did not.
        std::vector<std::wstring>    skippedLegacyFiles;

        // Whether a unified prefs file was on disk when the load began. False
        // means any failure came from the legacy migration, so there is no
        // file for the caller to point the user at.
        bool                         hadPrefsFile = false;
    };

    HRESULT      LoadAll           (GlobalUserPrefs  & prefs,
                                    IFileSystem      & fs,
                                    LoadReport       & outReport);
    HRESULT      SaveAll           (const GlobalUserPrefs & prefs,
                                    IFileSystem           & fs) const;
    // A window's preferences from before its unsaved edits. While they are
    // set, each save writes that window's fields from them and not from the
    // preferences it was given.
    void         SetUnsavedEdits   (PrefsWindow             window,
                                    const GlobalUserPrefs & baseline);
    void         ClearUnsavedEdits (PrefsWindow window);
    // Writes only the update fields of `prefs` over the file's global section.
    // Fails without writing when an existing file cannot be read.
    HRESULT      SaveUpdateFields  (const GlobalUserPrefs & prefs,
                                    IFileSystem           & fs);
    // Reads the global section another Casso may have written, leaving this
    // store's state and the file untouched.
    HRESULT      ReadGlobalPrefs   (IFileSystem      & fs,
                                    GlobalUserPrefs  & outPrefs) const;
    HRESULT      Load              (const std::string & machineName,
                                    const JsonValue   & defaultJson,
                                    IFileSystem       & fs,
                                    JsonValue         & outMerged) const;
    HRESULT      SaveDelta         (const std::string & machineName,
                                    const JsonValue   & currentJson,
                                    const JsonValue   & defaultJson,
                                    IFileSystem       & fs) const;
    // The slots and ports the last Load of the machine found changed
    // differently by an update's stock cards and by the user
    // (MachineCards::Merge). Until ResolveCards runs, Load returns the user's
    // card for each, and the settings stay as they were.
    std::vector<MachineCardConflict>  GetCardConflicts (const std::string & machineName) const;
    // Load, with each conflict taking the new stock card where takeStock has
    // true, and the merged cards saved.
    HRESULT      ResolveCards      (const std::string       & machineName,
                                    const JsonValue         & defaultJson,
                                    const std::vector<bool> & takeStock,
                                    IFileSystem             & fs,
                                    JsonValue               & outMerged) const;
    // ResolveCards without saving.
    HRESULT      PreviewCards      (const std::string       & machineName,
                                    const JsonValue         & defaultJson,
                                    const std::vector<bool> & takeStock,
                                    IFileSystem             & fs,
                                    JsonValue               & outMerged) const;
    // Removes the machine's saved overrides from the written file, not only
    // from this store's cache. Callers holding a merged config for it must
    // re-Load before their next SaveDelta.
    HRESULT      Reset             (const std::string & machineName,
                                    IFileSystem       & fs) const;

    // Writes `values` into the machine's $cassoUiPrefs block and saves the
    // machine's delta, in one read-modify-write, so two callers writing
    // different keys of the same machine both land.
    HRESULT      UpdateUiPrefs     (const std::string                                     & machineName,
                                    const JsonValue                                       & defaultJson,
                                    const std::vector<std::pair<std::string, JsonValue>>  & values,
                                    IFileSystem                                           & fs) const;
    std::wstring GetUserFilePath      (const std::string & machineName) const;

    // While the running machine's config has isTemporary, every write of
    // UserPrefs.json returns S_OK without writing. When a saved machine
    // replaces a temporary one, the settings of every other machine go back to
    // what they were before it, and later writes don't include a global
    // preference changed only while the temporary one ran.
    void         SetRunningMachine    (const MachineConfig & config);

    // After a SetRunningMachine on another thread, on the thread that called
    // LoadAll. A preference changed later is written.
    void         SyncTemporaryPrefs   () const;

    // Whether a saved machine has replaced a temporary one since the last call.
    // The name of a temporary machine is never written to UserPrefs.json.
    bool         TakeTemporaryEnd     ();
    std::wstring GetUserPrefsFilePath () const;

    // The clock the preserved copy's filename is stamped from. Tests install a
    // fixed source so the name is deterministic; unset, the wall clock.
    void  SetTimestampSource (std::function<time_t ()> source)
    {
        m_timestamp = std::move (source);
    }

    // What to tell the user when LoadAll failed. Lives here rather than in the
    // shell because the shell is not compiled into the test project, and the
    // outcomes it tells apart are exactly what a test should pin.
    static std::wstring ComposeLoadFailureMessage (const std::wstring & userDir,
                                                   const std::wstring & prefsPath,
                                                   const LoadReport   & report);

    // What to tell the user when a load SUCCEEDED but the migration left files
    // behind. Empty when nothing was skipped, so the caller shows nothing.
    static std::wstring ComposeSkippedLegacyMessage (const std::wstring & userDir,
                                                     const LoadReport   & report);

    // Pure helpers (exposed for testing)

    static JsonValue MergeJson    (const JsonValue & defaultV,
                                   const JsonValue & userV);
    static JsonValue DiffJson     (const JsonValue & currentV,
                                   const JsonValue & defaultV);
    static bool      AreJsonEqual    (const JsonValue & a,
                                      const JsonValue & b);

    // Returns `mergedJson` with `values` written into its $cassoUiPrefs
    // block, replacing keys that are already there and appending the rest.
    static JsonValue SpliceUiPrefs (
        const JsonValue                                      & mergedJson,
        const std::vector<std::pair<std::string, JsonValue>> & values);

private:
    // Schema keys, string/path plumbing, and the JSON merge/delta helpers.
    // Every reader is a UserConfigStore method. These names in particular
    // -- Widen, Narrow, JoinPath, EndsWith, FindObjectKey -- are the kind
    // that collide across translation units, which is precisely what the
    // anonymous namespace was papering over rather than solving.
    static constexpr const char *  kpszVersionKey       = "$cassoMachineVersion";
    static constexpr const char *  kpszLegacyVersionKey = "$cassoDefault";
    static constexpr const char *  kpszUiPrefsKey       = "$cassoUiPrefs";
    static constexpr const char *  kpszGlobalKey        = "global";
    static constexpr const char *  kpszMachinesKey      = "machines";

    // The stock cards a machine's saved changes were made from, beside any
    // change to its cards. An update's stock cards are merged with the
    // user's against them.
    static constexpr const char *  kpszStockCardsKey    = "$cassoStockCards";

    static JsonValue    GetCards       (const JsonValue & root);
    static JsonValue    AddStockCards  (const JsonValue & delta, const JsonValue & defaultJson);
    static JsonValue    RemoveKey      (const JsonValue & root, const std::string & key);

    HRESULT  LoadMerged      (const std::string       & machineName,
                              const JsonValue         & defaultJson,
                              IFileSystem             & fs,
                              const std::vector<bool> * takeStock,
                              bool                      isSaving,
                              JsonValue               & outMerged) const;
    HRESULT  MergeStockCards (const std::string       & machineName,
                              const JsonValue         & defaultJson,
                              const JsonValue         & userJson,
                              const JsonValue         & baseCards,
                              IFileSystem             & fs,
                              const std::vector<bool> * takeStock,
                              bool                      isSaving,
                              JsonValue               & ioMerged) const;

    static std::wstring  Widen  (const std::string & narrow);
    static std::string   Narrow (const std::wstring & wide);

    static std::wstring  JoinPath (
        const std::wstring & baseDir,
        const std::wstring & filename);

    static std::wstring  GetUserPrefsFilename         ();
    static std::wstring  GetLegacyGlobalPrefsFilename ();
    static std::wstring  GetLegacyUserSuffix          ();

    // `UserPrefs.20260903-141530.original.json`. The stamp keeps one launch's
    // rescue from overwriting another's, and the trailing `.json` is what the
    // user double-clicks to go repair it. The name must not end in the legacy
    // `_user.json` suffix: MigrateLegacyFiles adopts every file that does,
    // fails the whole migration on one that will not parse, and deletes it.
    static std::wstring  GetPreservedPrefsFilename (time_t when);

    static bool  EndsWith (
        const std::wstring & text,
        const std::wstring & suffix);

    static std::wstring  StripSuffix (
        const std::wstring & text,
        const std::wstring & suffix);

    static int  FindObjectKey (
        const std::vector<std::pair<std::string, JsonValue>> & entries,
        const std::string                                    & key);

    static const JsonValue *  FindObjectValue (
        const JsonValue   & obj,
        const std::string & key);

    static int  ExtractVersion (const JsonValue & v);

    static int  ExtractVersionForKey (
        const JsonValue   & v,
        const std::string & key);

    static bool  HasLegacyVersionAlias (const JsonValue & v);

    static JsonValue  CanonicalizeVersionStamp (
        const JsonValue & userJson,
        int               fallbackVersion);

    // Locates `key` in `obj` and confirms it holds `wanted`. The three
    // TryGet*Field helpers below differ only in the type they ask for and the
    // getter they call, so the lookup lives here once.
    static bool  TryFindTypedField (const JsonValue    &  obj,
                                 const std::string  &  key,
                                 JsonType              wanted,
                                 const JsonValue    *& outValue);

    static bool  TryGetBoolField   (const JsonValue & obj, const std::string & key, bool & out);
    static bool  TryGetIntField    (const JsonValue & obj, const std::string & key, int & out);
    static bool  TryGetStringField (const JsonValue & obj, const std::string & key, std::string & out);

    // `ports` is null when the user entry declares no connector list,
    // `switches` when it declares no Super Serial Card switches, and `network`
    // when it declares no network settings; in each case the default's own
    // value (if any) passes through untouched.
    static JsonValue  BuildObjectWithOverrides (
        const JsonValue & src,
        bool              enabled,
        const JsonValue * ports,
        const JsonValue * switches,
        const JsonValue * network);

    static bool  IsSameCard (
        const JsonValue & entry,
        const JsonValue & defaultArr,
        int               defIdx);

    static int  FindMovedCard (
        const JsonValue          & defEntry,
        const JsonValue          & defaultArr,
        const JsonValue          & userArr,
        const std::vector<bool>  & userMatched);

    static JsonValue  BuildUiPrefsDefaults ();

    static int  FindInternalByType (const JsonValue & arr, const std::string & type);
    static int  FindSlotByNumber   (const JsonValue & arr, int slot);
    static bool IsSlotCard         (const JsonValue & entry);

    static JsonValue  MergeHardwareArray (
        const JsonValue & defaultArr,
        const JsonValue & userArr,
        bool              slotArray);

    static JsonValue  BuildHardwareDeltaArray (
        const JsonValue & currentArr,
        const JsonValue & defaultArr,
        bool              slotArray);

    static void  AddShippedCardChanges (
        const JsonValue         & currentArr,
        const JsonValue         & defaultArr,
        std::vector<JsonValue>  & delta);

    static bool  IsObjectArray (const JsonValue & v);

    // One DiffJson step for a key present in BOTH current and defaults.
    static void  DiffMatchedKey (
        std::vector<std::pair<std::string, JsonValue>> & diff,
        const std::string                              & key,
        const JsonValue                                & cv,
        const JsonValue                                & dv);

    // `outFoundLegacy` is false when there was nothing from an older
    // layout to pull forward -- a first run, not a migration failure.
    HRESULT      MigrateLegacyFiles  (GlobalUserPrefs           & prefs,
                                      IFileSystem               & fs,
                                      bool                      & outFoundLegacy,
                                      std::vector<std::wstring> & outSkipped) const;
    // What a save does with the global prefs it is passed.
    enum class GlobalWrite
    {
        Changes,   // write the keys that differ from m_savedGlobal
        Whole,     // replace the section
    };

    // A document to write, and the global section to compare the next save
    // with once it is written.
    struct CombinedJson
    {
        JsonValue  root;
        JsonValue  global;
        bool       hasChanges = false;
    };

    // A null `prefs` preserves the on-disk global section instead of writing
    // one. A non-null `omitMachine` leaves that machine out of the document,
    // which is how Reset removes an entry the on-disk read-back would
    // otherwise carry straight back in.
    HRESULT      SaveCombinedJson    (const GlobalUserPrefs * prefs,
                                      IFileSystem           & fs,
                                      const std::string     * omitMachine,
                                      GlobalWrite             write = GlobalWrite::Changes) const;
    HRESULT      SaveWithGlobalPrefs (IFileSystem           & fs,
                                      const std::string     * omitMachine) const;
    HRESULT      WriteCombinedJson   (const GlobalUserPrefs * prefs,
                                      IFileSystem           & fs,
                                      const std::string     * omitMachine,
                                      GlobalWrite             write) const;
    HRESULT      BuildCombinedJson   (const GlobalUserPrefs * prefs,
                                      IFileSystem           & fs,
                                      const std::string     * omitMachine,
                                      GlobalWrite             write,
                                      CombinedJson          & outDocument) const;
    void         BuildGlobal         (const GlobalUserPrefs & prefs,
                                      const JsonValue       * existing,
                                      GlobalWrite             write,
                                      CombinedJson          & outDocument,
                                      JsonValue             & outGlobal) const;
    JsonValue    BuildMachine        (const std::string     & machineName,
                                      const JsonValue       & mine,
                                      const JsonValue       * existing) const;

    // Moves an unreadable prefs file aside under a stamped name. The copy is
    // written before the original is removed, so a copy that did not land
    // costs nothing.
    HRESULT      PreserveUnreadableFile (const std::string & text,
                                         IFileSystem       & fs,
                                         std::wstring      & outPreservedPath) const;
    HRESULT      LoadCombinedJson    (const JsonValue & root,
                                      GlobalUserPrefs & prefs) const;

    // Load and SaveDelta, for a caller that has m_lock: UpdateUiPrefs runs
    // both under one lock. MigrateMachinePrefs is Load's migration of an
    // out-of-date delta, which saves.
    HRESULT      LoadAllLocked        (GlobalUserPrefs  & prefs,
                                       IFileSystem      & fs,
                                       LoadReport       & outReport);
    HRESULT      LoadLocked           (const std::string & machineName,
                                       const JsonValue   & defaultJson,
                                       IFileSystem       & fs,
                                       JsonValue         & outMerged) const;
    HRESULT      SaveDeltaLocked      (const std::string & machineName,
                                       const JsonValue   & currentJson,
                                       const JsonValue   & defaultJson,
                                       IFileSystem       & fs) const;
    HRESULT      MigrateMachinePrefs  (const std::string & machineName,
                                       const JsonValue   & defaultJson,
                                       IFileSystem       & fs,
                                       JsonValue         & inOutUserJson) const;

    // SyncTemporaryPrefs, for a caller that has m_lock.
    void         SyncTemporaryPrefsLocked () const;

    // The prefs LoadAll was given, on the thread that called it, and null on
    // any other: a save from another thread writes the global section back as
    // the file has it, and never reads a struct that thread may be changing.
    const GlobalUserPrefs *  GetPrefsForCaller () const;

    void             KeepBeforeTemporary  (const std::string & machineName) const;
    GlobalUserPrefs  GetPrefsToWrite      (const GlobalUserPrefs & prefs) const;

    // One caller at a time, from any thread: each cache change, the read-back
    // of the file and its write are one unit. Take it before calling the
    // private helpers above.
    mutable std::mutex                          m_lock;

    std::wstring                                m_userDir;
    mutable std::map<std::string, JsonValue>    m_machinePrefs;
    mutable std::map<std::string, std::vector<MachineCardConflict>>  m_cardConflicts;

    // The machine deltas and the global section as this store last loaded or
    // saved them. A key that differs from these is one this store changed.
    // m_savedGlobal is null until LoadAll or a save sets it, and every key
    // then counts as changed, as does a machine missing from m_savedMachines.
    mutable std::map<std::string, JsonValue>    m_savedMachines;
    mutable JsonValue                           m_savedGlobal;

    // Whether this store has established what the document on disk holds,
    // either through LoadAll or through Load's first-touch read. The cache
    // being EMPTY is not the same question and was the wrong one to ask: it
    // made a re-read depend on how many machines happened to be cached rather
    // than on whether anything had been read at all.
    mutable bool                                m_hasReadFile    = false;

    // Set when a load failed and the file could NOT be moved aside, so what
    // this store holds is not a faithful continuation of what is on disk.
    // Every save is refused while it is set. Without it the refusal lasts only
    // as long as the file stays unreadable: a lock that clears mid-session
    // leaves the store holding whatever the caller reset it to, and the next
    // save writes that over settings that were intact the whole time.
    bool                                        m_loadUnresolved = false;

    GlobalUserPrefs                           * m_prefs          = nullptr;
    std::thread::id                             m_prefsOwner;

    // The running machine's MachineConfig::isTemporary.
    bool                                        m_isTemporary       = false;
    bool                                        m_hasTemporaryEnded = false;

    // Each machine's settings from before a change made while the running
    // machine is temporary; nullopt for a machine with none in memory.
    mutable std::map<std::string, std::optional<JsonValue>>  m_beforeTemporary;

    mutable TemporaryPrefs                      m_temporaryPrefs;

    // Each open window's preferences from before its unsaved edits, indexed
    // by PrefsWindow; null for a window with none.
    std::array<std::unique_ptr<GlobalUserPrefs>, GlobalUserPrefs::kWindowCount>  m_unsavedBaselines;

    std::function<time_t ()>                    m_timestamp;
};
