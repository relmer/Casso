#pragma once

// Resource IDs for Casso

// Menu IDs
#define IDM_FILE_OPEN               40001
#define IDM_FILE_RECENT             40002
#define IDM_FILE_EXIT               40003

//  Save the whole machine to a file, and load one back. As WM_COMMAND each
//  opens its file dialog; posted to the CPU thread with the chosen path as
//  the payload, each does the work there. Outside the File span above, so
//  routed one by one.
#define IDM_FILE_SAVE_STATE         40190
#define IDM_FILE_LOAD_STATE         40191

//  Posted to the CPU thread only, with a tokenized Applesoft program as the
//  payload's bytes: a BASIC listing dropped on the emulator window.
#define IDM_BASIC_LOAD              40192

#define IDM_EDIT_COPY_TEXT          40005
#define IDM_EDIT_COPY_SCREENSHOT    40006
#define IDM_EDIT_PASTE              40007

#define IDM_MACHINE_RESET_KEY       40008  // the Reset key without Control

//  Cold-starts the software without a power cycle: memory, the cards and the
//  inserted disks stay. MachineHost::Reboot contains the steps for each model.
#define IDM_MACHINE_REBOOT          40009
#define IDM_MACHINE_RESET           40010
#define IDM_MACHINE_POWERCYCLE      40011
#define IDM_MACHINE_PAUSE           40012
#define IDM_MACHINE_STEP            40013
#define IDM_MACHINE_SPEED_1X        40014
#define IDM_MACHINE_SPEED_2X        40015
#define IDM_MACHINE_SPEED_MAX       40016
#define IDM_MACHINE_INFO            40017
#define IDM_MACHINE_ARROWS_JOYSTICK 40018
#define IDM_MACHINE_ARROWS_PADDLE   40019


#define IDM_DISK_INSERT1            40020
#define IDM_DISK_INSERT2            40021
#define IDM_DISK_EJECT1             40022
#define IDM_DISK_EJECT2             40023
#define IDM_DISK_WRITEMODE_BUFFER   40024
#define IDM_DISK_WRITEMODE_COW      40025
#define IDM_DISK_WRITEPROTECT1      40026
#define IDM_DISK_WRITEPROTECT2      40027

// Per-drive image write-protect toggle (the WOZ INFO flag / the host
// file's read-only attribute), distinct from the per-drive USER
// write-protect preference above.
#define IDM_DISK_WP1                40028
#define IDM_DISK_WP2                40029

// Build a salvaged copy of a damaged image. Offered only for a disk that is
// both damaged and ordinarily formatted -- see DiskSalvager::AssessSalvage.
#define IDM_DISK_SALVAGE1           40070
#define IDM_DISK_SALVAGE2           40071

//  Writing the salvaged copy the user confirmed: "<drive> <mediaId> <path>".
//  Posted to the CPU queue by the salvage dialog and never sent as WM_COMMAND.
#define IDM_DISK_SALVAGE_WRITE      40403

// Start the disk browser beside this executable.
#define IDM_DISK_OPEN_CASSO_EXPLORER       40089

// Connect a serial port, a //c's port or a Super Serial Card's slot, to its
// device while the machine runs. Payload: "<port>:<device>", such as
// "2:tcp:6502", then a tab and the host file for a card's file attachment.
// An empty device loops back a //c's port and empties a card's connector.
#define IDM_SERIAL_CONNECT                 40193

// Attach the ImageWriter II to the parallel card in a slot, or take it off,
// while the machine runs. Payload: "<slot>:1" or "<slot>:0".
#define IDM_PRINTER_PARALLEL               40401

//  Answering the question raised when a mounted image changed outside Casso.
//  The answer is chosen on the UI thread and carried out on the thread that
//  owns disk writes, so it travels as a command like every other mount-path
//  action. The payload carries the bay and the chosen answer. It is never
//  sent as WM_COMMAND, so its value is outside the Disk range OnCommand checks.
#define IDM_DISK_RESOLVE_CHANGE     40074
#define IDM_VIEW_CONTROLLER_SETTINGS 40075  // Machine configuration, opened on the Controllers tab

//  Debugger work for the CPU thread. Neither is sent as WM_COMMAND: they are
//  posted to the CPU queue so a debugger command and a user pause run on the
//  thread that owns the machine, and never race it.
//
//  IDM_DEBUG_COMMAND carries one command line and the id of the client its
//  reply goes back to (see DebugCommandPayload). IDM_DEBUG_PAUSE_CHANGED is
//  queued with the call that passes the debugger whether the user paused
//  the machine or resumed it.
#define IDM_DEBUG_COMMAND           40155
#define IDM_DEBUG_PAUSE_CHANGED     40156

//  The debugger window, opened from the Debug menu. Opening it opens the
//  debug channel; closing it closes the channel. IDM_DEBUG_OPEN, _CLOSE, _PAUSE
//  and _VIEW are the window's requests to the CPU thread. _CLOSE and _VIEW are
//  queued with the call the CPU thread makes on the debugger (DebugCall), so
//  they have no payload.
#define IDM_VIEW_DEBUGGER           40150
#define IDM_DEBUG_OPEN              40151
#define IDM_DEBUG_CLOSE             40152
#define IDM_DEBUG_PAUSE             40153
#define IDM_DEBUG_VIEW              40154

//  A control's action in the debugger window, run directly on the CPU thread.
//  The actions wait in a queue on the shell, so the command carries no payload.
#define IDM_DEBUG_ACTION            40158

//  Power-cycles the machine with the debugger window open, so the call stack
//  is recorded from the first instruction the machine runs.
#define IDM_DEBUG_RESTART           40157

//  A reverse execution command for the CPU thread, queued with its call.
#define IDM_DEBUG_REVERSE           40180

//  Tools > Options' reverse execution settings for the CPU thread, queued
//  with their call.
#define IDM_DEBUG_REVERSE_OPTIONS   40181

//  Behind live, the yes to discarding the recorded history after where the
//  machine stands, sent ahead of the change that asked for it.
#define IDM_DEBUG_DIVERGE           40182

#define IDM_VIEW_COLOR              40030
#define IDM_VIEW_GREEN              40031
#define IDM_VIEW_AMBER              40032
#define IDM_VIEW_WHITE              40033
#define IDM_VIEW_FULLSCREEN         40034
#define IDM_VIEW_CRT_SHADER         40035
#define IDM_VIEW_RESET_SIZE         40036
#define IDM_VIEW_INPUT_LOG          40037
#define IDM_VIEW_DISK2_LOG          40038
#define IDM_VIEW_SETTINGS           40039  // Consolidated settings panel

#define IDM_AUDIO_DRIVE_ENABLE      40050
#define IDM_AUDIO_DRIVE_DISABLE     40051
#define IDM_AUDIO_DRIVE_MECHANISM   40052
#define IDM_AUDIO_DRIVE_VOLUMES     40053
#define IDM_AUDIO_DRIVE_PAN         40054
#define IDM_AUDIO_DRIVE_TEST        40055

// //c optional external drive: show / hide the second drive-mount widget.
// A per-machine UI pref ($cassoUiPrefs.externalDriveConnected), not a
// hardware-enable, so toggling it never forces a machine reset.
#define IDM_DRIVE_EXTERNAL_CONNECT    40056
#define IDM_DRIVE_EXTERNAL_DISCONNECT 40057

// //c mouse peripheral: connect / disconnect the mouse from the DB-9 port
// A per-machine UI pref like the external drive; the IOU stays
// (built-in silicon) but a disconnected mouse gets no host input and the
// Pointer mapping hides Mouse. Default connected.
#define IDM_MOUSE_CONNECT             40058
#define IDM_MOUSE_DISCONNECT          40059

// 40076 and 40077 were IDM_GAMEPORT_ADAPTER_NONE and _JOYPORT (removed: the
// Joyport is on while a player's mode puts that player in one of its jacks).

// Cassette tape deck. Insert, New and Eject start on the UI thread; the deck
// commands run on the CPU thread.
#define IDM_TAPE_INSERT             40078
#define IDM_TAPE_NEW                40079
#define IDM_TAPE_EJECT              40080
#define IDM_TAPE_PLAY               40081
#define IDM_TAPE_STOP               40082
#define IDM_TAPE_REWIND             40083
#define IDM_TAPE_RECORD             40084
#define IDM_TAPE_SEEK               40085
#define IDM_TAPE_FASTFORWARD        40086

// Connect or disconnect a storage device -- the second drive and the
// cassette recorder -- from the Storage menu or a device's right-click menu.
// Live: neither needs a reset, and each is saved with the machine.
#define IDM_STORAGE_DRIVE2          40087
#define IDM_STORAGE_RECORDER        40088
#define IDM_DISK_INSPECT1           40194
#define IDM_DISK_INSPECT2           40195
#define IDM_DISK_THUMBNAIL1         40510  // the screen as the mounted image's thumbnail
#define IDM_DISK_THUMBNAIL2         40511
#define IDM_DISK_INSPECTOR_SERVICE  40196  // internal: the CPU thread answers the disk inspector's requests
#define IDM_SSC_SWITCHES            40400  // Settings: the Super Serial Card's DIP switches

// The update installer's return to the live end before it saves the disks.
// The payload is the request's serial (DeploySave::FormatSerial).
#define IDM_DEPLOY_GO_LIVE          40402

// Apply the Uthernet II's LAN access and port forwards to the running card.
// The payload is the card's settings as JSON.
#define IDM_NETWORK_CONFIGURE       40300

// 40060 was IDM_PRINTER_EJECT (removed: delivery destination is now chosen
// per action via the preview's Print / Save buttons, not a File-menu Eject).
#define IDM_PRINTER_DISCARD         40061
#define IDM_PRINTER_COPY            40062
#define IDM_PRINTER_PREVIEW         40063
#define IDM_PRINTER_PRINT           40064
#define IDM_PRINTER_SAVEAS          40065

// Posted back by the modern (async) print session's completion callback so
// result dialogs run on the UI thread (DCR-1). Not menu items.
#define IDM_PRINTER_MODERN_SENT     40066
#define IDM_PRINTER_MODERN_FAILED   40067
#define IDM_VIEW_DRIVE_STRIP        40068  // Fullscreen drive overlay strip toggle
#define IDM_DEBUG_SAVE_TRACE        40069  // Write the --trace ring to the desktop


// Frames per second over the picture. On by default in a debug build and
// off in a release one, and remembered either way once toggled.
#define IDM_VIEW_FRAME_RATE         40072

// The scene orbit, zoom and pan across the middle of the picture, so a
// screenshot carries the pose it was taken from. Same default rule.
#define IDM_VIEW_SCENE_VIEW         40073

// Collapse the drives off the bottom edge until the pointer comes near it.
#define IDM_FLOPPY35_INSERT         40496
#define IDM_FLOPPY35_EJECT          40497
#define IDM_HARDDISK_ATTACH         40494
#define IDM_VIEW_FLOPPIES_ON_DESK   40498
#define IDM_VIEW_HARD_DISKS_ON_DESK 40499
#define IDM_VIEW_FLOPPY_PAIR_BESIDE 40495

// Taken from a separate block: open branches use the 40089-40499 range.
#define IDM_VIEW_AUTOHIDE_DRIVES    40500

// Attach an Apple 3.5 Drive or a 5.25-inch drive to the //c Plus's disk port.
// The chain is rebuilt, so the machine restarts.
#define IDM_STORAGE_ATTACH_APPLE35  40501
#define IDM_STORAGE_ATTACH_FLOPPY   40502

// The cassette recorder's place with the desk scene: the desk or the drive dock.
#define IDM_VIEW_RECORDER_ON_DESK   40503

// Grow or shrink the window in 10% steps, keeping its aspect ratio.
#define IDM_VIEW_ZOOM_IN            40504
#define IDM_VIEW_ZOOM_OUT           40505

// The status bar along the bottom of the window.
#define IDM_VIEW_STATUS_BAR         40506

// Machine configuration, opened on the CRT effects tab.
#define IDM_VIEW_CRT_SETTINGS       40507

// Show or hide the desk scene's monitor frame and the //c's switch bar.
#define IDM_VIEW_MONITOR_FRAME      40508
#define IDM_VIEW_SWITCH_BAR         40509

// Show or hide the Apple /// itself on the desk. Taken from a separate block
// above every open branch's ids.
#define IDM_VIEW_APPLE3_CASE        40650

// The //c Plus's second 5.25-inch drive on its disk port, slot 6 drive 2.
// Taken from a separate block above every open branch's ids.
#define IDM_DISK_INSERT3            40600
#define IDM_DISK_EJECT3             40601
#define IDM_DISK_WP3                40602
#define IDM_DISK_SALVAGE3           40603
#define IDM_DISK_INSPECT3           40604
#define IDM_DISK_THUMBNAIL3         40605

// The Apple ///'s drive 4, and the write-protect preference for drives 3 and
// 4. Posted to the CPU thread, the drive 3 commands address Disk II drive 3.
#define IDM_DISK_INSERT4            40606
#define IDM_DISK_EJECT4             40607
#define IDM_DISK_WP4                40608
#define IDM_DISK_SALVAGE4           40609
#define IDM_DISK_INSPECT4           40610
#define IDM_DISK_THUMBNAIL4         40611
#define IDM_DISK_WRITEPROTECT3      40612
#define IDM_DISK_WRITEPROTECT4      40613

// Set a floppy drive's real speed mark on the CPU thread. Not a menu row.
// The payload is "medium slot drive 0|1".
#define IDM_FLOPPY_REALSPEED        40614

// Save a hard disk or 3.5-inch disk whose image is in memory to a new file, on
// the CPU thread. Not a menu row. The payload is "0|1 slot drive path", with 1
// for a hard disk.
#define IDM_HARDDISK_SAVE_AS        40630

// The answer to the prompt about a hard disk or 3.5-inch disk whose file
// changed outside Casso, on the CPU thread. Not a menu row. The
// payload is "0|1 slot drive action path", with 1 for a hard disk, action a
// ChangeAction, and the changed file's path.
#define IDM_DISK_RESOLVE_SAVED      40631

// Save a disk whose later changes are in no file to the file the user picked,
// on the CPU thread. Not a menu row. The payload is "id path", with
// RestoredImage::lostId. With no path, the user closed its infobar, and the
// changes are dropped.
#define IDM_DISK_SAVE_LOST          40632

// Start once from a slot, given as the payload, when the machine next stops
// in slot 6's ROM or at the monitor's prompt, as C600G does.
#define IDM_START_FROM_SLOT_ONCE    40620

// The Machine configuration window. Taken from a separate block above every
// open branch's ids.
#define IDM_MACHINE_CONFIGURATION   40660

#define IDM_HELP_KEYMAP             40040
#define IDM_HELP_CHECK_UPDATES      40041
#define IDM_HELP_ABOUT              40042

// Application icons. Windows uses the icon with the lowest numerical
// resource ID as the EXE's shell icon, so the default app icon
// (plain silhouette — most legible at small sizes) gets the lowest
// ID. The remaining icons are embedded for completeness so callers
// can switch via LoadIcon.
#define IDI_CASSO_SILHOUETTE        102
#define IDI_CASSO_SILHOUETTE_ACCENT 103
#define IDI_CASSO_SILHOUETTE_RAINBOW 104
#define IDI_CASSO_FLAT_COLOR_HEAD   105
#define IDI_CASSO_PHOTOREAL         106
#define IDI_CASSO                   IDI_CASSO_SILHOUETTE
// CassoExplorer, the disk-image browser: its application icon, the lowest icon id
// in its own module, and the cassowary picture its About box shows.
#define IDI_CASSO_EXPLORER                 107
#define IDR_CASSO_EXPLORER_PICTURE_PNG     600
// A disk image's icon in File Explorer, once the user registers Casso for it.
#define IDI_DISK_IMAGE                     108
// An Applesoft BASIC file's icon inside a disk image: an Apple II monitor.
#define IDI_APPLESOFT_FILE                 109
#define IDI_APPLE_MACHINE                  110
#define IDI_APPLE_MACHINE_OFFLINE          111
// A partition's icon in the trees and lists, for dark and light surfaces.
#define IDI_PARTITION_DARK                 112
#define IDI_PARTITION_LIGHT                113
// A tape recording's icon in the trees and lists: a compact cassette.
#define IDI_TAPE_IMAGE                     114
#define IDI_DISK_READS                     115
#define IDR_CASSO_EXPLORER_CASSOWARY_PNG   603

// Embedded default machine configs (RCDATA) — extracted to disk on
// first run when the user has no Machines/ folder.
#define IDR_MACHINE_APPLE2          200
#define IDR_MACHINE_APPLE2PLUS      201
#define IDR_MACHINE_APPLE2E         202
#define IDR_MACHINE_APPLE2C         203
#define IDR_MACHINE_APPLE2E_ENHANCED 204
#define IDR_MACHINE_APPLE2C_PLUS    205
#define IDR_MACHINE_APPLE2E_GS      206
#define IDR_MACHINE_APPLE3          207
#define IDR_MACHINE_APPLE3_PLUS     208

// Embedded built-in theme files (RCDATA). Per spec 007-ui-overhaul
// The three built-in themes are extracted to
// <assetBase>/Themes/<Name>/ by AssetBootstrap::EnsureThemes on
// first run + upgrade. Resource IDs are blocked per theme so the
// asset bootstrap can iterate them via a single table.
//
//   Skeuomorphic:   300..319
//   DarkModern:     320..339
//   RetroTerminal:  340..359
//   Phosphor:       370..389
#define IDR_THEME_SKEUO_THEME_JSON          300

#define IDR_THEME_DARK_THEME_JSON           320

#define IDR_THEME_RETRO_THEME_JSON          340

#define IDR_THEME_PHOSPHOR_THEME_JSON       370
#define IDR_THEME_PHOSPHOR_FONT_TTF         380
#define IDR_THEME_PHOSPHOR_FONT_OFL         381

// Casso's own symbol font: the open and closed Apple keycap glyphs at
// U+E000 / U+E001. Unlike the theme fonts above it is never extracted to
// disk -- AssetBootstrap::RegisterSymbolFont hands the bytes straight to
// DirectWrite, since chrome that names a key must render whether or not the
// asset directory survived. Built from Assets/Apple by
// scripts/GenSymbolFont.py.
#define IDR_FONT_SYMBOLS                    360

// Embedded 3D model of the ImageWriter II for the printer window's scene
// (Printer3DScene), generated by scripts/modelgen/cad_imagewriter2.py. See
// Resources/Models/ImageWriterII/.
#define IDR_MODEL_IMAGEWRITER_MESH           400

// Embedded 3D models for the desk scene (generated by scripts/modelgen/,
// same OBJ+MTL dialect). See Resources/Models/.
// Paired by machine: the //e and ][+ wear the beige Monitor II over Disk II
// drives, the //c the platinum Monitor //c over its matching 5.25 drives.
// Mixing the two families is the thing that reads wrong -- a //c monitor
// over //e drives is two different eras of Apple industrial design stacked.
#define IDR_MODEL_MONITOR2C_MESH             402
#define IDR_MODEL_DISKII_MESH                404
#define IDR_MODEL_MONITOR2_MESH              406
#define IDR_MODEL_DISK2C_MESH                408
#define IDR_MODEL_DUODISK_MESH               410
#define IDR_MODEL_CASSETTE_RECORDER_MESH     412
#define IDR_MODEL_HARDDISK20SC_MESH          414
#define IDR_MODEL_PROFILE_MESH               416
#define IDR_MODEL_UNIDISK35_MESH             418
#define IDR_MODEL_APPLE35_MESH               420
#define IDR_MODEL_SIDER_MESH                 422
#define IDR_MODEL_DISK3_MESH                 424
#define IDR_MODEL_APPLE3_MESH                426
#define IDR_MODEL_APPLE3_SWITCH_MESH         428
#define IDR_MODEL_MONITOR3_MESH              430
#define IDR_MODEL_APPLE3_PROFILE_CARD_MESH   432

// Embedded ImageWriter II mechanical sound set (extracted to
// %LOCALAPPDATA%\Casso\ImageWriter II Sounds\ by EnsureImageWriterSounds).
// Recorded from a real machine by Scott Lawrence; CC BY 4.0 (BleuLlama
// ImageWriterIISimulator). See Assets/ImageWriter II Sounds/ATTRIBUTION.txt.
#define IDR_SOUND_PRINT_DRAFT               500
#define IDR_SOUND_PRINT_MEDIUM              501
#define IDR_SOUND_PRINT_NLQ                 502
#define IDR_SOUND_LINE_FEED_1               503
#define IDR_SOUND_LINE_FEED_2               504
#define IDR_SOUND_LINE_FEED_3               505
#define IDR_SOUND_PAGE_FEED_SHORT           506
#define IDR_SOUND_PAGE_FEED_MEDIUM          507
#define IDR_SOUND_PAGE_FEED_LONG            508
#define IDR_SOUND_PAPER_TEAR_1              509
#define IDR_SOUND_PAPER_TEAR_2              510
#define IDR_SOUND_PAPER_TEAR_3              511
#define IDR_SOUND_PAPER_TEAR_4              512
#define IDR_SOUND_PAPER_TEAR_5              513

// Embedded drive sounds (extracted to %LOCALAPPDATA%\Casso\Drive Sounds\ by
// EnsureDriveSounds). The Sony 3.5-inch set is MAME's, CC0. See
// Assets/Drive Sounds/Sony 3.5/ATTRIBUTION.txt.
#define IDR_SOUND_SONY35_SPIN_START         520
#define IDR_SOUND_SONY35_SPIN_LOOP          521
#define IDR_SOUND_SONY35_SPIN_END           522
#define IDR_SOUND_SONY35_STEP               523
#define IDR_SOUND_SONY35_SEEK               524
