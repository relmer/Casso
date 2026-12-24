#pragma once

#include "Pch.h"

#include "Config/GlobalUserPrefs.h"
#include "Core/JsonValue.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TemporaryPrefs
//
//  The global preferences from before a temporary machine ran and from when
//  it was replaced by a saved one. A preference changed only in between is not
//  written to the user's file, and one changed later is.
//
////////////////////////////////////////////////////////////////////////////////

class TemporaryPrefs
{
public:
    //  Between Start and Stop, the preferences change without being written.
    void             Start      (const GlobalUserPrefs & prefs);
    void             Stop       (const GlobalUserPrefs & prefs);
    bool             IsStarted  () const { return m_before != nullptr && m_atStop == nullptr; }

    //  The preferences to write to the file: `prefs`, where each one that is
    //  as it was at Stop has its value from Start. Later calls compare with
    //  `prefs`, so a preference set again to its value from Stop is written.
    GlobalUserPrefs  Remove     (const GlobalUserPrefs & prefs);

private:
    static constexpr const char *  kpszWidthKey = "w";
    static constexpr const char *  kpszPathKey  = "path";

    static const JsonValue *         Find            (const JsonValue * object, const std::string & key);
    static bool                      IsSame          (const JsonValue * a, const JsonValue * b);
    static bool                      IsList          (const JsonValue & value);
    static bool                      IsInList        (const JsonValue & list, const JsonValue & element);
    static bool                      IsPlacementKey  (const std::string & key);
    static std::optional<JsonValue>  MergeValue      (const JsonValue * before, const JsonValue * atStop, const JsonValue * current);
    static JsonValue                 MergeObject     (const JsonValue * before, const JsonValue & atStop, const JsonValue & current);
    static JsonValue                 MergeList       (const JsonValue * before, const JsonValue & atStop, const JsonValue & current);

    //  A recent disk's path and the time it was loaded, by its index.
    using RecentDisk = std::pair<std::string, std::int64_t>;

    static std::vector<RecentDisk>    GetRecentDisks   (const GlobalUserPrefs & prefs);
    static const RecentDisk         * FindRecentDisk   (const std::vector<RecentDisk> & disks, const std::string & path);
    void                              MergeRecentDisks (const GlobalUserPrefs & prefs, GlobalUserPrefs & ioMerged) const;

    //  Placements changed only between Start and Stop, removed from the ones
    //  the user of this Casso changed.
    static void                      RemoveTouched   (const std::map<std::string, GlobalUserPrefs::WindowBounds> & current,
                                                      const std::map<std::string, GlobalUserPrefs::WindowBounds> & merged,
                                                      std::vector<std::string>                                   & ioTouched);

    //  On the heap, since a UserConfigStore is often on the stack.
    std::unique_ptr<GlobalUserPrefs>  m_before;
    std::unique_ptr<GlobalUserPrefs>  m_atStop;
};
