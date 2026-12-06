# Quickstart: Validating walkthroughs

## Prerequisites

- `scripts/FetchRoms.ps1` has run in this worktree.
- A Debug x64 build: `scripts/Build.ps1`.
- Every launch passes `--title <session title>` and runs minimized unless the
  owner asked to see it. Set `CASSO_PROFILE_DIR` to a fresh folder for
  first-launch checks, so the new process does not pass its window to an
  open Casso Explorer.

## Unit tests

```powershell
scripts/RunTests.ps1 -Build -Filter Walkthrough
scripts/RunTests.ps1 -Filter CassoExplorerPrefs
```

## Disk Inspector (SC-001)

1. Before the move, on `master`'s build, capture each step of the inspector's
   walkthrough on a WOZ image in a drive and on the same image opened as a
   file, in the Dark theme at 100% and 150%.
2. After the move, capture the same steps and compare pixel by pixel. Every
   pair must match.

## Casso Explorer

1. Fresh profile folder: launch Casso Explorer. The general walkthrough opens
   on the tabs step. Step through to Done; check each area step outlines its
   area and the concept steps dim the whole window.
2. Relaunch with the same folder: no walkthrough opens.
3. Open a disk image: Inside a disk image opens. Open another: nothing opens.
4. Run a search: Search opens once.
5. Help > Walkthroughs: every topic is listed, General first; each starts at
   step 1.
6. Options: turn off "Show walkthroughs automatically", reset topics, open a
   disk image: nothing opens. Turn it on, open a disk image: the topic opens.
7. Turn off the preview pane, start the general walkthrough, and step to the
   preview pane step: the card is in the middle and the whole window is
   dimmed.
8. Open a picker from Casso (File > Open): no walkthrough opens.
