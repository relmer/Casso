#pragma once

#include "Pch.h"

#include "CassoExplorer/Actions/ActionsTypes.h"
#include "CassoExplorer/Actions/IAppleDriveLocation.h"
#include "CassoExplorer/Actions/LinkCompletionGuard.h"
#include "CassoExplorer/Model/AppleFileProperties.h"
#include "CassoExplorer/Model/BasicConversion.h"
#include "CassoExplorer/Model/HostFileNaming.h"
#include "Machines/Apple2/Common/VolumeImage.h"
#include "CassoExplorer/Model/CassoLinkConnections.h"

class CassoExplorerActions;
struct AppleSingleFile;





////////////////////////////////////////////////////////////////////////////////
//
//  ActionsAppleDrive
//
//  Operations on a linked Apple's drives: files put, got, deleted,
//  renamed and made, the file system of a drive, and the check for the
//  link disk.
//
////////////////////////////////////////////////////////////////////////////////

class ActionsAppleDrive : public IAppleDriveLocation
{
public:
    explicit ActionsAppleDrive (CassoExplorerActions & actions);

    //  Entries to delete from a drive, read while the drive is on display, so
    //  they can be deleted after the window has moved on, as a cut's are
    //  once they are pasted.
    struct DriveDeletion
    {
        struct Item
        {
            std::string  path;
            std::string  name;
            bool         isFolder = false;
        };

        std::string        link;
        int                drive = 0;
        std::string        directory;
        std::vector<Item>  items;
    };

    bool     TryGetAppleDrive (std::string & outLink, int & outDrive, std::string & outDirectory) const override;

    ActionsTypes::Outcome  CopyEntriesToAppleDrive (const std::string & sourceImage, VolumeKind sourceKind, const std::vector<std::string> & catalogPaths);

    //  A file read from an Apple, converted as a copy out of an image is,
    //  and wrapped for HostFileNaming::Style::AppleSingle.
    bool  CanChooseDriveFilesystem (const std::string & link, int drive) const;
    void  AddFilesystemVerbs       (std::vector<ActionsTypes::Verb> & inOutVerbs) const;
    void  ChooseDriveFilesystem    (VolumeKind kind);
    void  ChooseDriveFilesystem    (const std::string & link, int drive, VolumeKind kind);

    static HRESULT  ToHostBytes (FilePayload payload, ActionsTypes::Encoding encoding, bool appleSingle, const AppleSingleFile & single, std::vector<Byte> & outBytes);

    //  A host file as the payload a put plan makes of it.
    static HRESULT  MakePayload (const std::wstring & hostPath, const ActionsTypes::PutPlan & plan, const std::vector<Byte> & bytes, VolumeKind kind, FilePayload & outPayload);

    HRESULT  CheckLinkDisk (const std::string & link, int drive, ActionsTypes::LinkDiskFn then);

    std::wstring  DescribeAppleDrive () const;

    void  CancelLinkOperation ();
    void  GetAppleSingle      (const std::string & image, const FileEntry & entry, const std::wstring & hostPath, ActionsTypes::Outcome & inOutOutcome);

    //  The verbs on an Apple drive. Each queues its operations on the link
    //  and returns at once; each result is reported when the link's
    //  completions run.
    ActionsTypes::Outcome  GetFromAppleDrive           (const std::wstring & hostFolder, HostFileNaming::Style style, const ActionsTypes::CollisionFn & collision);
    ActionsTypes::Outcome  PutOnAppleDrive             (const std::vector<std::wstring> & hostPaths, const ActionsTypes::AddressFn & askAddress);
    ActionsTypes::Outcome  DeleteOnAppleDrive          (std::vector<FileEntry> entries = {});
    bool                   TryPlanDeletion             (std::vector<FileEntry> entries, DriveDeletion & outPlan) const;
    ActionsTypes::Outcome  RunDeletion                 (const DriveDeletion & plan);
    ActionsTypes::Outcome  RenameOnAppleDrive          (const std::string & newName);
    ActionsTypes::Outcome  SetLockedOnAppleDrive       (bool locked);
    ActionsTypes::Outcome  ApplyPropertiesOnAppleDrive (std::vector<FileEntry> entries, const AppleFileProperties::Edits & edits);
    ActionsTypes::Outcome  ConvertOnAppleDrive         (const FileEntry & entry, BasicConversion::Kind kind, const std::vector<std::string> & made, std::string & outNewName);
    ActionsTypes::Outcome  CreateFolderOnAppleDrive    (const std::string & name);
    void     PutItemsOnAppleDrive     (const std::string & link, int drive, const std::string & directory, std::vector<std::string> taken,
                                       const std::vector<std::wstring> & hostPaths, const ActionsTypes::AddressFn & askAddress, ActionsTypes::Outcome & inOutOutcome);

    //  onNoDisk, when set, is called instead of reporting a write that failed
    //  because the drive has no disk.
    static void  SubmitWrite (CassoLinkConnections & links, const std::string & link, int drive, CassoLinkConnections::Queuer queue, ActionsTypes::Outcome & inOutOutcome,
                              std::function<void()> onNoDisk = {});

private:
    friend class CassoExplorerActions;

    CassoExplorerActions  & m_actions;
    LinkCompletionGuard     m_guard;
};
