#pragma once

#include "Pch.h"

#include "CassoExplorer/Model/FolderChanges.h"
#include "CassoExplorer/Model/HostFolderReader.h"
#include "CassoExplorer/Model/HostPathMove.h"
#include "CassoExplorer/Model/Location.h"
#include "CassoExplorer/Model/TreeChildChecks.h"
#include "CassoExplorer/Model/TreeImageNodes.h"
#include "Config/IFileSystem.h"
#include "Seams/IShellItemVerbs.h"

enum class VolumeKind;





////////////////////////////////////////////////////////////////////////////////
//
//  TreeNode
//
//  One row the tree can show. The id is stable across refreshes and says
//  which root the node hangs from, so the same folder reached under Casso
//  and under This PC is two nodes with two ids and one location.
//
////////////////////////////////////////////////////////////////////////////////

struct TreeNode
{
    enum class Kind { CassoRoot, ThisPcRoot, RecycleBinRoot, KnownFolder, Drive, HostFolder, DiskImage, DiskDirectory, ShellRoot, CassoLinkConnection, AppleDrive, CassoLinkRoot, AddLink, Partition, DriveTest };

    std::wstring  id;
    Kind          kind         = Kind::HostFolder;
    std::wstring  label;
    Location      location;
    bool          canExpand    = false;
    bool          missing      = false;   // a known folder that is no longer there, drawn dimmed
    bool          pinned       = false;   // pinned to Quick access, drawn with a pin
    bool          archive      = false;   // a file the shell opens as a folder, such as a zip
    bool          hidden       = false;   // a hidden host folder, its icon drawn faded
    std::wstring  loadError;   // an image that failed to parse: the tooltip and the list-area message
    bool          broken       = false;   // an image that is not a disk at all, as against one with no file system
    bool          dividerAbove = false;   // a line above it, as between Explorer's navigation groups
    bool          offline      = false;   // a linked machine that is not connected, drawn in grays
    bool          warning      = false;   // a connection Windows Firewall blocks, drawn as a warning sign
    bool          transferring = false;   // a connection or its receiving folder during a transfer, drawn with a pulsing dot
    int           unseen       = 0;       // a receiving folder's files not yet listed, drawn as a count
    std::wstring  iconId;                 // the shell's name for the entry whose icon it shows
};





////////////////////////////////////////////////////////////////////////////////
//
//  StorageCardTreeEntry
//
//  A storage card with a partition Windows hasn't mounted, as the tree
//  lists it under This PC.
//
////////////////////////////////////////////////////////////////////////////////

struct StorageCardTreeEntry
{
    struct Partition
    {
        //  The partition's step, `#3.po`, and its label in the tree.
        std::wstring  step;
        std::wstring  label;
    };

    //  The card's path, `\\.\PhysicalDrive2`.
    std::wstring            path;
    std::wstring            label;

    //  The card's Apple partitions, once it is open. A card that is not open
    //  has no expander, as opening it raises the UAC prompt.
    std::vector<Partition>  partitions;

    //  The drive letters of the card's volumes that Windows can't read, as
    //  "I:\". The card's node replaces them, and they are left out of
    //  This PC and the tree's top level.
    std::vector<std::wstring>  hiddenRoots;
};





////////////////////////////////////////////////////////////////////////////////
//
//  LinkTreeEntry
//
//  An CassoLink as the tree lists it: a root with the link's name, and
//  under it the Apple's drives, or, while Casso's program is not replying,
//  the link's state and the reason in their place.
//
////////////////////////////////////////////////////////////////////////////////

struct LinkTreeEntry
{
    struct Drive
    {
        int           slot    = 6;
        int           drive   = 1;
        bool          empty   = false;
        std::wstring  volume;

        //  A block device or SmartPort unit: its unit and size, its drive the
        //  session's number for it, from 3, and an Apple ///'s SOS device
        //  name, as .D1, or a SmartPort unit's name and type from its device
        //  information block.
        bool          isBlockDevice = false;
        bool          isSmartPort   = false;
        bool          isInternal    = false;   // the drive built into a //c or //c Plus
        int           unit          = 0;
        uint32_t      blocks        = 0;
        Byte          kind          = 0xFF;
        std::wstring  device;

        //  A Sider's whole drive, and its partitions, listed under it, each
        //  with its number from 1 and its label in device.
        bool          isWholeDrive  = false;
        int           partition     = 0;

        //  A ProDOS drive's top-level folders, once its catalog is read.
        std::vector<std::wstring>  folders;

        //  Whether its disk has only 13-sector address fields.
        bool          thirteenSector = false;
    };

    std::wstring        name;
    std::wstring        label;   // the displayed name (CassoLinkConnectionText::DescribeName)
    std::wstring        model;   // the Apple's model once connected, as Apple //c
    bool                replying     = false;
    bool                probing      = false;   // a drive's catalog being read; its row is left out until it arrives
    bool                transferring = false;
    bool                fullSending  = false;   // the transfer is a Full Send, received in the Full Send folder
    std::wstring        status;
    std::vector<Drive>  drives;
    std::wstring        folder;   // an ADTPro server's shared folder, listed under it

    //  Why Windows Firewall blocks what the connection receives, for one that
    //  other computers connect or send to; empty when nothing is blocked.
    std::wstring        firewall;
    bool                firewallPublic = false;   // the blocking is on a public network, so making it private is offered
};





////////////////////////////////////////////////////////////////////////////////
//
//  TreeModel
//
//  The two roots and everything under them, produced on demand.
//
//  CHILDREN ARE FETCHED ON FIRST EXPAND AND KEPT until the caller invalidates
//  them; a folder of two hundred images is read once, not on every repaint.
//  Ids record the root and the path in text, so a node can be rebuilt from its
//  id alone after a refresh.
//
//  Whether a host folder exists is asked through a probe the caller supplies,
//  because the file-system seam speaks only of files; the shell probes the
//  real disk and a test answers from a list.
//
////////////////////////////////////////////////////////////////////////////////

class TreeModel
{
public:
    using DirectoryProbe = std::function<bool (const std::wstring & path)>;

    TreeModel (IFileSystem & fs, HostFolderReader & hostFolders);

    void                         SetKnownFolders        (std::vector<std::wstring> folders);
    bool                         IsKnownFolder          (const std::wstring & path) const;
    void                         SetDrives              (std::vector<std::wstring> driveRoots);

    //  The storage cards listed under This PC after its drives.
    void                         SetStorageCards        (std::vector<StorageCardTreeEntry> cards);
    void                         SetDirectoryProbe      (DirectoryProbe probe) { m_directoryProbe = std::move (probe); }
    bool                         IsDirectory            (const std::wstring & path) const { return m_directoryProbe && m_directoryProbe (path); }
    void                         SetMediaProbe          (DirectoryProbe probe) { m_mediaProbe = std::move (probe); }
    bool                         IsDriveReadable        (const std::wstring & path) const { return !m_mediaProbe || m_mediaProbe (path); }


    //  The shell's navigation roots and pinned folders, read again on each
    //  call: Explorer's sections below Casso's own root. Without the shell the
    //  tree has Casso, This PC and the Recycle Bin alone.
    void  SetShellVerbs      (IShellItemVerbs * verbs)
    {
        m_shellVerbs = verbs;

        if (!std::exchange (m_hasPresetRoots, false))
        {
            RefreshShellRoots();
        }
    }

    //  Navigation roots and pinned folders read ahead of time. The next
    //  SetShellVerbs uses these instead of reading the shell again.
    void  SetShellRoots      (std::vector<IShellItemVerbs::ShellFolderItem> navRoots, std::vector<IShellItemVerbs::ShellFolderItem> pinned)
    {
        m_navRoots       = std::move (navRoots);
        m_pinned         = std::move (pinned);
        m_hasPresetRoots = true;
    }

    //  How the tree reads a shell folder: false while it is being read on a
    //  thread of its own, when the node shows nothing yet and asks again.
    using ShellFetch = std::function<bool (const std::wstring & id, std::vector<IShellItemVerbs::ShellFolderItem> & outItems)>;
    void  SetShellFetch      (ShellFetch fetch)        { m_shellFetch = std::move (fetch); }

    //  How the tree reads a host folder on a network path, the same way:
    //  false while it is being read, so an unreachable share never stops the
    //  window. Without one, every host folder is read at once.
    using HostFetch = std::function<bool (const std::wstring & path, std::vector<FileSystemEntry> & outEntries, HRESULT & outResult)>;
    void  SetHostFetch       (HostFetch fetch)         { m_hostFetch = std::move (fetch); }
    void  RefreshShellRoots  ();
    bool  IsPinnedFolder     (const std::wstring & path) const;
    bool  IsFrequentFolder   (const std::wstring & path) const;

    //  The roots the navigation pane's own menu shows or hides, as
    //  Explorer's does; all folders adds the Recycle Bin. A root with no
    //  value of its own shows as File Explorer's pane shows it.
    struct NavPaneOptions
    {
        std::optional<bool>  showThisPc;
        std::optional<bool>  showNetwork;
        std::optional<bool>  showLibraries;
        bool                 showAllFolders = false;
    };

    enum class NavRoot { ThisPc, Network, Libraries };

    void  SetNavPaneOptions  (const NavPaneOptions & options) { m_navOptions = options; }

    //  With false the CassoLink root is not in the pane, as in a picker,
    //  which has no connections.
    void  SetCassoLinkShown  (bool shown) { m_showCassoLink = shown; }

    //  True adds the "Stock disks" node under the Casso node.
    void  SetStockDisksShown (bool shown) { m_showStockDisks = shown; m_children.erase (kCassoRootId); }
    void  SetDemoDisksShown  (bool shown) { m_showDemoDisks  = shown; m_children.erase (kCassoRootId); }

    //  The CassoLink connections, each under CassoLink. Their drives are listed
    //  again on the next expand.
    void  SetLinks           (std::vector<LinkTreeEntry> links);

    //  Connections listed after the real ones, such as a walkthrough's example.
    void  SetSampleLinks     (std::vector<LinkTreeEntry> samples);

    //  Where every connection's Full Send sessions write, listed under CassoLink once it
    //  exists.
    void  SetFullSendFolder  (std::wstring folder);

    //  The sample disks' folder, listed as "Sample disks" under the Casso node
    //  after the stock and demo disks, once the folder exists.
    void                   SetSampleDisksFolder (std::wstring folder);
    const std::wstring  &  GetSampleDisksFolder () const { return m_sampleDisksFolder; }

    //  Whether a folder is one disks arrive in over CassoLink: the Full Send
    //  folder, or an ADTPro server's shared folder.
    bool  IsLinkFolder       (const std::wstring & path) const;

    //  The Full Send folder and each ADTPro server's. Each has a count of files
    //  received and not yet listed, and only files that a transfer delivers are
    //  counted, not the manifest or a list of unreadable sectors.
    std::vector<std::wstring>  GetLinkFolders () const;
    void                       SetUnseenFiles (const std::wstring & folder, int count);
    int                        GetUnseenFiles (const std::wstring & folder) const;
    static bool                IsReceivedFile (const std::wstring & name);

    static constexpr const wchar_t *  kNotReceived[] = { L".fullsend", L".csv", L".txt", L".md" };

    //  A link's state while its Apple is not replying, for the list in place
    //  of its drives; false once it replies.
    bool  GetLinkStatus      (const std::wstring & name, std::wstring & outStatus) const;

    //  Whether the link's Apple is replying to Casso's program.
    bool                                IsLinkReplying (const std::wstring & name) const;
    const std::vector<LinkTreeEntry>  & GetLinks       () const { return m_links; }
    bool                                IsNavRootShown (NavRoot root) const;

    void     GetRoots    (std::vector<TreeNode> & outNodes) const;
    HRESULT  GetChildren (const std::wstring & id, std::vector<TreeNode> & outNodes);

    void  Invalidate    (const std::wstring & id);
    void  InvalidateAll ();

    //  Whether a host folder's cached children match the folder on disk: the
    //  same subfolders, archives and disk images. A write to a file in the
    //  folder leaves them current, so the tree doesn't read the folder again.
    bool  IsHostListingCurrent (const std::wstring & id);

    //  Applies changes in a host folder to its cached children without reading
    //  the folder. Each changed entry is looked up once.
    enum class HostUpdate
    {
        Current,        // the changes don't affect the children
        Updated,
        Unread,         // the folder has to be read: nothing is cached, or the changed entries aren't known
    };

    HostUpdate  UpdateHostListing (const std::wstring & id, const FolderChanges & changes);

    //  Changes the cached nodes of a renamed file or folder, and of everything
    //  in it, to their new ids and paths. Returns whether the children of
    //  Casso's node were dropped, as when a known folder is renamed.
    bool  MoveHostItem (const HostPathMove & move);

    //  The same for one id. An id of the shell's is not affected.
    static HostPathMove::Effect  MoveId (const HostPathMove & move, std::wstring & inOutId);

    //  How many times a listing was actually produced, so a test can prove
    //  the cache answers the second expand.
    int   GetFetchCount () const { return m_fetchCount; }

    //  The id grammar. A root tag, then the host path, then for a directory
    //  inside an image the directory's name after a bar, and after another,
    //  for the second and later entries of the same name, which one it is.
    //  The known folders' labels in the tree: each folder's name, or for a name
    //  two folders share, that name after as many of the folders above it as
    //  make the two differ, such as Casso\Disks and ADTPro-2.1.0\disks.
    static std::vector<std::wstring>  GetKnownFolderLabels (const std::vector<std::wstring> & paths);

    static std::wstring  MakeFolderId    (bool underCasso, const std::wstring & path);
    static std::wstring  MakeImageId     (bool underCasso, const std::wstring & path);
    static std::wstring  MakePartitionId (bool underCasso, const std::wstring & path);
    static std::wstring  MakeDirectoryId (bool underCasso, const std::wstring & path, const std::string & inner, size_t occurrence = 0);

    //  The node of an image's partitions of one operating system, such as a
    //  Sider drive's CP/M volumes.
    static std::wstring  MakePartitionGroupId (bool underCasso, const std::wstring & path, VolumeKind system);

    //  Whether a node is below Casso: a folder, a disk image or a directory in
    //  one, though not the Casso node itself.
    static bool          IsUnderCasso    (const std::wstring & id);

    //  Reads an image node's file, which a folder's listing leaves unread,
    //  and sets the node's error and whether it expands.
    HRESULT              ReadImageNode   (TreeNode & inOutNode);

    TreeImageNodes   & GetImageNodes  () { return m_images; }
    TreeChildChecks  & GetChildChecks () { return m_childChecks; }

    //  Sets the expander of each listed host folder whose check finished, and
    //  returns each node's id and whether it expands.
    std::vector<std::pair<std::wstring, bool>>  ApplyChildChecks ();

    static std::wstring  GetLeaf         (const std::wstring & path);

    static constexpr const wchar_t *  kCassoRootId  = L"casso:";
    static constexpr const wchar_t *  kThisPcRootId = L"pc:";
    static constexpr const wchar_t *  kShellRootTag = L"nav:";

    //  File Explorer's one root with the all-folders option on, the desktop's
    //  namespace, with Home, This PC and the rest under it.
    static constexpr const wchar_t *  kDesktopRootId = L"desktop:";

    //  An CassoLink's root, link:<name>, and its drives, link:<name>|<slot>,<drive>.
    static constexpr const wchar_t *  kLinkRootTag   = L"link:";

    //  CassoLink's root, after This PC, and its copy after Casso: every
    //  linked Apple.
    static constexpr const wchar_t *  kCassoLinkRootId = L"cassolink:";

    //  A picker's "Stock disks" node, the first child of the Casso node.
    static constexpr const wchar_t *  kStockDisksId    = L"stock:";

    //  A picker's "Demo disks" node, after "Stock disks": the disks in the
    //  Apple2\Demos folder that comes with Casso.
    static constexpr const wchar_t *  kDemoDisksId     = L"demo:";

    //  A folder listed where it is not on the disk, adtpro:<path>: an ADTPro
    //  server's under its connection, or a Full Send's under CassoLink,
    //  which lists the folder there rather than where the folder is.
    static constexpr const wchar_t *  kAdtProId        = L"adtpro:";

    //  The node that adds a CassoLink connection; selecting it opens the
    //  dialog, and the list stays where it was.
    static constexpr const wchar_t *  kAddLinkId       = L"addlink:";

    //  The node under CassoLink whose page opens the drive test window. It is
    //  there with nothing connected too.
    static constexpr const wchar_t *  kDriveTestId     = L"drivetest:";

    //  A storage card under This PC: card:<its path>.
    static constexpr const wchar_t *  kStorageCardTag  = L"card:";

    //  The copy of CassoLink's root after Casso, and of the links and drives
    //  under it: top:<id>, at the same location as the first.
    static constexpr const wchar_t *  kLinkCopyTag   = L"top:";

    static std::wstring  StripLinkCopy    (const std::wstring & id);

    static std::wstring  MakeLinkId       (const std::wstring & name);
    static std::wstring  MakeLinkDriveId  (const std::wstring & name, int slot, int drive);
    static bool          TryParseLinkId   (const std::wstring & id, std::wstring & outName, int & outSlot, int & outDrive);

    //  "Slot 6, Drive 1", and the volume in parentheses after it when known.
    static std::wstring  GetLinkDriveLabel (int slot, int drive);
    static std::wstring  GetLinkDriveLabel (const LinkTreeEntry::Drive & drive);

    //  A block device's: "Slot 5, Unit 1, 800K".
    static std::wstring  GetBlockDeviceLabel (const LinkTreeEntry::Drive & drive);
    static std::wstring  GetLinkDriveTip     (const LinkTreeEntry::Drive & drive);
    static std::wstring  GetLinkDriveName    (const LinkTreeEntry::Drive & drive);
    static std::wstring  GetBlockDeviceType  (const LinkTreeEntry::Drive & drive);

    //  A drive of a link, by its id, as the tree labels it: its slot, its drive
    //  and its volume once known.
    std::wstring  GetLinkDriveTitle (const std::wstring & driveId) const;

    //  A drive of a link by its id, once the connection lists it.
    bool  TryGetLinkDrive (const std::wstring & driveId, LinkTreeEntry::Drive & outDrive) const;

    //  Whether a drive of a link, by its id, has a 13-sector disk.
    bool  IsThirteenSectorDrive (const std::wstring & driveId) const;

    //  A root's label in the tree, the tab and the address bar, or empty for
    //  an id that is no root.
    static std::wstring  GetRootLabel (const std::wstring & id);

private:
    static constexpr const wchar_t *  kImagePrefix     = L"img:";
    static constexpr const wchar_t *  kDirectoryPrefix = L"dir:";
    static constexpr const wchar_t *  kPartitionPrefix = L"part:";
    static constexpr const wchar_t *  kGroupPrefix     = L"group:";
    static constexpr const wchar_t *  kCassoTag        = L"casso";
    static constexpr const wchar_t *  kThisPcTag       = L"pc";
    static constexpr wchar_t          kSeparator       = L'|';

    HRESULT  ListRoot        (bool underCasso, std::vector<TreeNode> & outNodes);
    void     ListStorageCard (const std::wstring & path, std::vector<TreeNode> & outNodes) const;
    HRESULT  ListLink        (const std::wstring & name, std::vector<TreeNode> & outNodes);
    HRESULT  ListLinkFolders (const std::wstring & driveId, std::vector<TreeNode> & outNodes) const;
    void     AppendLinkRoots (std::vector<TreeNode> & outNodes, bool copy) const;

    static TreeNode  MakeLinkDriveNode (const std::wstring & name, const LinkTreeEntry::Drive & drive);

    HRESULT   ListShellFolders (const std::wstring & id, std::vector<TreeNode> & outNodes);
    HRESULT   ListDesktopRoot  (std::vector<TreeNode> & outNodes);
    TreeNode  MakeRootNode     (const std::wstring & id) const;

    //  The node for an item of the shell's: a folder on a disk is a host
    //  folder, with all a host folder's children; anything else opens through
    //  the shell.
    TreeNode         MakeShellNode      (const IShellItemVerbs::ShellFolderItem & item) const;
    bool             IsHiddenDrive      (const std::wstring & path) const;
    HRESULT          ListHostFolder     (bool underCasso, const std::wstring & path, std::vector<TreeNode> & outNodes);
    TreeNode         MakeHostNode       (bool underCasso, const HostFolderItem & item);
    bool             ApplyHostItem      (bool underCasso, const HostFolderItem & item, std::vector<TreeNode> & inOutNodes);
    bool             HasTreeChildren    (const std::wstring & path);
    bool             GetFolderExpands   (const std::wstring & id, const HostFolderItem & item);

    //  The order of a host folder's nodes: folders, archives, then disk images,
    //  each by name.
    static bool          IsHostNodeBefore (const TreeNode & a, const TreeNode & b);

    //  The node at a path, in any case, or the end.
    static std::vector<TreeNode>::iterator  FindNodeAt (std::vector<TreeNode> & nodes, const std::wstring & path);

    //  The node id for an item ListHostFolder lists, or empty for a plain file.
    static std::wstring  GetHostItemId (bool underCasso, const HostFolderItem & item);

    static bool  TryParseImageOrDirectoryId (const std::wstring & id, bool & outUnderCasso,
                                             std::wstring & outPath, std::string & outInner);

    IFileSystem                                    & m_fs;
    std::map<std::wstring, int>                      m_unseen;
    std::vector<std::wstring>                        m_knownFolders;
    std::vector<std::wstring>                        m_drives;
    std::vector<StorageCardTreeEntry>                m_storageCards;
    DirectoryProbe                                   m_directoryProbe;
    DirectoryProbe                                   m_mediaProbe;   // false for a path on a removable drive with no media
    HostFolderReader                               & m_hostFolders;
    std::map<std::wstring, std::vector<TreeNode>>    m_children;
    TreeImageNodes                                   m_images;
    int                                              m_fetchCount     = 0;
    IShellItemVerbs                                * m_shellVerbs     = nullptr;
    ShellFetch                                       m_shellFetch;
    HostFetch                                        m_hostFetch;
    std::vector<IShellItemVerbs::ShellFolderItem>    m_navRoots;
    std::vector<IShellItemVerbs::ShellFolderItem>    m_pinned;
    bool                                             m_hasPresetRoots = false;
    NavPaneOptions                                   m_navOptions;
    bool                                             m_showCassoLink  = true;
    bool                                             m_showStockDisks = false;
    bool                                             m_showDemoDisks  = false;
    std::vector<LinkTreeEntry>                       m_links;
    std::vector<LinkTreeEntry>                       m_realLinks;
    std::vector<LinkTreeEntry>                       m_sampleLinks;
    std::wstring                                     m_fullSendFolder;
    std::wstring                                     m_sampleDisksFolder;

    //  Last, so its worker stops before the members its checks read.
    TreeChildChecks                                  m_childChecks;
};
