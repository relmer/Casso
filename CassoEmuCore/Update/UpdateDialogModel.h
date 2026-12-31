#pragma once

#include "Pch.h"

#include "Update/InstallTypeDetector.h"
#include "Update/ReleaseInfo.h"
#include "Update/ReleaseNotesExtractor.h"
#include "Update/ReleaseNotesFormatter.h"
#include "Update/UpdateFailure.h"





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateButtonSet
//
//  The actions the update dialog offers. Skip this version is always there,
//  bottom-left; the set decides the primary button, bottom-right:
//
//    UpdateNow    Update now (the default) and Update when closed: an
//                 official copy with a download for it
//    ReleasePage  Open release page: no download for this copy, or a
//                 folder Casso cannot write to
//    Developer    no primary: a pull-and-rebuild nudge in its place
//
////////////////////////////////////////////////////////////////////////////////

enum class UpdateButtonSet
{
    UpdateNow,
    ReleasePage,
    Developer,
};





////////////////////////////////////////////////////////////////////////////////
//
//  NotesTab
//
//  The update dialog's notes tabs: the README highlights, and the CHANGELOG
//  sections.
//
////////////////////////////////////////////////////////////////////////////////

enum class NotesTab
{
    WhatsNew,
    Changelog,
};





////////////////////////////////////////////////////////////////////////////////
//
//  UpdateDialogModel
//
//  The update dialog's decisions and text, as data in and data out so the
//  tests reach every branch without building a window.
//
////////////////////////////////////////////////////////////////////////////////

class UpdateDialogModel
{
public:
    static constexpr LPCWSTR  kpszTitle          = L"Casso update";
    static constexpr LPCWSTR  kpszSkip           = L"Skip this version";
    static constexpr LPCWSTR  kpszOpenPage       = L"Open release page";
    static constexpr LPCWSTR  kpszCancel         = L"Cancel";
    static constexpr LPCWSTR  kpszPageLink       = L"View this release on GitHub";
    static constexpr LPCWSTR  kpszNotesLoading   = L"Loading the release notes...";
    static constexpr LPCWSTR  kpszNotesMissing   = L"The release notes could not be loaded. They are on the release page.";
    static constexpr LPCWSTR  kpszInstalling     = L"Installing the update...";
    static constexpr LPCWSTR  kpszInstallingLong = L"Windows is still installing the update. This can take several minutes.";
    static constexpr LPCWSTR  kpszRestarting     = L"Restarting Casso...";
    static constexpr LPCWSTR  kpszClosing        = L"Closing Casso to finish the update...";   // an MSIX install, which has no restart
    static constexpr LPCWSTR  kpszUpToDate       = L"Casso is up to date.";
    static constexpr LPCWSTR  kpszUpdateNow      = L"Update now";
    static constexpr LPCWSTR  kpszUpdateClosed   = L"Update when closed";
    static constexpr LPCWSTR  kpszPendingStatus  = L"Casso will update when you close it. Update now restarts it on the new version.";
    static constexpr LPCWSTR  kpszPendingLine    = L"Updates when you close Casso";
    static constexpr LPCWSTR  kpszWhatsNewTab    = L"What's new";
    static constexpr LPCWSTR  kpszChangelogTab   = L"Changelog";

    static UpdateButtonSet  SelectButtons        (InstallType installType, bool hasAsset);
    static UpdateButtonSet  SelectAfterFailure   (UpdateButtonSet current, UpdateFailure failure);
    static bool             HasAsset             (const ReleaseInfo & release, InstallType installType, ReleaseArch arch);

    using RandomIndexFn = std::function<size_t (size_t count)>;
    using JudgementList = std::span<const LPCWSTR>;

    static std::wstring     MakeHeader           (const ReleaseVersion  & newer,
                                                  const std::string     & publishedDate,
                                                  const ReleaseVersion  & running,
                                                  std::wstring_view       judgement);
    static std::wstring     MakeAgeHeader        (const ReleaseVersion  & newer,
                                                  const std::string     & publishedDate,
                                                  const ReleaseVersion  & running,
                                                  std::wstring_view       ageRemark);
    static std::wstring     MakeFinalHeader      (const ReleaseVersion  & newer,
                                                  const std::string     & publishedDate,
                                                  const ReleaseVersion  & running,
                                                  std::optional<int>      ageDays,
                                                  const RandomIndexFn   & randomIndex);
    static JudgementList              GetJudgements        ();
    static std::wstring               PickJudgement        (const RandomIndexFn & randomIndex);
    static std::vector<std::wstring>  GetOpeners           ();
    static std::wstring               PickOpener           (const RandomIndexFn & randomIndex);
    static JudgementList              GetDeveloperNudges   ();
    static std::wstring               PickDeveloperNudge   (const RandomIndexFn & randomIndex);
    static size_t                     GetAgeRemarkCount    ();
    static std::wstring               MakeAgeRemark        (size_t index, int days, const ReleaseVersion & running);
    static bool                       TryGetDaysSince      (std::string_view date, std::int64_t nowUtc, int & outDays);
    static std::wstring               MakeUpToDateText     (const ReleaseVersion & running);
    static std::wstring               MakeUpdatedNotice    (const std::string & version);
    static std::wstring               MakeProgressText     (std::uint64_t bytesDone, std::uint64_t bytesTotal);
    static std::wstring               DescribeFailure      (UpdateFailure failure);
    static std::wstring               MakeCheckFailedText  (UpdateFailure failure);
    static std::wstring               MakeUpdateFailedText (UpdateFailure failure);
    static LPCWSTR                    GetInstallingText    (std::chrono::milliseconds elapsed);
    static void                       FormatNotes          (const ReleaseNotes & notes, std::vector<FormattedLine> & outLines);
    static void                       FormatNotesTab       (const ReleaseNotes & notes, NotesTab tab, std::vector<FormattedLine> & outLines);
    static std::vector<NotesTab>      GetNotesTabs         (const ReleaseNotes & notes);
    static bool                       ShowsTabStrip        (const std::vector<NotesTab> & tabs);
    static LPCWSTR                    GetTabLabel          (NotesTab tab);

    using MeasureWidthFn = std::function<float (const std::wstring & text)>;

    static int              CountWrappedLines    (std::wstring_view text, float widthPx, const MeasureWidthFn & measure);
    static std::string      StripVersionBrackets (const std::string & heading);

private:
    static std::wstring     FormatMegabytes      (std::uint64_t bytes);
};
