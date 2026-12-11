#include "Pch.h"

#include "CassoExplorer/Model/TreeImageNodes.h"
#include "CassoExplorer/Model/DiskImageCatalog.h"
#include "CassoExplorer/Model/TreeModel.h"
#include "Core/TextEncoding.h"
#include "Devices/Disk/Partitions/PhysicalCards.h"
#include "Machines/Apple2/Common/AppleFileName.h"
#include "Machines/Apple2/Common/VolumeImage.h"





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::Describe
//
//  A volume's directories are the node's children, and a node with children
//  has an expander. A file that will not open gets the error as its tooltip
//  and no expander. The partitions of a partitioned image follow the
//  directories, and a file that has partitions is not an error. Volumes
//  inside a volume, such as DOS Master's, are volumes; any other image's are
//  partitions. Without a catalog, the node has no children.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeImageNodes::Describe (bool underCasso, const std::wstring & path, TreeNode & inOutNode, std::vector<TreeNode> & outChildren)
{
    HRESULT                hr = S_OK;
    ImageContents          contents;
    std::vector<TreeNode>  partitions;



    inOutNode.canExpand = false;
    inOutNode.broken    = false;
    inOutNode.loadError.clear();
    outChildren.clear();

    BAIL_OUT_IF (m_catalog == nullptr, S_OK);

    hr = m_catalog->Describe (path, std::string(), contents);

    AddPartitionNodes (underCasso, path, contents, partitions);

    if (FAILED (hr) && partitions.empty())
    {
        inOutNode.loadError = contents.error;
        inOutNode.broken    = contents.broken;
        BAIL_OUT_IF (true, S_OK);
    }

    hr = S_OK;

    AddDirectoryNodes (underCasso, path, contents.subdirectories, outChildren);
    outChildren.insert (outChildren.end(), partitions.begin(), partitions.end());

    inOutNode.canExpand = !outChildren.empty();

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::ListImage
//
//  The children of an image expanded before its folder was listed, such as
//  a restored tab's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeImageNodes::ListImage (bool underCasso, const std::wstring & path, std::vector<TreeNode> & outNodes)
{
    TreeNode  image;



    image.id       = TreeModel::MakeImageId (underCasso, path);
    image.kind     = TreeNode::Kind::DiskImage;
    image.label    = TreeModel::GetLeaf (path);
    image.location = Location::MakeDiskImage (path);

    return Describe (underCasso, path, image, outNodes);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::ListDirectory
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeImageNodes::ListDirectory (bool underCasso, const std::wstring & path, const std::string & inner, std::vector<TreeNode> & outNodes)
{
    HRESULT        hr = S_OK;
    ImageContents  contents;



    outNodes.clear();

    CBREx (m_catalog != nullptr, E_UNEXPECTED);

    hr = m_catalog->Describe (path, inner, contents);
    CHR (hr);

    AddDirectoryNodes (underCasso, path, contents.subdirectories, outNodes);

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::ListPartitionVolumes
//
//  The volume in a partition, or for a partition with no file system Casso
//  reads, the partitions inside it, such as an 800K UniDOS disk's two
//  volumes.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeImageNodes::ListPartitionVolumes (bool underCasso, const std::wstring & path, std::vector<TreeNode> & outNodes)
{
    HRESULT                hr     = S_OK;
    auto                   found  = m_partitions.find (path);
    PartitionInfo          info   = (found != m_partitions.end()) ? found->second : PartitionInfo { TreeModel::GetLeaf (path), L"Untitled", true, false };
    TreeNode               volume = MakeVolumeNode (underCasso, path, info.volumeLabel, info.isProDos);
    std::vector<TreeNode>  inside;



    outNodes = { volume };

    if (!info.hasFileSystem)
    {
        hr = Describe (underCasso, path, volume, inside);
        CHR (hr);

        if (!inside.empty())
        {
            outNodes = inside;
        }
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::ListPartitionGroup
//
//  The partitions of one operating system on an image, read from the image
//  when the group is expanded before the image is listed, such as a
//  restored tab's.
//
////////////////////////////////////////////////////////////////////////////////

HRESULT TreeImageNodes::ListPartitionGroup (bool underCasso, const std::wstring & path, VolumeKind system, std::vector<TreeNode> & outNodes)
{
    HRESULT                hr      = S_OK;
    std::wstring           groupId = TreeModel::MakePartitionGroupId (underCasso, path, system);
    TreeNode               image;
    std::vector<TreeNode>  children;



    outNodes.clear();

    if (!m_groups.contains (groupId))
    {
        image.id       = TreeModel::MakeImageId (underCasso, path);
        image.kind     = TreeNode::Kind::DiskImage;
        image.location = Location::MakeDiskImage (path);

        hr = Describe (underCasso, path, image, children);
        CHR (hr);
    }

    if (m_groups.contains (groupId))
    {
        outNodes = m_groups[groupId];
    }

Error:
    return hr;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::GetPartitionLabel
//
//  A partition's label and its volume's, once the image it is in is listed,
//  or empty.
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeImageNodes::GetPartitionLabel (const std::wstring & path) const
{
    auto  found = m_partitions.find (path);



    return found == m_partitions.end() ? std::wstring() : found->second.label;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::GetVolumeLabel
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeImageNodes::GetVolumeLabel (const std::wstring & path) const
{
    auto  found = m_partitions.find (path);



    return found == m_partitions.end() ? std::wstring() : found->second.volumeLabel;
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::GetPartitionGroupId
//
////////////////////////////////////////////////////////////////////////////////

std::wstring TreeImageNodes::GetPartitionGroupId (bool underCasso, const std::wstring & path) const
{
    auto    found = m_partitions.find (path);
    size_t  bar   = path.rfind (L'|');



    if (found == m_partitions.end() || !found->second.isGrouped || bar == std::wstring::npos)
    {
        return std::wstring();
    }

    return TreeModel::MakePartitionGroupId (underCasso, path.substr (0, bar), found->second.system);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::AddPartitionNodes
//
//  A partition is a node with the volumes in it below it, and a volume
//  inside a volume is a volume. A ProDOS volume has an expander before its
//  directories are read: they are read when the node is expanded. A
//  partition that ends past the end of the image is listed as damaged.
//
////////////////////////////////////////////////////////////////////////////////

void TreeImageNodes::AddPartitionNodes (bool underCasso, const std::wstring & path, const ImageContents & contents, std::vector<TreeNode> & outNodes)
{
    bool  isInsideVolume = contents.kind != VolumeKind::Unknown;



    outNodes.clear();

    for (const PartitionEntry & entry : contents.partitions)
    {
        TreeNode       node;
        std::wstring   partitionPath = path + L"|" + TextEncoding::NarrowToWide (entry.step);
        std::wstring   volumeLabel   = TextEncoding::NarrowToWide (PartitionAccess::GetVolumeLabel (entry));
        bool           isProDos      = !entry.partition.damaged && entry.partition.volumeKind == VolumeKind::ProDos;
        PartitionInfo  info;

        info.label         = DiskImageCatalog::GetPartitionLabel (path, entry, false);
        info.volumeLabel   = volumeLabel;
        info.hasFileSystem = entry.partition.volumeKind != VolumeKind::Unknown || entry.partition.isHfs;
        info.isProDos      = isProDos;

        m_partitions[partitionPath] = info;

        //  A partition with a volume Casso reads is shown as that volume.
        if (isInsideVolume || (info.hasFileSystem && !entry.partition.damaged && !PhysicalCards::IsOnCard (path)))
        {
            node = MakeVolumeNode (underCasso, partitionPath, volumeLabel, isProDos);
        }
        else
        {
            node.id        = TreeModel::MakePartitionId (underCasso, partitionPath);
            node.kind      = TreeNode::Kind::Partition;
            node.label     = info.label;
            node.location  = Location::MakePartition (partitionPath);
            node.canExpand = !entry.partition.damaged;
        }

        if (entry.partition.damaged)
        {
            node.broken    = true;
            node.loadError = DiskImageCatalog::DescribeDamagedPartition (path, entry);
        }

        outNodes.push_back (node);
    }

    if (contents.layout == PartitionLayoutKind::Sider && !isInsideVolume)
    {
        GroupPartitions (underCasso, path, contents, outNodes);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::GroupPartitions
//
//  A Sider drive's partitions are listed under a node for each operating
//  system, in drive order: DOS 3.3, CP/M, ProDOS and Pascal. Each partition's
//  label has its size after it. A partition with no volume kind is listed
//  after the groups.
//
////////////////////////////////////////////////////////////////////////////////

void TreeImageNodes::GroupPartitions (bool underCasso, const std::wstring & path, const ImageContents & contents, std::vector<TreeNode> & ioNodes)
{
    std::vector<TreeNode>  groups;
    std::vector<TreeNode>  ungrouped;



    for (size_t i = 0; i < contents.partitions.size() && i < ioNodes.size(); i++)
    {
        const PartitionEntry  & entry   = contents.partitions[i];
        TreeNode                node    = ioNodes[i];
        VolumeKind              system  = entry.partition.volumeKind;
        std::wstring            groupId = TreeModel::MakePartitionGroupId (underCasso, path, system);
        PartitionInfo         & info    = m_partitions[path + L"|" + TextEncoding::NarrowToWide (entry.step)];

        if (system == VolumeKind::Unknown)
        {
            ungrouped.push_back (node);
            continue;
        }

        if (std::none_of (groups.begin(), groups.end(), [&groupId] (const TreeNode & group) { return group.id == groupId; }))
        {
            TreeNode  group;

            group.id        = groupId;
            group.kind      = TreeNode::Kind::Partition;
            group.label     = TextEncoding::NarrowToWide (VolumeImage::GetSystemName (system));
            group.location  = Location::MakeSystemGroup (path, (int) system);
            group.canExpand = true;

            groups.push_back (group);
            m_groups[groupId].clear();
        }

        node.label = TextEncoding::NarrowToWide (PartitionAccess::GetVolumeLabel (entry) + " (" + PartitionAccess::FormatSize (entry.byteCount) + ")");

        info.isGrouped = true;
        info.system    = system;

        m_groups[groupId].push_back (node);
    }

    groups.insert (groups.end(), ungrouped.begin(), ungrouped.end());
    ioNodes = std::move (groups);
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::AddDirectoryNodes
//
//  Each directory can expand only when it contains subdirectories. Two
//  entries with the same name, as a damaged directory can have, get
//  different ids.
//
////////////////////////////////////////////////////////////////////////////////

void TreeImageNodes::AddDirectoryNodes (bool underCasso, const std::wstring & path, const std::vector<ImageSubdirectory> & subdirectories, std::vector<TreeNode> & outNodes)
{
    std::unordered_map<std::string, size_t>  seen;



    for (const ImageSubdirectory & subdirectory : subdirectories)
    {
        TreeNode  child;

        child.id        = TreeModel::MakeDirectoryId (underCasso, path, subdirectory.path, seen[subdirectory.name]++);
        child.kind      = TreeNode::Kind::DiskDirectory;
        child.label     = AppleFileName::ToDisplay (subdirectory.name);
        child.location  = Location::MakeDiskDirectory (path, subdirectory.path);
        child.canExpand = subdirectory.hasSubdirectories;

        outNodes.push_back (child);
    }
}





////////////////////////////////////////////////////////////////////////////////
//
//  TreeImageNodes::MakeVolumeNode
//
////////////////////////////////////////////////////////////////////////////////

TreeNode TreeImageNodes::MakeVolumeNode (bool underCasso, const std::wstring & path, const std::wstring & label, bool canExpand)
{
    TreeNode  node;



    node.id        = TreeModel::MakeImageId (underCasso, path);
    node.kind      = TreeNode::Kind::DiskImage;
    node.label     = label;
    node.location  = Location::MakeDiskImage (path);
    node.canExpand = canExpand;

    return node;
}
