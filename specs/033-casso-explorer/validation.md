# 033 Casso Explorer validation

Results of walking `quickstart.md`. Each section records the build it ran
on, what was checked, and what came out. Sections that need a person at the
keyboard are marked as such until someone walks them.

## 1-7. Interactive walkthrough

Not yet walked by hand on a Release build (T077). Parts checked by driving
the Debug build with posted input on 2026-09-17:

| Check | Result |
|---|---|
| Right-click a host file: icon row (Cut, Copy, Rename, Share, Delete), Open, Open with, Refresh, Copy as path, Properties, Show more options | Shown as listed |
| F2 on a host file: an edit box over the name with the stem selected; Escape restores the row | As expected |
| The address bar's `>` menu on a folder of ~60 subfolders, window mid-screen: hangs under the bar at the room below, scrolls by wheel, thumb moves | As expected |
| The same, window near the bottom of the screen: flips above the bar and fits the room above | As expected |

Still to check by hand: the Open with submenu's programs, Show more options
opening the shell menu and its items, Share opening the share sheet, paste
of files cut or copied in Explorer, a drag from Explorer and from another
image onto the list and the tree, and a read-only image refusing the drop.

### Release x64, 2026-09-18, commit `c8ccbca9`

Driven with posted clicks and keys, and with the posted command message
(`WM_APP + 0x33`) where a key needs a modifier, on copies of
`UnitTest/Fixtures/CassoExplorer/dos33.dsk` and `prodos.po`. The CLI side ran
`CassoCli disk delete` on a second copy of each.

| Check | Result |
|---|---|
| §1 Delete ODD from the DOS 3.3 image, Delete key then Yes; `fc /b` against the CLI's delete | No differences |
| §1 The same on the ProDOS image | No differences |
| §2 The DOS 3.3 image lists every entry `disk list` reports, with the same types | As expected |
| §2 HELLO previews as its listing; PICTURE ($2000, 8192 bytes) as a hi-res picture | As expected |
| §6 F1 opens About with the cassowary picture and the explanation of the name | As expected |
| Posted command 502 (Large icons) switches the list's view | As expected |
| The command bar's See more, reached by Tab and Left, opens with Enter | Shows About Casso Explorer, F1 |
| Context menu Open with, reached by the Apps key and arrows (Debug) | Lists the handlers; Enter on Notepad opened the file |

Not yet checked on Release: the rest of §1 (get, put, create, init, sector
and block reads and writes need the folder picker or a drag), §3 and §5
(they need Casso running with a disk and its menus), §4 (drags), the
Ctrl shortcuts of §6 other than through the command message, and §7.

### Release x64, 2026-09-25, commit `1cbee0e2`

Driven with posted clicks and the posted command message on copies of
`UnitTest/Fixtures/CassoExplorer/dos33.dsk` and `prodos.po`, a folder of 200
copies of `prodos.po`, and a 26-byte text file named `broken.dsk`. Timings are
the round trip of a sent command message, which returns once the list is
refilled.

| Check | Result |
|---|---|
| §2 Refresh on the folder of 200 images, five times | 29 to 67 ms; the list is full each time, well inside one second |
| §2 Refresh on each image, which reads its catalog again, three times each | ProDOS 51 to 66 ms, DOS 3.3 57 to 67 ms, inside 200 ms |
| §2 The DOS 3.3 image against `disk list` | The same seven entries and types; 379 free sectors shown as 94.7 KB free |
| §2 The ProDOS image against `disk list` | The same entries; 214 free blocks shown as 107 KB free |
| §2 A tab at `broken.dsk` | The size error in the list area, 0 items |
| §2 The preview toggle, then close | `previewVisible` saved as changed |
| §6 Two tabs, a different row selected in each, switched away and back | Each keeps its own selection and status |
| §6 The Theme drop-down | Light theme, Dark theme, Follow system, Casso Skeuomorphic (colors only), Casso Dark Modern, Casso Retro Terminal |
| §2 Rename by the command | The edit box opens over the name with it selected |

Found on this pass:

- Keys posted to a window that is not in the foreground do not reach it, so
  F2 and typing into the rename box did nothing; rename needs the keyboard.
- With the location deep in the folder tree, every label lay past the pane's
  right edge. The tree has no horizontal scroll, as Explorer's has none; the
  cause was an 18 dip indent per level against Explorer's 8, now matched.

Still to check by a person: §1 beyond delete (get, put, create, init,
sector and block reads and writes need the folder picker or a drag); §2
rename on each image with a colliding name, and the broken image's tooltip
in the tree; §3 and §5, which need Casso running with its menus; §4, the
drags; §6 with the mouse disconnected and with Windows dark mode toggled.

### Shipping, 2026-09-22

Run on the renamed tree with a Release x64 build.

| Check | Result |
|---|---|
| `scripts/StageRelease.ps1 -Platforms x64` into a scratch folder | `CassoExplorer.exe` staged beside `Casso.exe` and `CassoCli.exe`, with `msvcp140.dll`, `msvcp140_atomic_wait.dll`, `vcruntime140.dll` and `vcruntime140_1.dll` |
| The staged `CassoExplorer.exe`, started from that folder | Opens, titled "Casso Explorer"; no build tree needed |
| `scripts/GenerateMsixAssets.ps1 -Source Resources/Icons/CassoExplorer.png -Prefix Explorer` | 40 pictures written; Casso's 40 left alone |
| The same script with no prefix | 40 written; Casso Explorer's 40 left alone |
| `scripts/BuildMsix.ps1` over the staged payload | Bundle built; the package holds `Casso.exe`, `CassoCli.exe` and `CassoExplorer.exe`, and 35 Explorer tile pictures |
| `Installer/Package.appxmanifest` | Parses; three applications: Casso, CassoExplorer, CassoCli |

Not yet checked: installing the package and starting Casso Explorer from the
Start menu, from its executable's name at a prompt, and from Casso's Browse
disks command (T131, SC-014), and unpacking the zip on a machine with no
build tools (SC-015). Both need a signed package or a development
certificate.

### Navigation pane and search beside File Explorer, 2026-10-11

Debug x64, the same machine and user as File Explorer, both windows captured
with the same folders open.

| Check | Result |
|---|---|
| SC-016: section order | Matches: Home, Gallery, the OneDrive root; a line; Quick access; a line; iCloud Drive, iCloud Photos, This PC with its drives, Libraries, Network, Linux. Casso's own root comes first, as specified |
| SC-016: Quick access content | Matches after fixes: the pinned folders with a pin each, then the frequent folders (Screenshots, Assets, Demos) with none, and no expanders on either |
| SC-016: folder content | Matches after a fix: OneDrive's `SkyDrive camera roll` is listed as Camera Roll, from its desktop.ini |
| SC-016: a pin made in File Explorer | A scratch folder pinned with the shell's Pin to Quick access verb appears in Casso Explorer's Quick access, with its pin |
| SC-016: a pin removed in Casso Explorer | Unpin from Quick access in Casso Explorer's pane; the folder left File Explorer's Quick access |
| SC-016: a pin changed while Casso Explorer is open | A folder pinned and then unpinned through the shell appears with its pin, then leaves Casso Explorer's Quick access, within seconds and without a refresh |
| SC-016: OneDrive's zip files | Not matched: File Explorer's tree lists the .zip files under the OneDrive root as folders, and Casso Explorer's lists none |
| SC-017: first results | 1,000 text files in an indexed folder under the user profile, 100 of them containing the word "zephyrine". With a restored search tab for the word, the first results were on screen 0.86 s after the process started, startup included |
| SC-017: same files as File Explorer | 100 results, the same 100 the Windows Search index returns for the word over that folder |

### Apple file-type icons, 2026-10-13

Debug x64 at 150%. A ProDOS image built for the check with CassoCli: 12 text
(TXT), 12 Applesoft (BAS), 12 binary (BIN) and 12 system (SYS) files, and 2
directories, 50 entries in all.

| Check | Result |
|---|---|
| SC-019: Details, List, Small icons | Each kind has its own icon at 16-24 px: the orange B page, the slate T page, the BASIC monitor, the red S page and the folder |
| SC-019: Medium, Large, Extra large icons | The same icons, drawn at each size. Directories drew as a small folder in a dark box at these sizes until a fix in this pass, and the pages drew blurred at Extra large |
| SC-019: Tiles, Content | The same icons, beside the name, the type and the size |

### File associations, 2026-10-13

Debug x64, the owner's own account, registered and unregistered from Casso
Explorer's Options. `HKCU\Software\Classes` and File Explorer's `FileExts`
record were exported before the first registration and after the last.

| Check | Result |
|---|---|
| SC-018: the program and icon Windows resolves | All six formats open with `Casso.exe --disk1 "%1"` and take the icon `Casso.exe,-108`, by AssocQueryString in a new process. Before a fix in this pass, .do, .po, .nib and .nb2 resolved to Windows' Open with prompt and a blank page: Casso Explorer was a second type under each, and for two types with no choice made, Windows displays that prompt |
| SC-018: Open with | Casso and Casso Explorer are both recommended for all six formats |
| SC-018: the icon on screen | Casso's floppy icon on all six in a new process, by SHGetFileInfo and in Casso Explorer's own listing. A File Explorer window open from before the registration drew blank pages after it, after a refresh, and after the icon was moved to another file, so that process does not reread the types |
| SC-018: Open | The resolved command, run on a copy of the Casso Rocks disk, started Casso with the image in drive 1 and booted it to its first prompt |
| SC-018: after unregistering | No association differs. `Classes` differs only in Windows' own caches (MuiCache and timestamps). `FileExts` has three keys more, for .do, .nib and .nb2, each with an empty OpenWithList and no values; Windows adds these for an extension it handles, and .po had one before Casso was registered. Before a fix in this pass, Casso's type stayed in the .do record |

### Picture previews on Casso's monitors, 2026-10-13

Debug x64 at 150%, a scratch DOS 3.3 image with a hi-res and a double
hi-res picture.

| Check | Result |
|---|---|
| SC-021: redraw on a monitor switch | 36 to 41 ms from the command to the redrawn picture, over six switches through all four monitors; the picture is decoded again, drawn through the CRT pass and read back in that time |
| SC-021: the choice after a restart | Amber chosen from the Monitor drop-down, and a brightness of 198% set on the Display page, were both in effect after Casso Explorer was closed and started again |
| SC-021: Cancel | A brightness change on the Display page brightened the preview at once (mean level 68 to 146), and Cancel put it back to 68 |
| FR-067: the custom monitor | Custom monochrome from the Display page drew the picture in the default light blue; the color picker opened from the swatch, a hue of 32 degrees redrew the preview in orange while the picker was open, and after OK and a restart the preview was orange and the prefs file had `custom` and `FFB866` |
| SC-020: setup | The Casso Rocks color hi-res cassowary, booted straight to hi-res page 1 in Casso and stored as a binary at $2000 for Casso Explorer; both on the color monitor in Dark Modern with no effect changed; Casso's client 1120 wide and Casso Explorer's preview pane widened so both drew it at 1120 by 768 |
| SC-020: before the fixes | 38% of pixels identical, every one within 2 codes per channel inside the picture, and up to 25 apart in its first and last rows. The final pass's dither was keyed on the pixel's place in the render target, and Casso draws the picture lower in its back buffer than the preview drew it in its own; and the preview's target ended at the picture's edges, where Casso's bloom spills into its letterbox |
| SC-020: after | 99.72% of pixels identical over the picture and its top and bottom margin, and the rest one code apart in one channel, scattered through the bright areas. The dither is now counted from the picture's corner, and the preview draws the picture in a black margin as wide as its bloom and bleed sample, the glow showing in it. The one-code differences are float rounding: Casso's target is its whole client area and the preview's is the picture and its margin |

### Apple text previews, 2026-10-13

Debug x64 at 125%, a host folder with a 300-line `LONG.Applesoft BASIC.txt`.

| Check | Result |
|---|---|
| SC-026, FR-082 | The plain ASCII export previewed as lines of text in the theme's monospaced face; a plain `.txt` without an export suffix opens in the hex view, and a disk text file splits into lines (unit tests) |
| FR-068 | The command bar ends with Theme and the Preview toggle; no Monitor drop-down |
| Dropped | A CRT pass over the text and a font made from the video ROM were each built and run, then removed at the owner's request |

### Shell previews, File Explorer's menus and archives, 2026-10-14

Debug x64, commit `45787513`, driven with posted clicks. The files are a PDF,
a Markdown file, a PNG and a two-paragraph Word document made for the test,
and a zip of two of them.

| Check | Result |
|---|---|
| SC-022: .pdf | The PDF handler's window appeared 111 to 120 ms after the click, and the page was drawn by 172 to 175 ms, over three rounds |
| SC-022: .docx | Word's handler window appeared at 113 to 136 ms, and both paragraphs were drawn in the theme's colors by 171 to 183 ms |
| SC-022: .png | The thumbnail settled in the preview pane within 264 to 311 ms. Each sample is a full-window capture, so these are upper bounds |
| SC-022: same preview | Each preview comes from the handler File Explorer loads for the extension; a Markdown file on the disk uses the PowerToys handler |
| SC-023: a .png file | Icon row Cut, Copy, Rename, Share, Delete; Open; Open with; New; Copy as path; Properties; then the installed apps' commands with their icons: Edit with Clipchamp, Edit with Paint, Unlock with File Locksmith, Edit with Photos, Edit in Notepad, Beyond Compare 5, a WinRAR submenu; `Show more options` |
| SC-023: a tree node | Icon row Cut, Copy, Delete; Collapse; Open in new tab; Pin to Quick access; Add to Casso; Copy as path; Properties; then Move to OneDrive, Unlock with File Locksmith, Rename with PowerRename, Beyond Compare 5, a WinRAR submenu; `Show more options` |
| SC-023: against File Explorer | Not compared yet; the comparison takes File Explorer's menus for the same items on this machine |
| Open with Code | Absent from both programs on this machine. VS Code's `GetState` returns `ECS_HIDDEN` unless `Software\Classes\VSCodeContextMenu` exists under `HKCU` or `HKLM`, and neither key exists here. Its manifest is inside the `.appx` in its package folder, which is now read |
| SC-024 | Double-click the zip, click a file, Extract all, Extract: four actions. The list and the preview each appeared within the 2 s allowed for them; the wizard opened 0.4 s after the click with the zip's own folder as the destination; both files were extracted 0.2 s after Extract |
| SC-025 | Not measured: a drag from File Explorer moves the real pointer, so a person at the keyboard walks it (T077) |

### Quickstart 7a, 2026-10-14

x64 Debug and Release, commit `f4537304`, driven with posted clicks on a copy
of `UnitTest/Fixtures/CassoExplorer/dos33.dsk`. The export was written by
`CassoCli disk get HELLO --basic` under Casso Explorer's descriptive name;
Casso Explorer's own export reads the file through the same
`DiskOperations::Get` call with the same encoding. The results were identical
on both builds at every step.

| Check | Result |
|---|---|
| SC-026, FR-082: the disk text file | NOTES previewed as its lines in the monospaced face, the tab expanded |
| SC-026: the export against the image | `HELLO.Applesoft BASIC.txt` and HELLO inside the image previewed as the same six lines |
| FR-073: a plain `.txt` | Previewed by the `.txt` preview handler installed here (PowerToys), as File Explorer previews it. The quickstart listed the hex view here, written before the shell previews; that line is corrected |
| FR-068 | The command bar ends with Theme and the Preview toggle, with no Monitor drop-down |
| FR-067, Release | With PICTURE selected, Amber monochrome picked on the options dialog's Display page turned the preview amber before OK: the lit pixels' mean went from R 118 G 121 B 121 to R 151 G 124 B 33. Cancel was then pressed |

### Quickstart 1, 2026-10-18

x64 Debug at commit `9fd4f138`, driven with posted clicks, against
`CassoCli` from the same build. Each operation ran on its own copy of
`UnitTest/Fixtures/CassoExplorer/dos33.dsk` or `prodos.po`, once in Casso
Explorer and once in the CLI, and the resulting files or images were compared
with `fc /b`.

| Operation | Casso Explorer | CLI | `fc /b` |
|---|---|---|---|
| Get as a listing | HELLO, Copy as Descriptive, pasted in a folder | `get HELLO --basic` | no differences |
| Get raw | PICTURE, Copy as CiderPress: `PICTURE#062000` | `get PICTURE` | no differences |
| Put text | `MEMO.txt` with Put file, stored as a T file with no dialog | `put MEMO.txt --text --as MEMO` | no differences |
| Put binary at an address | `BLOB.Binary.$6000.bin` with Put file, stored as B at $6000 with no dialog | `put --type B --load $6000 --as BLOB` | no differences |
| Delete | BLOB, Delete, Yes | `delete BLOB` | no differences |
| Create, defaults | New, Disk image: WOZ, DOS 3.3, volume 254 | `create D1.woz` | no differences |
| Create, bootable | The same with Bootable | `create D2.woz --bootable` | no differences |
| Create, ProDOS | ProDOS order, ProDOS, volume NEWDISK | `create D3.po --format prodos` | no differences |
| Init | Format disk image, DOS 3.3, Yes | `init` | no differences |
| Sector read | Track 17, sector 0, 3 logical sectors | `sectorread --logical --track 17 --sector 0 --count 3` | no differences |
| Sector write | A 512-byte file at track 20, sector 5, Overwrite | `sectorwrite --logical --track 20 --sector 5` | no differences |
| Block read | Blocks 2 to 5 of the ProDOS image | `blockread --block 2 --count 4` | no differences |
| Block write | A 512-byte file at block 100, Overwrite | `blockwrite --block 100` | no differences |

Notes from the walk:

- A Put of `MEMO.txt` stores the entry as `MEMO`, as `.txt` is the text
  form's suffix; the CLI's `put` with no `--as` stores it as `MEMO.TXT`. The
  row above passes `--as` so that both entries are `MEMO`.
- Copy as CiderPress on an Applesoft program copies its listing, as FR-017a
  applies the host file name setting only to raw copies.
- New, Disk image with an image selected in the list took the selection as
  the files to copy onto the new disk, and reported that it did not fit;
  File Explorer's New takes no account of the selection.

### Quickstart 7b steps 1 to 4, 2026-10-17 and 18

x64 Release, then x64 Debug at commit `64741e1d`, driven with posted clicks and
keys. An emulated //c in Casso had `link.dsk` in drive 1 and a copy of
`UnitTest/Fixtures/CassoExplorer/dos33.dsk` with a 10 KB binary, TENK at
$4000, in drive 2; its port 2 was the TCP bridge on port 6502. For step 3,
drive 1 had ADTPro 2.1.0's client disk. Eight defects were found in the walk,
each fixed before the Debug pass and listed below the table.

| Check | Result |
|---|---|
| FR-083b: no setup | With Casso running and Casso Explorer started, CassoLink listed `Casso on port 6502`, and the connection opened with the status bar at `Connected to Apple //c (ROM 4)` |
| FR-090: the screens | Before Casso Explorer started, the shim's `WAITING FOR THE PC ON PORT 2 AT 115200`; connected, the program's status screen with `PC: CONNECTED`; during the catalog read, `READING THE CATALOG OF D2` |
| Drives and volumes | Two drives, `Slot 6, Drive 2 (DOS 3.3 volume 77)` once its catalog was read, eight files with TENK at 11 KB |
| Closing Casso | Its connection was removed from CassoLink, and the list on it went to This PC |
| SC-029: copy out | TENK copied and pasted into a folder as `TENK.Binary.$4000.bin`: `fc /b` against the original, no differences, on both builds |
| SC-029: copy in | A copy pasted onto drive 2 as TENK2, read back with `CassoCli disk get`: loads at $4000, `fc /b` no differences, on both builds |
| SC-029: disk to `.dsk` | Create image, 30 s: `fc /b` against the source image, no differences, on both builds |
| Step 2: a pause | The //c paused 10.0 s (Release 11.1 s) in the middle of a read; the read completed in 38 s (Debug 40 s), equal to the disk |
| SC-032: ADTPro send | The client's Send of drive 1, 29 s on both builds: `STEP3.dsk` in the ADTPro folder, byte for byte the client disk |
| SC-032: ADTPro receive | The client's Receive into drive 2, picked from its file chooser: drive 2's image byte for byte the client disk, 43 s (Debug 45 s), `COMPLETE!` |
| SC-030: the line closed | Port 2 set to Not connected partway through a read: `Drive 2: the connection to the Apple closed.`, no image file. Port 2 back on TCP: the connection was made again with no action, and the next read, 28 s (Debug 29 s), equal, with neither program restarted |

Defects found and fixed in the walk:

- A file copied out of a disk image or a CassoLink drive could not be pasted
  in Casso Explorer itself; Paste now goes through the folder's drop target.
- Paste was offered only in host folders; it now puts files onto disk images
  and CassoLink drives by the rules a drop follows.
- The status bar drew its activity text over the item count, and a link
  operation's progress flickered on and off as other updates replaced it.
- With ADTPro's client served, a Casso found on its own was not opened until
  its connection was, so the client's first request timed out.
- A receive into a //c running at its own speed stopped after 40 blocks: the
  host's timeout for the client's next request, 3 s, was shorter than the
  client's write of the blocks to its disk. The timeout is now 30 s.
- A line that closed was reported as `the Apple did not complete it`.
- The message box's error icon was a pink circle with a black cross.
- The tree did not open to a CassoLink connection or drive open in the list, and
  highlighted `Documents\ADTPro` for a tab in the ADTPro folder.

### Quickstart 5 and 6, the steps left from 2026-10-18, on 2026-10-20

x64 Release after commit `dbdbdd85`, driven with posted clicks. No Casso was
running.

| Check | Result |
|---|---|
| §5: a single-drive default machine | With drive 2 of the Apple //e Enhanced detached in the user's prefs, `dos33.dsk`'s menu has Insert into drive 2 disabled. Before the fix in `dbdbdd85` it was enabled: the drive count was read from the shipped machine file without the user's changes |
| §5: no Casso running | Insert into drive 1 started a Casso, the Apple //e Enhanced with its one drive, with `dos33.dsk` in drive 1 |
| §6: Follow system | Windows' app mode set to light and back: the window was light within a second and dark again within a second, with no restart |

### Quickstart 7b steps 5 to 7 on the owner's //c, 2026-10-20

The owner's //c, ROM 4, on COM3 through a null modem cable, with a Disk II on
its external port as drive 2; program version 43, shim version 4. The
timings come from a session on the same code as Casso Explorer's, driven by
a probe outside the suite. The hardware findings are in
`real-2c-findings.md`.

| Check | Result |
|---|---|
| SC-033: bootstrap | Bootstrapped from Casso Explorer several times with `IN#2` and Ctrl+A `14B` typed on the //c; the status screen each time, after the loader's typing of about 40 s |
| Leaving CassoLink | Escape on the //c: the BASIC prompt, `LIST` empty, `CATALOG` of drive 1 worked, no stray characters |
| ADTPro's own bootstrap | Speediboot from ADTPro 2.1.0's server, after `IN#2` and Ctrl+A `14B`: the monitor beeped at the loader's lines, at its 250 ms pacing and at 1000 ms, and the client did not start; its client disk, written to drive 2 by CassoLink, booted |
| Drive speeds | Drive 1 at 293.2 rpm (2.3% slow), drive 2 at 298.4 rpm; each format's gap fits its drive |
| Write image to disk | The DOS 3.3 System Master to drive 1, 65.9 s including the drive's timing; every track verified |
| SC-027: disk to image | Drive 1 into an image at 115,200 baud in 27.6 s, byte for byte the System Master image written to it. After two files were written to it, read again in 28.1 s: byte for byte the image ADTPro 2.1.0's client sent of the same disk, from drive 2, in 26.4 s |
| SC-028: file from the //c | A 10 KB binary, T10K, in 3.2 s from a new session after its catalog (7.1 s, the first listing of the drive), equal to the original |
| SC-028: file onto the //c | **Not met:** T10K written in 31.0 s with program version 43. With version 47, a new 10 KB file in 5.7 s and 7.6 s on an empty disk, and 9.2 s and 6.7 s on the nearly full System Master, equal when read back. The rest is about 2.2 revolutions a track and the tracks a file is spread over; the owner stopped here. Finding 34 |
| Step 5: Save link to disk, boot it | The link disk, program version 45, written to drive 2 over the link in 59.8 s, moved to drive 1 and booted: the shim waiting on port 2 at 115,200; the PC connected with no bootstrap in about 10 s, and both drives were listed |
| Step 7: booting a written image | ADTPro 2.1.0's client disk, written to drive 2 over the link in 60.4 s, moved to drive 1 and booted to ADTPro's menu. Writing a `.woz` with a non-standard track fails with the track listed, in the scenario tests |

### Quickstart 7b steps 5 to 7 on the owner's //c, 2026-10-28

The same //c, cable and drives as 2026-10-20, with the Release build after
the window rework (Phase 27) and the restored startup block. The owner timed each step with a
stopwatch or estimated it.

| Check | Result |
|---|---|
| SC-033: bootstrap | `IN#2` and Ctrl+A `14B` typed on the //c, then Bootstrap: about 45 s until the program was sent and 3 to 4 s more to the status screen; both drives listed with their volumes |
| Step 5: Save link to disk, boot it | Written to drive 2, moved to drive 1 and booted: the shim waiting on both ports at 115,200, then connected on port 2 |
| Write image to disk | ADTPro 2.1.0's client disk to drive 1, dropped on the drive's node: about a minute |
| SC-027: disk to image | Drive 1 into `readback.dsk` in 27 s, byte for byte `ADTPRO-2.1.0.DSK` |
| SC-028: file onto the //c | A 10 KB file, `T10K`, in about 5 s, the drive's spin-down included |
| SC-028: file from the //c | `T10K` to a host folder in under a second or two; byte for byte the original |
| Step 7: booting a written image | Drive 1 booted to ADTPro's menu |

Found in the walk, each a task under Phase 28:

- Saved connections had no roots until the window's startup block, dropped
  by `313293aff`, was restored.
- A tab switch to a linked Apple re-reads every drive's catalog.
- After a refresh during a drag, the drop highlight stays on the old row.
- Create image from a drive's menu also opens the drive in the list.
- Ctrl+V does nothing in a linked drive's file list.
- Deleting a file redraws the whole list.
- The activity log has no copy, wraps its lines, is not monospace, and
  lists only when operations finished.
- A new folder isn't selected once its name is entered.

### The link over a Super Serial Card and an Uthernet II, 2026-10-21

x64 Debug, the working tree after merge `1e6d77a7f` (T215 to T217), on an
emulated Enhanced //e. Casso and Casso Explorer ran minimized or on the
portrait monitor, with the session locked, and were driven by posted
messages: Explorer's command message, posted clicks, and sent messages into
the file dialogs. Drive 2 had a copy of the DOS 3.3 System Master in it. The link
disks were built with `CassoCli disk create --boot` from the assembled shims,
with their headers written as `LinkProgram::BuildShim` writes them.

| Check | Super Serial Card, slot 2, TCP port 6502 | Uthernet II, slot 3, port 6503 |
|---|---|---|
| The shim, booted from the link disk | `WAITING FOR THE PC IN SLOT 2 AT 115200` | `WAITING FOR PC AT 127.0.0.1:6503`, listening on 127.0.0.1:6503 |
| Finding the Apple | Casso's link file has `"serialPort":2,"onCard":true`; the root `Casso on port 6502 (Apple //e enhanced)` appears with no setup, and connects | The saved Uthernet II link connects to the address |
| Drives and catalog | Both drives; drive 2's whole catalog | Both drives; drive 2's whole catalog, with the file written over the card |
| A file out, by its preview | HELLO's listing, 768 bytes | FROMPC's bytes at $6000, as written |
| Disk to image | 31 s, byte for byte the disk | 43 s, byte for byte the disk |
| Image to disk | Failed while the disk was write-protected, with the reason; with the disk writable, an image with a new file written, and Casso's disk file byte for byte the image | The original image written back, and the disk file byte for byte it |
| The program's screen | Connected; history of each operation | `SLOT 3, PORT 6503`, connected; history of each operation |
| Casso exits | Its link file is deleted; Casso relaunched is connected to again with no action in Explorer | |
| The link dialog | Serial: COM port, Apple's port, speed, bootstrap speed, handshake | Uthernet II: address and the card's slot, Slot 3 |

Copy and Paste were not checked live: in a locked session the clipboard
cannot be opened, and Copy fails. The scenario tests copy files both ways over
both cards.

Findings:

1. An Uthernet II link's name from its address, `Uthernet II at
   127.0.0.1:6502`, contains a colon, which the dialog does not accept, so Add
   is disabled until a name is typed.
2. Over a Super Serial Card the program's connection row reads `PORT 2,
   115200`, a //c's wording; the shim's state row reads `IN SLOT 2`.
3. Two links at the same address, a saved Casso link and an Uthernet II link
   at 127.0.0.1:6502, are both started. The Casso link connected first,
   sent the 6551 program to the W5100 shim, and the Apple stopped answering
   until it was booted again. The program sent is chosen by the link's
   transport, not by the shim's Ready.
4. Write image's confirmation includes the drive's volume only once the
   drive has been read in the session: after a reconnect it read `Overwrite Slot 6,
   Drive 2 with modified.dsk?`.
5. A Copy that fails reports `The files could not be copied.` with no reason.
6. When the emulated Apple's Casso exits, the status bar reads `The Apple
   stopped answering: the line failed with 0x8007006D`, an error code rather
   than a reason.

Findings 1 to 3 are fixed in `d42ab1b99`, with tests: the name is `Uthernet
II at 127.0.0.1 port 6502`; the row reads `SLOT 2, 115200` on a card; and the
W5100 builds set bit 7 of Ready's shim version, from which the host chooses
the program. Findings 4 to 6 are fixed in `b0ba858d4`, with tests: a link connected
again reads its drives again, so the confirmation has the volume; a failed
Copy's message has its reason, such as the clipboard that could not be
opened; and the status bar reads `the connection closed` when the line closes. The name in finding 1 is now
`Uthernet II at 127.0.0.1:6502`, since a link's name may contain a colon
that does not follow a drive letter at the start.

### File Explorer's menus beside Casso Explorer's, 2026-10-18

x64 Debug, the working tree after commit `0ff8f5ff`. Each menu was opened with a
real right click, File Explorer's in `C:\LinkTest\menus` and Casso Explorer's on
the same items, and both were captured from the screen.

| Check | Result |
|---|---|
| SC-023: a .png file | The same icon row and items in the same order, with two exceptions: AI actions, and Share with. The apps' commands follow File Explorer's order, which is by each app's own display name, `Photos` rather than the package's `Microsoft Photos` |
| SC-023: a folder | The same items in the same order, with Paste in the icon row while the clipboard has files |
| SC-023: two files | The same items in the same order, except Share with |
| SC-023: the background | Paste; View, Sort by, Group by; Undo with the step it reverses, New, Properties; then the apps' commands: the same items in the same order |
| SC-023: a tree node | Icon row Cut, Copy, Paste, Rename, Delete; Collapse, with no Open; then the same items in the same order. Rename edits the node's label in place and renamed the folder; Paste copied a file into it |
| Not offered | Share with: ntshrui.dll, the shell's handler for it, faults inside Casso Explorer, so it is left out. AI actions is not among the commands Casso Explorer reads: packaged apps' manifests, the shell's command store and the file type's static verbs. This PC's Rename and Delete buttons in the tree: deleting This PC has no use and an effect nobody has tested, so both are left out |
| Casso's own | Add to Casso, on a folder and the background, which File Explorer does not have |
| SC-025: the drag | `src.txt` dragged with a real mouse from a File Explorer window, the pointer resting 1.5 s on each target in Casso Explorer, then over the same kinds of item in File Explorer; Escape ended each drag, and nothing was dropped |
| SC-025: a folder | Both: the row lit, `Move to Folder` |
| SC-025: an archive | Both: the zip's row lit, `Copy` |
| SC-025: a program | Both: the row lit, `Open with tool.exe` |
| SC-025: a drive | Both: the tree node lit, `Copy to Micron 2TB SSD (F:)`. File Explorer opened the collapsed node after the drag rested on it 970 to 1,086 ms; Casso Explorer did not, and now opens one after a second, measured at 900 to 1,017 ms |
| SC-025: a disk image | Casso Explorer: the tree node lit, `Copy to dos33.dsk`. Not compared: the File Explorer pass had no disk image among its targets |
| Tabs | A drag over a tab opens it in both programs |
### Quickstart 2 to 6 on x64 Release, 2026-10-18

x64 Release after commit `9a37b6ee`, driven with real mouse and key input. The
images are copies of `UnitTest/Fixtures/CassoExplorer/dos33.dsk` (`a.dsk`,
`b.dsk`, and `ro.dsk` marked read-only) and `prodos.po` (`p.po`), with a 24-byte
text file called `broken.dsk`, a text file `plain.txt`, and 8192 random bytes in
`rand.bin`. Casso was a Release //c of the walk's own, and Casso Explorer was
opened from its Storage menu. Five defects were found, each fixed and checked
again on the rebuilt Release, and are listed below the table.

| Check | Result |
|---|---|
| §2 The tree | `a.dsk` and `b.dsk` have no expand affordance, `p.po` has one with SUBDIR under it, `broken.dsk` has the broken badge and none |
| §2 `broken.dsk` | Its tree node's tooltip and the list area both contain `broken.dsk is not a valid .dsk image. File size is 24 bytes but should be 143,360 bytes.` |
| §2 Lists against `disk list` | `a.dsk`: the same seven entries and types, 94.7 KB free. `p.po`: the same seven entries, SUBDIR among them, 107 KB free |
| §2 Previews | NOTES as text; ODD, 777 bytes at $0803, as a hex dump, and with Disassemble as 6502 instructions from `ORA $FB66,Y` on, then as the hex dump again; `a.dsk` selected in its folder as its catalog, matching `disk list` |
| §2 Rename, DOS 3.3 | F2 on HELLO, NOTES typed: `a.dsk: NOTES: is already the name of another file on this volume`. HELLO2 typed: HELLO2 is in `disk list` |
| §2 Rename, ProDOS | The same on `p.po`: the same refusal, then HELLO2 in `disk list` |
| §3 Browse, then insert | Browsing `C:\LinkTest\walk` and previewing in it left it out of `KnownFolders.json`. Insert into drive 1 on `a.dsk` put the disk in Casso's drive 1, added the folder to `KnownFolders.json` and to the Casso root |
| §3 Casso's picker | Insert drive 2 lists `a.dsk`, `p.po` and `broken.dsk` from that folder |
| §3 Add and Remove | Add to Casso on `out` added it to the file, and Remove from Casso took it out |
| §4 Between two tabs | ODD dragged from `a.dsk` onto the tab showing `b.dsk`, which opened, and into its list: `ODD (2)`, B at $0803, unlocked, as ODD is; the two read back by `disk get`, `fc /b` no differences |
| §4 To File Explorer | HELLO2 dropped into a File Explorer window as `HELLO2.Applesoft BASIC.txt`, `fc /b` against `disk get --basic` no differences; PICTURE as `PICTURE.Binary.$2000.bin` |
| §4 Back onto an image | `PICTURE.Binary.$2000.bin` dropped on `b.dsk`, with `Copy to b.dsk` under the pointer: `PICTURE (2)`, loads at $2000, 8192 bytes, no dialog; read back, `fc /b` no differences |
| §4 A text file, then random bytes | `plain.txt` on `a.dsk`: PLAIN, type T, no dialog. `rand.bin`: the load address prompt with `$2000` filled in, then RAND, type B |
| §4 Onto Casso | `b.dsk` dropped on Casso's drive 2 replaced `x.dsk` there |
| §4 Read-only | Over `ro.dsk`, the no-drop pointer |
| §5 From Casso's menu | Browse disks in Casso Explorer opened Casso Explorer; chosen again, no second process, and the window came to the front |
| §5 Insert, Open in new Casso | Insert into drive 1 as in §3. Open in new Casso on `b.dsk`: a second Casso with `b.dsk` in drive 1, the first one's title and disks as they were |
| §5 A put onto a mounted disk | Paste onto `a.dsk` in drive 1: Casso reloaded it, with `Casso Explorer modified a.dsk and inserted it into Drive 1.` |
| §6 Keyboard | Ctrl+T, Ctrl+L and a typed path, Down to select, Ctrl+Tab to a tab whose list and selection were as left, Shift+F10 for the menu, Delete moving a file to the Recycle Bin, Ctrl+W closing the tab, F2 and Enter for the renames above |

Not checked on this pass:

- §5 with no Casso running: the only other Casso on the machine belonged to
  another session, and Insert into Drive 1 would have gone to it.
- §5 Insert into Drive 2 with a single-drive machine as Casso's default,
  which means changing the default machine.
- §6 Windows dark mode under Follow system, a system setting.

Defects found and fixed:

- A broken image in the tree had no tooltip; the node's location is an image,
  and the lookup used accepted only folders.
- Disassemble binary was in no menu or toolbar. It is now a toggle on the hex
  preview's toolbar, which remains visible over the disassembly.
- A file dropped on a disk image's row from the folder with that image had
  no effect: the row resolved to the folder, and a drop into the folder its
  files came from is no drop.
- A disk changed by Casso Explorer was reported as `CassoCli modified`.
- The load address prompt's title was in title case.
### Follow-up checks on x64 Release, 2026-10-19

The build of commit `ea371969`, driven with real input.

| Check | Result |
|---|---|
| New, Disk image with `plain.txt` selected | `NEWD.woz` created empty: 496 sectors free of 560 |
| The delete prompt | `Delete PLAIN from a.dsk?`, and with two entries selected, `Delete these 2 items from a.dsk?` |
| The load address prompt | Titled `Load address`, with `$2000` filled in |
| A folder renamed in the tree, then Ctrl+Z | `out` became `out2` and then `out` again |
| `CassoCli disk put` with no `--as` | `NEWPIC.Binary.$2000.bin` stored as NEWPIC, B at $2000, and `NEWHI.Applesoft BASIC.txt` as NEWHI, an Applesoft program, on a DOS 3.3 and a ProDOS image; both read back with `fc /b` no differences. `MEMO.txt` stored as `MEMO.TXT` |
| A soft reset during SAVE | On a //e with a copy of the DOS 3.3 System Master: SAVE T, SAVE U interrupted by Reset, SAVE V, then Casso closed. No prompt and no spare copy; T and V in the catalog. The file was not written at the reset, so this pass did not catch a write in flight; the unit test `ASoftResetFlushesADirtyDiskThroughTheStore` covers that case |

Not checked: the two §5 steps for when no Casso is running, as two Cassos
of other sessions were running, and §6 Windows dark mode.

### The owner's checklist, 2026-10-23 to 25, at `ebd1e19b5`

One pass over the checks left from the earlier passes, on two machines:

- **The laptop**, 2026-10-23 to 25. Before 2026-10-24 22:00, three builds of
  Casso Explorer failed with LNK1168 while it was running and exited 0, so
  every result from before then is of a stale build of 2026-10-23 21:09, and
  is marked so below. Later results are of `b20cfcfea`, built at 22:00:19 and
  22:02:50, and of `3fbe53e9d` and later.
- **The desktop**, 2026-10-25 from 19:50, x64 Debug built at 19:07 from
  `ebd1e19b5`. The session was unlocked at the start and locked from 19:56,
  so the clipboard, real input and drags were not available after that.

Both were driven by Casso Explorer's command message, posted clicks, keys and
characters, sent messages into the file dialogs, and `PrintWindow` captures,
per-monitor DPI aware. The emulated Apple was an Enhanced //e with a Super
Serial Card in slot 2 on a TCP port and an Uthernet II in slot 3, with a copy
of the DOS 3.3 System Master in drive 2.

#### The link, both ways, over each card

| Check | Result |
|---|---|
| A running Casso listed with no setup | Desktop: with Casso's card on TCP port 6502, `Casso on port 6502` appeared under CassoLink after a refresh, and reads `Casso on port 6600 (Apple //e enhanced)` once connected |
| The link disk | Saved with Save CassoLink disk image from that connection and inserted with Insert into Casso drive 1. Booted: `CASSOLINK`, `WAITING FOR THE PC ON:`, `SLOT 2 AT 115200`, `SLOT 3 AT 10.0.65.15:6502`, so one disk serves both cards |
| Over the Super Serial Card | Desktop, card on TCP port 6600: `Connected to Apple //e enhanced`; `Slot 6, Drive 1` and `Slot 6, Drive 2 (DOS 3.3 volume 1)`; the whole catalog; the drive's preview is its catalog, every file locked, 283 sectors free of 560. On TCP port 6502 it does not connect: finding 1 |
| A file from the Apple | HELLO's listing in the preview, 768 bytes, status `COPYING HELLO FROM D2: done`. The laptop, stale build: Copy of HELLO produced `HELLO.Applesoft BASIC.txt`, 609 bytes |
| A file to the Apple | Desktop: Put file on the linked drive, `SSCTEST.txt`: stored as type T with no dialog; `CassoCli disk list` has ` T 002 SSCTEST` and `disk get --text` returns its text. The laptop, stale build: Paste of `SSCTEST`, the catalog 19 to 20 |
| Over the Uthernet II | Desktop: with the serial link disconnected, a new `Uthernet II at 127.0.0.1:6502` connection, a link disk saved from it, booted, and connected with no port forward: `Connected to Apple //e enhanced`, both drives, the whole catalog; FID previewed as `B, 5.00 KB, $0803`; `UTHTEST.txt` put, read back by the CLI. The laptop on `b20cfcfea`: the same, with FID copied out as `FID.Binary.$0803.bin`, 4687 bytes, and `UTHTEST` pasted in |
| Copy and Paste over the link | Desktop, locked: Copy fails with `The files could not be copied: the clipboard could not be opened. Another program may have it open, or Windows may be locked.` Not checked on the current build while unlocked |
| Two windows on one link | Desktop: one window on drive 2, the other on the link's root; the first went to a host folder; the one socket stayed established, and the other window then opened drive 2 and previewed FID |
| Disconnect, Connect, Remove | Disconnect from the connection's menu reads `Disconnected`; the connection's page then has `Casso on port 6600 is disconnected.` and a Connect button, which connects again. Remove connection works (the laptop) |

#### Settings and Casso Explorer's dialogs

| Check | Result |
|---|---|
| Add connection (FR-083c, FR-083d) | Desktop: Connection first; no name field and no Apple-side port or slot; the COM port list has Any and COM3; `With Any, each port is searched in turn.`; bootstrap speed 9,600 above transfer speed 115,200; the info glyph on Handshake; `Serial (any port) is listed already, with these settings.` with Add disabled; five transports, Serial port, TCP, Wi-Fi modem, Uthernet II and ADTPro-compatible server, and no Emulated. The laptop, stale build: an empty address or folder has no error row, and connections listed as `Wi-Fi modem on port 6400`, `TCP 127.0.0.1:6502` and `Uthernet II at 127.0.0.1:6503` |
| FR-095b, tabs that do not fit | The Settings tab strip has the arrows |
| The serial connector's list | None, Loopback plug, Write output to file, Read input from file, TCP port 6502 on this PC, COM3, and no ImageWriter II |
| FR-095b, a connector changed with no reset | The card's connector from TCP port 6600 to None and OK: Casso's listener on 6600 closed at once, the machine was not reset, and the footer had plain OK throughout |
| The ImageWriter II on the card | After the list closed: `The ImageWriter II requires printer mode, so the Super Serial Card in slot 2 was switched from communications mode. If you connect the printer somewhere else, the card will be switched back to communications mode.` The card's tab then has Mode Printer and the connector `ImageWriter II` |
| The card taken out of printer mode | `The ImageWriter II has been disconnected from the Super Serial Card because it requires printer mode. You can reconnect it on the Printing tab.` |
| The printer moved off the card | `The Super Serial Card in slot 2 was switched back to communications mode, the mode it had before the ImageWriter II was connected to it.` |
| Info tips | A click on the glyph raises the tip, which stays up; a click elsewhere or Escape closes it, and the dialog is open after Escape. With posted input the tip was up after a second click on the glyph; on `b20cfcfea` with real input a second click closed it, and so did a focus change. Hover alone raised nothing (the laptop); FR-095b specifies how a tip closes, not how it opens |
| Port forwards (the laptop) | Adding TCP 6600 to 6502 has plain OK, and Casso listens on 127.0.0.1:6600 at once |
| Hex preview refresh (`d40f410fb`) | Desktop: a host file's preview changed within 4 seconds after the file was written in place, and after a new file was moved over it |
| A locked folder marked for deletion (`9ca28ec0a`) | Desktop: a ProDOS image with a folder locked through its access byte, since no tool sets a lock: `Delete OUTER from lockvol.po?`, `OUTER/NOTE`, `OUTER   (locked)`, `2 entries, 2 blocks`; Cancel left the image as it was. `CassoCli disk rmdir` lists it the same way |
| A folder copied into itself (the laptop, `b20cfcfea`) | `OUTER: a folder cannot be copied into itself.` |
| A move of a locked entry | On DOS 3.3, MUFFIN survived a failed Shift-drag to File Explorer (the owner, the laptop) |
| A maximized window minimized and restored (the laptop) | Comes back maximized |

#### The ADTPro-compatible server (B2)

On the desktop, `ADTPro server at 127.0.0.1:6600`, sharing a folder, with ADTPro
2.1.0's client booted in the emulated Apple and set to Serial.

| Check | Result |
|---|---|
| The dialog | `This connection allows a standard ADTPro client on the Apple to transfer disk images to and from this PC.`, a Line of TCP address, and `ADTPro's client reads and writes disk images in this folder and its subfolders only.` |
| Its root | The shared folder and `What's an ADTPro-compatible server.md`, which previews as Markdown. Selecting it wrote a copy to `%TEMP%` |
| `Documents\ADTPro` | Not there before the connection was added or after the whole session |
| DIR | `DIRECTORY OF: C:\LinkTest\night\adtshare\`, with the image in it |
| CD `..` | `UNABLE TO CHANGE DIRECTORY` |
| Receive `..\OUTSIDE.DSK`, and by its full path | The client's list of the shared folder with `NO FILES`; nothing read, and the Apple's disk and `OUTSIDE.DSK` hash as their copies do |
| Send to `..\EVIL.DSK` | All 280 blocks read, and no file written anywhere under `C:\LinkTest` or at `C:\` |
| Send to a plain name | The image written into the shared folder |

#### Firewall, on the laptop at `b20cfcfea`

The laptop's network was public: Casso Explorer had inbound block rules for TCP
and UDP on the public profile, and Casso allow rules.

| Check | Result |
|---|---|
| The tree's tip on a real hover | `Windows Firewall blocks UDP port 6510 for Casso Explorer on this public network (rule "cassoexplorer.exe").` |
| The amber badge | On `Uthernet II (any address)` alone |
| The connection's page | The same sentence, then `Allow the port on public networks, or make this network private if it is one you trust, such as your home network.`, the listener's purpose, and Allow in Windows Firewall and Make this network private |
| Casso's Network page | No banner, as Casso is allowed |
| T250 | Adding `Uthernet II (any address)` opened UDP 0.0.0.0:6510, and removing it closed it |

#### Quickstart

| Check | Result |
|---|---|
| §1, the steps for a person, desktop | Casso Explorer on one copy of the System Master and the CLI on another, `fc /b`: Get by Extract all files, HELLO as Applesoft and FID raw; Put file of a text file and of `PROG.Binary.$6000.bin`; Delete; Read sectors to file and Write sectors from file at tracks 17 and 18; New disk image, DOS 3.3 bootable; Format disk image. No differences in any. Block read and write not run |
| §1, a host image's menu | Casso's items, Open in new tab and window, Insert into Casso drive 1 and 2, Open in new Casso, Extract all files, Format disk image and Advanced, beside the shell's, and `Show more options` at the foot |
| §5, a single-drive default machine | With drive 2 of the Enhanced //e detached in the user's prefs and no Casso running, a new window's menu has Insert into Casso drive 2 disabled |
| §5, no Casso running | Insert into Casso drive 1 started a Casso, the Enhanced //e with its one drive, with the image in drive 1 |

Not run in this pass:

- Copy and Paste and drags over the link and between images on the current
  build, and with them a locked file's copy keeping its lock and dates: the
  desktop was locked from 19:56, and with these menus no copy to another
  image or to a folder is possible without the clipboard or a drag.
- The help item dragged out to a temporary file: a drag.
- A hover over an info tip with the real cursor on the current build.
- §6 with Windows dark mode: a system setting this pass did not change.
- The firewall's Allow and Make private actions, the package install, and
  two profiles active at once (T256, the owner's).
- On the owner's //c on 10-27: T214, quickstart §7b steps 5 to 7, and SC-027,
  SC-028 and SC-033.

Findings:

1. **A Super Serial Card on TCP port 6502 with an Uthernet II in the same
   machine never connects over the card.** Casso's bridge has 127.0.0.1:6502,
   so the port the W5100 listens on is not opened on the PC, and only 6502 and
   UDP 6511 were listening. The serial log has the PC's prompt, `C1 00 00 C9
   08`, delivered to the Apple, and no reply; Explorer stays at `Waiting for Casso
   on port 6502 on 127.0.0.1:6502` through a refresh and two power cycles. With
   the card on port 6600 both listen, and the same disk connects at once. There
   is no message about the port clash. The likely cause, not yet confirmed: while the
   socket is not listening, the stage's wait loop in `Universal.s` sets it to
   listen again on every pass, and at 115,200 baud the pass is too slow to
   read the prompt's first byte out of the 6551's one receive register.
2. The Uthernet II's text before it connects has the address twice:
   `Connecting to Uthernet II at 127.0.0.1:6502 at 127.0.0.1:6502.`
3. An Uthernet II connection's menu offers Bootstrap the Apple, Bootstrap from
   the cassette input and Save cassette bootstrap, which a network card cannot
   use.
4. The name clash prompt for a file off a link drive (the laptop, stale
   build) offers Copy and Replace and Don't copy with no `Keep both`, and its
   source line reads `HELLO.Applesoft BASIC (C:\WINDOWS)`.
5. No tool sets a lock, in Casso Explorer or CassoCli, so a locked entry can
   be had only from an image that has one. If that is intended, the lock
   checks rest on images such as the System Master.
6. A serial connector set to a TCP port other than 6502 is listed by its
   device id, `tcp:6600`, and after the ImageWriter II is moved onto the card
   and off it again the card's connector is None, not the one chosen before.
7. With the ADTPro server added, `Casso on port 6600` left the CassoLink tree,
   and two connections from Casso Explorer to 127.0.0.1:6600 were open at
   once, the serial link's and the server's.
8. The preview's view is chosen by content: 256 bytes of $AA in a `.bin` preview
   as text, and bytes that start with FF FE as UTF-16 text.
9. Before the desktop locked, a Copy in the CassoLink root put nothing on the
   clipboard and raised no message. Not reproduced.
10. The black block beside a host `.dsk`'s drag tip in the owner's picture of
    18:19 did not reproduce in four captures on the laptop.

### What the lock stopped, and the findings' fixes, 2026-10-26, on the laptop

x64 Debug, built from the fixes of T263 on top of `ebd1e19b5`, with Casso and
Casso Explorer stopped before each build and the build log read. Driven as
above, the laptop's session unlocked. The emulated Apple was the same Enhanced
//e, its drive 1 a link disk saved from Casso Explorer and its drive 2 a fresh
copy of the System Master, with `--serial-log` on the card.

#### The link, both ways, over each card

| Check | Result |
|---|---|
| The serial card on TCP port 6502 beside the Uthernet II (finding 1) | With the card bound first, Casso Explorer's first prompt went out at cycle 2, as the Apple powered on, and was missed; the next attempt prompted again and the Apple answered at cycle 25,003,208. Before the fix the line was kept open and never prompted again, which is the whole of finding 1 when the Apple boots after the link opens. The Uthernet II then cannot listen on 6502; T262 reports that |
| Copy, Apple to PC, over the card | HELLO pasted into a host folder: `HELLO.Applesoft BASIC.txt`, 609 bytes, the System Master's HELLO |
| The name clash (finding 4) | Pasting it again: Casso Explorer's own `out already has a file called "HELLO.Applesoft BASIC.txt". Replace it with the copy, skip this file, or keep both?`. Keep both wrote `HELLO (2).Applesoft BASIC.txt`, identical; no `C:\WINDOWS` |
| Paste, PC to Apple, over the card | `SSCNEW.Applesoft BASIC.txt` pasted on drive 2: `CassoCli disk list` has ` A 002 SSCNEW`, and it reads back as `PRINT "PASTED OVER THE SSC ON 6502"` |
| Over the Uthernet II | The card's connector set to None in Settings, the Apple power-cycled, `Uthernet II at 127.0.0.1:6502` connected. HELLO copied out: Skip left both files as they were, Keep both wrote `HELLO (3)`, identical. `UTHNEW` pasted in: ` A 002 UTHNEW`, reading back `"PASTED OVER THE UTHERNET II"`. `Casso on port 6502` left the tree while the card had no connector |
| The waiting text (finding 2) | `Waiting for Casso on port 6502.` |
| The Uthernet II's menu (finding 3) | Open in new tab, Edit connection, Connect, Save CassoLink disk image, Remove connection |
| A drag off the Apple, real cursor | HELLO dragged from the card's drive 2 to a File Explorer folder under `+ Copy to help`: `HELLO.Applesoft BASIC.txt`, 609 bytes |
| A drag onto the Apple, real cursor | `DRAGIN.Applesoft BASIC.txt` dragged from File Explorer onto drive 2 under `+ Copy`: ` A 002 DRAGIN`. Casso Explorer's tip as a target has no destination, where File Explorer's says `Copy to help` |
| The Apple's screens name each interface (T264) | The universal disk waits on `SSC, SLOT 2, 115200` and `UTHERNET II, SLOT 3, 10.0.65.15:6502`; the program, connected, reads `CONNECTION: SSC, SLOT 2, 115200` over the card and `CONNECTION: UTHERNET II, SLOT 3, 6502` over the Uthernet II. A //c's `SERIAL PORT 2` and a modem's `WI-FI MODEM, SLOT 2` are in the scenario tests only |

#### Images, locks and the preview

| Check | Result |
|---|---|
| A locked file's copy keeps its lock | HELLO, locked, copied from a System Master copy into a new DOS 3.3 image: ` *A 003 HELLO`, its bytes as the original's |
| A move of a locked entry | FID, locked, Shift-dragged between the two images' windows with the real cursor under the tip `Move to dst.dsk`: copied, ` *B 020 FID`, and the original kept, with `src.dsk: Unable to delete FID: it is locked. Unlock it on the disk first`. Cut is not offered inside an image, so a move is a drag |
| A copy keeps its dates | Not on screen: neither `CassoCli disk put` nor a paste into a ProDOS image writes a date, so no dated file was to hand; `ACopyBetweenImages_KeepsTheLockAndTheDates` covers it |
| Hex preview refresh | A host file's hex preview showed new bytes within 4 seconds of another program writing them |
| The preview's view (finding 8) | 256 bytes of $C1 preview as one line of `┴`, which is $C1 in code page 437: by `GetHostCharset`'s rule a file with no NUL and few control codes is text, and DOS text when most of its high bytes draw lines. By design |

#### Settings

| Check | Result |
|---|---|
| A connector outside the list (finding 6) | With `tcp:6600` in the user's prefs the list ends with `TCP port 6600 on this PC` |
| The ImageWriter II's round trip (finding 6) | The card on TCP port 6502, the printer moved onto it and back: the card is on `TCP port 6502 on this PC` and in communications mode again, with both notices after the list closed |
| An info tip on a hover | In Settings, the Interrupts tip opened after a 2.5 second rest. In the Add connection dialog the Handshake tip did not, since nothing ticked it; fixed in T263, it opened, and then stayed up after the pointer left, since a field took the moves first; fixed in T264, it opens on a rest and closes when the pointer leaves |
| The status bar's log tip (T264) | Its lines, time, link and words, each on one line |

#### The ADTPro-compatible server

| Check | Result |
|---|---|
| A server at a running Casso's port (finding 7) | `ADTPro server at 127.0.0.1:6600` added with Casso's card on 6600: before the fix, `Casso on port 6600` stayed listed, and opening it made a second connection to the port, which Casso never served. After it, the Casso is not listed beside the server, and one connection is open |
| `Documents\ADTPro` | Its two files as before the server was added, by name, size and time |
| The help item dragged out, real cursor | `What's CassoLink.md`, 2278 bytes, in the File Explorer folder, starting `# What's CassoLink?`. The tip said `Move to help`: the item is a file in `%TEMP%`, on the same drive, and moving it loses nothing, as the next preview writes it again |
| The server's menu | Bootstrap is gone; Save CassoLink disk image is still offered, which an ADTPro server has no use for |

#### Quickstart §6

| Check | Result |
|---|---|
| The Theme list | Casso Skeuomorphic (colors only), Casso Retro Terminal, Casso Dark Modern, Dark theme, Light theme, Follow system |
| Follow system | Windows' app mode set to light: the window was light 933 ms later, and dark again when it was set back. Casso Explorer's theme and Windows' mode were then put back as they were |

## 8. Headless tests

Run 2026-09-17 on commit `fc7d628e` plus the working tree, after a build of
each configuration.

| Configuration | `-Filter Casso Explorer` | Full suite |
|---|---|---|
| Debug x64 | 95 of 95 passed | 6054 of 6054 passed |
| Release x64 | 95 of 95 passed | 6052 of 6052 passed |

Release runs two fewer tests than Debug: two tests exist only in Debug
builds.

Required test classes, all present: `HostFileNamingTests`,
`ContentSnifferTests`, `IntegerBasicDetokenizerTests`, `DisassemblerTests`,
`PreviewDecoderTests`, `KnownFolderStoreTests`, `CassoTargetingTests`,
`DragPayloadTests`, `BrowserModelTests`, `TreeViewTests` and
`TreeViewNavigationTests` (the tree view's), `DxuiListViewMultiSelectTests`
and the other `DxuiListView*Tests` (the list view's), `DxuiSplitterTests`,
`DxuiStatusBarTests`, `DxuiFramebufferViewTests`,
`DxuiDragDropSourceTests`, `IntentChannelTests`.

## 9. Structural checks

| Check | Result |
|---|---|
| Statements in `CassoExplorer\Main.cpp` | 0 |
| `CassoExplorer.vcxproj` sources | `Main.cpp` and `CassoExplorer.rc` only |
| `EntryPointSymbol=wWinMainCRTStartup` | In all four configurations |
| `Dxui/` naming Casso Explorer or Casso, against master | One comment added on this branch, in `DxuiIconImage.cpp`; reworded to name no application |

## 10. Gates

| Gate | Result |
|---|---|
| `scripts/CheckStyle.ps1 -Mode Tree` | OK, 1708 files; on 2026-10-28, OK apart from the CassoLink probe file, which is not committed |
| `scripts/Build.ps1 -Target Rebuild -RunCodeAnalysis`, all four configurations | Zero warnings, 2026-09-16 (T081); to be rerun before the master merge |
| Release x64, Release ARM64, Debug x64 `-Target Rebuild -RunCodeAnalysis` | Built, 2026-10-28 (T280); the analysis rebuild's one warning, C4091 in `ExplorerTabStrip.h` and `ExplorerAddressBar.h`, where `class` was missing, fixed in `4ef2710da` |
| Unit suite | 7,875 passed, 2026-10-28 |

## 11. Component split, 2026-10-28

Each file the branch added or grew past about 2,000 lines, with its size when the split began, and every .cpp it became.

| Was | Now |
|---|---|
| CassoExplorerWindow (17,455) | `CassoExplorerWindow.cpp` 1,237, `ExplorerAddressBar.cpp` 1,414, `ExplorerDispatch.cpp` 1,405, `ExplorerDragDrop.cpp` 1,368, `ExplorerFileOps.cpp` 1,473, `ExplorerFolderSync.cpp` 648, `ExplorerInput.cpp` 688, `ExplorerLayout.cpp` 306, `ExplorerLinks.cpp` 1,815, `ExplorerListColumns.cpp` 500, `ExplorerListMenus.cpp` 777, `ExplorerListPane.cpp` 1,409, `ExplorerMenus.cpp` 828, `ExplorerPreview.cpp` 1,600, `ExplorerPreviewArchive.cpp` 323, `ExplorerPreviewFind.cpp` 320, `ExplorerStatusBar.cpp` 216, `ExplorerTabStrip.cpp` 1,010, `ExplorerThemes.cpp` 222, `ExplorerTips.cpp` 77, `ExplorerToolbars.cpp` 562, `ExplorerTreePane.cpp` 1,262, `PreviewHexSources.cpp` 207 |
| CassoExplorerBrowser (5,171) | `CassoExplorerBrowser.cpp` 1,801, `BrowserCells.cpp` 1,034, `BrowserLoader.cpp` 1,056, `BrowserPreviewer.cpp` 1,342 |
| CassoExplorerActions (4,217) | `CassoExplorerActions.cpp` 1,403, `ActionsAppleDrive.cpp` 1,283, `ActionsCopy.cpp` 1,112, `ActionsGoTo.cpp` 479 |
| DxuiListView and DxuiListViewItems (6,932 and 3,904) | `DxuiListView.cpp` 1,537, `DxuiListBand.cpp` 239, `DxuiListColumns.cpp` 894, `DxuiListFlowLayout.cpp` 388, `DxuiListGroups.cpp` 883, `DxuiListHeader.cpp` 1,174, `DxuiListIcons.cpp` 98, `DxuiListItemKeys.cpp` 1,012, `DxuiListItemLayout.cpp` 1,697, `DxuiListItemPainter.cpp` 602, `DxuiListKeyboard.cpp` 811, `DxuiListRows.cpp` 523, `DxuiListScrollbars.cpp` 1,521 |
| Win32ShellItemVerbs (3,763) | `Win32ShellItemVerbs.cpp` 23, `Win32RecycleBin.cpp` 831, `Win32ShellMenus.cpp` 657, `Win32ShellNamespace.cpp` 1,130, `Win32ShellSearch.cpp` 503, `Win32ShellTransfers.cpp` 716 |
| DxuiHexView (3,131) | `DxuiHexView.cpp` 695, `DxuiHexLayout.cpp` 1,168, `DxuiHexPainter.cpp` 595, `DxuiHexScroll.cpp` 364, `DxuiHexSelection.cpp` 560 |
| CassoLinkHost (2,393) | `CassoLinkHost.cpp` 1,181, `CassoLinkAdtProServer.cpp` 1,230 |
| CassoLinkSession (2,374) | `CassoLinkSession.cpp` 1,212, `CassoLinkConnector.cpp` 717, `CassoLinkDiskTransfer.cpp` 479 |
| ProDosVolume (3,048) | `ProDosVolume.cpp` 1,112, `ProDosVolumeWriter.cpp` 1,412, `ProDosVolumeRemover.cpp` 568 |
| SettingsPanelState (3,480) | `SettingsPanelState.cpp` 871, `SettingsJson.cpp` 1,686, `SettingsConnectors.cpp` 974 |
| DxuiTextRenderer (3,011) | `DxuiTextRenderer.cpp` 1,913, `DxuiRenderTargets.cpp` 475, `DxuiRenderIcons.cpp` 534, `DxuiGdiText.cpp` 157 |
| DxuiPopupMenu (2,997) | `DxuiPopupMenu.cpp` 1,995, `DxuiPopupMenuLayout.cpp` 527, `DxuiPopupMenuPainter.cpp` 533 |
| DxuiTabStrip (2,183) | `DxuiTabStrip.cpp` 1,246, `DxuiTabSlides.cpp` 271, `DxuiTabStripPainter.cpp` 720 |
| DxuiTreeView (2,002) | `DxuiTreeView.cpp` 2,003 |

The largest is `DxuiTreeView.cpp`, at 2,003 lines.

## 12. Packaged firewall walk, 2026-11-08 (T256)

The Release x64 build packed by `BuildMsix.ps1` and registered from its layout with Developer Mode on, as the Azure-signed package can't be installed here. On this PC, with the Ethernet network public and Tailscale's private.

| Check | Result |
|---|---|
| Registered 1.32.0: the manifest's rules for Casso Explorer, UDP 6510 and TCP 6400, and for Casso, UDP 6511 and TCP 6502-6509, on every profile, with no prompt | Passed |
| Packaged Casso Explorer listening on UDP 6510 and linking to sp8 | Failed at first: the packaged process read every port as blocked. Fixed in `59fda3cd5`; it then listened and linked with no prompt |
| Registered 1.32.1 over it: the rules moved to the new install folder, the old ones gone, no prompt | Passed |
| The package's UDP 6510 rule disabled by the owner in Windows Firewall: the warning in the connection's pane and the tip on its tree node | Passed, after the window was activated, a few seconds late |
| Allow: UAC, then "Casso Explorer, UDP 6510" for private and public, and the listener open in the same process | Passed |
| A serial connection with no warning throughout | Passed |
| Packaged Casso's Uthernet II infobar | Not walked: no machine with the card and LAN access in Casso's settings here |

Two findings to follow up: the pane didn't offer to make the network private, with Tailscale's network private beside the public one, and the warning appeared only some seconds after the rule changed.

## 13. File-type fixtures, 2026-11-09 (T478, T523)

`FileTypeFixtureTests` reads every file on the disks below, decodes each one a contract row identifies, and fails on a decode error or on a decode slower than half a second at up to 64 KB. A file of an import row is exported, imported and compared with the file on the disk, byte for byte.

| Disk | Source | Rows it covers |
|---|---|---|
| `CiderPress/fileconv/test-files.sdk` | CiderPress II's test data, fetched by `scripts/FetchCiderPressTestFiles.ps1` | Random-access text, Merlin, LISA, Business BASIC, OMF, the AppleWorks files, AppleWorks GS, Teach, the super hi-res pictures, IIgs animation, LZ4FH, Print Shop graphics, shape table, IIgs icons, Apple /// font, IIgs font |
| `CiderPress/fileconv/dos-files.do.gz` | The same | Magic Window, S-C Assembler, LISA, hi-res font, Fontrix font, Print Shop font |
| `Disks/Merlin-proProdos2.33-a.dsk`, `-b.dsk` | In the tree | Merlin |
| `CassoExplorer/prodos.po` | In the tree | Apple /// font |

Rows with no fixture, for the owner: Pascal textfile, Pascal codefile, VisiCalc and Gutenberg. A disk with an Apple Pascal volume covers the first two. `ScenarioTests/Fixtures/FileTypes/` is not created: CiderPress II's files are fetched, not checked in, and the other fixtures are disks already in the tree.

The round trip failed on the Merlin importer until these were fixed: a semicolon inside an operand such as `]1;]2` was read as the start of a comment, a comment after an opcode with no operand was put in the operand column, and the comment after `IF ]1="` was read as part of a string.
## 14. VisiCalc recalculation, 2026-11-09 (T562 to T565)

`VisiCalcEvaluatorTests` and `VisiCalcSheetTests` cover each operator and function, ERROR and NA, a circular reference, a forward reference by rows and by columns, and each format at a column width. The preview lists values, and its Values and Formulas buttons switch the listing; a copy out writes the form the preview is in.

T565 is open: no VisiCalc disk or saved sheet is in the tree, so no cell was compared with the program. These rules were taken from the User's Guide and are unconfirmed until that comparison is made:

- An entry is evaluated once as the file is read, in the file's order, and the sheet is then recalculated once.
- A label is zero in arithmetic and in a list function, and `@COUNT` counts it.
- ERROR takes precedence over NA where a formula has both.
- The general format drops the zero ahead of the decimal point and uses up to 11 significant digits.
- A value has one column fewer than the column width, and a value too long for it is drawn as `>` characters.
- A label is cut at the column width in the values listing.

## 15. The expanded preview, 2026-11-11 (T633 to T636, T677)

`ExplorerWindowPartsTests` drives the expanded preview through `ExplorerInput` and the commands: Alt+Shift+P, Right and Esc; previous and next over a selection of files; View as on a BASIC program; Save as to a PNG and to the file's bytes; and Enter with Options' setting on. `PreviewStepsTests`, `PreviewViewChoicesTests` and `PreviewSaveChoicesTests` cover the rules underneath.

SC-063: `ExpandedPreview_StepsWithinHalfASecond` steps through every file of `CassoExplorer/prodos.po` with a 64 KB binary added. The slowest of 6 steps took 85.5 ms on x64 Debug, against the half second.

Checked on screen in a separate window on the fixtures: the preview expands over the tab below the tab strip, steps to the next file, and collapses with the list, the status bar and the selection as they were. View as lists "BASIC listing (default)", Text, Hex and Disassembly for HELLO, and Hex displays its bytes. View as, Copy, Save as and Expand stay on the toolbar in a narrow pane. Options has the Enter setting.

A host text file can take about a second to appear after a step, docked or expanded: Casso Explorer starts the Windows preview handler for .txt first, and displays the file's bytes when the handler takes too long. Files in disk images don't take that path.

## 16. Raw capture on a real //c, 2026-11-12 (T580, SC-055)

Archon, the owner's original disk, captured from drive 1 of the owner's //c over CassoLink at 115,200 baud, synchronized:

| Measure | Result |
|---|---|
| Time | 18 minutes 47 seconds: 321 reads, 306 seconds reading the disk and 606 seconds sending over the line. SC-055's 5 minutes isn't met |
| Positions | Every whole track, and 96 of the 102 positions between whole tracks, as tracks 3 on aren't standard |
| Sectors | Every sector of tracks 0 to 4 and 7 to 34 matches the reference's but six: track 1's sector 3 and one sector each of tracks 23, 27 and 29 differ with good checksums, as the owner's copy differs from the reference's; two sectors of track 30 have a bad nibble, and track 31's sector 12 is missing. Tracks 4.75 to 6.5 have no flux on the owner's disk |
| Boot | In Casso's //c, the image boots to Archon's board and its options screen |

Captured again 2026-11-21 from drive 2 with this build (Release), synchronized:

| Measure | Result |
|---|---|
| Time | 7 minutes 19 seconds: 144 reads, 120 seconds reading the disk and 294 seconds sending over the line, 1,427,456 bytes sent for 2,027,520 stored. SC-055's 5 minutes isn't met |
| Positions | 12 of the 102 positions between whole tracks; 39 streams, 4 weak tracks and no unstable one |
| Boot | In Casso, the image boots to Archon's options screen |

## 17. SOS disks in MAME's Apple ///, 2026-11-12 (T626 to T628, SC-060)

MAME 0.289's `apple3` with the Apple /// ROM from the apple2.org.za
Documentation Project mirror, booted headlessly by `scripts/MameSnapshot.ps1`.
Casso has no Apple ///, so these boots are in MAME.

| Disk | Machine | Result |
|---|---|---|
| Apple's System Utilities | Apple /// | Utilities main menu |
| System Utilities with a file written by `casso disk put` | Apple /// | Utilities main menu |
| `disk create --format sos --bootable` | Apple /// | SOS 1.1 starts, and the Utilities interpreter prompts for its Pascal system disk, as on the original |
| `disk create --format prodos+sos --bootable` | Apple /// | the same |
| `disk create --format prodos+sos --bootable` | //e in MAME | ProDOS BASIC prompt |
| `disk create --format prodos+sos --bootable` | //e in Casso | BASIC prompt, and CAT lists the SOS files (`SosTests`) |
| System Utilities with block 0 the ProDOS Apple II loader and block 1 the SOS loader | Apple /// | Utilities main menu |
| the same with block 1 zeroed | Apple /// | doesn't start |

Before the case word fix, disks Casso made stopped at "INTERPRETER FILE NOT
FOUND": a case word of `` put `` in the byte SOS reads as the file's
minimum version. Apple's System Demo disk stops at "SYSTEM FAILURE = ``"
in MAME as downloaded, so it was left out of the boots; Casso reads it, with its
12 entries a block, and writes to it (`SosTests`).

## 18. The Apple /// client in MAME, 2026-11-17 (T603 to T606, SC-059)

MAME 0.289's `apple3`, headless, with the CassoLink SOS disk made from Apple's System Demo disk in the built-in drive and a blank ProDOS disk in the external drive. Its serial port is on a TCP socket to a Wi-Fi modem connection at 9,600 baud. `CassoLinkAppleIIITests`, run with `CASSO_MAME_APPLE3` set, passed in 11 minutes 32 seconds:

| Story 14 operation | Result |
|---|---|
| Connect | The root's model is Apple /// |
| List the drives | `.D1` with CASSOLINK and `.D2` with EXTERNAL, 280 blocks each |
| Browse | `.D1`'s catalog has SOS.KERNEL and SOS.INTERP |
| Copy a file from the Apple | SOS.KERNEL is the disk's, byte for byte |
| Copy a file to the Apple | A 3,000-byte file written to `.D2` and read back |
| Rename, make a folder, delete | `.D2`'s catalog has the folder alone |
| Read a disk to an image | `.D1`'s image is the link disk |
| Write an image to a disk | An image written to `.D2` and read back is the same |

Before this, a 140K block device's catalog was empty: the volume layer read its 280 blocks, which arrive in block order, as a DOS-order buffer. The SOS program's CRC in its Ready differed from the host's at first, since the CRC loop changes the operand of one of its instructions; a disk with that build would have failed to connect as another version. Apple's System Utilities disk has no .RS232 in its SOS.DRIVER, so on a disk made from it the Apple /// displays a message and the link doesn't connect.

## Story 28's emulator targets (T602, SC-059)

### The Uthernet in AppleWin, 2026-11-18

AppleWin's Linux build, `sa2` from github.com/audetto/AppleWin as of
2026-11-08, in a copy of the owner's WSL Ubuntu that was removed afterward.
Its Uthernet runs over libslirp, so no packet capture driver was installed.
The Apple got its address from slirp's DHCP server, and UDP 6502 was
forwarded to it. A test on Windows sent the link's packets to the copy's
address, loaded the program, and read track 0 of drive 1; the first sector
matched the disk image. Two patches to `sa2`, made only in the copy, let it
run under WSL: a swap interval failure was made a warning, and the text
screen and a few memory areas were written to files.

Found and fixed:

1. The universal disk took the card for an Uthernet II. AppleWin's CS8900A
   starts its PacketPage pointer at 0 and reads it back as written, without
   the 011 in bits 14 to 12 that the card check waited for before writing
   the pointer. The product ID is now read first with nothing written.
2. The Load program packet was dropped when page 0 came right behind it.
   Each byte read of RxEvent skips the frame being read in AppleWin's
   CS8900A, so the two-byte read took both frames. RxEvent's high byte alone
   is now read.

`AnUthernetAsAppleWinHasIt_ReadsADiskOverUdp` runs the link against a fake
CS8900A with both of AppleWin's behaviors, and failed before each fix.

### The LANceGS in MAME, 2026-11-19

MAME 0.285's enhanced //e with a LANceGS in slot 3, built from source with
the SMC91C96's logging, in the WSL instance `Ubuntu-CassoEmu`. On Linux,
MAME's card uses a TAP device, so no packet capture driver was installed. A
relay on the TAP device padded each frame to the Apple to 60 bytes and added
a CRC, as a real wire does: MAME's SMC91C96 drops frames shorter than 64
bytes, and frames from a TAP device have no CRC. dnsmasq assigned the
Apple 10.0.3.2, and UDP 6502 on the instance's address was forwarded to it. A test
on Windows loaded the program and read track 0 of drive 1, and all 16
sectors matched the disk image.

Found and fixed: the shim turned on the SMC91C96's CRC strip, which removed
the last 4 bytes of each frame MAME received from the TAP device. The DHCP
acknowledgment was dropped as a result. The strip is off now, since the IP
and UDP lengths mark a datagram's end. `ALanceGs_TakesItsAddressFromDhcp`
runs DHCP against a fake SMC91C96.

The source build reads its settings from `./cfg`, not `~/.mame/cfg`, so it
was started with `-cfg_directory`. Without it, MAME didn't open the TAP
device, and each transmit wrote nothing.

### A IIgs's modem port in MAME and KEGS, 2026-11-19

The universal disk in drive 1 and a ProDOS disk with one file in drive 2,
with the modem port on a TCP socket to a Wi-Fi modem connection at 9,600
baud. `CassoLinkIIgsTests::AnAppleIIgs_RunsStory14sOperations` ran with
`CASSO_IIGS_EMULATOR` set to each emulator:

- MAME 0.289's `apple2gs` on Windows, with its null modem.
- KEGS 1.38, built from source in the WSL instance `Ubuntu-CassoEmu`. Its
  modem port was set to connect to the Windows host, and it ran at 2.8 MHz.

| Story 14 operation | MAME | KEGS |
|---|---|---|
| Connect | The root's model is Apple IIgs | The same |
| Read a disk to an image | Drive 2's image is its disk | The same |
| Browse | Drive 2's catalog has HELLO | The same |
| Copy a file from the Apple | HELLO is the disk's, byte for byte | The same |
| Copy a file to the Apple | A 3,000-byte file written and read back | The same |
| Rename, make a folder, delete | The catalog has HELLO and the folder | The same |
| Write an image to a disk | Failed: "sector not found" in the read-back check of a written track | An image written to drive 2 and read back is the same |

MAME 0.285 on Linux failed the write the same way. In MAME's `apple2gs`,
DOS 3.3's INIT formats a disk that Casso lists, and Casso's written track has
good address fields when decoded. KEGS passes the write and its read-back,
and so does an emulated //e in Casso. The test skips the write on MAME. A
real IIgs hasn't been tested.

Found and fixed:

1. Nothing came over the modem port: the shim and the universal disk had the
   8530's channels swapped. Port 1 is channel A and port 2 channel B.
2. The universal disk set the 8530's clock without the crystal bit in
   register 11. `UniversalSccTests` found it against a fake 8530.

Four changes to KEGS, made only in that instance, let it run the link:

- The ROM 03 image was dumped from MAME's memory at $FC0000 to $FFFFFF.
  MAME's two ROM files joined end to end have no reset vector at the end.
- With no disk in slot 7, KEGS boots slot 5 and skips slot 6.
  Its fallback was changed to slot 6.
- Unthrottled, KEGS ran at about 4,500 MHz, and the shim's waits, which are
  counted in instructions, ran out. It ran at 2.8 MHz instead.
- KEGS drops each $00 byte from a socket, which suits a terminal and breaks
  a binary link: a page of the program arrived 15 bytes short. A raw
  outgoing connection now passes them.

### Every target through scripts/EmuTargets, 2026-11-19

The targets are started by `scripts/EmuTargets/Mame.ps1` (MAME on Windows)
and `scripts/EmuTargets/Wsl.ps1` (the WSL instance), and the tests start
them the same way. `Wsl.ps1 -Setup` built KEGS, GSplus, MAME 0.285 and
AppleWin in the instance from `scripts/EmuTargets/wsl/`, with the KEGS
patches applied by `kegs-patch.py`; KEGS and GSplus take a ROM 03 image
dumped from MAME's apple2gs by `DumpIIgsRom.lua`.

| Target | Interface | Test | Result |
|---|---|---|---|
| MAME 0.289 `apple2gs` | Modem port | `CassoLinkIIgsTests`, `mame` | Passed, the whole-disk write skipped |
| MAME 0.289 `apple2gs` | Super Serial Card in slot 7 | `CassoLinkIIgsTests`, `mame-ssc` | Passed, the whole-disk write skipped |
| KEGS 1.38 | Modem port | `CassoLinkIIgsTests`, `kegs` | Passed, write included |
| GSplus 1.38.0 | Modem port | `CassoLinkIIgsTests`, `gsplus` | Passed, write included |
| MAME 0.285 `apple2ee` | LANceGS in slot 3, UDP | `CassoLinkEthernetTests`, `lancegs` | Passed, write included |
| AppleWin `sa2` | Uthernet in slot 3, UDP | `CassoLinkEthernetTests`, `uthernet` | Passed, write included |

Each test runs Story 14's operations: connect, read drive 2 to an image,
browse, copy a file each way, rename, make a folder, delete, and write an
image to drive 2 and read it back. The LANceGS's MAC address is the shim's
02:43:41:53:53:01, set in MAME's `apple2ee.cfg`; the universal disk salts it
for each Apple, as `TheUniversalDisk_TakesADhcpAddress_SaltsItsMac_AndAnnounces`
tests.

GSplus is KEGS 1.38 with an SDL3 front end, and its stock build has the same
two faults as KEGS, so it takes the same patches.

Found along the way:

- A Super Serial Card with a dial command waits for a modem's reply line
  before its Ready. MAME's card connects straight to Casso, so no reply
  comes; the test boots the universal disk with no dial command, MAME's
  socket listens, and a TCP connection is made to it.
- A serial, TCP or UDP connection prompted five times in the first seconds
  of an attempt and then waited for a Ready, so an Apple that booted the
  universal disk later linked only on the next attempt, 25 seconds on. The
  connection now prompts each second until a Ready arrives or the attempt
  ends. `AnAppleThatBootsLate_IsPromptedUntilTheAttemptEnds` tests it, and
  the Super Serial Card and network tests start the connection with the
  emulator.
- MAME doesn't start the Super Serial Card without its ROM, 341-0065-A, in
  `roms\a2ssc`; `Mame.ps1` copies it from Casso's data folder.
- GSplus running offscreen doesn't end on SIGTERM, so `run.sh stop` kills
  what remains after a second.

## Block devices in other emulators (T574, SC-054), 2026-11-20

`CassoLinkBlockEmulatorTests` reads each volume an emulator mounted through
the link, compares it with the image mounted, and puts a file on the 800K
volume through the link, which the Apple then lists and reads back.

| Target | Volumes | Result |
|---|---|---|
| MAME 0.289 `apple2cp`, the //c Plus, through `Mame.ps1 -Target IIcPlus` | 800K in the internal 3.5-inch drive | Passed in 19 minutes: the volume read through the link is the image mounted, and COPIED is listed and read back |
| MAME's //c with ROM 4 and a UniDisk 3.5 | | Not possible: `apple2c4` and `apple2c0` have only 5.25-inch drives in MAME 0.289, and their ROM sets aren't installed |
| AppleWin `sa2` with a hard disk card in slot 7, through `Wsl.ps1 -Target HardDisk` | 32 MB and 800K | Passed in 51 minutes over the Uthernet: both volumes read through the link are the images mounted, and COPIED is listed and read back |

The //c Plus link runs at 9,600 baud, since MAME's null modem is set to it
and its rate can't be changed from the command line, so the 800K volume takes
about 18 minutes. The universal disk boots from the external 5.25-inch drive
with the 800K volume in the internal drive, since a ProDOS volume with no
PRODOS file is passed over.

The AppleWin link runs over its original Uthernet (CS8900A), since the Linux
build's Super Serial Card has no TCP serial. The Linux build has the hard disk
card in slot 7 only, which the Apple boots first, so the 32 MB volume's boot
block is a jump to the Disk II in slot 6. AppleWin's hard disk card copies a
block into memory itself, with no 6502 loop, so its reads are far cheaper than
a real card's.

### Speed, and ADTPro 2.1 on the same setup

The first AppleWin run read 12 blocks a second over Ethernet, no faster than
serial: the Apple spent about 80 ms of 6502 time on each block. Program 106
puts a block to the card in one pass, finds its CRC two bytes a round and its
EOR four bytes a round, and copies a frame to the CS8900A a page at a time.
`BlockReads_AreProfiled`, run with CASSO_PROFILE_BLOCKS set, writes the cycles
a block by routine on an emulated //c.

ADTPro 2.1's Ethernet client ran on the same AppleWin setup through
`Wsl.ps1 -Target Adtpro`, with 2 blocks at once and sound off, its server in
the WSL instance. Speeds count the volume's bytes only.

| Volume | CassoLink, program 105 | CassoLink, program 106 | CassoLink, program 107, Block runs | CassoLink, program 107, final | ADTPro 2.1 |
|---|---|---|---|---|---|
| 800K, free blocks random (CASSO_BLOCK_RANDOM) | | 91 kbps, 72 s | 91 kbps, 72 s | 167 kbps, 39.1 s | 50 kbps, 130 s |
| 32 MB, free blocks random | | | | 167 kbps, 26.7 minutes | |
| 800K, mostly empty | 49 kbps | 91 kbps, 72 s | 231 kbps, 28.4 s | 231 kbps, 28.4 s | 105 kbps, 62 s |
| 32 MB, mostly empty | | 91 kbps, 49.2 minutes | 233 kbps, 19.2 minutes | 231 kbps, 19.3 minutes | 108 kbps, 41.4 minutes |

The final program 107 sends Ethernet blocks with no CRC: each frame has
Ethernet's CRC32, and a TCP or UDP checksum covers the PC's end, so the
block's CRC-16 costs 15% of the speed and checks only the copy inside the
Apple. A block with no runs is read into the datagram and sent from there,
with no copy. After a block with runs, the next block is read into the block
buffer, where the run search reads it. Serial reads are checked by the CRC.

Program 107 sends a block with runs of a byte as Block runs, written whole
into the datagram, or into the W5100's transmit memory, in one pass that finds
the runs and the CRC. A block with no two bytes alike at 32 places 16 bytes
apart is sent as Block data, so data that doesn't repeat is read as fast as
before. On Casso's Uthernet II, an empty 800K UniDisk volume costs 68,880
cycles a block against 93,586 for random data, most of both the UniDisk's
firmware. The 6551 and cassette builds send Block data.

ADTPro sends each byte as its difference from the last and drops runs of a
byte, so it is faster on empty space and slower on data that doesn't repeat.
Each copy it sent was compared with the image and is the same.

The Uthernet II build puts a block to the W5100's transmit memory in one
pass. AppleWin's Uthernet II has no TCP listen, so it can't run the program,
whose socket listens for the PC. `CassoLinkUthernetBlockTests` reads an 800K
UniDisk volume through Casso's Uthernet II on an enhanced //e instead: the
volume read is the image, at 93,704 cycles a block, of which the UniDisk's
firmware takes about 56,600.

## A2Pico cards (Story 41, SC-070)

The owner has no A2Pico, so the card is checked against the A2retroNET
firmware's README and source (R58) and in Casso. `A2PicoCardTests` fills an
in-memory card through Casso Explorer's actions with Apple's ProDOS Users Disk.

| Step | Result |
|---|---|
| The starter A2retroNET.txt Initialize card writes | the firmware's defaults: boot delay 3, 8 drives, none set |
| The Users Disk copied as it is distributed, a ProDOS volume in DOS order | offered for Write as .po |
| Write as .po | `users.po`, the same 280 blocks in ProDOS order |
| `users.po` set as drive 1 | the drive passes `A2retroNetConfig::CheckImage`, with no problem listed |
| `users.po` mounted in a Disk II on an enhanced //e in Casso | boots ProDOS |

Casso has no SmartPort card, so a drive's image is booted from a Disk II, which
takes only a 140K image. Larger images are checked by `CheckImage` alone.

### On a real card (T708)

Walked 2026-11-13 on a 1 GB micro SD card in a USB reader, in a copy of Casso
Explorer started with `CASSO_PROFILE_DIR` set to a profile with no links, so no
serial port was opened. Input was posted to the window and checked by capture.

| Step | Result |
|---|---|
| Initialize card, A2Pico adapter, on a card with four CFFA volumes | one FAT32 volume labeled A2PICO, and a starter `A2retroNET.txt` with LF line ends |
| The card's root | an infobar with the drives in a sentence and Drives... |
| `users.dsk` in a folder | the Write as .po offer; the button wrote `users.po`, a ProDOS volume USERS.DISK |
| Drives... | 8 rows with grippers, disk icons and image lists of the card's `.po`, `.hdv` and `.2mg` files |
| One image picked for a second drive | the first drive emptied |
| A row dragged by its gripper | the row lifted with an outline, the others slid, and the drives renumbered on the drop |
| Drives in use set to 4 | drives 5 to 8 disabled, each `<not configured>` |
| Save | `A2retroNET.txt` rewritten with LF line ends, in the order on screen |
| Rename of drive 3's image | drive 3 renamed with it |
| Cut and paste of drive 2's image into a folder | drive 2 moved with it |
| Delete of drive 3's image | Casso Explorer's confirmation, then Windows'; drive 3 emptied |

Two bugs were found and fixed. A click on the buttons in the infobars above the list
went nowhere, because the window's input didn't route to the bars. A move
within one volume left a drive's line and the undo behind, because the
file operation reports such a move with `COPYENGINE_S_DONT_PROCESS_CHILDREN`,
and that code was dropped as a skip. Edit as text and a drag between Casso
Explorer's windows were not walked: the one opens Notepad, and posted input
can't start an OLE drag.

## Block devices in MAME (T709)

MAME 0.289's enhanced //e, headless through `scripts/MameSnapshot.ps1`, with
a hard disk on a card in slot 7: the Apple II SCSI Card with Apple's ROM
341-0437-A, and the CFFA 2.0 with its 65C02 firmware EEC02. Both ROMs are from
the apple2.org.za Documentation Project mirror, and their checksums match
MAME's. Casso has no SmartPort or hard drive card yet. It is a separate spec,
begun in a worktree cut from 033.

| Image | Made by | SCSI Card | CFFA 2.0 |
|---|---|---|---|
| Apple's ProDOS Users Disk in ProDOS order | the disk, reordered | Users Disk menu | Users Disk menu |
| 800K `.po` | `casso disk create --size 800K --bootable` | ProDOS BASIC prompt | ProDOS BASIC prompt |
| 5 MB `.hdv` | `--size 5M --bootable` | ProDOS BASIC prompt | ProDOS BASIC prompt |
| 32 MB `.hdv` | `--size 32M --bootable` | ProDOS BASIC prompt | ProDOS BASIC prompt |
| 32 MB `.2mg` | `--size 32M --bootable` | ProDOS BASIC prompt | ProDOS BASIC prompt |
| CFFA card of four 32 MB volumes | Initialize card's layout, with volume 1 from `--bootable` with ProDOS 2.4.2 | - | volume 1 boots, and its STARTUP catalogs CARD2, CARD3 and CARD4 |

The first run found that `--bootable` was dropped without a word for a volume
larger than 140K: the 32 MB image had no PRODOS, and neither card started it.
The fix installs PRODOS and BASIC.SYSTEM as on a 140K disk.
`DiskCommandRunnerTests` tests it. With ProDOS 1.x on volume 1, the CFFA card
read CARD2 and not CARD3, since ProDOS 8 before 2.0 reads two drives in a
slot.

The 800K, 32 MB `.hdv` and 32 MB `.2mg` images are the forms an A2Pico's
drives take, so these boots also check what A2retroNET reads, short of an
A2Pico.
## Block mode on screen (T678)

Walked 2026-11-13 in a copy of Casso Explorer started with `CASSO_PROFILE_DIR`
set to a profile with no links, on copies of CiderPress II's samples. Input
was posted to the windows and checked by capture.

| Step | Result |
|---|---|
| Inspect disk image on `simple-sparse.po`, 800K ProDOS | block mode, its map colored by use, block 0 annotated as the boot loader |
| Block 2 | the volume header's fields, and the next directory block as a link |
| The link | block 3, with Back to block 2 and Forward again |
| A byte typed in block 3 | "1 byte changed, not written"; Apply edits wrote it to the file |
| Compare disk images on that file and a copy without the edit | block 3 marked, its changed byte in red, Previous and Next difference |
| Find leftover data on a copy with text in two free blocks | the run marked on the map; Save leftover as file wrote its 1,024 bytes |
| `simple-gsos.po`, 800K HFS | block mode, and the master directory block's fields annotated |
| `MultiPart.hdv`, Apple Partition Map | a band per partition, ProDOS_Part and HFS_Part, and block 0's driver descriptor annotated |

Found and fixed: the status line read "1 blocks differ" and "1 runs of
leftover data". Found and left as is: the status line has "Boot blocks" for
the partitioned disk's block 0, where its annotation is the Apple Partition
Map's driver descriptor.

The search for text and code in free blocks (Find leftover data) and its
Save as file were removed on 2026-11-15, at the owner's request, with T674's
and T678's part for them. FR-255 is comparison only, and a free block is
drawn as free.

The "Boot blocks" status line was fixed on 2026-11-13: block 0 and the map's
blocks read "Driver descriptor" and "Partition map".

## Quickstart 7d to 7h, 2026-11-13 (T525, T653)

Walked in a test copy of Casso Explorer (a separate profile, no links) on x64
Debug and x64 Release, with CassoCli of the same build. The fixtures are
CiderPress II's `test-files.sdk`, its Apple Pascal disk, and blank DOS 3.3 and
ProDOS images made by `disk create`, copied to a folder outside the tree.

### 7d. File types

| Step | Debug | Release |
|---|---|---|
| 1. Previews | AppleWorks WP, random-access text, Teach, Merlin, Business BASIC, OMF, Integer BASIC, LZ4FH, IIgs icons, hi-res font, hi-res picture and Pascal codefile previews match their programs' output. `FileTypeFixtureTests` decodes every file of the fixtures under half a second | AppleWorks WP and the pictures, the same |
| 2. Copy out | Every file of the archive's Docs folder pasted into a PC folder as `.rtf`, `.csv` and `.txt` with the contract's suffixes, and a Pascal text file as `NAME.Pascal text.txt` with its text | The same |
| 3. Right-drag out | Not walked: posted input can't drive an OLE drag. See the findings | Not walked |
| 4. Merlin back | `TESTCASE.S.Merlin.txt` pasted onto the ProDOS image is byte for byte the original, type $04; on the DOS 3.3 image it is `B T.TESTCASE`, and its text reads back the same. `GuestVisibleMerlinTests` loads both in Merlin | The same |
| 5. Pascal text | A `.txt` pasted onto the Pascal volume is `NOTES.TEXT`, type TEXT, with the same text. `GuestVisiblePascalTests` opens one in Apple Pascal's editor | The same |
| 6. `disk get` | The same bytes as the copy out for every Docs file and the Pascal text, after the fix below | The same |
| 7. A file that fails to decode | An LZ4FH file of 64 bytes previews with "The LZ4FH picture doesn't unpack." above its bytes, and a copy of it with two pictures reports that and pastes the two, after the fixes below | The same |

Fixed during the walk:

- The reason a decoder gave was kept with the preview and drawn only in a text
  preview, so a file shown as its bytes had none (FR-169). It is in the
  summary above the bytes.
- Copy failed whole when one file of the selection failed to convert, and its
  message ended in two periods. The file is left out with its reason, and the
  rest are put on the clipboard (FR-169). A cut fails whole as before, since
  its originals are deleted once the paste is reported.
- `disk get` to a name in Casso Explorer's text form, such as
  `sample.text.Text.txt`, wrote the file's bytes. It converts as `--text` does,
  and a BASIC listing name as `--basic` does (FR-170).
- `disk put` didn't read the `._NAME` AppleDouble file beside a file, which
  `disk get` writes and Casso Explorer reads, so a resource fork and the ProDOS
  type were lost (FR-170). It reads them.

### 7e. Large volumes, resource forks and archives

| Step | Result |
|---|---|
| 1. Images | On an 800K and a 32 MB ProDOS image and an 800K Disk Copy 4.2 image made by CiderPress II, a folder made and a file copied in and out with `disk mkdir`, `put` and `get`; `cp2 test` passes each |
| 2. MAME's //c Plus | Passed 2026-11-13 in MAME 0.289's apple2cp, with the archive.org ROM set: an 800K image Casso made booted ProDOS, and CAT through a STARTUP program listed WALK/DEEP and HELLO. CAT's listing has `<NO DATE>` for each file (T754) |
| 3. Forks | A Teach file got from the archive with its `._NAME`, put on the 800K image, has the original's data fork, resource fork and type in `cp2 extract`, after the `disk put` fix. Finder information isn't in cp2's extraction, so it wasn't compared. `ResourceForkTests` covers the host name styles |
| 4. Archives | Every file of `test-files.sdk` against CiderPress II's extraction: `ArchiveTests`. Add to ShrinkIt archive and Make a ShrinkIt disk, on Release, wrote a `.shk` and an `.sdk` that pass `cp2 test`. NuLib2 isn't installed; `cp2 test` is used in place of `nulib2 t` |
| 5. An archive on an image in a ZIP | Failed: the ZIP and the image opened in place, and the archive on the image didn't, as `NOTES` or as `NOTES.SHK`. Passed 2026-11-14 after T759: NOTES on a ProDOS image opens in place and lists its records |

### 7f. CassoLink additions

Walked on the emulator targets by the Story 23 to 29 tasks; the results are in the
sections below. The step on the owner's //c left is under T580.

| Step | Result |
|---|---|
| 1. Block devices | AppleWin's hard disk and MAME's //c with a UniDisk 3.5: Block devices in other emulators (T574) and Block devices in MAME (T709) |
| 2. Raw capture | Each protected WOZ captured in an emulated //c and booted: `CassoLinkCaptureTests` (T579). Archon on the owner's //c took 18 minutes 47 seconds, over SC-055's 5 minutes: section 16 (T580, open) |
| 3. Virtual drives | SAVE to each drive on an emulated //c: `CassoLinkVirtualDriveTests` (T585). Passed on the owner's //c 2026-11-22 (SC-056): CAT of each drive, and TEST1 and TEST2 saved from BASIC.SYSTEM to drives 1 and 2 and found in their .po images |
| 4. Cassette disks | A 140K disk each way on an emulated ][+ and //e, and ADTPro's audio client: `CassoLinkCassetteTests` and `CassoLinkAdtProAudioTests` (T592) |
| 5. Tape recordings | Each format loaded and run in an emulated ][+ and read back: `TapeRecordingTests` (T597) |
| 6. Interfaces and the Apple /// | Story 28's emulator targets (T602) and section 18 (T606) |

### 7g. File systems and layouts

| Step | Result |
|---|---|
| 1. Each file system and layout | `PartitionTests`, `Dos32Tests`, `SosTests`, `RdosTests` and `LargeVolumeTests`, which change each writable one, run `cp2 test` and compare with CiderPress II's extraction; and the images of 7e |
| 2. GS/OS on a changed HFS image | Passed 2026-11-18, walked by the owner in GSplus 1.38.0: GS/OS 6.0.1 booted from a hard disk image with HFS.FST, and the Finder mounted `hfs800-plain.po`, an 800K HFS image Casso made. TeachTest opened in Teach, and Walk Folder:Notes opened through Teach's Open command, as the Finder doesn't open a text file in Teach. Notes read as Casso wrote it. The owner added a line to Notes, saved it and made a folder on the volume. Afterward `cp2 test` and `CassoCli disk test` found no problems, and Notes has both lines in plain ASCII with $0D line ends. Earlier walks: 2026-11-13 in MAME, the Finder mounted the image, but MAME took no typed keys. 2026-11-17, Teach drew Notes as boxes, because Casso wrote high-bit text with $8D line ends, fixed since |
| 3. Gutenberg | Passed 2026-11-17 in `GutenbergTests::ADocumentCassoWrites_OpensAndSavesInGutenberg`: Gutenberg, Jr. on a //e in Casso formats a data disk, opens a document Casso copied to it, adds to it and saves it, and the disk passes Casso's check |
| 4. A CF card | Passed 2026-11-14: a 2 GB CF card initialized with CFFA 2.0's layout, a 32 MB ProDOS image written to partition 1 and read back with the same SHA-256, after one administrator prompt (T620) |

### 7h. Tools

| Step | Result |
|---|---|
| 1. VisiCalc | Passed 2026-11-13: VisiCalc 1984 from archive.org booted in the Casso //e, and each sample sheet, loaded with /SL and recalculated with !, draws the values Casso's preview has in columns A to D. Row 1's `/GCC5` cell was drawn as ERROR in Casso, a column width the 80-column version saves at a cell; fixed |
| 2. The expanded preview | On Release: expanded on a hi-res picture, a step to the next file and back, and Escape back to the list with the selection as it was. `ExpandedPreview_StepsWithinHalfASecond` measures the steps |
| 3. Disk list and Find duplicates | `CollectionScaleTests` |
| 4. Tokenize and renumber | `GuestVisibleBasicToolsTests` and `BasicCorpusFixtureTests` |
| 5. Wizardry and Infocom | `GameDataTests`. Checked against the games in Casso 2026-11-14: `WizardryI_ACharacterMadeInTheGame_DecodesAsItsSheet` creates a fighter in Wizardry I and decodes the saved SCENARIO.DATA as the game's character sheet has it, and the Zork I tests boot the story to the room the decoded story opens in and decode a save made in the game |

### Findings left open

T751 to T759 were fixed 2026-11-14.

- Bold and italic runs overlap the text after them in an AppleWorks or Teach
  document's preview (T751).
- The Type column has `$50`, `$09`, `$B5`, `$08`, `$CA`, `$07` and `$E0` with no
  abbreviation (T752).
- A long Merlin line wraps to column 0 in the preview, under the label, not
  under the operand (T753).
- A new file has no date: a paste onto a Pascal volume, `disk put` on ProDOS,
  and a record of Add to ShrinkIt archive (T754).
- `disk list --recurse` runs a long path into the type column, with a blank
  line after it (T755).
- `disk put --type` takes only TXT, BIN, BAS, INT and SYS on ProDOS, and `--as`
  drops the type a host name has (T756).
- By `--text`'s help it writes Windows line endings; it writes LF, and the
  Pascal text conversion CRLF (T757).
- A right-drag out ends with File Explorer's menu, with no choice of the
  conversion or a raw copy; Copy as has both (T758).
- An archive on a disk image doesn't open in place, and a double-click opens
  Windows' Pick an app window (T759).
- A path typed into the address bar was lost three times under posted input,
  each time a "Pick an app" window or a burst of characters was involved, and
  Enter on a path that isn't there does nothing. Not seen with real typing.
- A short packed super hi-res picture previews with the missing part black,
  rather than failing.

## Thumbnails and the Full Send window on screen, 2026-11-14 (Stories 42 and 43)

Walked on x64 Debug in this worktree's Casso Explorer, Casso and CassoCli, on
copies of disk images in a scratch folder. Input was posted to the windows and
each result captured; a composited popup was captured from the screen. The
thumbnail cache is the user's, so nothing was cleared there.

| Step | Result |
|---|---|
| `CassoCli disk thumbnail <image> <picture>` | the picture in the icon view and the preview pane, marked as set by the user |
| `--out`, `--remove` with none set, no action, a file that isn't a picture | the PNG written, and each error as on the help page |
| A picture set from the command line while the folder is in view | the icon redrawn with no refresh, after the cache watcher below |
| Remove thumbnail on a disk image's menu | the item there for an image with a thumbnail; a picture the user set removed and the picture made by booting drawn again; a second Remove removes that one |
| Casso's "Save screenshot as disk 1's thumbnail" with a disk mounted | the screen, Arcticfox's title, as the image's thumbnail; byte-identical copies of the image have it too |
| A folder of eight images with no thumbnails | "Capturing thumbnails: 8" in the status bar, gone once all eight were booted |
| Options, General page | "Automatically create thumbnails for disk images by booting them headlessly and capturing the screen", checked; the Clear thumbnails button removed (owner) |
| The Full Send window with no session | the disks of the folder's manifest, newest first |
| A row's right-click | Open, Inspect disk image and Disk properties for a WOZ |
| A row's double-click | the Full Send folder in the window that opened it, the image selected and previewed with "Boots on the enhanced Apple //e" |
| The window moved, closed, Casso Explorer restarted | the window at the place it was moved to |

Found and fixed:

- A row whose image was renamed or deleted outside Casso Explorer went to the
  folder and selected nothing. A message with the file's name is drawn instead.
- A thumbnail set by Casso or CassoCli wasn't drawn until the list was filled
  again. Casso Explorer watches the cache folder for pictures the user sets and
  removes, and redraws the icons.
- The boot check read only main memory for an 80-column screen, so Apple
  Pascal's title came out as every other character. Both memory banks are read.
- Clear thumbnails deleted every `.json` in the cache folder, `given.json`
  among them. Only files that begin with an image's hash are cleared.

Found and left as is: the activity list's Copy is on its menu only while the
list has lines, and a click on the status bar's Full Send line works only with a session
in progress, so both have unit tests and no walk. Apple Pascal's boot disk
reported "did not boot" on the ][ plus once on 2026-11-14 at 10:55 and boots
on the enhanced //e in every run since, ten of ten in
`ImagesInAFolder_AreCheckedAsCassoExplorerChecksThem`; the cause wasn't found.

## Boot check over the captures of 2026-11-13 (T730, SC-072)

`ImagesInAFolder_AreProbed` booted each image saved from the owner's //c on
2026-11-13, on an emulated //c in a Debug build, with `CASSO_PROBE_IMAGES` set
to their folder. Each image took 4 to 10 seconds.

| Image | Result |
|---|---|
| Wizardry I | booted |
| Archon | booted |
| Arcticfox | booted |
| The Witness | booted |
| One-on-One, the images that boot | booted |
| One-on-One, the second bad capture | did not boot |

Casso Explorer boots each image a Full Send saves on the machines of FR-275 in
order: the model it was captured from, then the enhanced //e, then the ][ plus.
`BootCheckTests::TheMachines_BeginWithTheModelCapturedFrom` tests the order, and
the Wizardry I images of 2026-11-15 were checked that way after their Full Send.

## Full Send timing on an emulated //c (T707, T739, 2026-11-16)

Casso Explorer ran a Full Send against a Debug build of Casso emulating a //c,
with the CassoLink program on its drive 1. The images are in
`Downloads\Wizardry Full Send\Timing test`.

| Disk | Time left on screen | Time taken |
|---|---|---|
| DOS 3.3 System Master | 0:16 at 0:10, 0:26 in all | 0:28 |
| Archon as sectors, 496 unreadable | 0:29 at 0:22, 0:51 in all | 0:49 |
| Archon again, raw capture | 4:29 at 1:14, 4:35 at 3:00 | 5:43 |

A sector read's time left is within 2 seconds of the time taken, unreadable
sectors included. A raw capture's runs about 20% low: its raw phase read
"1:24 on the disk, 1:59 on the line", 3:23 in all, and took 4:54.

The boot check added 6 seconds to each sector image and 9 to the raw capture.
The check for a duplicate of an earlier image took 3 seconds. The raw capture
of Archon boots, and its sector image doesn't.

Found and fixed: Space on a likely copy-protected disk whose image didn't boot
read the whole disk as sectors again, 49 seconds, before its raw capture. The
raw capture now begins at once, with the first read's hash and counts.

Found and left as is: the Drive 2 row reads "No disk" until its drive is read,
whether or not a disk is in it, since the drive isn't checked before then. The
Apple's line read "Bad 0" while the window counted 1 disk with bad sectors.

The walk on the owner's //c remains for both tasks.


## A CFFA card on screen (T677, T772, 2026-11-20)

Walked on the 2 GB CF card in a USB reader, in a copy of Casso Explorer started
with `CASSO_PROFILE_DIR` set to a profile with no links, so no serial port was
opened. Input was posted to the window and checked by capture. Nothing was
written to the card.

| Step | Result |
|---|---|
| Casso Explorer started with the card in the reader | This PC lists "Storage card (H:, SCM CF USB3.0 CF SD, 1.9 GB)" and hides H:, after the fix below |
| The card opened | Casso Explorer's Administrator access prompt, then Windows' UAC prompt for Casso Storage Card Broker |
| The card | four 32 MB CFFA partitions: NEWDISK, CARD2, CARD3 and CARD4 |
| Partition 1 | the volume, 31.9 MB free, with the folder WALK |
| WALK | the folder DEEP and the 21-byte text file HELLO |
| Inspect disk image on partition 1 | "Block inspector - Partition 1: NEWDISK on SCM CF USB3.0 CF SD (1.9 GB)": block 0 is the ProDOS boot loader, with the volume bitmap, volume directory and WALK listed; 65,536 blocks, 25 used |

A card already in the reader when Casso Explorer started wasn't listed: since
the cards stopped being read every two seconds, they were read only when a
drive letter changed or Windows reported a device change. They are now read
once at the start.

The card's node in the tree had no expander after the card was opened: a tree
node read with nothing under it stayed that way when it was refreshed with
children to read. Now the node opens to the four partitions.

## A 13-sector disk on the owner's //c (T611, 2026-11-22)

CiderPress II's `3.2.1-master.d13` was written to a blank floppy in the //c's
drive 2 over CassoLink on COM3, and the disk booted DOS 3.2.1 through Apple's 13-sector boot utility (BOOT13), since the //c's ROM boots only 16-sector disks. Create image
from read it back as `DOS 3.2.1 Master.d13` in 0:45, with no sectors that
couldn't be read. The two files are byte-identical, 116,480 bytes each.

The program's bar stayed empty through the 13-sector read and write: those
requests didn't send the bar's percentages. They do now.

## Images opened from File Explorer in a temporary machine (T1414, 2026-11-25)

The developer build registered itself at startup and replaced its earlier
`--disk1` registration with `--launch "%1"`, the block types and `.d13`, and
the six `Casso.OpenOn` rows. Each image was opened from a copy, with the
window started minimized and not activated. Opening a type went through
`ShellExecuteEx` with the default verb, as a double-click does; an Open in
Casso on row ran the row's registered command. A launch was checked by its
process and its window title.

| Opened | Result |
|---|---|
| .dsk .do .po .woz .nib .nb2, default verb | "Apple //e Enhanced (temporary)" |
| .d13 .2mg .2img .hdv .dc .dc42 .image, default verb | Windows' "Pick an app" prompt, the first time each type is opened |
| 140K .dsk, each Open on row | every model, "(temporary)" |
| 800K .image, each Open on row | every model but the Apple ][, "(temporary)"; the Apple ][ refusal message |
| 32 MB .hdv, each Open on row | the ][, ][+, //e and //e Enhanced, "(temporary)"; a refusal message on the //c and //c Plus |

`CassoData\Machines` and `UserPrefs.json` were byte-identical before and
after the launches (SC-079).

Windows displays its app prompt the first time a type is opened after a
program registers it, and the user's answer is stored where a program can't
write it. The six types an earlier build registered had been opened before,
so only the new seven prompted.

Not checked here: the guest screen after each boot, Casso Explorer's Open on
rows on screen, and the package's submenu, which can only be checked in an installed package.

## Hex dump as a copy conversion (T1432, 2026-11-26)

The owner checked the hex dump conversion on screen in Casso Explorer.

Not checked here: the hex dump item on File Explorer's right-drag menu, as
the registered shell extension was an older build. The 033 gate wasn't run.

## Explorer speed in big folders (T1436 to T1441, 2026-11-27)

Checked on screen with the Debug x64 build of 2026-11-27 20:14, opened on the
Temp folder:

- The tree draws with Casso, This PC and the other fixed roots, and the pinned
  folders appear once the shell's read finishes (T1441).
- Under C: and AppData\Local, a folder has an expander only when it has a
  subfolder or a disk image: AMD, Google and NuGet have one; DiscCache,
  inetpub, gk and matplotlib don't (T1436).
- At startup the tree opens down to Temp, including folders whose check
  hadn't finished yet. The first build stopped at Users; the fix is in the same
  change.
- The list draws its rows and labels, and the toolbar's buttons are enabled
  for the selection (T1437, T1439).

Unit tests for each task pass.

Checked again with the Debug x64 build of 2026-11-27 23:35:

- In a scratch folder under Temp, a subfolder with a child folder has an
  expander and an empty one doesn't. With the parent open, a folder made in
  the empty one and the child deleted from the other swapped the expanders
  within 5 seconds. The first build left both expanders as they were, even
  after Refresh: the parent's subfolder names were the same, so the tree
  skipped reading it again. A closed subfolder whose modified time changed
  is now checked again; the fix is in the same change.
- The Screenshots folder, about 1,700 pictures and no subfolders, drew its
  thumbnails within 3 seconds of launch, and its tree row has no expander.

Not checked here: traces before and after, since WPR needs an elevated
prompt, and the 033 gate.

Not checked here: traces before and after, since WPR needs an elevated prompt;
the Screenshots folder; and the 033 gate.

## Second batch of reads at 10 cycles, before the part-turn count (T1461, 2026-11-27)

Counted from the saved reads of the "Karateka recapture 9 (D1)" capture
(drive 1, 2026-11-27, 19:20 to 19:57). The link log has one request and one
status line per read and no cycle count, so the delay of each read comes from
the reads file. The log has 671 read requests and the reads file has 660
reads, 188 at 8 cycles, 48 at 12 and 424 at 10.

| Whole tracks | Count |
|---|---|
| in the capture | 35 |
| with one batch of 8 reads at 10 cycles | 15 |
| with the second batch, 16 reads at 10 cycles | 19 |
| with no read at 10 cycles | 1 |

This capture was made before part turns were counted, so it is the "before"
number only. T1461 stays open: in a capture made with the current program,
far fewer tracks must take the second batch, about 2 by the replay.

## Choosing the machine an image opens in (T1531 to T1536, 2026-11-28)

Debug x64 build from this branch, launched with `--title`.

- `--prompt-for-machine` with an 800K ProDOS image opened the picker. The ][ row has the
  reason it can't boot the image, the ][+ and //c rows have "doesn't have a
  3.5-inch drive", and the //e, //e Enhanced and //c Plus rows have no
  warning. The last selected machine, the //e Enhanced, was selected.
- Selecting the ][+ changed the checkbox to "Use a temporary copy of your
  Apple ][+ with a 3.5-inch drive and controller in slot 7 and a language
  card added" and disabled Open. Checking it enabled Open. Open booted
  "Apple ][ plus (temporary)".
- `--open` with a 5.25-inch disk booted the saved //e Enhanced, without
  "(temporary)" in the title.
- `--open --machine Apple2c` with the 800K image opened the picker with the
  //c selected and the checkbox "Use a temporary copy of your Apple //c with
  a 3.5-inch drive on the disk port added".
- Casso Explorer's Casso submenu for a disk image lists "Open in Casso (Apple
  //e Enhanced)" and "Open in Casso...", and no Open on submenu.
- Found and fixed on screen: the warnings were laid out in the radio
  buttons' description area and were hard to read, and an early layout
  pass measured them at zero width, which asserted.

The owner checked File Explorer on 2026-11-29, with this build registered
from Casso Explorer's Options and Casso Explorer started outside Claude Code:

- Turning the Options checkbox on and off adds and removes the verbs in File
  Explorer at once, without restarting it.
- "Open in Casso..." is under Show more options and opens the picker.
- Double-clicking an image the saved machine takes boots it, and
  double-clicking one it can't take opens the picker with that machine
  selected.
- The picker's checks and Casso Explorer's two Casso submenu items pass.

The owner approved the picker's title, heading and buttons, and the help
lines once `--choose` was renamed `--prompt-for-machine`. Not checked: the
package's context menu.

## Raw capture with a stored turn on the owner's //c (T1458, T1462, T1449, T1461, 2026-11-28)

Karateka side A, the copy written as arcs on drive 1, captured on drive 2
of the owner's //c with program 118 and the capture module's build for a
free language card, version 17. The //c was started from the bootstrap with
no DOS, reported a free card, and was sent that build. The capture is
`T1449 Karateka D2 capture of D1 write.woz` in `Downloads`. Casso Explorer's
boot check booted it on the emulated //c.

| Capture | Program, module | Reads | Time | Seconds a read |
|---|---|---|---|---|
| Drive 2, 2026-11-27 | 115, 11 | 598 | 34 min | 3.17 median |
| Drive 1, 2026-11-28 | 116, 13 | 653 | 29.8 min | 2.67 median, 2.74 mean |
| Drive 2, 2026-11-28, this one | 118, 17 | 596 | 20.4 min | 2.05 mean |

From the link log, for a read of this capture: 0.99 s from the request to
the first packet (0.67 s before), 0.79 s from the first packet to the last
for a mean of 13.6 packets and a median of 7 (35 and 32 before), and 0.16 s
from the Status to the next request. The estimate from saved reads was 14.5
packets a read and about 21 minutes (research.md R77).

The reads are 53 pages. `RealReads_BuildAWoz` builds a WOZ from the saved
reads with 49 streams, 14 weak and none unstable, against 50, 18 and 1 for
the drive 1 capture of the same disk; its last check, track 0's first sector
as a standard sector, fails for both, as Karateka's track 0 is not a
standard track. `RealReads_PositionsThatReadATrack` has each track read from
two quarter tracks below its position to one above on drive 2.

Second batch of reads at 10 cycles (T1461), by whole track:

| Capture | One batch | Second batch | No read at 10 cycles |
|---|---|---|---|
| 2026-11-27, before part turns were counted | 15 | 19 | 1 |
| Drive 1, 2026-11-28 | 22 | 13 | 0 |
| Drive 2, 2026-11-28, this one | 27 | 7 | 1 |

The replay's estimate was about 2 tracks with the second batch; real
captures have 13 and 7.

### The build for a machine with no card (T1462)

The same disk in the same drive, captured with Casso Explorer's
`--link-ignore-card`, so the //c was sent capture module version 15, the
build for a ][ Plus. The capture is
`T1449 Karateka D2 capture of D1 (no LC use) write.woz` in `Downloads`, and
Casso Explorer's boot check booted it on the emulated //c.

| Capture | Program, module | Reads | Time | Seconds a read | Packets a read |
|---|---|---|---|---|---|
| Free card | 118, 17 | 596 | 20.4 min | 2.05 mean | 13.6 mean, 7 median |
| Card ignored | 118, 15 | 648 | 26.5 min | 2.45 mean | 29.9 mean, 27 median |

From the link log, for a read with the card ignored: 0.65 s from the request
to the first packet, 1.65 s from the first packet to the last, and 0.16 s
from the Status to the next request. The estimate from saved reads was about
28 minutes.

Each of the five captures of Karateka side A has the loader's marks: `D5 AA AA`
and `B7 AB AA` at 2.0, and `B5 AA AB` and `BC AB AB` at 2.5, each pair half a
turn apart as in the original (T1449).

## CassoLink from 3.5-inch drives in MAME (T1474, T1476, 2026-12-02)

MAME 0.289, through `scripts/EmuTargets/Mame.ps1`. The machines and their
3.5-inch drives:

| Machine | 3.5-inch drives in MAME | Run |
|---|---|---|
| //c Plus (`apple2cp`) | the internal drive, `flop3`; `flop4` isn't a SmartPort unit | yes |
| IIgs (`apple2gs`) | two drives on the built-in port, `flop3` and `flop4` | yes |
| //e with a UniDisk 3.5 card | MAME has no UniDisk 3.5 (Liron) card | no |
| //e with an Apple II 3.5" Disk Controller Card | `superdrive`, ROM 341-0438-A present | not yet |

`CassoLinkMame35Tests` (`CASSO_35_EMULATOR` = `iicplus` or `iigs`) puts
the 800K universal boot disk in the first 3.5-inch drive and an 800K
ProDOS volume in the second, with the 5.25-inch drives empty, at 9,600
baud:

- **//c Plus:** boots the disk from the internal drive and connects. List
  block devices returns `[s5 u1 1600 blocks]`. The drive, read through the
  link, is the boot disk byte for byte. Passed in 3 m 59 s.
- **IIgs:** boots the disk from the first 3.5-inch drive, dials the Wi-Fi
  modem connection and connects. List block devices returns `[s5 u1 1600
  blocks]` and `[s5 u2 1600 blocks 'DRIVETWO']`. `/DRIVETWO` lists
  HELLO, and the volume read through the link is the one mounted. Passed in
  3 m 6 s.

`CassoLinkBlockEmulatorTests` with `iicplus` (the universal disk from the
5.25-inch drive, the volume in the internal drive) also passed: 1,600
blocks in 199.3 s, 8.0 blocks a second.

**IIgs Full Send:** `AFullSend_EjectsEach35Disk_AndSendsTheOneInserted_OnAnAppleIIgs`
boots the universal disk from `flop3` with an 800K volume in `flop4` and
the 5.25-inch drives empty. The Full Send sends both 3.5-inch disks and
ejects each one. A MAME Lua script then loads a third 800K volume into
`flop4`, and the Full Send sends it on its insert. Passed in 10 m 22 s.

Two hangs on MAME's empty 5.25-inch drive came first, at "D1: Checking".
That drive doesn't return nibbles, and real hardware and Casso's drive
always do. The address field search waited forever for the first one,
and so did the raw read that follows a track with no sectors. The program
now waits about 0.1 seconds for any nibble before either one, and D1's row
is "Unformatted, or no disk". The wait is outside the read loops: a first
try at counting inside the search loop slowed each poll to 11 cycles,
missed nibbles, and failed the Disk II read tests with sector not found.

On the owner's //c (2026-12-03, the Casso Explorer build of 01:17:58, the
CassoLink boot disk ejected after the connect): after Space with both drives
empty, each drive's row was "Unformatted, or no disk". DOS Master
was sent, and sent again as a duplicate.

The owner's Full Sends of copy-protected disks the same evening (T707), in
`Downloads\Casso Full Send`: Archon D2, Ultima IV disk A, Wizardry I disk A,
DOS 3.2.1 Master and Karateka were each captured raw, and each booted. The
folder's images match the rows of `manifest.fullsend`. Each time left was
close to the time taken, by the owner's check.

The //c Plus and the //e with the Apple II 3.5" Disk Controller Card
(2026-12-03, MAME 0.289, 9600 baud):

- //c Plus: a Full Send of the internal drive's disk passed in 7 m 41 s.
  The disk was ejected and sent, and a second disk was put in the drive and
  sent. Each image matches its disk byte for byte.
- //e (`Mame.ps1 -Target IIeSuperDrive`): the card is in slot 7, so the //e
  boots it first, and a Super Serial Card is in slot 2. MAME numbers drives
  in slot order, so the card's drives are flop3 and flop4. The universal disk
  booted, and List block devices listed both drives in slot 7 (2 m 52 s).
  A Full Send of both drives and a third disk put in after the eject passed
  in 9 m 38 s. Each image matches its disk byte for byte.

MAME's "superdrive" is Apple's 3.5-inch controller card, not the UniDisk 3.5
Liron card, so the Liron card isn't tested in MAME.
The //c Plus's accelerator (2026-12-04): CassoLink counts its waits in
cycles, and at 4 MHz each is a quarter as long. The accelerator slows the
machine for port 2, slot 2, and not for port 1. The shim's startup part now
turns the accelerator off on a //c Plus and slows a IIgs (shim version 13,
program version 123), and the program turns it on again at exit when it was
on. On Casso's //c Plus, port 2: the bootstrap, file operations and both
Full Sends pass. Not tested: port 1, and a real //c Plus.
Not done: the IIgs's time with and without T1473.

## IIgs pictures and the resource fork (T1430, T1431, T1552, 2026-12-02)

The owner checked these on screen in Casso Explorer: the Beagle Clip Art
PICTs, `PICTURE` and `PACKED` on `QuickDraw.po`, Draw Plus's
`DRAWTOOLS:SCREEN`, and View as Resource fork.

The 033 gate passed: the full unit suite except Harte, 11,181 of 11,181, and
`scripts/CheckStyle.ps1 -Mode Tree`.

## Opening images in Casso from Casso Explorer (T1414, 2026-12-02)

The owner opened a 140K ProDOS disk, an 800K disk and a 32 MB hard disk
image with Open in Casso (the last machine) and Open in Casso... (the
machine picker), and checked each guest screen.

Fixed during the check:

- A 48K ][ or ][+ now takes any image only in a temporary copy with a
  language card. A 140K ProDOS disk stopped at "REQUIRES 64K" before.
- An 800K image opened on a saved ][+ mounts on the UniDisk 3.5 of the
  slot 5 card. The drive came up empty before.
- The reason a picker row's machine fails to load, such as a missing ROM,
  appears in the row.
- Once "Use a temporary copy" is checked, the selected machine's warning
  becomes an info note listing what the copy adds.
- Hard disks are silent.

Not checked here: the package's submenu, which can only be checked in an
installed package.


## CP/M disks, boot checks and new files in a receiving folder (T1421, 2026-12-02)

The owner checked T1416 to T1420 on screen in Casso Explorer, one step at
a time.

- T1416: Unknown (CP-M).woz, whose directory has invalid entries, lists as
  CP/M.
- T1417: the preview pane and the disk inspector report CP/M damage the
  way they report DOS 3.3 and ProDOS damage. Compared against a DOS 3.3
  and a ProDOS disk with sectors in use but marked free, and against a
  CP/M disk with a missing extent, whose file is marked incomplete.
- T1418 and T1419: the boot checks count a CP/M loader that stops at the
  Z-80 card check as booted, and the //c "Check disk drive" screen as not
  bootable.
- T1420: a file copied into the Full Send receiving folder is marked new.

Fixed during the check:

- The free space and the directory damage appear in full in the status bar.
  The text was cut off before.
- A CP/M disk Casso Explorer opens read-only has a notice in the preview
  infobar, the disk inspector banner and the status bar, in yellow. Its sectors
  can be changed in the disk inspector.
- Paste, the other commands that write and drops are disabled in a
  read-only disk. A paste failed with error 0x80070013 before.
- The disk inspector's reason that Repair isn't available ends in "can be
  automatically repaired".

## Full Send on the owner's //c (T707, 2026-12-02 to 2026-12-03)

The owner ran Full Send on the //c over CassoLink, with a DOS 3.3 disk, the
same disk again, and Archon. The images are in `Downloads\Casso Full Send\CPM`.

| Disk | Drive | Result | Time taken |
|---|---|---|---|
| DOS 3.3 disk, 0014 | D1 | 0 unreadable sectors, boots, file system OK | 1:37 |
| The same disk again | D1 | Reported as a match of 0014.woz, with the choice to send it anyway | 0:00 |
| Archon, 0015 to 0019 | D2 | Raw captures that don't boot | 32:59 to 37:31 |
| Archon, 0020 | D1 | Raw capture that boots | 34:34 |
| Archon, 0021 | D2 | Raw capture that boots | 35:10 |
| Music+Archon, 0022 | D1 | Raw capture that boots | 34:49 |

Each Archon capture is 642 to 666 reads, 16 at 10 cycles and 3 others on most
tracks: about 12 minutes of stepping and reading and about 19 minutes of
sending at 4.0 to 4.1 KB/s.

Found and fixed: the 10-cycle reads a //c takes to count zero bits also counted
when the reads were aligned, voted on and checked for weak bytes. On Archon's
protected tracks those reads differ from the 8- and 12-cycle reads, so the
tracks filled with random bits and 0015 to 0018 didn't boot. Rebuilt with the
fix, 0016, 0017 and 0018 boot in Casso's //c.

Found and left as is: 0019, from D2, doesn't boot even from the 8- and
12-cycle reads alone. Its three reads of tracks 4, 14, 30 and 32 disagree, and
those tracks have random bits. 0021, from the same drive, boots, so one pass
in five read those tracks badly. Three reads of a track can't outvote a pass
like that.

Found, not fixed yet: a raw capture on a //c takes about 35 minutes, against
about 7 before the 10-cycle reads. After Casso Explorer was restarted, a
stale "Ready" from the //c led to a speed change the //c didn't answer, and
the link took 34 seconds to connect. Renaming captures of the same disk can
move a name to another capture, since their manifest rows have the same hash.

Time left on screen for 0022: 4 to 5 minutes at track 0 of the raw capture,
then 3:30 taken and 31:06 left at track 1, 34:36 in all, against 34:49. The
estimate at track 0 counts only the whole reads (T1557). From track 1 it is
within 1%; on an emulated //c on 2026-11-16 it was about 20% low.

0022 is a second Archon disk with data on tracks 5 and 6, which the first has
blank. Its tracks are about 0.7% longer, so it was written on a slower drive.
On the other tracks, 88% to 90% of 0020's 16-byte stretches are found in
0022, the same as between 0020 and 0021, two reads of one disk.

## Plain tracks and 13-sector sends on the owner's //c (T1555, T1563, T1564, 2026-12-03)

The owner ran raw captures and Full Send on the //c with a build that captures
a plain track from its 3 whole reads. The images are in
`Downloads\Casso Full Send`.

| Disk | Result | Time taken |
|---|---|---|
| Archon (Karateka disk), D2 | Plain tracks, the game runs | 7 min |
| Wizardry I boot disk | Plain tracks, boots to the animated title | 14 min |
| Ultima IV boot disk | No plain tracks, 19 reads a track, boots to the title | 41:27 |
| DOS 3.2.1 master, raw | Boots | 21:53 |
| DOS 3.2.1 master, Full Send | Sent by sectors as a .d13, boots on the ][+ with a 13-sector Disk II | 0:44 |

Archon took about 35 minutes before plain tracks. The boot check of a sent
image no longer ends in "Link lost" on the Apple (T1563).

Found and left as is:

- Ultima IV can't be captured from 3 reads. Its address fields have no DE AA
  epilog, and its loader reads the zero bits in the junk after each one. An
  image whose zero bits were estimated from 3 reads stopped at the copyright
  screen; with the zero bits from the 19 reads, it booted.
- Stopping the timing reads early isn't worth it. Tracks settle after 6 to 8
  reads, and each stop rule we tested ended wrong on 5 to 10 of 35 tracks.
- Archon tracks 5 and 6 are unformatted, so they aren't in the image.
- Ultima III has gaps with 1 or 2 sync bytes in some reads, so loosening the
  plain test from 4 sync bytes to 3 makes only 1 of 35 tracks plain. The
  test stays at 4. Its player disk reads only track 0 before the prompt for the
  master disk, so a boot exercises nothing past track 0.

Found and fixed: a .d13 with no boot sector was judged to boot, since the
13-sector ROM prints ERR and runs through zeroed memory in a loop too wide
for the stuck-loop check.

Link speed (T1558): the //c's port is at its 115,200 baud maximum, about
11 KB/s, and a raw capture sends at 3.3 to 4.6 KB/s. The Apple encodes each
read before sending it, and that is about 60% of the sending time. The
options are in [#198](https://github.com/relmer/Casso/issues/198).

## Block inspector redesign, unit tests only (2026-11-30)

Debug x64 build from this branch. Only the unit tests have run; nothing in
this section has been checked on screen, and the owner's look is pending.

- The layout around the map:
  - `BlockInspectorLayoutTests`: the map column, the tabs, the strip and the
    block area are placed for each window size, with and without a
    comparison or a card.
  - `BlockPanelSplittersTests`: the splitters move, are clamped, and are saved.
  - `BlockContentsTests`: the Contents tree for a card, a volume, system
    areas, directories, files and a file's parts, built when first drawn,
    with search over the volume.
  - `BlockIssuesViewTests`: the findings as rows, with Repair.
  - `BlockImageTabsTests`: the A and B tabs and the partition bar's segments.
  - `BlockCellColorsTests`: the map's coloring by kind of difference.
  - `BlockSelectionHistoryTests`: Back and Forward over the one selection.
  - `BlockInspectorPanelTests`: the panel's selection between the map,
    Contents and the block area.
- The block area while comparing:
  - `BlockCompareRowsTests`: hex rows that match are drawn once, and rows
    that differ are drawn A over B with the differing bytes marked.
  - `BlockInspectorPanelTests`: the fields' A and B columns, the header line
    with both block numbers, and Ctrl+C in a B row.
- The comparison by file:
  - `FileBlockListTests`: a file's blocks in file order by fork, with sparse
    blocks, for ProDOS, Pascal and HFS.
  - `VolumeComparisonTests`: files matched by path, contents fork by fork,
    entries field by field, the Dates and Location options, volume
    structures, free space, and an unrecognized volume compared block by
    block.
- The Differences tab:
  - `BlockDifferenceTests`: the tree's rows, pills, stepping, the position
    text and the totals.
  - `BlockCommandSetTests`: Previous, Next, Alt+P and Alt+N.
  - `BlockInspectorPanelTests`: a new comparison selects the Differences tab
    and its first row.
- The file strip:
  - `BlockStripCellsTests`: a seedling, a tree file with its index blocks
    first, a sparse block, two forks with a gap, two images aligned by each
    block's number in the file and drawn A over B whichever image is active,
    more blocks than cells, and the hit test.
  - `BlockCounterpartTests`: B's block for the same layout, for a file at
    other blocks, for a block past the other file's end, and for a file only
    in one image.

## Block inspector layouts per mode (2026-12-03)

Debug x64 build from `claude/block-inspector-redesign-5c9221`. Checked by
unit tests and by the owner on screen.

- `BlockContentsTests`: a click on a row's chevron opens it, and the left
  column is as wide as the Contents list.
- The block, inspector and prefs tests, among them the saved shares for one
  image and for a comparison.
- On screen: the maximize and restore when a comparison starts and ends,
  the three-row floor on a restored layout, the fitted columns, the
  chevrons and the Issues count.
