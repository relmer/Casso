#include "Pch.h"

#include "Ui/DiskInspector/InspectorWalkthrough.h"





static const InspectorWalkthrough::Step  s_kSteps[] =
{
    { WalkthroughArea::Platter, L"The platter",
      L"This is the disk, seen from above. Each ring is one quarter track: track 0 is the outermost ring and the innermost rings are near the hub. "
      L"Along each ring, colors mark what is written there: dark sync between sectors, then each sector's address field and data field.\n\n"
      L"Click a ring to select that track and the sector under the pointer. Use the mouse wheel to zoom in, drag to move around, "
      L"double-click a field to zoom to it, and press 0 to see the whole disk again. In the corners are the legend, the tilt, the overlays such as Files, and the zoom." },

    { WalkthroughArea::Toolbar, L"The menus and toolbar",
      L"The menus list every command with its shortcut. Under them, choose Drive 1 or Drive 2 to see the disk in that drive, and Structure "
      L"to color the platter by what is written on it, or Timing to color it by how fast or slow each stretch spins, on disk images that "
      L"have that timing.\n\n"
      L"At the right, Follow head selects the track the drive's head is on, Go to jumps to a track, sector or nibble, and Find searches "
      L"the disk for bytes, nibbles or text. Compare, Export and Decode settings are in the menus.",
      L"The menus list every command with its shortcut. Under them, choose Structure to color the platter by what is written on it, or "
      L"Timing to color it by how fast or slow each stretch spins, on disk images that have that timing.\n\n"
      L"At the right, Go to jumps to a track, sector or nibble, and Find searches the disk for bytes, nibbles or text. Compare, Export "
      L"and Decode settings are in the menus." },

    { WalkthroughArea::Track, L"The track and its sectors",
      L"The header shows the selected track's number, what kind of track it is, and its size. Below it is one button per sector, in the "
      L"order the sectors pass under the head. A check mark means the sector was read without an error, and a red mark means it was not.\n\n"
      L"Click a sector to see its bytes." },

    { WalkthroughArea::Tabs, L"The views",
      L"Choose a view above the content. Issues lists anything unusual on the disk, and is there only when there is something to list. "
      L"Files shows the file each sector is part of, Sectors the selected sector's 256 bytes, Tracks every quarter track, and Image the "
      L"image file itself.\n\n"
      L"Nibbles shows every nibble on the track under a header for each field and sync run. Flux, on disks with timing, shows a graph of "
      L"how long each bit cell takes." },

    { WalkthroughArea::Strip, L"The strip",
      L"The strip is the selected track unrolled into a straight line, starting at the index. Each block is one nibble, in the same colors "
      L"as the platter, and each stretch is labeled where the label fits.\n\n"
      L"Zoom in with + to see each nibble's value and, further in, each bit cell. Drag across the strip to select nibbles." },

    { WalkthroughArea::None, L"Tracks and quarter tracks",
      L"A 5.25-inch disk has 35 tracks: rings of magnetic recording around the disk. The drive's head can also stop a quarter of the way "
      L"between two tracks, so there is a ring for every quarter track, 160 in all.\n\n"
      L"On most disks only the whole tracks are written, and the head reads the same data from the quarter tracks beside each one." },

    { WalkthroughArea::None, L"Sectors",
      L"Each track is divided into sectors: 16 on a DOS 3.3 or ProDOS disk, and 13 on an older DOS 3.2 disk. A sector has 256 bytes "
      L"of data.\n\n"
      L"A file is stored as a list of sectors, so one file can be spread across many tracks. The Files view shows the file each sector is part of." },

    { WalkthroughArea::None, L"Nibbles",
      L"The drive cannot record every byte value as it is, so each byte is encoded as nibbles: 8-bit values whose top bit is always set "
      L"and that never have two zero bits in a row.\n\n"
      L"The 6-and-2 encoding turns a sector's 256 bytes into 342 nibbles. The 5-and-3 encoding, on 13-sector disks, turns them into 410." },

    { WalkthroughArea::None, L"Sync",
      L"Between sectors are runs of $FF sync nibbles, each followed by extra zero bits. They are there so the drive's hardware can line up "
      L"with the nibbles before a sector starts.\n\n"
      L"The longest run on a track usually marks the write seam: where the track was last written from start to end." },

    { WalkthroughArea::None, L"Address and data fields",
      L"Each sector has two fields. The address field starts with D5 AA 96 and has the volume, track and sector numbers and a checksum. "
      L"The data field starts with D5 AA AD and has the encoded bytes and their checksum. Both fields end with DE AA.\n\n"
      L"Copy protection often changes these marks or checksums, which is why a protected disk can look wrong here." },

    { WalkthroughArea::None, L"What the colors mean",
      L"Each kind of recording has its color: sync, address marks, address fields, data marks, data fields, failed checksums, noise and "
      L"random bits.\n\n"
      L"Click the legend at the platter's top left for the key to every color, and hover over the platter or the strip for the colors "
      L"under the pointer. Choose Help > Walkthrough, or click ? at the bottom of the window, to see this walkthrough again." },
};





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWalkthrough::GetSteps
//
////////////////////////////////////////////////////////////////////////////////

std::span<const InspectorWalkthrough::Step> InspectorWalkthrough::GetSteps()
{
    return s_kSteps;
}





////////////////////////////////////////////////////////////////////////////////
//
//  InspectorWalkthrough::BuildSteps
//
////////////////////////////////////////////////////////////////////////////////

std::vector<DxuiWalkthroughStep> InspectorWalkthrough::BuildSteps (bool hasDrives)
{
    std::vector<DxuiWalkthroughStep>  steps;



    for (const Step & step : s_kSteps)
    {
        steps.push_back ({ (step.area == WalkthroughArea::None) ? DxuiWalkthroughStep::kNoArea : static_cast<int> (step.area),
                           step.title,
                           (!hasDrives && step.fileBody != nullptr) ? step.fileBody : step.body });
    }

    return steps;
}
