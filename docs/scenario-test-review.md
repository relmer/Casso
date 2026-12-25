# Scenario test review

A review of every test in `ScenarioTests/` on master at `da8e2b37a`, with a
proposal for moving as many as possible into `UnitTest/`. Nothing here is
converted yet. The two files that exist only on the 058 branch
(`CassoLinkFastGuestTests.cpp`, `CassoLinkThroughputTests.cpp`) are out of
scope, and the virtual-time rig that 058 adds is treated as available.

## Summary

| | Cases | On demand | Release seconds | Debug seconds |
|---|---|---|---|---|
| (a) Unit test with an existing rig | 190 | 4 | 380 | 3,323 |
| (b) Unit test with a rig to build | 181 | 32 | 134 | 1,177 |
| (c) Stays a scenario test | 203 | 20 | 1,263 | 1,084 |
| (d) Delete as a duplicate | 74 | 10 | 33 | 322 |
| Total | 648 | 66 | 1,810 | 5,907 |

- The merge gate runs this suite in Debug. One serial Debug pass is 98 minutes
  of test time. A sharded run can't finish sooner than its slowest class, and
  `CassoLinkCassetteScenarioTests` alone is 19 minutes.
- 56% of the Debug time is in (a): cases that are in memory today, with no
  socket, no fetched disk and no real clock. They are in `ScenarioTests/` only
  because they are slow, and they are slow because they move whole disks.
- Eleven cases are 2,200 of the 5,907 Debug seconds. Four move a whole disk
  over the cassette ports. Seven read all 1,600 blocks of an 800K volume over
  an emulated network card. Two tracks or 64 blocks prove the same thing.
- A move by itself saves nothing. A 10-second boot is a 10-second unit test.
  Every step below shortens a test first and moves it second.
- `CassoLinkCaptureScenarioTests` is compiled only in Release, so the Debug
  gate has never run it.
  Its cases total 19 minutes in Release, and one case is 8 minutes. That class is 1,162 of the 1,810 Release seconds.
- 19 cases in the regular run check nothing on this PC and report a pass.
  More do the same behind an unset environment variable. See "Cases that
  pass without checking anything".

Estimated end state, Debug, serial: the scenario suite drops from 98 minutes
to about 5, and the unit suite grows by about 3 minutes before sharding.
Those two figures are estimates from the cuts listed under "Order of work",
not measurements.

## How the times were measured

- **Release**: this review built master at `da8e2b37a` in a worktree and ran
  each class alone in one `vstest.console` process with a trx logger, one
  class at a time, each under a 15-minute limit. Durations are
  `UnitTestResult/@duration`.
- **Debug**: `%TEMP%\CassoTestTimes\ScenarioTests-Debug.csv`, the per-test
  record that `RunTestShards.ps1` saved from the last passing sharded Debug
  run on this PC (2026-12-22 00:49). It was a 12-shard run, so each figure
  includes some contention. The file does not identify the checkout it came from.
- On-demand cases (`OnDemand_` in the name) were not run. The appendix
  lists their cost from the code.
- Cases that need files this PC lacks returned at once. Their times are
  near zero and are not their real cost. The Sider classes and the "matches
  CiderPress" cases are the main examples.

## Time by class

Sorted by Debug seconds. A blank Debug cell is a class the Debug record
lacks. The letters are the count of cases in each classification.

| Class | File | Cases | On demand | a | b | c | d | Release s | Debug s | Slowest case, Debug s |
|---|---|---|---|---|---|---|---|---|---|---|
| CassoLinkCassetteScenarioTests | CassoLinkCassetteTests.cpp | 12 | 0 | 9 | 2 | 1 | 0 | 154.5 | 1,157.6 | AWholeDisk_IsWritten_OnAnApple2e, 406.9 |
| CassoLinkNetworkScenarioTests | CassoLinkNetworkTests.cpp | 10 | 0 | 10 | 0 | 0 | 0 | 72.2 | 760.8 | ALanceGs_ReadsABlockDevice_WithNoCrc, 218.3 |
| CassoLinkUthernetBlockTests | CassoLinkUthernetBlockTests.cpp | 4 | 0 | 4 | 0 | 0 | 0 | 51.1 | 399.9 | AnEmptyVolume_IsReadThroughAnUthernetII, 143.8 |
| Floppy35BootTests | Floppy35BootTests.cpp | 33 | 0 | 4 | 20 | 2 | 7 | 29.7 | 352.2 | Apple2cPlus_SavesAFileOfManyBlocksToTheInternalDrive, 47.5 |
| GameDataTests | GameDataTests.cpp | 17 | 3 | 0 | 0 | 15 | 2 | 24.5 | 267.9 | Spellbreaker_ThePlayerHasTheSpellBook, 76.3 |
| CassoLinkWizardSetupTests | CassoLinkWizardSetupTests.cpp | 22 | 0 | 0 | 21 | 0 | 1 | 18.6 | 224.8 | TheAudioSetup_EndsReady_OnAnApple2Plus, 27.9 |
| CaptureProgramScenarioTests | CaptureProgramScenarioTests.cpp | 25 | 4 | 20 | 2 | 3 | 0 | 10.5 | 181.2 | AWrite_TimesTheDriveAgain_AfterARead, 36.1 |
| CassoLinkAdtProAudioScenarioTests | CassoLinkAdtProAudioTests.cpp | 4 | 0 | 1 | 0 | 0 | 3 | 15.8 | 158.3 | TheAudioClient_ReceivesADiskFromThePc, 55.1 |
| CollectionScaleTests | CollectionScaleTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 14.0 | 134.4 | FiveThousandImages_ListedAndEveryCopyFound_InUnderFiveMinutes, 134.4 |
| BootScoreTests | BootScoreTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 1.4 | 118.7 | ScoreBootCheckOnInventory, 112.0 |
| NoSlotClockBootTests | NoSlotClockBootTests.cpp | 8 | 0 | 0 | 5 | 1 | 2 | 17.4 | 118.2 | Apple2cPlus_ProDosReadsTheClock, 41.9 |
| CassoLinkWizardAdtProTests | CassoLinkWizardAdtProTests.cpp | 6 | 0 | 0 | 6 | 0 | 0 | 27.6 | 113.3 | TheAudioRoute_SendsTheDisk_ToAnApple2e, 31.7 |
| BlockCountTests | BlockCountTests.cpp | 4 | 0 | 3 | 1 | 0 | 0 | 5.8 | 99.4 | Full32MbProDos_ListsAndCopiesInFewerThan64Blocks, 49.1 |
| GuestVisibleKermitTests | GuestVisibleKermitTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 6.7 | 99.1 | KermitRunsItsInitFileAndACommandTypedAtItsPrompt, 99.1 |
| LaunchBootTests | LaunchBootTests.cpp | 5 | 0 | 5 | 0 | 0 | 0 | 10.5 | 90.0 | A35InchWoz_BootsWhereAn800KImageDoes, 34.4 |
| UthernetSoftwareTests | UthernetSoftwareTests.cpp | 3 | 0 | 0 | 0 | 3 | 0 | 11.1 | 87.7 | ContikiServesItsPageThroughAPortForward, 62.3 |
| FullSendFileSystemCheckTests | FullSendFileSystemCheckTests.cpp | 3 | 0 | 0 | 3 | 0 | 0 | 6.7 | 86.5 | ADamagedDisk_ThatBoots_IsBad_AndItsRepairedCopyIsOk, 53.9 |
| CassoLinkOldApplesTests | CassoLinkOldApplesTests.cpp | 6 | 0 | 4 | 0 | 2 | 0 | 9.2 | 83.6 | TheBootstrap_AndALink_ReadWriteCaptureAndRawWrite_AndExit_OnAnApple2, 30.6 |
| CassoLinkSuperSerialScenarioTests | CassoLinkSuperSerialTests.cpp | 11 | 0 | 11 | 0 | 0 | 0 | 9.2 | 81.6 | TheUniversalDisk_RunsACardWithTheSscsIdAndNo6551_ThroughItsFirmware, 12.3 |
| Apple2cPlusTests | Apple2cPlusTests.cpp | 3 | 0 | 3 | 0 | 0 | 0 | 3.7 | 76.0 | EscapeAtPowerOnOrReset_TurnsTheAcceleratorOff, 55.0 |
| GuestVisibleSuperSerialCardTests | GuestVisibleSuperSerialCardTests.cpp | 6 | 0 | 6 | 0 | 0 | 0 | 7.2 | 71.5 | FirmwareCommandsSetTheBaudRateDataFormatAndParity, 25.4 |
| CassoLinkBlockScenarioTests | CassoLinkBlockTests.cpp | 10 | 0 | 8 | 0 | 1 | 1 | 13.9 | 67.1 | ARequestOfSeveralRuns_IsReadAsTheDiskHasIt, 18.9 |
| CassoLinkVirtualDriveScenarioTests | CassoLinkVirtualDriveTests.cpp | 3 | 0 | 0 | 0 | 3 | 0 | 6.7 | 65.1 | The800KDisk_BootsFromAUniDisk_OnAnApple2e, 33.4 |
| GuestVisibleInspectorEditTests | GuestVisibleInspectorEditTests.cpp | 6 | 0 | 0 | 6 | 0 | 0 | 4.0 | 55.5 | AnExplorerApplyOverUnsavedGuestWritesEndsAsFileCommandsDo, 11.7 |
| Dos32Tests | Dos32Tests.cpp | 10 | 0 | 1 | 0 | 9 | 0 | 7.2 | 54.6 | Dos321MasterD13_BootsAndSavesAProgram_OnEachMachine, 25.1 |
| StockDiskBootScenarioTests | StockDiskBootTests.cpp | 4 | 0 | 1 | 2 | 0 | 1 | 8.0 | 54.4 | AQueuedImage_IsBooted_AndItsThumbnailStored, 14.2 |
| ProDosFileDateTests | ProDosFileDateTests.cpp | 7 | 0 | 0 | 0 | 7 | 0 | 5.9 | 50.6 | Apple2eEnhanced_NoSlotClock_UsersDisk, 13.0 |
| CassoLinkSessionScenarioTests | CassoLinkSessionScenarioTests.cpp | 34 | 28 | 0 | 33 | 0 | 1 | 4.7 | 48.1 | TheSessionsBootstrap_FindsAnApple2cPlus, 9.2 |
| CatalogReproductionTest | CatalogReproductionTest.cpp | 6 | 0 | 0 | 0 | 6 | 0 | 5.1 | 42.6 | DOS33_CATALOG_DoesNotErrorOnMasterDisk, 15.3 |
| GutenbergTests | GutenbergTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 5.7 | 38.4 | ADocumentCassoWrites_OpensAndSavesInGutenberg, 38.4 |
| BlockModeTests | BlockModeTests.cpp | 9 | 0 | 7 | 0 | 2 | 0 | 2.1 | 35.1 | MicroDriveCard_AStepToAPartitionsBlockTakesUnderATenthOfASecond, 13.8 |
| GuestVisiblePlacementTests | GuestVisiblePlacementTests.cpp | 3 | 0 | 0 | 3 | 0 | 0 | 3.3 | 33.2 | Dos33_APlacedBinary_IsCatalogedByTheGuestAndBloadsToItsAddress, 14.4 |
| GuestVisibleTwoImgTests | GuestVisibleTwoImgTests.cpp | 3 | 0 | 0 | 0 | 0 | 3 | 2.9 | 31.3 | Dos33_Nibbles_BootsAndSaves, 10.7 |
| MemoryExpansionApple2cBootTests | MemoryExpansionBootTests.cpp | 5 | 0 | 4 | 1 | 0 | 0 | 3.1 | 30.5 | Apple2c_ProDosUsesA512KRamDisk, 6.8 |
| BlockDeviceBootTests | BlockDeviceBootTests.cpp | 15 | 1 | 3 | 8 | 2 | 2 | 2.1 | 30.4 | ProFile_RealTimingBootsWhenReady, 11.0 |
| ProtectedDiskBootScenarioTests | ProtectedDiskBootTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 2.8 | 30.1 | RockysBoots_BootsOnTheApple2c, 15.4 |
| Apple2cSelfTestTests | Apple2cSelfTestTests.cpp | 3 | 0 | 3 | 0 | 0 | 0 | 1.6 | 29.2 | ClosedAppleAloneDoesNotStartTheSelfTest, 13.9 |
| MemoryExpansionApple2cPlusBootTests | MemoryExpansionBootTests.cpp | 1 | 0 | 0 | 1 | 0 | 0 | 2.9 | 28.7 | Apple2cPlus_ProDosUsesTheRamDisk, 28.7 |
| GuestVisibleFluxTests | GuestVisibleFluxTests.cpp | 3 | 0 | 0 | 3 | 0 | 0 | 1.8 | 26.3 | Dos33BootsSavesAndCatalogsOnAFluxDisk, 13.8 |
| GuestVisibleJoyportTests | GuestVisibleJoyportTests.cpp | 6 | 0 | 6 | 0 | 0 | 0 | 3.6 | 24.5 | AFailedStepIsTriedAgainNotRestarted, 8.0 |
| Apple2cPlusSelfTestTests | Apple2cSelfTestTests.cpp | 2 | 0 | 2 | 0 | 0 | 0 | 1.4 | 21.9 | Apple2cPlus_BothAppleKeysPassTheSelfTest, 11.4 |
| IdleDevicePerformanceTests | IdleDevicePerformanceTests.cpp | 3 | 0 | 2 | 0 | 1 | 0 | 4.6 | 19.7 | EveryCardIdle_CostIsBounded, 15.6 |
| GuestVisibleDiskAccessTests | GuestVisibleDiskAccessTests.cpp | 1 | 0 | 0 | 1 | 0 | 0 | 1.1 | 19.4 | CatalogSaveAndRunMarkTheSectorsInRwtsCalls, 19.4 |
| MemoryExpansionBootTests | MemoryExpansionBootTests.cpp | 3 | 0 | 0 | 1 | 0 | 2 | 2.3 | 18.3 | Apple2eEnhanced_CardInSlot7DoesNotStopTheDiskBoot, 7.4 |
| FormatStampRealDiskTests | FormatStampRealDiskTests.cpp | 3 | 0 | 1 | 0 | 2 | 0 | 0.9 | 16.7 | EveryImage_ReadsNoWorseWithItsStamp, 9.5 |
| MemoryExpansionSizeBootTests | MemoryExpansionBootTests.cpp | 2 | 0 | 0 | 0 | 0 | 2 | 1.8 | 16.0 | Apple2eEnhanced_ProDosUsesA8MBRamDisk, 8.3 |
| CassoLinkDosProbeTests | CassoLinkDosProbeTests.cpp | 3 | 0 | 0 | 0 | 3 | 0 | 1.9 | 14.8 | UnderDos_TheBootstrapAndALink_LeaveDosWorkingAfterEscape, 9.0 |
| RealPascalCpmDiskTests | RealPascalCpmDiskTests.cpp | 6 | 0 | 0 | 0 | 6 | 0 | 1.2 | 14.4 | TheApplePascalDiskPrintsItsLoadersMessage, 7.3 |
| PartitionTests | PartitionTests.cpp | 17 | 0 | 5 | 0 | 9 | 3 | 0.9 | 13.3 | MicroDrive120Mb_HasTenProDosVolumes, 12.5 |
| TapeRecordingTests | TapeRecordingTests.cpp | 7 | 0 | 7 | 0 | 0 | 0 | 3.1 | 13.1 | Applesoft_LoadsAndRunsFromMp3, 2.6 |
| GuestVisibleApple2cSerialTests | GuestVisibleApple2cSerialTests.cpp | 3 | 0 | 1 | 2 | 0 | 0 | 1.3 | 11.7 | LoaderTypedIntoPort1UnderProDos_SendsItsReadyByteOnPort1, 4.5 |
| BasicCorpusFixtureTests | BasicCorpusFixtureTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 1.1 | 11.7 | TheCommittedFixture_IsWhatApplesoftStoresForTheCommittedListing, 11.7 |
| GuestVisibleBasicTests | GuestVisibleBasicTests.cpp | 3 | 0 | 0 | 1 | 0 | 2 | 0.6 | 11.5 | Tokenize_ProducesTheBytesApplesoftItselfStoresForTheSameListing, 5.7 |
| GuestVisibleMerlinTests | GuestVisibleMerlinTests.cpp | 2 | 0 | 0 | 2 | 0 | 0 | 2.1 | 9.8 | MerlinLoadsASourcePutBackOntoItsDos33Disk, 5.2 |
| GuestVisibleBootTests | GuestVisibleBootTests.cpp | 3 | 0 | 0 | 3 | 0 | 0 | 1.5 | 9.6 | ProDos_ADiskToldToBootASystemProgram_LaunchesItInsteadOfTheOldOne, 6.6 |
| GuestVisibleProDosTextTests | GuestVisibleProDosTextTests.cpp | 1 | 0 | 0 | 1 | 0 | 0 | 1.9 | 9.3 | BasicSystem_ReadsPlainAndHighBitText_AndWritesPlainText, 9.3 |
| FileSystemVerdictTests | FileSystemVerdictTests.cpp | 2 | 0 | 0 | 0 | 1 | 1 | 1.3 | 9.2 | TheCollectionHasNoProtectedDiskBadAndEveryStandardDiskOk, 7.0 |
| GuestVisibleBasicToolsTests | GuestVisibleBasicToolsTests.cpp | 2 | 0 | 2 | 0 | 0 | 0 | 1.2 | 8.9 | Applesoft_TokenizedListingMatchesTheGuestAndARenumberedProgramRunsTheSame, 6.8 |
| CassoLinkThirteenSectorScenarioTests | CassoLinkThirteenSectorTests.cpp | 1 | 0 | 0 | 0 | 0 | 1 | 0.9 | 8.6 | TheDos32Master_IsReadOverTheLink_AsItDecodes, 8.6 |
| GuestVisiblePascalTests | GuestVisiblePascalTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 1.0 | 8.3 | ApplePascalsEditorOpensATextFilePutFromThePc, 8.3 |
| DeskModelAssetTests | DeskModelAssetTests.cpp | 3 | 0 | 0 | 3 | 0 | 0 | 0.6 | 8.3 | EachDrive_LoadsWithItsLampAndSlot, 8.3 |
| SiderChdTests | SiderChdTests.cpp | 5 | 0 | 1 | 0 | 4 | 0 | 1.1 | 7.7 | ChdmanFileOfAProDosDisk_OpensAsTheVolume, 7.7 |
| CassoLinkSccScenarioTests | CassoLinkSccTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.6 | 7.6 | AIIgsModemPort_ReadsADisk, 7.6 |
| CassoLinkCaptureScenarioTests | CassoLinkCaptureTests.cpp | 14 | 2 | 3 | 0 | 11 | 0 | 1,161.8 | 5.8 | Dos321SavedReads_PlainTracksFromThreeReads_HaveEverySector, 5.8 |
| GuestVisibleDirectBootTests | GuestVisibleDirectBootTests.cpp | 5 | 0 | 3 | 1 | 0 | 1 | 0.4 | 6.9 | ADirectBoot_ReachesTheProgramInUnderAQuarterOfWhatTheDos33RouteSpends, 3.0 |
| Woz35FileTests | Woz35FileTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.4 | 5.9 | Put_WritesAFileToA35InchWoz, 5.9 |
| BlankProDosBootTests | BlankProDosBootTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.3 | 5.7 | BlankProDosDisk_PrintsUnableToLoadProDos, 5.7 |
| MemoryExpansionStockDiskTests | MemoryExpansionBootTests.cpp | 2 | 0 | 0 | 0 | 1 | 1 | 0.6 | 5.0 | Apple2c_ProDos24ListsTheRamDisk, 2.9 |
| PickerTimingTests | PickerTimingTests.cpp | 1 | 0 | 0 | 0 | 0 | 1 | 0.4 | 4.0 | FiveHundredImages_AreListedWithBothColumns, 4.0 |
| DisassemblerCorpusTests | DisassemblerCorpusTests.cpp | 2 | 0 | 0 | 1 | 1 | 0 | 0.3 | 4.0 | EverySourceInTheRepository_RoundTrips, 4.0 |
| GuestVisibleSharedImageTests | GuestVisibleSharedImageTests.cpp | 1 | 0 | 0 | 1 | 0 | 0 | 0.6 | 3.9 | AProgramRebuiltOutsideTheEmulatorIsLoadableByTheRunningGuest, 3.9 |
| FileTypeFixtureTests | FileTypeFixtureTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.3 | 3.9 | TestFiles_EveryIdentifiedFileDecodes, 3.9 |
| CassoLinkSiderTests | CassoLinkBlockEmulatorTests.cpp | 13 | 3 | 9 | 1 | 2 | 1 | 0.6 | 3.6 | AnHd20scInSlot7_HasNoWholeDriveUnit, 2.4 |
| CaptureCardDosTests | CaptureCardDosTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.2 | 3.4 | Int_AfterAStoredTurn_IsNotAvailable_AndReturnsToThePrompt, 3.4 |
| ProDosDeleteBootTests | ProDosDeleteBootTests.cpp | 1 | 0 | 0 | 1 | 0 | 0 | 0.4 | 3.2 | StockDisk_BootsAfterQuitSystemIsDeleted, 3.2 |
| SharedPrefsFileTests | SharedPrefsFileTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 3.0 | 3.0 | ReadsAndReplacesAtOnce_AllSucceed, 3.0 |
| LargeVolumeTests | LargeVolumeTests.cpp | 11 | 0 | 2 | 0 | 9 | 0 | 1.6 | 3.0 | CassoHfsVolumes_ReadTheSameInCiderPress, 2.0 |
| SosTests | SosTests.cpp | 5 | 0 | 1 | 0 | 3 | 1 | 0.5 | 2.4 | ProDosAndSos_StartsAnAppleIIWithProDosInCasso, 2.4 |
| ArchiveTests | ArchiveTests.cpp | 6 | 0 | 0 | 1 | 4 | 1 | 0.9 | 1.9 | WrittenArchives_PassCiderPressTest, 1.8 |
| WozEditRealImageTests | WozEditRealImageTests.cpp | 5 | 0 | 3 | 0 | 0 | 2 | 0.4 | 1.6 | Woz2_Edits_LoadAndReadBack_WithTheTracksUntouched, 1.6 |
| CassoLinkUthernetVirtualDriveTests | CassoLinkUthernetVirtualDriveTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.3 | 1.6 | AProgramSavedToAVirtualDrive_IsInItsImageOnThePc, 1.6 |
| CassoLinkDriveLinksScenarioTests | CassoLinkDriveLinksTests.cpp | 1 | 0 | 0 | 1 | 0 | 0 | 0.1 | 1.6 | FillListAction_LinkUsingItsVirtualDrives_ShowsEachDrivesImage, 1.6 |
| CassoExplorerFileContentsTests | CassoExplorerFileContentsTests.cpp | 23 | 0 | 0 | 15 | 8 | 0 | 0.7 | 1.5 | Load_LargeTxt_StopsAtTheLimit, 0.4 |
| GuestVisibleTextScreenTests | GuestVisibleTextScreenTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.4 | 1.5 | Dos33_PR3ThenPrint_ScrapesEveryColumn, 1.5 |
| TcpStreamTests | TcpStreamTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 0.9 | 1.2 | ADroppingStream_DoesNotBlockWhenTheClientStopsReading, 1.0 |
| CassoExplorerShellSearchTests | CassoExplorerShellSearchTests.cpp | 17 | 0 | 1 | 9 | 7 | 0 | 0.5 | 1.1 | HomeItems_HaveIdsForCopyAndProperties, 0.3 |
| A2PicoCardTests | A2PicoCardTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.1 | 0.5 | UsersDisk_IsWrittenAsAPoSetAsADriveAndBoots, 0.5 |
| CassoLinkWin32SeamTests | CassoLinkWin32SeamTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 0.1 | 0.5 | AnAnnouncementOnThisPc_IsReceived, 0.5 |
| FileMapStockDiskTests | FileMapStockDiskTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 0.0 | 0.4 | TheDos33SystemMasterMapsWithNoFindings, 0.2 |
| Rw18RealDiskTests | Rw18RealDiskTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 0.0 | 0.4 | SideAHasASixteenSectorTrackZeroAndThirtyFourGoodRw18Tracks, 0.2 |
| DiskCommandRealDiskTests | DiskCommandRealDiskTests.cpp | 25 | 0 | 15 | 9 | 0 | 1 | 0.0 | 0.3 | Create_MakesALargeProDosVolumeBootable, 0.1 |
| DiskFileCommitScenarioTests | DiskFileCommitScenarioTests.cpp | 6 | 0 | 0 | 2 | 3 | 1 | 0.1 | 0.2 | AWriteThatFailsLeavesTheImageByteForByte, 0.1 |
| ResourceForkTests | ScenarioTests/ResourceForkTests.cpp | 1 | 0 | 0 | 0 | 0 | 1 | 0.0 | 0.2 | TeachDocument_KeepsBothForksAcrossVolumesAndThePc, 0.2 |
| ImageClassifierScenarioTests | ImageClassifierScenarioTests.cpp | 1 | 0 | 0 | 0 | 0 | 1 | 0.0 | 0.2 | RuleMatchesEveryMountOfTheFixtureImages, 0.2 |
| HostFirewallScenarioTests | HostFirewallTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.0 | 0.1 | ThisPcsFirewall_IsRead, 0.1 |
| CassoLinkWizardExternalTests | CassoLinkWizardExternalTests.cpp | 9 | 0 | 0 | 0 | 6 | 3 | 0.0 | 0.1 | TheApple3SosDisk_IsMade_AtTheConnectionPagesSpeed, 0.1 |
| CassoLinkSosDiskTests | CassoLinkSosDiskTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.0 | 0.1 | SaveLinkSosDisk_WritesADiskWithTheUsersSos, 0.1 |
| SiderInstallTests | SiderInstallTests.cpp | 12 | 0 | 0 | 0 | 9 | 3 | 0.0 | 0.1 | DefaultImage_MatchesTheInstalledDrive, 0.1 |
| LanguageCardBootTests | LanguageCardBootTests.cpp | 4 | 0 | 0 | 1 | 3 | 0 | 4.0 | 0.0 |  |
| InspectorPerformanceTests | InspectorPerformanceTests.cpp | 5 | 0 | 1 | 0 | 2 | 2 | 0.4 | 0.0 |  |
| PerformanceTests | EmulationPerformanceTests.cpp | 4 | 0 | 1 | 0 | 2 | 1 | 0.3 | 0.0 |  |
| VisiCalcTests | VisiCalcTests.cpp | 1 | 1 | 0 | 0 | 1 | 0 | 0.0 | 0.0 |  |
| BootRuleHarnessTests | BootRuleHarnessTests.cpp | 2 | 2 | 0 | 0 | 2 | 0 | 0.0 | 0.0 |  |
| UthernetLoopbackTests | UthernetLoopbackTests.cpp | 2 | 0 | 0 | 0 | 2 | 0 | 0.0 | 0.0 |  |
| ThumbnailRecordTests | ThumbnailRecordTests.cpp | 5 | 0 | 0 | 4 | 1 | 0 | 0.0 | 0.0 |  |
| MameComparisonTests | MameComparisonTests.cpp | 4 | 0 | 0 | 0 | 0 | 4 | 0.0 | 0.0 |  |
| CassoLinkAppleIIITests | CassoLinkAppleIIITests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.0 | 0.0 |  |
| CassoLinkBlockEmulatorTests | CassoLinkBlockEmulatorTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.0 | 0.0 |  |
| DurableCommitFileTests | DurableCommitFileTests.cpp | 4 | 0 | 0 | 0 | 4 | 0 | 0.0 | 0.0 |  |
| NestedContainerTests | NestedContainerTests.cpp | 1 | 0 | 1 | 0 | 0 | 0 | 0.0 | 0.0 |  |
| CassoLinkEthernetTests | CassoLinkEthernetTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.0 | 0.0 |  |
| RdosTests | RdosTests.cpp | 3 | 0 | 0 | 0 | 3 | 0 | 0.0 | 0.0 |  |
| CassoLinkHardwareTests | CassoLinkHardwareTests.cpp | 22 | 22 | 4 | 3 | 7 | 8 | 0.0 | 0.0 |  |
| CassoLinkIIgsTests | CassoLinkIIgsTests.cpp | 1 | 0 | 0 | 0 | 1 | 0 | 0.0 | 0.0 |  |
| CassoLinkMame35Tests | CassoLinkMame35Tests.cpp | 4 | 0 | 0 | 0 | 2 | 2 | 0.0 | 0.0 |  |
| CassoLinkMameSiderTests | CassoLinkMameSiderTests.cpp | 5 | 0 | 0 | 0 | 1 | 4 | 0.0 | 0.0 |  |
| SiderMameTests | SiderMameTests.cpp | 3 | 0 | 0 | 0 | 2 | 1 | 0.0 | 0.0 |  |
| ProDosVolumeRealDiskTests | ProDosVolumeRealDiskTests.cpp | 4 | 0 | 4 | 0 | 0 | 0 | 0.0 | 0.0 |  |

## Slowest cases

Cases over 30 seconds in Debug or 10 in Release. The capture cases have a
blank Debug cell because a Debug build excludes them. They were timed one
case per process, four processes at a time, after the class ran past its
limit as a whole.

| Case | Classification | Debug s | Release s |
|---|---|---|---|
| CassoLinkCaptureScenarioTests::ProtectedDisks_ReadFromOtherAngles_AreCaptured_AndBoot | c |  | 483.4 |
| CassoLinkCaptureScenarioTests::KaratekaAndLodeRunner_ReadFromOtherAngles_AreCaptured_AndBoot | c |  | 299.6 |
| CassoLinkCaptureScenarioTests::Choplifter_TracksWithNoFlux_AreCaptured_AndBoot | c |  | 156.9 |
| CassoLinkCaptureScenarioTests::CopyProtectedDisks_AreCapturedTrackForTrack_AndBoot | c |  | 109.6 |
| CassoLinkCassetteScenarioTests::AWholeDisk_IsWritten_OnAnApple2e | a | 406.9 | 38.6 |
| CassoLinkCassetteScenarioTests::ADiskRecording_WritesTheDisk_WithNoPcAnswering | a | 359.3 | 47.6 |
| CassoLinkCaptureScenarioTests::RockysBoots_TimingBits_AreCaptured_AndBoot | c |  | 45.8 |
| CassoLinkCassetteScenarioTests::AThirteenSectorDisk_IsWrittenOverTheCassettePorts | a | 223.2 | 43.2 |
| CassoLinkCaptureScenarioTests::RdosGame_IsCapturedTrackForTrack | c |  | 36.0 |
| CassoLinkNetworkScenarioTests::ALanceGs_ReadsABlockDevice_WithNoCrc | a | 218.3 | 19.2 |
| CassoLinkNetworkScenarioTests::AnUthernet_ReadsABlockDevice_WithItsCrc | a | 189.2 | 16.6 |
| CassoLinkNetworkScenarioTests::AnUthernet_ReadsAnEmptyBlockDevice | a | 180.9 | 16.4 |
| CassoLinkNetworkScenarioTests::AnUthernet_ReadsABlockDevice_WithNoCrc | a | 147.4 | 16.8 |
| CassoLinkUthernetBlockTests::TheUniDisk_IsReadThroughAnUthernetII | a | 107.7 | 18.4 |
| CassoLinkUthernetBlockTests::AnEmptyVolume_IsReadThroughAnUthernetII | a | 143.8 | 16.4 |
| CassoLinkUthernetBlockTests::TheUniDisk_IsReadThroughAnUthernetII_WithNoCrc | a | 143.7 | 16.0 |
| CollectionScaleTests::FiveThousandImages_ListedAndEveryCopyFound_InUnderFiveMinutes | a | 134.4 | 14.0 |
| CassoLinkWizardAdtProTests::TheSerialRoute_SendsNothing_ToAnApple2cOnPort1WithDsrNotReady | b | 18.6 | 15.5 |
| BootScoreTests::ScoreBootCheckOnInventory | c | 112.0 | 0.4 |
| GuestVisibleKermitTests::KermitRunsItsInitFileAndACommandTypedAtItsPrompt | c | 99.1 | 6.7 |
| CassoLinkCaptureScenarioTests::Choplifter_Spiral_IsWrittenAtItsAngles_AndBoots | c |  | 11.7 |
| CassoLinkCassetteScenarioTests::AWholeDisk_IsRead_AndATrackWritten_OnAnApple2Plus | a | 78.5 | 9.4 |
| GameDataTests::Spellbreaker_ThePlayerHasTheSpellBook | c | 76.3 | 5.4 |
| GameDataTests::Cutthroats_ThePlayerInBedHasTheWatch | c | 72.0 | 5.1 |
| UthernetSoftwareTests::ContikiServesItsPageThroughAPortForward | c | 62.3 | 8.2 |
| CassoLinkCassetteScenarioTests::ACassetteSession_ReadsTheDiskToAnImage | b | 39.7 | 7.2 |
| CassoLinkAdtProAudioScenarioTests::TheAudioClient_ReceivesADiskFromThePc | d | 55.1 | 4.5 |
| Apple2cPlusTests::EscapeAtPowerOnOrReset_TurnsTheAcceleratorOff | a | 55.0 | 2.6 |
| FullSendFileSystemCheckTests::ADamagedDisk_ThatBoots_IsBad_AndItsRepairedCopyIsOk | b | 53.9 | 2.0 |
| GameDataTests::ZorkII_ASaveHasTheLampCarriedAndTheSwordHere | c | 53.0 | 4.5 |
| BlockCountTests::Full32MbProDos_ListsAndCopiesInFewerThan64Blocks | a | 49.1 | 1.6 |
| Floppy35BootTests::Apple2cPlus_SavesAFileOfManyBlocksToTheInternalDrive | b | 47.5 | 5.1 |
| NoSlotClockBootTests::Apple2cPlus_ProDosReadsTheClock | b | 41.9 | 5.8 |
| GameDataTests::ZorkIII_AnEarlyInterpretersSaveIsFound | c | 40.3 | 5.8 |
| GutenbergTests::ADocumentCassoWrites_OpensAndSavesInGutenberg | c | 38.4 | 5.7 |
| CassoLinkAdtProAudioScenarioTests::TheAudioClient_SendsADiskToThePc | d | 41.5 | 4.2 |
| Floppy35BootTests::MotorsStopWhenIdleAfterABoot | b | 40.3 | 3.2 |
| CassoLinkAdtProAudioScenarioTests::TheAudioClient_ReceivesADisk_OverTheDualStream | d | 36.4 | 3.9 |
| CaptureProgramScenarioTests::AWrite_TimesTheDriveAgain_AfterARead | b | 36.1 | 2.4 |
| BlockCountTests::CopyOntoAFullCardPartition_ReadsOnlyTheBlocksItTouches | a | 34.5 | 1.6 |
| LaunchBootTests::A35InchWoz_BootsWhereAn800KImageDoes | a | 34.4 | 3.7 |
| CassoLinkVirtualDriveScenarioTests::The800KDisk_BootsFromAUniDisk_OnAnApple2e | c | 33.4 | 2.7 |
| Floppy35BootTests::TrollSportsMath_ProtectedWozRunsOnTheDrivesItSupports | c | 32.3 | 2.5 |
| CassoLinkWizardAdtProTests::TheAudioRoute_SendsTheDisk_ToAnApple2e | b | 31.7 | 3.6 |
| LaunchBootTests::An800KDisk_BootsOnEachModelWithAUniDiskCard | a | 30.8 | 3.7 |
| CassoLinkOldApplesTests::TheBootstrap_AndALink_ReadWriteCaptureAndRawWrite_AndExit_OnAnApple2 | a | 30.6 | 3.3 |

## Where the time goes

1. **Whole disks where a few tracks or blocks prove the same thing.** The
   cassette, network-card, Uthernet block, Super Serial, old-Apple, session,
   ADTPro and capture classes all do it. This is most of the suite's time.
2. **Fixed cycle budgets.** `RunCycles` has no early exit, and boots run flat
   budgets of 15 to 80 million cycles. `MachineIdle::RunUntilIdle` ends early
   only at a BASIC prompt: it needs a bottom screen row of two characters or
   fewer. A menu, a launcher, Pascal, VisiCalc or an Infocom game never
   matches, so those runs spend the whole cap. `NoSlotClockBootTests`,
   `RealPascalCpmDiskTests`, `GameDataTests`, `GutenbergTests` and
   `VisiCalcTests` are examples. A wait that ends on screen text, a memory
   marker or a quiet drive motor fixes all of them.
3. **One cold boot per case.** No class shares a booted machine.
   `GuestVisibleSuperSerialCardTests` boots DOS 17 times and needs DOS for
   none of it. `CassoLinkSessionScenarioTests` boots DOS and types the whole
   bootstrap in every case, and only six cases are about the bootstrap.
4. **An operating system booted for a prompt or a banner.** About 28 block
   and 3.5-inch boot cases load ProDOS or DOS only to look for its banner.
   A boot block of a few bytes that writes a marker proves the same firmware
   read. The session and wizard classes boot Apple's DOS master only to get
   a `]` prompt, which ROM BASIC provides with no disk.
5. **Real time around a machine that runs on virtual time.** The DSR case in
   `CassoLinkWizardAdtProTests` always costs 15 real seconds. The wizard and
   session classes poll with 100 and 200 ms sleeps. `SharedPrefsFileTests`
   always runs 3 seconds. `UthernetSoftwareTests` paces the guest against
   the real clock and uses real sockets, and needs neither.
6. **Whole-image copies per file written.** `BlockCountTests`,
   `BlockModeTests` and `LargeVolumeTests` copy a 32 MB to 1 GB image for
   each file they add: about 1.3 GB per volume built, and about 2.8 GB in
   one `LargeVolumeTests` case.
7. **Every model or every size where one would do.** `LaunchBootTests`,
   the memory expansion classes, `NoSlotClockBootTests` and
   `GuestVisibleKermitTests`.
8. **Real files read where a builder exists.** `DiskCommandRealDiskTests`,
   `ProDosVolumeRealDiskTests`, `WozEditRealImageTests`,
   `NestedContainerTests`, most of `BlockModeTests`, and the block-link
   classes, which boot Apple's ProDOS only so that the SmartPort firmware
   assigns unit numbers.
9. **Copied helpers.** `RunUntilScreenShows` is in nine files with slices
   from 100,000 to 1,000,000 cycles. The link rigs, `ParseNapsName`,
   `RunCp2` and the 140K-to-800K reorder are each in several.

## Rigs

Shared rigs, most useful first. "Moved" means the code exists inside a
scenario file today and goes to a shared header under `UnitTest/`.

| Rig | State | Made of | Used by |
|---|---|---|---|
| Track and block limits | Small product change | A track range on `CassoLinkThirteenSector::WriteDisk` and `ReadDisk`, a first track on `CassoLinkCapture`, a track count on `DiskAudioRecording::Build`. Block reads already take a range | Every whole-disk case |
| GuestWait | To build, small | `RunUntilText`, `RunUntilMarker` (a RAM byte), `RunUntilMotorQuiet`, `RunUntilScreenStill`, each with a slice and a cap that fails the test. Replaces nine copies of `RunUntilScreenShows` and most flat budgets | Nearly every class with a machine, in both suites |
| Link rigs | Moved | `SscLinkRig`, `SccLinkRig`, `BlockLinkRig`, `CassetteLinkRig` and `CassoLinkNetworkRig`: the real program on an in-memory machine with a stepped host, per card. Each takes a machine, a slot and a drive built by `Dos33Skeleton`, `ProDosSkeleton` or `SiderImageBuilder`, and stops on screen text | Super Serial, old Apples, SCC, block, Sider, cassette, network card and Uthernet block classes: about 60 cases |
| ProgramRig | Exists | `UnitTest/CassoLink/ProgramRig.h` | `CaptureProgramScenarioTests` and the synthetic parts of the capture class |
| VirtualLinkRig | From 058, then extended | The real `CassoLinkSession` and the real program on virtual time. To replace the session and wizard classes it also needs: any machine model with a Super Serial Card, a start with the shim preloaded as well as the typed bootstrap, block drives with insert and eject, cassette, modem and `FakeHostNetwork` lines, and waits measured in machine time | Session, wizard setup, and the session cases of the cassette, capture and Sider classes: about 60 cases |
| RomBasicRig | To build, small | `TestMachine` with empty slots, `KeystrokeInjector` and a wait for the prompt. Starts at ROM BASIC with no disk | Joyport, Super Serial card, BASIC tools, text screen, BASIC corpus, the //c printer listing |
| BootPayloadRig | To build | `BlockBootBuilder` and `DirectBootBuilder` disks with a small payload (write a marker, read or write N blocks through the slot's driver, call SmartPort CONTROL), in any container (`Woz35Builder`, `DiskCopy42Container`), on `TestMachine` over `FakeDiskFileIo`, with `RunUntilMarker`. Unit tests already boot such disks on the //c Plus and the UniDisk card | Block device, 3.5-inch, launch, direct boot, stock disk and A2Pico boot classes: about 45 cases |
| AdtProClientRig | Moved | ADTPro's committed disk in a `TestMachine`, the key script that types when its text is on the screen, and a serial, audio or UDP line. Stops after a few chunks | Wizard ADTPro and ADTPro audio classes |
| GuestSectorRig | To build | A short 6502 loop that reads or writes chosen sectors with no DOS, joined to `SharedImageRig` | Inspector edit, shared image, flux |
| CommittedGuestRig | To build, needs a ruling | The committed DOS 3.3, ProDOS and Merlin disks, one booted machine per class, each case inserting its disk after the boot | About 20 guest-visible cases. Without the ruling they are (c) with the same shared boot |
| Thumbnail and boot-check file seam | Product change | `ExplorerBootWorker::Check` reads through `IDiskFileIo`; `ThumbnailStore` behind an interface with an in-memory version | Full Send file-system check, thumbnail entries, stock disk boot. It also lets `ThumbnailStoreTests` and `DiskImagePicturesTests` in `UnitTest/` stop writing real files |
| Explorer seams | To build | `FileContentsSeams` (filter lookup, file bytes, a scripted filter process) and `FakeSearchFolder` (a listing with attributes, sizes and dates) | Explorer file contents and shell search classes: 25 cases |
| Small builders | To build | `CatalogDiskBuilder`, `ArchiveByteBuilder`, `SparseBlockStore`, `EmbeddedModels`, `TrackTimingGuest`, a "request done" signal on `FakeAppleFactory` | Disk command, archive, block count, desk model, the Wizardry track checks, drive links |

For the cases that stay:

| Helper | Made of | Used by |
|---|---|---|
| SharedBoot | One booted guest per class, with the disk under test in drive 2 or inserted after the boot. A machine snapshot would do this for every class. Master lacks one; the 045 branch adds `IMachineState` | Catalog reproduction, DOS 3.2, ProDOS file dates, DOS probe, old Apples, Sider install, Uthernet software |
| ExtractionHashes | A committed list of path, fork, size and hash from cp2's extraction, in place of the `extracted` folder, which `scripts/FetchCiderPressTestFiles.ps1 -Extract` creates with `cp2.exe` | Archive, DOS 3.2, large volume, RDOS |
| MameRig | One copy of `StartMame`, the Lua script writer and the null-modem setup, unthrottled, with steps that wait for screen text and 50 ms polls | Every MAME class |
| SiderImage | The reference drive from `SiderDefaultImage::Build` at class setup | Sider classes |

## What must stay a scenario test

203 cases, 1,084 Debug seconds today. The reasons, with how to make each
group fast:

| Reason | Classes | How to make fast |
|---|---|---|
| Apple's or a third party's software is the oracle, and the disk is fetched, not committed | Catalog reproduction, DOS 3.2, ProDOS file dates, Pascal and CP/M, RDOS, Gutenberg, VisiCalc, Kermit, game data, Uthernet software, language card, virtual drive, DOS probe, parts of the guest-visible classes | SharedBoot, GuestWait in place of flat budgets, one model in place of each model. `UthernetSoftwareTests` also moves to `FakeHostNetwork` with no pacing |
| Real-world disk images are the point | Capture (protected games), block mode stock images, file type fixtures, partition, large volume, RW18, boot score | Capture only the protected tracks. One image per file system. ExtractionHashes so that a case can't skip |
| An external emulator | The MAME, AppleWin and KEGS classes: Apple ///, IIgs, 3.5 drives, Sider, Ethernet, wizard external | MameRig. Unthrottled. A few blocks in place of a whole drive. One MAME start per class. Fail when the case is selected and its gate is unset |
| Real hardware | Seven `CassoLinkHardwareTests` cases, the sound-device burst | On demand already. A few tracks by default |
| Win32 code is the subject | `TcpStreamTests`, `UthernetLoopbackTests`, `CassoLinkWin32SeamTests`, `HostFirewallScenarioTests`, `DurableCommitFileTests`, `SharedPrefsFileTests`, parts of the Explorer classes | Already under 2 seconds each except `SharedPrefsFileTests`. Ephemeral ports in place of the seven fixed ones, which can collide between shards |
| Tools stored as tests | About 20 on-demand cases that read a user's file and log, with little or no assertion | Move to CLI commands or scripts. They are not tests |

## Order of work

Seconds are Debug, from the saved record. "After" figures are estimates.

| Step | Work | Cases | Debug seconds now | After |
|---|---|---|---|---|
| 1 | Limit the cassette cases to two tracks | 4 | 1,068 | 60 |
| 2 | Limit the network-card and Uthernet block cases to 64 blocks, drop the per-instruction profile, end the boot when the card listens | 7 | 1,131 | 50 |
| 3 | Delete the (d) cases whose twin already runs | 74 | 322 | 0 |
| 4 | Fix the waits that can't end early: GuestWait in No-Slot Clock, game data, Gutenberg, Kermit, Pascal, VisiCalc; the 15-second DSR wait; the 3-second prefs run; `BootScoreTests` to on demand with real assertions | about 40 | about 700 | about 150 |
| 5 | Move the (a) cases, shortened, class by class: link rigs first (Super Serial, old Apples, SCC, block, Sider, cassette, network), then `CaptureProgramScenarioTests`, then the in-memory file and volume classes | 190 | 3,323 before steps 1, 2 and 4 | about 120, in the unit suite |
| 6 | Build RomBasicRig and BootPayloadRig and move the boot classes | about 75 | about 600 | about 40, in the unit suite |
| 7 | After 058 merges: extend VirtualLinkRig and move the session and wizard classes, with one thin scenario case that types IN#2 under Apple's DOS | about 60 | about 300, plus the on-demand session cases | about 30, in the unit suite |
| 8 | File seams and small builders: thumbnail and boot check, Explorer contents and search, archives, block counts | about 60 | about 200 | about 5, in the unit suite |
| 9 | The cases that stay: SharedBoot, ExtractionHashes, MameRig, capture limited to protected tracks, gates that fail | 203 | 1,084 | about 250 |

Steps 1 to 4 can start without a rig or a ruling. They take the Debug suite from 98
minutes of test time to about 50, and the slowest class from 19 minutes to
about 6 (`Floppy35BootTests`).

### Steps 1 to 4, measured

Steps 1 to 4 were done on 2026-12-22. "Before" is the saved Debug record.
"After" is one Debug run of each touched class, three classes at a time, and
includes about a second of process start per class. The touched classes went
from 4,156 seconds to 769, which takes the suite from 98 minutes to about 42.
The slowest touched class is `Floppy35BootTests` at 136 seconds.

| Class | Before s | After s |
|---|---|---|
| CassoLinkCassetteScenarioTests | 1,158 | 105 |
| CassoLinkNetworkScenarioTests | 761 | 30 |
| CassoLinkUthernetBlockTests | 400 | 18 |
| Floppy35BootTests | 352 | 136 |
| GameDataTests | 268 | 32 |
| CassoLinkWizardSetupTests | 225 | 91 |
| CassoLinkAdtProAudioScenarioTests | 158 | 33 |
| BootScoreTests | 119 | 10 |
| NoSlotClockBootTests | 118 | 13 |
| CassoLinkWizardAdtProTests | 113 | 77 |
| GuestVisibleKermitTests | 99 | 29 |
| Every other touched class | 385 | 195 |

Differences from the plan above:

- The cassette cases write or read two tracks through the existing cancel
  callback and sector calls, so no product change was needed.
- The network cases read blocks 0 to 31 and 240 to 271. Each request is
  longer than the Apple module's batch.
- Eight (d) cases were not deleted because the twin checks less: the two
  `NoSlotClockBootTests` Users Disk cases, the DOS 3.2 master read, the
  damaged-volume timing, the SOS write, the 8 MB RAM disk, the hybrid
  volume write and `MameInstall_BootsInCasso`. The eight on-demand
  `CassoLinkHardwareTests` tools were not deleted either.
- `ScoreBootCheckOnInventory` is now `OnDemand_ScoreBootCheckOnInventory`
  and fails below a score of 75.
- The appendix lists each case under the title it had before these steps.

### Step 5, measured

Step 5 was done on 2026-12-22. Of the 190 (a) cases, 163 are now unit tests
and 27 are scenario tests that were shortened. A case that takes over 1 second
in Debug without load was not moved.

| Suite, Debug | Before step 1 | After step 4 | After step 5 |
|---|---|---|---|
| Scenario, seconds of class time | 5,907 | about 2,520 | 1,103 |
| Scenario, slowest class | 1,158 | 136 | 126 (`Floppy35BootTests`) |
| Unit, slowest of 12 shards | not measured | not measured | 69 |

The scenario figure is one run of every class, three classes at a time, and
includes about a second of process start per class.

| Area | Assigned | Moved | Not moved |
|---|---|---|---|
| Cassette and tape | 17 | 12 | 5 |
| Serial | 31 | 27 | 4 |
| Network and block | 32 | 24 | 8 |
| Capture and timing | 29 | 25 | 4 |
| Boot and machine | 40 | 34 | 6 |
| File and volume | 41 | 41 | 0 |

Checks that the moved cases dropped or changed:

- The launch boot, protected-disk and boot-check cases boot a small synthetic
  disk and not DOS or ProDOS. The //c RAM disk cases call the ROM's block
  driver directly.
- Three time limits have no case: five minutes for 5,000 images, the
  inspector's frame time, and the shared-image idle probe. The moved cases
  count draw calls, clock reads and duplicates found.
- The network and Uthernet block cases read a hard disk card and not a
  UniDisk.
- The Sider cases use a small drive built in memory. Only a scenario case
  lists every partition of the 20 MB default drive.
- The fat-track write covers track 7 and two rings.

Two product findings came out of the work and are not fixed:
`NibbleImageCodec::RotateGapToEnd` does not recognize the 13-sector address
prologue, and the emulated drive erases the half track beside a link write
only when the arm next moves.

### Step 6, measured

Step 6 was done on 2026-12-22 for 64 (b) cases in the boot and guest
classes. 61 are now unit tests and 3 were shortened in place. The scenario
suite is 78 classes and 293 regular cases, 786 seconds of class time in
Debug. The slowest class is `CassoLinkWizardSetupTests` at 97 seconds, which
is step 7 work. The unit suite is 13,535 cases, and its slowest shard of 12
took 72 seconds.

| Group | Assigned | Moved | Not moved |
|---|---|---|---|
| 3.5-inch boots | 20 | 20 | 0 |
| Cards, clock and RAM disk | 20 | 18 | 2 |
| Guest-visible files and boots | 14 | 13 | 1 |
| Guest sector reads and writes | 10 | 10 | 0 |

Checks that the moved cases dropped or changed:

- The 3.5-inch and card boot cases boot a small program and not ProDOS.
  Guest writes are checked as a raw block. A //c write to drive 2 behind a
  UniDisk has no case, and the stock 800K disk boots only on the //c Plus.
- The clock, RAM disk and Language Card cases run ProDOS 1.1.1 from the
  committed `/APPLESOFT` disk and call the MLI. On the //c and //c Plus the
  kernel is put in memory and no drive is read.
- The inspector edit, flux and shared-image cases run a 6502 program that
  reads and writes sectors through the Disk II card. DOS 3.3 is not the
  guest, and no case runs its `SAVE` or `CATALOG` on a flux disk.
- The old `LironCard_EmptyDrivePassesToTheFloppy` had its card in slot 5, so
  the floppy in slot 6 booted first and the card was not exercised. The moved
  case uses slot 7.
- The many-blocks write case fails at three sync groups between sectors and
  passes at six, as the old case did.

### Steps 8 and 9, measured

Steps 8 and 9 were done on 2026-12-23, after the `MachineTests` project was
added with a 10-second limit for cases that run an emulated machine. Step 7
is being done on the 058 branch, which has the virtual-time rig.

The scenario suite is 68 classes and 249 regular cases. Its Debug class time
is 786 seconds, the same as after step 6, for three reasons:

- The classes changed in these steps went from 513 to 430 seconds.
- The protected-game captures now run in Debug, on the protected tracks only.
  They were compiled out of Debug before. That added about 67 seconds.
- The session and wizard classes, which step 7 moves, measured 355 seconds
  against 273 after step 6 with no change to their files. The machine was
  busier during this run.

The unit and machine suites are 13,642 cases.

| Group | Result |
|---|---|
| Cases left over from steps 5 and 6 at 1 to 10 seconds | 24 moved to `MachineTests`, the slowest at 6.8 seconds; 16 not moved |
| Disk command, block count, desk model, archive, Explorer contents and search | 19 moved to `UnitTest`; 39 not moved, because the registry, real files, a filter process or another program's output is the subject |
| Boot check and thumbnail store | `ExplorerBootWorker::Check` reads through `IDiskFileIo`, and `ThumbnailStore` reads and writes through `IThumbnailFiles`. The Full Send file-system check cases moved to `MachineTests` and the thumbnail record cases to `UnitTest`. `ThumbnailStoreFileTests` is a new scenario class for the real files |
| Fetched-disk classes | One guest boot per class (`ScenarioTests/SharedBoot.h`), the Uthernet software on an in-memory network, waits that end on a condition |
| Real-disk classes | One image per file system in the block mode cases, parallel reads, three capture cases moved to `MachineTests` |

A case whose disk, extraction folder or tool is missing now fails with a
message in `ArchiveTests`, `Dos32Tests`, `LargeVolumeTests`, `RdosTests`,
`PartitionTests`, `SiderChdTests`, `GameDataTests`, `BlockModeTests` and the
boot inventory case. The extraction folder comes from
`scripts/FetchCiderPressTestFiles.ps1 -Extract`, which needs `cp2.exe`.

Checks that the cases dropped or changed:

- The Full Send file-system check cases use built disks. The boot worker's
  check is not run on the DOS 3.3 System Master or Choplifter.
- `ExplorerBootWorker::Check` reads with `Win32DiskFileIo` in place of
  `std::ifstream`: a cloud placeholder is downloaded, a short read is an
  error, and a file over 4 GB is an error.
- The DOS 3.2 cases reboot from the saved `.d13` on the ][ plus only. Kermit
  runs on the enhanced //e only. The Uthernet software cases use no Windows
  sockets.
- The protected-disk boot cases stop sooner after the boot, so a loader that
  fails late could pass.
- The capture cases capture the protected tracks and put them back in the
  original image. The seeds are not the read angles that once failed, since
  those came from capturing the whole disk. Choplifter is captured whole and
  in Release only.
- The moved old-Apple, clock and Uthernet virtual drive cases boot DOS 3.3 or
  ProDOS from the committed Merlin disk. The moved Sider cases use a drive
  built by `SiderDefaultImage`.

### After steps 8 and 9

- `HalfTrack_WithTheWholeTracksStream_IsReadAgain_AndHasAStream` is in
  `CassoLinkCaptureBootScenarioTests` again. It took 6.2 s alone and 10.2 s
  on a loaded machine, over the 10-second limit of the machine tests.
- A `SiderInstallTests` case fails when a drive image or SiderWare disk is
  missing. The installer cases have the `OnDemand_` prefix, and
  `CASSO_SIDER_INSTALL` is no longer read.
- Captures in the owner's `Downloads\Casso Full Send` folder were
  rewritten on 2026-12-22, and the hashes in `ScenarioTests/BootInventory.tsv`
  differed for the rows of some of them. The boot check was run on each. The
  DOS 3.2.1 master, Ultima IV disk A and `0027.woz` boot, as listed in
  their rows. Archon D2 attempts 4 and 5 now boot to the title board, so their
  rows changed from did-not-boot to booted.
- `PlatterRendererTests::ZoomFromFitTo600xStaysWithinAFrame` times this
  machine's GPU and took 1.0 s alone. It is now
  `PlatterZoomTimingTests::OnDemand_ZoomFromFitTo600xStaysWithinAFrame` in
  `ScenarioTests`, and it fails on a machine with no hardware device.
- Step 7 is being done on the 058 branch.

## Cases that pass without checking anything

The project rule is that a test that cannot get to its data fails. These
don't follow it.

- **Missing files, logged and passed.** 13 "matches CiderPress" cases in
  `ArchiveTests`, `Dos32Tests`, `LargeVolumeTests` and `RdosTests` need
  `UnitTest/Fixtures/CiderPress/extracted`. `scripts/FetchCiderPressTestFiles.ps1 -Extract` creates that folder with
  `cp2.exe`, and neither this checkout nor the main repo had it. All 12
  `SiderInstallTests`, all 5 `SiderChdTests` and most `CassoLinkSiderTests`
  return a pass without the Sider images. Seven or more `GameDataTests` and
  `VisiCalcTests` do the same without their disks.
- **Unset gates, logged and passed.** The MAME classes,
  `CassoLinkEthernetTests`, `CassoLinkWizardExternalTests` and
  `MameComparisonTests` log "NOT RUN" and return. The sound-device case
  returns with no log line. These should use the `OnDemand_` prefix and fail
  when selected without their setting.
- **"OnDemand" in the title with no gate.** Three `CassoLinkSiderTests`
  cases run whenever the generated images exist and move a 20 MB drive each
  way with a 60-minute limit.
- **No assertion on the result.** `BootScoreTests::ScoreBootCheckOnInventory`
  logged "SCORE 8 of 92 match" in this review's run and passed. Both
  `BootRuleHarnessTests` cases, five of the six comparisons in
  `EveryCardIdle_CostIsBounded`, `PickerTimingTests`, and the last two
  `DeskModelAssetTests` cases with their model files missing are the same.
- **Compiled out.** All of `CassoLinkCaptureScenarioTests` except one case
  is inside `#ifdef NDEBUG`, and `InspectorPerformanceTests` checks nothing
  in Debug.
- **Tied to one PC.** `CassoLinkCaptureScenarioTests` (the saved-reads
  case), `FileSystemVerdictTests`, `RealPascalCpmDiskTests`,
  `Rw18RealDiskTests`, `WozEditRealImageTests`, `BootScoreTests` and one
  `FullSendFileSystemCheckTests` case read the owner's Documents or
  Downloads folders.

## Open questions

1. **Which rule applies to unit tests?** `.github/copilot-instructions.md`
   limits a unit test to one component with every collaborator faked, bans
   "CassoLink connections", counts fixture files as file I/O, and calls for a
   run in milliseconds. Most (a) and (b) cases here run the real host code
   against the real Apple program on a whole emulated machine, as the
   `ProgramRig` tests in `UnitTest/CassoLink` already do. If the new rule
   applies, that section needs rewriting. A proposed wording: a unit test may
   run a whole emulated machine and several real components, with no file,
   socket, registry, window or real clock, inside a time budget.
2. **What is the time budget for one unit test?** A proposal: 1 second in
   Debug, checked from the trx by `RunTests.ps1`, with a short list of
   allowed exceptions. Without a budget the slow cases move and stay slow.
3. **May committed disks be used by unit tests?** About 33 unit test files
   already read the Merlin and CassoExplorer fixtures through
   `FixtureProvider`. Apple's DOS 3.3 is on the committed
   `Disks/Casso/JoyportTest.dsk` (tracks 0 to 2 match the fetched master
   except the greeting), and ProDOS with BASIC.SYSTEM is on a committed
   Merlin disk, whose license is CC BY-NC-ND. A yes moves about 20 more
   guest-visible cases; with a no they stay scenario cases with a shared
   boot.
4. **May `SSC.rom` become a unit fixture?** It is `"fixture": false` in
   `Resources/AssetCatalog.json`, and CI would have to fetch it. Most Super
   Serial cases need only the card's ID bytes, but the bootstrap cases need
   the firmware.
5. **Tools stored as tests.** Move about 20 on-demand cases to CLI commands
   or scripts, or delete them?
6. **MAME twins.** 19 (d) cases in the MAME classes repeat an in-memory
   case, but MAME is an independent model of the drive and the card. Delete
   them, or reduce each MAME class to one run?
7. **Shared boots.** Wait for 045's `IMachineState` and snapshot a booted
   machine, or merge checks into fewer boots now?
8. **Product changes for seams.** `ExplorerBootWorker::Check` and
   `ThumbnailStore` on a file interface, `DiskFileCommit` on `DurableCommit`
   (the emulator's save path never calls `FlushFileBuffers` today), a stream
   overload of `Cpu::DumpTraceToFile`, and the track limits in the first rig
   row. Are these in scope for this work?
9. **Media Foundation in unit tests.** The seven `TapeRecordingTests` cases
   are in memory except for the decoder. Is that allowed in `UnitTest/`?
10. **The capture class.** Run the protected-game captures in the regular
    run limited to the protected tracks, or make them on demand?
11. **The cp2 `extracted` folder.** Commit a hash list in its place, or add
    a script that creates it?

## Appendix: every case

One section per class. "Class" is the classification from the summary.
"Release s" is this review's run and "Debug s" is the saved record; "on
demand" marks a case that the regular run excludes. Line numbers are in the
class's file at `da8e2b37a`.

### CaptureProgramScenarioTests (CaptureProgramScenarioTests.cpp)

Runs `ProgramRig` (`UnitTest/CassoLink/ProgramRig.h`): the real program placed at its address on an in-memory //c, with the host stepped on the test's thread. Disks come from `Dos33Skeleton` or synthetic WOZ data. There is no boot, socket or real wait, and no real file outside the on-demand cases. These are scenario tests only because they are slow. Gates: `CASSO_RAW_WRITE_IMAGE` (350, 1026), `CASSO_PROBE_IMAGE` (1158), `CASSO_SESSION_CAPTURE` (1886).

Waste: whole 35-track disks at 166, 1197 and 1958; rigs built before the gate is checked at 352 (gate 375), 1160 (gate 1171) and 1891 (gate 1905); session timeouts of 60 minutes (1886) and 15 minutes (1958).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AThirteenSectorDisk_IsWrittenAndReadBack_OverTheLink (166) | A 13-sector disk is written and read back intact | a | ProgramRig | Use 2 or 3 tracks. Needs a track range on `CassoLinkThirteenSector::WriteDisk` and `ReadDisk`, or one `WriteNibbleTrack` per track | 1.4 | 27.3 |
| TheDrive_IsTimedInCycles_ForAnyTurn (202) | `TimeDrive` is right for turns of 50,400, 51,000 and 51,600 bits | a | ProgramRig | Use one rig and resize track 0, not three rigs | 0.6 | 11.1 |
| ARawTrack_IsWrittenBitForBit_OverTheLink (278) | A raw track is written bit for bit at positions 20, 22 and 136 | a | ProgramRig | Already small | 0.2 | 4.8 |
| OnDemand_ARawImage_IsWrittenTrackForTrack_OverTheLink (350) | A user's image is written track for track | c | Reads a user's file from an environment variable. It is a tool | Check the gate before building the rig; better as a CLI command | on demand |  |
| TheFatTrackWrite_LeavesTheLastRing_AndTracksFourAndSevenBeside (634) | Only the last ring and the neighbor tracks are on the disk after a fat track write | a | ProgramRig, synthetic WOZ | Already small | 0.5 | 9.0 |
| TheRawWriteAndThirteenSectorModules_EndBelowTheirBuffers (737) | Both modules end below their buffers at $5500 | a | No machine, assembly only | Move into `ModuleFitTests`. Its test at line 104 checks only the module area's outer limit, so this check is not a duplicate | 0.0 | 0.0 |
| ArcsAHalfTrackApart_AreWrittenInOnePass_OverTheLink (774) | Arcs a half track apart are written in one pass at their angles | a | ProgramRig | Already small | 0.2 | 3.2 |
| WholeTracks_AreWrittenAtTheirSourceAngles_OverTheLink (942) | Whole tracks are written at their source angles | a | ProgramRig | Already 3 tracks | 0.2 | 4.2 |
| OnDemand_ARawImagesArcs_AreListed (1026) | Nothing about content; prints a listing | c | A tool that reads a user's file | Move to a CLI command | on demand |  |
| ASectorMissingFromASparseTrack_IsGivenUpOnQuickly (1087) | A missing sector fails in under 12 revolutions | a | ProgramRig | Already small | 0.1 | 2.3 |
| OnDemand_AnImagesBootSector_IsReadQuickly (1158) | Logs how long a user's boot sector takes | c | A tool that reads a user's file | Check the gate before building the rig; move to a CLI command | on demand |  |
| SectorsWithNoDataField_ReadAsZeros_OverTheLink (1197) | Sectors with no data field read as zeros | a | ProgramRig | Writes and reads the whole disk to test track 5; use that track alone | 1.4 | 27.1 |
| ARead_WhoseMarksDifferFromTheRevolutionBefore_IsSentAsCopies (1277) | Reads with differing marks are sent as copies | a | ProgramRig | Already small | 0.1 | 2.2 |
| AWriteProtectedDisk_IsAWriteProtectedWoz (1314) | Write protection is copied to the WOZ | a | ProgramRig | Track 0 only, two rigs; one would do | 0.4 | 6.6 |
| AFirstRead_WithTheArmUnknown_ReadsItsTrack (1344) | A first read finds its track with the arm unknown | a | ProgramRig | Already small | 0.1 | 2.6 |
| WholeTrack_IsReadByteForByte_WithEverySyncMarked (1379) | A whole track is read exactly with each sync marked | a | ProgramRig | Already small | 0.1 | 2.2 |
| AMarkerThatDoesntPass_FailsTheRead_AndTheNextReadWorks (1452) | A missed marker fails one read and not the next | a | ProgramRig | Already small | 0.2 | 3.1 |
| SixTracks_ArePlacedAsTheDrivesTracksAre (1526) | Captured tracks are aligned as they are on the disk | a | ProgramRig | 6 tracks with 3 reads each; use 3 tracks | 0.7 | 10.5 |
| ACaptureStopped_EndsCanceled_AndTheLinkGoesOn (1579) | A stopped capture ends canceled and the link works after it | a | ProgramRig | Already small | 0.1 | 2.2 |
| TwoTracks_CaptureToAWozOfTheSameTracks (1606) | Two tracks capture to an equal WOZ | a | ProgramRig | Already small | 0.3 | 4.6 |
| TwoTracks_CaptureAfterSevenSectorReads_ReadsEachTrackThreeTimes (1666) | The same from another start phase, with three reads a track | a | ProgramRig | Merge with 1606 as a second start phase | 0.3 | 5.1 |
| AShortWeakStretch_AfterAnAddressField_IsCapturedWeak (1715) | A short weak stretch is captured as weak | a | ProgramRig | Already small | 0.6 | 8.5 |
| AnEndingWithThreeZeroBits_IsCapturedAsRead (1762) | An ending with three zero bits is captured as read | a | ProgramRig | Already small | 0.6 | 8.5 |
| OnDemand_ARawCapture_IsTimedAndTitled_ThroughASession (1886) | A session's raw capture has its time and title | b | VirtualLinkRig | Capture 1 or 2 tracks. The title is tested in `CassoLinkDiskTransferTests:110` | on demand |  |
| AWrite_TimesTheDriveAgain_AfterARead (1958) | The drive is timed again for a write after a read (counts 1, 2, 2) | b | VirtualLinkRig, or FakeApple with a count of `kTimeDrive` requests | Reads one whole disk and writes two; FakeApple doesn't need a machine | 2.4 | 36.1 |

### CassoLinkBlockEmulatorTests (CassoLinkBlockEmulatorTests.cpp)

Runs MAME's //c Plus or AppleWin in WSL over TCP 19803 or UDP 6502 with temp files. Gate: `CASSO_BLOCK_EMULATOR` set to `iicplus` or `harddisk`. Waste: `MakeVolume` runs before the gate; it reads a whole 800K volume and a whole 32 MB volume (`kConnectMs` 180,000, `kVolumeMs` 3,600,000, `kFileMs` 180,000); MAME starts without `-Unthrottled`.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheEmulatorsBlockDevices_ReadAsMounted_AndTakeAFile (158) | Block devices of another emulator read correctly and accept a file | c | External emulator is the point | Read a block range or use a small volume; run MAME unthrottled; check the gate first | 0.0 | 0.0 |

### CassoLinkSiderTests (CassoLinkBlockEmulatorTests.cpp)

Runs an enhanced //e with a Sider card in slot 7 and a Super Serial Card in slot 2, the shim placed in memory and the host stepped. The drive is `ScenarioTests/Fixtures/Sider/default.raw` (20 MB, gitignored, generated by the Sider install tests).

The only gate on most cases is that file's presence. **If it is missing they log "SKIPPED" and pass**, which `copilot-instructions.md:598` forbids (a test without its data must fail).

Waste: each test copies 20 MB, runs `kStartCycles` 2,000,000 and sends the block module again. `SSC.rom` is read at 319-324, although the shim drives the 6551 directly. `SiderImageBuilder` already builds a Sider drive in memory, and `CassoLinkSessionTests.cpp:586` has a 1,280-block one. By `specs/054-sider-hard-drive/validation.md`, one pull of the whole drive is 819 s of emulated time.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheWholeDrive_IsListedAfterTheSlotsDrives_WithItsSize (445) | The whole drive is listed last, at its size | a | BlockLinkRig, built drive | Small drive, no SSC.rom | 0.0 | 0.0 |
| BlocksOfTheWholeDrive_AreTheImagesBytes (469) | Blocks read equal the image's | a | BlockLinkRig, built drive | First, last and one block of each partition kind | 0.0 | 0.0 |
| ARequestOfSeveralRuns_IsReadVerified (504) | A request of several runs is read and verified | a | BlockLinkRig | Small drive | 0.0 | 0.0 |
| BlocksWritten_ChangeExactlyThoseBytes (525) | A write changes only its blocks | a | BlockLinkRig | Small drive | 0.0 | 0.0 |
| AReadPastTheEnd_FailsAfterTheBlocksBeforeIt (558) | A read past the end fails after the valid blocks | a | BlockLinkRig | Small drive | 0.0 | 0.0 |
| Eject_Fails (581) | Eject fails on a fixed drive | a | BlockLinkRig | Small drive | 0.0 | 0.0 |
| AnHd20scInSlot7_HasNoWholeDriveUnit (602) | Another card has no whole-drive unit | a | BlockLinkRig | Already in memory | 0.3 | 2.4 |
| FilesPutThroughTheSession_AreOnTheMachinesDrive (690) | Files put over the link are seen by Apple's DOS on the drive | c | Boots Apple's DOS and the SiderWare menu from an installed drive | The transfer half is `CassoLinkSessionTests:723`. Put the file in the image on the PC, boot once, type CATALOG | 0.0 | 0.0 |
| OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession (873) | A whole drive goes both ways | b | VirtualLinkRig with a 1,280-block drive | Not on demand despite its title: it runs whenever the file is there, at 20 MB each way with a 60-minute limit. Move the measurement to a script | on demand |  |
| ABlankDrive_HasNoBlocks (920) | A blank drive has no blocks | a | BlockLinkRig | Already in memory | 0.3 | 1.2 |
| TheReport_ReadsTheCardAndEveryPartition (968) | The Sider report finds the card and each partition on the real ROM | a | BlockLinkRig | One partition of each kind; `SiderReportTests` has the report logic on FakeApple | 0.0 | 0.0 |
| OnDemand_APartitionIsPulled_AndAPushedDriveBoots (1024) | A pushed drive boots to the Sider menu | c | Boots SiderWare, which can't be built in memory | Boot `variant.raw` directly and drop the 20 MB push. The pull half duplicates `CassoLinkSessionTests:965` | on demand |  |
| OnDemand_AnInterruptedPull_Resumes (1093) | A canceled pull resumes | d | Duplicate of `CassoLinkSessionTests:931` and `CassoLinkBlockTransferTests:225` | Uses `Sleep (100)` polling (1118-1120) and a 60-minute limit | on demand |  |

### CassoLinkBlockScenarioTests (CassoLinkBlockTests.cpp)

Runs a //c with a UniDisk 3.5. It boots the fetched ProDOS Users Disk padded to 800K only so that the ROM's SmartPort firmware assigns unit numbers (142-146, `kBootCap` 80,000,000 with an early exit). ProDOS itself is not needed. An 800K `ProDosSkeleton` volume with a small boot block that loops should do. `CassoLinkBlockBootDiskTests` already boots a built disk on an enhanced //e and a //c Plus. **I did not confirm that the //c ROM boots such a block.** Waste: one cold boot for each test. Gate: `CASSO_PROFILE_BLOCKS` (447 only).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheUniDisk_IsListedWithItsSizeAndVolume (250) | The UniDisk is listed with its size and volume | a | BlockLinkRig, built 800K disk | Built boot block | 1.2 | 6.3 |
| Eject_EjectsTheDisk_AndItsReadsFailWithNoDisk (269) | Eject works and later reads fail with no disk | a | BlockLinkRig | Built boot block | 1.3 | 5.8 |
| WaitForADiskOrAKey_EndsOnAKey (286) | The wait ends on a key | a | BlockLinkRig | Built boot block | 1.3 | 5.8 |
| WaitForADiskOrAKey_EndsWhenADiskIsInsertedInTheSecondUnit (307) | The wait ends on a disk in unit 2 | a | BlockLinkRig | Built boot block | 1.3 | 6.7 |
| ARequestOfSeveralRuns_IsReadAsTheDiskHasIt (337) | A 45-block request equals the disk | a | BlockLinkRig | Add 421's start block (275) here | 3.8 | 18.9 |
| ABlockThatFailsInARun_EndsTheReadAfterTheBlocksBeforeIt (364) | A failed block ends the read after the valid ones | a | BlockLinkRig | Built boot block | 1.5 | 7.2 |
| AfterAFloppyRead_TheBlockDevicesAreListed_AndTheRamDiskIsPassedOver (393) | Block devices are listed after a floppy read, without the RAM disk | a | BlockLinkRig | No boot. The DOS 3.3 master is only a readable track 17; use `Dos33Skeleton` | 0.2 | 1.1 |
| Blocks_AreReadAsTheDiskHasThem (421) | A 10-block request equals the disk | d | Subset of 337 | Delete | 1.6 | 7.8 |
| BlockReads_AreProfiled (447) | Nothing; writes a cycle profile to the temp folder | c | A measurement tool | Move to a script | 0.0 | 0.0 |
| Blocks_AreWrittenVerified_AndReadBack (562) | Blocks written are verified and read back | a | BlockLinkRig | Built boot block | 1.7 | 7.5 |

### CassoLinkCaptureScenarioTests (CassoLinkCaptureTests.cpp)

Split after this review, because the class took about 20 minutes. The line
numbers and times below are from before the split.

| Class | File | Cases |
|---|---|---|
| CassoLinkCaptureScenarioTests | CassoLinkCaptureTests.cpp | 223, 316, 336, 496, 990 |
| CassoLinkCaptureBootScenarioTests | CassoLinkCaptureBootTests.cpp | 434, 444, 691, 860 |
| CassoLinkCaptureAngleScenarioTests | CassoLinkCaptureAngleTests.cpp | 871 |
| CassoLinkCaptureAlignScenarioTests | CassoLinkCaptureAlignTests.cpp | 894, 918 |
| EmulatedCaptureTests, in the machine suite | EmulatedCaptureTests.cpp | 454, 623 |

Captures real WOZ images through `ProgramRig` and boots the results with `BootCheck`. Game images come from `Documents\Casso Disks`; the CiderPress samples are fetched. Everything except 223 is inside `#ifdef NDEBUG` (276-1152, with the comment "Unoptimized, they take most of an hour"), so **a Debug run silently omits all of them**. Gates: `CASSO_CAPTURE_WOZ` (918), `CASSO_TRACE_WOZ` with `CASSO_TRACE_DIR` (990).

Waste: the cases that are not on demand do 16 full-disk captures: 316 (1), 336 (1), 434 (2), 444 (1), 860 (1), 871 (6) and 894 (4). Each reads 35 tracks at least three times, plus half tracks. Each boot check can run up to 120 slices of 1,000,000 cycles and continues for 60 slices after the disk has booted (`BootProbe.h:81-84`).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos321SavedReads_PlainTracksFromThreeReads_HaveEverySector (223) | Saved reads from real hardware contain each sector | c | Reads a capture in the owner's `Downloads\Casso Full Send`, so **it fails on any other machine**, and a fetched disk | Already has no machine. Make the file a fixture. The built 13-sector version is in `CaptureProgramTests:3946` onward | 0.7 | 5.8 |
| Dos32Master_IsCapturedTrackForTrack (316) | Apple's DOS 3.2 master captures exactly | c | Apple's disk is fetched and can't be embedded | A few tracks. Move "each track is read three times" to ProgramRig with `StampDiskFixtures::MakeThirteenSector` | 8.4 |  |
| RdosGame_IsCapturedTrackForTrack (336) | An RDOS game captures exactly | c | Fetched game image | A few tracks | 36.0 |  |
| CopyProtectedDisks_AreCapturedTrackForTrack_AndBoot (434) | Two protected disks capture and boot | c | Game images and boot | Capture only the protected tracks; stop the boot check sooner | 109.6 |  |
| Choplifter_TracksWithNoFlux_AreCaptured_AndBoot (444) | Choplifter's tracks with no flux capture and boot | c | Game image and boot | As 434 | 156.9 |  |
| Choplifter_TracksWithNoFlux_AreCapturedAtTheirLength (454) | Tracks with no flux have the right length | a | ProgramRig with a synthetic WOZ (`WozLoader::BuildSyntheticV21`) | Already 2 tracks | 5.4 |  |
| HalfTrack_WithTheWholeTracksStream_IsReadAgain_AndHasAStream (496) | A half track equal to its neighbor is read again | a | ProgramRig | The tested tracks are already synthetic; Choplifter is only the container | 4.3 |  |
| ARevolution_FarFromADrivesTurn_IsNotTheDrivesTiming (623) | An impossible turn time is not used | a | No machine and no file | Move to `CaptureProgramTests` as is | 0.0 |  |
| Choplifter_Spiral_IsWrittenAtItsAngles_AndBoots (691) | A spiral track is written at its angles and boots | c | Game image and boot | Test the angles with a synthetic spiral on ProgramRig, like 774 and 942 above | 11.7 |  |
| RockysBoots_TimingBits_AreCaptured_AndBoot (860) | Timing bits capture and boot | c | Game image and boot | Capture only track 34; `Capture` needs a first-track limit | 45.8 |  |
| ProtectedDisks_ReadFromOtherAngles_AreCaptured_AndBoot (871) | Captures from six start angles boot | c | Game images and boot | One seed for each title, not three, and only the track at fault | 483.4 |  |
| KaratekaAndLodeRunner_ReadFromOtherAngles_AreCaptured_AndBoot (894) | Captures from four start angles boot | c | Game images and boot | One seed for each title; tracks 0 and 27 only | 299.6 |  |
| OnDemand_AnImage_ReadFromOtherAngles_IsCaptured_AndBoots (918) | A user's image captures and boots | c | A tool that reads a user's file | CLI command | on demand |  |
| OnDemand_AnImage_LoaderDriveTrace_IsLogged (990) | Nothing; writes a drive trace | c | A tool: 60,000,000 cycles one instruction at a time | CLI command | on demand |  |

### CassoLinkCassetteScenarioTests (CassoLinkCassetteTests.cpp)

Runs a //e or ][ Plus with `EmulatedCassetteAudio` (already in `UnitTest`) and the host stepped on the test's thread. The only file is the committed `CassoExplorer/dos33.dsk`, which `Dos33Skeleton` with one file can replace. Gate: `CASSO_CASSETTE_AUDIO` (473 only).

Waste: each rig runs a fixed 4 s of emulated time to get to BASIC (180-183), including for cases that place the program directly and don't need BASIC. There are 35-track loops over a slow line at 409, 432, 558 (:570), 593 (:610) and 346.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ATrack_IsReadOverTheCassettePorts_OfAnApple2e (309) | A track is read over the cassette ports | a | CassetteLinkRig | Subset of 321; can be merged | 0.5 | 3.8 |
| TheProgram_LoadsFromTape_AndReadsATrack (321) | The program loads from tape and reads a track | a | CassetteLinkRig | Stop the start-up at idle | 2.4 | 15.4 |
| TheProgram_LoadsFromTape_AndReadsATrack_OnAnApple2Plus (326) | The same on a ][ Plus | a | CassetteLinkRig | Stop the start-up at idle | 2.7 | 17.8 |
| ACassetteSession_ReadsTheDiskToAnImage (346) | A session reads a disk over cassette | b | VirtualLinkRig with a cassette line | One file or 2 tracks; today a whole disk with a 10-minute limit | 7.2 | 39.7 |
| ACassetteSession_SendsTheTape_AndConnects (375) | A session sends the tape and connects | b | VirtualLinkRig with a cassette line | Only the session's waits are real; 5-minute limit | 2.4 | 9.5 |
| AThirteenSectorDisk_IsWrittenOverTheCassettePorts (409) | A 13-sector disk is written over cassette | a | CassetteLinkRig | 1 or 2 tracks | 43.2 | 223.2 |
| ADiskRecording_WritesTheDisk_WithNoPcAnswering (432) | A recording alone writes a disk | a | CassetteLinkRig | 2 tracks; needs a track count on `DiskAudioRecording::Build` | 47.6 | 359.3 |
| TheSoundDevices_SendABurst (473) | A real sound device outputs and captures a burst | c | Real WASAPI hardware | Listens for 3,000 ms. **Passes without a log line when the gate is off** | 0.0 | 0.0 |
| ADamagedProgram_FailsItsCrc_AndIsntLoadedAgain (530) | A damaged tape fails its CRC | a | CassetteLinkRig | Stop the start-up at idle | 0.2 | 1.1 |
| AWholeDisk_IsRead_AndATrackWritten_OnAnApple2Plus (558) | A disk is read and a track written on a ][ Plus | a | CassetteLinkRig | First and last tracks | 9.4 | 78.5 |
| AWholeDisk_IsWritten_OnAnApple2e (593) | A disk is written on a //e | a | CassetteLinkRig | First and last tracks | 38.6 | 406.9 |
| ATrack_IsRead_OverAPoorAudioPath (637) | A track is read through noise | a | CassetteLinkRig | One sector; `CassetteCodecTests:131-185` tests the codec | 0.3 | 2.4 |

### CassoLinkDosProbeTests (CassoLinkDosProbeTests.cpp)

Runs a //c under Apple's DOS 3.3 from the fetched master. No gate. Waste: three cold boots of the same state, each a fixed 15 x 1,020,484 cycles with no early exit (:71). The `Rig (false)` branch (73-77) is never used. The rig is a copy of the one in `PromptProbeTests`, which has the no-DOS versions.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| UnderDos_TheProbe_SendsA5WithinTheProbesWait (166) | The probe responds in time under DOS | c | Apple's DOS can't be embedded | Merge into 198, whose first steps are the same | 0.4 | 2.9 |
| UnderDos_TheProbe_WithEachLinesFirstTwoCharactersLost_SendsA5 (180) | The probe survives lost characters under DOS | c | Apple's DOS | Share one boot. The probe's DOS branch can be a unit test with a stub hook | 0.4 | 2.9 |
| UnderDos_TheBootstrapAndALink_LeaveDosWorkingAfterEscape (198) | DOS works after a link ends | c | DOS and its RWTS are the point | Stop at idle in the boot and in the 2 s and 5 s runs | 1.1 | 9.0 |

### CassoLinkDriveLinksScenarioTests (CassoLinkDriveLinksTests.cpp)

Uses `ExplorerWindowPartsRig` from `UnitTest` with FakeApple: no window, file or socket. No gate. Waste: polls with a real 20 ms `sleep_for` for up to 10 s (55-61).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| FillListAction_LinkUsingItsVirtualDrives_ShowsEachDrivesImage (33) | The list action displays each virtual drive's image | b | Same rig, plus a signal from `FakeAppleFactory` when a virtual drive request is completed | Move beside `CassoLinkListActionsTests:146`, the not-in-use case | 0.1 | 1.6 |

### CaptureCardDosTests (CaptureCardDosTests.cpp)

Runs a ][ Plus with a language card and boots the fetched DOS 3.3 master with an early exit at idle. No gate.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Int_AfterAStoredTurn_IsNotAvailable_AndReturnsToThePrompt (59) | After a capture uses the card's memory, `INT` prints LANGUAGE NOT AVAILABLE | c | DOS's check is the point | Share the DOS boot. What the card's memory contains is a unit test (`CaptureCardTests`) | 0.2 | 3.4 |

### CassoLinkThirteenSectorScenarioTests (CassoLinkThirteenSectorTests.cpp)

Uses `ProgramRig` with the fetched CiderPress DOS 3.2 master and reads the whole disk. No gate.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheDos32Master_IsReadOverTheLink_AsItDecodes (46) | The DOS 3.2 master reads over the link as it decodes | d | Duplicate of CaptureProgramScenarioTests 166 and 1197 | Deleting it loses the real master's irregular tracks. To retain them, read 1 to 3 tracks in the CiderPress scenario group | 0.9 | 8.6 |

### CassoLinkSosDiskTests (CassoLinkSosDiskTests.cpp)

No machine. It uses an in-memory file system; the fetched `sos-demo.dsk` is the only real file. No gate.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| SaveLinkSosDisk_WritesADiskWithTheUsersSos (34) | The saved Apple /// link disk has the user's SOS on it | a | `SosVolumeTests::MakeSosDisk()` builds a SOS disk in memory | Move to `LinkDiskActionsTests`, which has no SOS case | 0.0 | 0.1 |

### CassoLinkAppleIIITests (CassoLinkAppleIIITests.cpp)

Runs MAME's Apple /// over TCP 19801 with temp files. Gate: `CASSO_MAME_APPLE3`. Waste: three whole-disk transfers at 9,600 baud, about 2.5 minutes of line time each, and no unthrottled option in the MAME command (:150). Limits: `kConnectMs` 120,000, `kWholeDiskMs` 600,000, `kFileMs` 180,000.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AnAppleIIIInMame_RunsStory14sOperations (89) | Every link operation works on MAME's Apple /// | c | External emulator | Run unthrottled and do one whole-disk transfer. FakeApple version: `CassoLinkSessionTests:1260` | 0.0 | 0.0 |

### CassoLinkIIgsTests (CassoLinkIIgsTests.cpp)

Runs MAME, KEGS or GSplus over TCP 19802. Gate: `CASSO_IIGS_EMULATOR` set to `mame`, `mame-ssc`, `kegs` or `gsplus`. Waste: up to three whole-disk transfers at 9,600 baud (`kConnectMs` 180,000, `kWholeDiskMs` 600,000). `mame` runs unthrottled and `mame-ssc` does not.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AnAppleIIgs_RunsStory14sOperations (65) | Every link operation works on a IIgs | c | External emulator; Casso has no IIgs | One whole disk, a higher speed after connecting, `mame-ssc` unthrottled | 0.0 | 0.0 |

### CassoLinkOldApplesTests (CassoLinkOldApplesTests.cpp)

Runs a 48K ][ Plus or original ][ with Apple's `SSC.rom` in slot 2 at 9,600 baud, and boots the fetched DOS 3.3 master with an early exit at idle. No gate. Waste: six cold boots, four typed bootstraps and a 35-track loop (:340), which I estimate at 150 s of emulated line time in each of two tests.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheProbe_AtApplesoftsPrompt_SendsA5_OnAnApple2Plus (448) | The probe responds at Applesoft's prompt | a | SscLinkRig, ROM BASIC, no Disk II | No DOS boot | 0.3 | 2.6 |
| TheProbe_AtIntegerBasicsPrompt_SendsA5_OnAnApple2 (449) | The probe responds at Integer BASIC's prompt | a | SscLinkRig, no Disk II | No DOS boot. `LinkBootstrapTests:181` has the text logic | 0.4 | 2.6 |
| TheBootstrap_AndALink_ReadWriteCaptureAndRawWrite_AndExit_OnAnApple2Plus (450) | Bootstrap and each operation work on a ][ Plus | a | SscLinkRig, in-memory disk | 2 tracks; move the CATALOG check to 452 | 3.0 | 26.3 |
| TheBootstrap_AndALink_ReadWriteCaptureAndRawWrite_AndExit_OnAnApple2 (451) | The same on a ][ | a | SscLinkRig, in-memory disk | 2 tracks; move the CATALOG check to 453 | 3.3 | 30.6 |
| ControlReset_DuringALink_EndsAtApplesoft_OnAnApple2Plus (452) | DOS works after Ctrl-Reset during a link | c | Apple's DOS must work afterward (3D0G, CATALOG) | End the fixed 2, 1 and 5 s runs at idle. The prompt part is a unit test, like `CassoLinkSectorTests:422` | 1.2 | 10.5 |
| ControlReset_DuringALink_EndsAtTheOldMonitor_OnAnApple2 (453) | The same with the old Monitor | c | Apple's DOS | As 452 | 1.0 | 11.0 |

### CassoLinkSccScenarioTests (CassoLinkSccTests.cpp)

Runs an enhanced //e patched to look like a IIgs, with `FakeScc8530`. Everything is in memory. No gate. Waste: a fixed `kBootCycles` of 30,000,000 (:249).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AIIgsModemPort_ReadsADisk (238) | The universal disk reads a disk through a IIgs modem port | a | SccLinkRig, moved as is | Stop when "SERIAL PORT 2, 9600" is on the screen | 0.6 | 7.6 |

### CassoLinkSuperSerialScenarioTests (CassoLinkSuperSerialTests.cpp)

Runs a //e with a Super Serial Card in slot 5 and a stepped host. No gate. The reason in the file (45-47) is that `SSC.rom` isn't committed. That reason isn't valid: ROMs can be test fixtures, and this one lacks only `"fixture": true` at `Resources/AssetCatalog.json:124`. Most tests need only the card's ID bytes or no ROM at all.

Waste: a fixed `kBootCycles` of 20,000,000 in seven tests, which could stop at "WAITING FOR THE PC ON:"; a 35-track loop (:431); and a real file, `%TEMP%\CassoSscCloneCard.rom` (:156).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheLinkDisk_OverACardInSlot5_ReadsAndWritesTheDisk (409) | The link disk works over a card in slot 5 | a | SscLinkRig, no firmware | 2 tracks | 1.1 | 7.7 |
| TheUniversalDisk_FindsACardInSlot5_AndReadsADisk (450) | The universal disk finds the card | a | SscLinkRig, ID bytes only (`SuperSerialCardMachineTests:637 MakeIdFirmware`) | Stop on screen text | 0.4 | 4.5 |
| ASuperSerialCard_SendsANakForIIgsSpeed_AndReadsADisk (476) | The card sends a NAK for the IIgs speed and the link works | a | SscLinkRig, ID bytes | Stop on screen text | 0.6 | 4.6 |
| ASuperSerialCard_AtIIgsSpeed_IsListedAt115200 (501) | The card at IIgs speed is listed at 115,200 | a | SscLinkRig, ID bytes | Stop on screen text | 0.4 | 4.1 |
| TheUniversalDisk_DrivesAnSscClonesChip (533) | A clone card's chip is driven directly | a | SscLinkRig, `SetFirmware` with ID $32 | No temp file | 0.5 | 3.9 |
| TheUniversalDisk_RunsAPascalFirmwareCard_ThroughItsFirmware (565) | A Pascal 1.1 card runs through its firmware | a | SscLinkRig | Already has no Apple ROM; stop on screen text | 1.1 | 10.0 |
| TheUniversalDisk_RunsACardWithTheSscsIdAndNo6551_ThroughItsFirmware (598) | A card with the SSC's ID and no 6551 uses its firmware | a | SscLinkRig | As 565 | 1.0 | 12.3 |
| ABareIIe_IsBootstrappedThroughTheCardsFirmware_AndReadsADisk (633) | A //e bootstraps through the SSC's firmware | a | SscLinkRig with `SSC.rom` as a fixture | Merge with 657 | 1.1 | 9.6 |
| AfterEscape_EverySlotsScreenHoles_MatchTheirValuesBeforeTheBootstrap (657) | Exit restores each slot's screen holes | a | SscLinkRig with `SSC.rom` as a fixture | Same bootstrap as 633 | 1.3 | 10.1 |
| ABareIIe_IsBootstrappedThroughTheCassetteInput_AndReadsADisk (700) | A //e bootstraps through the cassette input | a | SscLinkRig | Merge with 721 | 1.0 | 7.8 |
| ACassetteFlip_FailsTheMonitorsCheck_AndTheAudioSentAgainLoads (721) | Damaged audio fails the Monitor's check and a resend loads | a | SscLinkRig | Includes 700's load. Reset the global `LinkFaults` state | 0.7 | 7.0 |

### CassoLinkVirtualDriveScenarioTests (CassoLinkVirtualDriveTests.cpp)

Boots CassoLink ProDOS disks made from the fetched ProDOS Users Disk. The host runs on a `std::jthread` that calls `ServeOne (20)` over a real-clock pair (93-103); it could be stepped on the test's thread. No gate. The driver's logic is already in `VirtualDriveDriverTests` and `CassoLinkVirtualDrivesTests`. Waste: fixed 60,000,000-cycle boots in 215 and 275, and a no-reply wait of up to 200,000,000 cycles (`kNoReplyCap`) in 165.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AProgramSavedToEachVirtualDrive_IsInItsImageOnThePc (165) | BASIC.SYSTEM saves to each virtual drive | c | Apple's ProDOS and BASIC.SYSTEM are the point | Step the host. Drop the no-reply part, tested at `VirtualDriveDriverTests:597` | 0.6 | 3.7 |
| The800KDisk_BootsFromTheInternalDrive_OfAnApple2cPlus (215) | The 800K disk boots on a //c Plus | c | Apple's ProDOS boot | Use `RunUntilIdle`; check only that the installer reports a slot | 3.4 | 28.0 |
| The800KDisk_BootsFromAUniDisk_OnAnApple2e (275) | The 800K disk boots from a UniDisk on a //e | c | Apple's ProDOS boot | As 215. Consider keeping one; `CassoLinkBlockBootDiskTests` has the boot path | 2.7 | 33.4 |

### CassoLinkHardwareTests (CassoLinkHardwareTests.cpp)

22 cases, all `OnDemand_`. RunTests.ps1 excludes them with `FullyQualifiedName!~OnDemand_`. Each also needs an environment variable, and an unset one is a failure: `Assert::Fail (L"CASSO_LINK_PORT isn't set; ...")`. Seven need a real Apple on a COM port. The rest read a user's file and write logs or files to `CASSO_LINK_OUT`. Many have no assertion about the result, so they are tools stored as tests.

Waste: `LogBoot` runs 6 steps of 10M cycles (60M) with no early exit, and BuildAWoz runs it twice. The Wizardry tests boot for 60M cycles (`kBootCycles`), then take 400 samples 997 cycles apart; the first boots two images. The other two each measure all 35 tracks again. RunWithKeys runs 60M cycles, then 30M for each key. The disk event trace runs 100M cycles in slices of 2,000.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| OnDemand_RealApple_CapturesTheDisk (131) | A real drive's disk is captured | c | Real Apple and drive. Host logic is in CaptureProgramTests | Default to a few tracks; whole disk by request | on demand |  |
| OnDemand_RealApple_WritesARawImage (195) | A raw write to a real disk, with two timings within 200 cycles | c | Real drive. Erases the disk. Logic is in the RawWritePass, RawWriteStream and RawWriteArcs unit tests | Call `CassoLinkDiskTransfer::WriteRawDisk`, whose steps it repeats. Write a few tracks | on demand |  |
| OnDemand_RealApple_TimesTheDrive (390) | A real drive's speed | c | Real drive. Unit part: CassoLinkSectorTests | One pass, not 3 | on demand |  |
| OnDemand_RealApple_ReadsTheSectors (432) | All sectors read | c | Real drive | 3 tracks (outer, middle, inner), not 35 | on demand |  |
| OnDemand_RealApple_ProbesTrackZero (495) | Track 0 probe data | c | Real drive. Unit part: DriveProbeTests | Fine as is | on demand |  |
| OnDemand_RealApple_ReadsThePositions (541) | Reads at chosen head positions | c | Real drive | The caller's position list sets the time | on demand |  |
| OnDemand_RealApple_WritesAFatTrack (613) | A fat track written to a real disk | c | Real drive. Unit part: FatTrackWriteTests | Fine as is | on demand |  |
| OnDemand_RealReads_BuildAWoz (787) | Saved reads build a WOZ | d | CaptureProgramTests (`ParseReads`, `BuildWoz`) | Make it a tool. If a saved read exposes a bug, add a small synthetic case to the unit tests | on demand |  |
| OnDemand_RealReads_PositionsThatReadATrack (928) | A count only; asserts tracks > 0 | d | Same unit tests | Make it a tool | on demand |  |
| OnDemand_AnEmulatedWoz_IsCapturedAndBoots (1106) | The Apple program captures a WOZ | a | `ProgramRig` with a WOZ built in memory by `TrackLayoutWriter::BuildWoz` | Capture 1 or 2 tracks with the `last` parameter and compare bits; no boot | on demand |  |
| OnDemand_SyncDelay_IsMeasuredOnEachTrack (1150) | Time from sync to data; log only | a | `ProgramRig` and an in-memory WOZ, with asserted bounds. Only the real-port half needs hardware | 2 tracks; drop the port branch or retain it as a tool | on demand |  |
| OnDemand_StepToSectorZero_IsCounted (1263) | Bytes from a step to sector 0; log only | a | Same | 2 tracks and 2 step reads, not 20 for each track | on demand |  |
| OnDemand_AnImage_Boots (1383) | Nothing asserted about the boot | d | BootProbeTests | Make it a tool | on demand |  |
| OnDemand_ASaveDisk_IsDrawnForItsThumbnail (1417) | `ExplorerBootWorker::DrawSave` draws a frame | a | `TestMachine` plus the in-memory save disks SaveSummaryTests builds (`MakeDisk`, `WizardryScenarioBuilder`). No unit test calls `DrawSave` today, so this fills a gap | No boot is needed; the machine is powered on and not run | on demand |  |
| OnDemand_ImagesInAFolder_AreProbed (1448) | A log of a user's folder | d | BootProbeTests | Make it a tool | on demand |  |
| OnDemand_ImagesInAFolder_AreCheckedAsCassoExplorerChecksThem (1541) | Same, with the boot check. Runs machines together, then each alone | d | BootCheckTests | Make it a tool | on demand |  |
| OnDemand_AWozBuiltToTheMeasuredLayouts_PassesWizardrysTrackCheck (1661) | A built WOZ passes a commercial track check | b | TrackTimingGuest. Unit part today: TrackLayoutWriterTests | A small synthetic check replaces the 60M cycle boot | on demand |  |
| OnDemand_TheMeasuresOfAWizardryDisk_BuildAWozThatPassesItsCheck (1707) | Measure, build, check | b | TrackTimingGuest. Unit part today: TrackMeasuresTests | 3 tracks, not 35 | on demand |  |
| OnDemand_TheMeasuresOfAWizardryDiskOnASlowDrive_BuildAWozThatPassesItsCheck (1745) | Same at a slow drive speed | b | TrackTimingGuest. Unit part today: `Layouts_FromASlowDrive_HaveTheDisksLengths` | Same | on demand |  |
| OnDemand_TheBootSounds_AreWrittenAsFiles (1861) | Writes sound files | d | BootSoundsTests | Make it a tool | on demand |  |
| OnDemand_AnImage_IsRunWithKeys (1874) | Nothing asserted | d | Not a test. The debugger and MCP tools can boot a disk and type keys | Remove or make it a tool | on demand |  |
| OnDemand_ImageFile_LogsTheDiskEventsOfABoot (1999) | Only that the file isn't empty | d | Not a test; a trace tool | Remove or make it a tool | on demand |  |

The last two (d) rows have no unit test that they repeat. They are (d) because they check nothing.

### CassoLinkMame35Tests (CassoLinkMame35Tests.cpp)

4 cases. Gate: `CASSO_35_EMULATOR` is `iicplus`, `iigs` or `iie`; otherwise "NOT RUN". Runs MAME through Mame.ps1, real TCP on port 19804, a `CassoLinkSession` worker thread and temp files.

Waste: the link runs at 9600 baud, and MAME isn't started with `-Unthrottled`, though the Sider tests do that. The whole 800K disk (1,600 blocks) is read. Limits: `kConnectMs` 240,000, `kVolumeMs` 600,000, `kFileMs` 180,000, `kSendMs` 20 minutes. `RunFullSend` polls with a 1,000 ms sleep, and its Lua script waits 5 s and 10 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| The800KUniversalDisk_BootsFrom35_AndReadsTheOtherDrive (64) | The link disk boots from 3.5 and reads the other drive in an emulator that isn't Casso | c | External emulator. Unit part: CassoLinkBlockBootDiskTests | Unthrottled, 115,200 baud, 32 blocks | 0.0 | 0.0 |
| AFullSend_EjectsEach35Disk_AndSendsTheOneInserted_OnAnAppleIIgs (196) | Full Send on a IIgs | c | Casso doesn't emulate a IIgs | Same. Poll every 50 ms, shorten the Lua waits, and share one MAME run with the row above | 0.0 | 0.0 |
| AFullSend_EjectsThe35Disk_AndSendsTheOneInserted_OnAnAppleIIcPlus (212) | Full Send on a //c Plus | d | CassoLinkSessionScenarioTests `OnDemand_AFullSend_Sends35InchDisks_OnAnApple2cPlus`, which can move to VirtualLinkRig | The boot test above runs MAME's //c Plus | 0.0 | 0.0 |
| AFullSend_EjectsEach35Disk_AndSendsTheOneInserted_OnAnAppleIIeWithTheCard (227) | Full Send through the 3.5 card | d | `OnDemand_AFullSend_SendsADiskIiAndAnApple35Card_OnAnApple2eEnhanced`, same rig | Same | 0.0 | 0.0 |

The two (d) rows lose a check against MAME's independent model of the drive's eject. Delete them only after the twins run regularly.

### CassoLinkMameSiderTests (CassoLinkMameSiderTests.cpp)

5 cases. Gate: `CASSO_SIDER_EMULATOR` is `mame`; otherwise "NOT RUN". Runs MAME headless and unthrottled, TCP on port 19806 at 115,200 baud, and the untracked 20 MB `Fixtures/Sider/default.raw`. Each has an in-memory twin in `CassoLinkSiderTests` (CassoLinkBlockEmulatorTests.cpp).

Waste: each test starts MAME again (Files starts it 3 times, the whole-drive test twice). The whole-drive test moves 39,168 blocks each way. Limits: `kWholeMs` 60 minutes, `kListMs` 10 minutes, `kStageMs` 300,000 with 1 s polls.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheWholeDrive_IsListed_ReadAndWritten_OnASiderInMame (268) | List, read and write on MAME's Sider card | c | External emulator, independent model of the card | Retain this as the one MAME run. Add a short report and file check to it. Read a few runs of blocks | 0.0 | 0.0 |
| ABlankDrive_HasNoBlocks_OnASiderInMame (368) | A blank drive has no blocks | d | `CassoLinkSiderTests::ABlankDrive_HasNoBlocks` | | 0.0 | 0.0 |
| TheReport_ReadsTheCardAndEveryPartition_OnASiderInMame (427) | The card report | d | `CassoLinkSiderTests::TheReport_ReadsTheCardAndEveryPartition` and SiderReportTests | | 0.0 | 0.0 |
| FilesPutThroughTheSession_AreOnMamesDrive (756) | Files put on the drive | d | `CassoLinkSiderTests::FilesPutThroughTheSession_AreOnTheMachinesDrive` | | 0.0 | 0.0 |
| TheWholeDrive_IsPulledAndPushed_OnASiderInMame (831) | Whole drive both ways | d | `OnDemand_TheWholeDrive_IsPulledAndPushedThroughTheSession` and `OnDemand_APartitionIsPulled_AndAPushedDriveBoots` | | 0.0 | 0.0 |

### MameComparisonTests (MameComparisonTests.cpp)

4 cases. Gate: `CASSO_MAME_COMPARE` is a folder of images; otherwise "NOT RUN". No MAME runs here in spite of the class name: Casso boots images that were also booted manually in MAME. `kBootCap` is 80M cycles in slices of 100K, with an early exit. The class writes `800k.woz` into the user's folder.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ScsiCard_BootsEachImage (185) | The SCSI card boots three images | d | `BlockDeviceBootTests::ScsiCard_BootsProDosFromAHardDisk`; GuestVisibleTwoImgTests for .2mg | The 32 MB size isn't in the twin. Test it at the media layer | 0.0 | 0.0 |
| Apple35Card_BootsEachImage (214) | The 3.5 card boots .po, .dc42 and .woz | d | Floppy35BootTests: `Apple35Card_BootsProDosFrom800K`, `Apple35Card_BootsAWoz35Image`, and the DiskCopy 4.2 boot | | 0.0 | 0.0 |
| Apple2cPlus_BootsAndRunsTheLoopFourTimesAsFast (245) | Boot, then a speed ratio of 3.8 to 4.0 | d | `Apple2cPlusTests::DelayLoop_RunsFourTimesAsFast` and `Floppy35BootTests::Apple2cPlus_BootsFromTheInternalDrive` | | 0.0 | 0.0 |
| Apple2cPlus_BootsFromTheExternalDrive (286) | Boot from an external drive | d | `Floppy35BootTests::Apple2cPlus_BootsFromAnExternalApple35Drive` | | 0.0 | 0.0 |

`DelayLoop_RunsFourTimesAsFast` doesn't use a disk. It can be a unit test as is.

### SiderMameTests (SiderMameTests.cpp)

3 cases. Gate: `CASSO_SIDER_EMULATOR` is `mame`; otherwise "NOT RUN". Uses untracked SiderWare disks, `default.raw`, temp files and port 19807.

Waste: `CassoInstall_BootsInMame` first runs the whole SiderWare install in Casso (`kInstallCycles` cap 3,000,000,000, plus flat runs of 40M and six of 60M), which SiderInstallTests also does. `kStageMs` is 300,000 with 1,000 ms polls. The first two tests start MAME twice each.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| CassoInstall_BootsInMame (324) | MAME boots a drive Casso made | c | External emulator | Use `SiderDefaultImage::Build`, which `DefaultImage_MatchesTheInstalledDrive` proves is the same drive, in place of the install | 0.0 | 0.0 |
| FilesAddedByCasso_AreListedAndLoadInMame (411) | MAME's DOS and ProDOS read files Casso added | c | External emulator. Casso twin: `Dos_FileAddedByCassoIsListed` | One MAME run for both systems, shared with the row above; poll every 50 ms | 0.0 | 0.0 |
| MameInstall_BootsInCasso (525) | Casso boots `default.raw`. MAME doesn't run | d | `SiderInstallTests::Boot_ShowsTheMainMenu` and `Dos_CatalogListsVolume3`, same file and text | | 0.0 | 0.0 |

### CassoLinkNetworkScenarioTests (CassoLinkNetworkTests.cpp)

10 cases with no gate. All in memory: the real program on an emulated //e, FakeNetworkCards, `SteppedByteStream`. There are no sockets, threads or clock. The only file is the committed `dos33.dsk` through `FixtureProvider`, which unit tests already use. Nothing requires a scenario test; these can move today.

Waste: `kBootCycles` is a flat 30M `RunCycles` (line 44; used at 180, 235, 327 and 407) with no early exit, and each test boots cold. Four tests read all 1,600 blocks. They call `SetProfile` (348), which steps one instruction at a time and updates a map for each one, probably the slowest part of the class.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AnUthernet_ReadsADiskOverUdp | Disk reads over a CS8900A | a | FakeNetworkCards and SteppedByteStream, shared as CassoLinkNetworkRig | Stop the boot when the announcement is sent; read 2 tracks | 0.5 | 4.4 |
| ALanceGs_ReadsADiskOverUdp | Same over a LAN91C96 | a | Same | Same | 0.7 | 4.0 |
| AnUthernetAsAppleWinHasIt_ReadsADiskOverUdp | Same with AppleWin's version of the card | a | Same | 1 track; only the card's behavior differs | 0.5 | 3.8 |
| AnUthernet_TakesItsAddressFromDhcp | DHCP on a CS8900A | a | Same | Stop at the address | 0.4 | 3.8 |
| ALanceGs_TakesItsAddressFromDhcp | DHCP on a LAN91C96 | a | Same | Same | 0.4 | 4.0 |
| AnUthernet_ReadsABlockDevice_WithNoCrc | Block reads without a CRC | a | Same | 64 to 96 blocks, no profile | 16.8 | 147.4 |
| AnUthernet_ReadsABlockDevice_WithItsCrc | Same with a CRC | a | Same | Same; share the boot | 16.6 | 189.2 |
| AnUthernet_ReadsAnEmptyBlockDevice | Runs of empty blocks | a | Same | 64 blocks; share the boot | 16.4 | 180.9 |
| ALanceGs_ReadsABlockDevice_WithNoCrc | Block reads on a LAN91C96 | a | Same | 64 to 96 blocks | 19.2 | 218.3 |
| ALanceGs_SendsAnArpReplyForItsAddress | ARP reply | a | Same | Share the boot | 0.7 | 5.0 |

### CassoLinkEthernetTests (CassoLinkEthernetTests.cpp)

1 case. Gate: `CASSO_NET_EMULATOR` is `lancegs` or `uthernet`; otherwise "NOT RUN". Runs MAME or AppleWin in WSL, with UDP port 6502 and temp files. Limits: `kConnectMs` 120,000, `kWholeDiskMs` 600,000, `kFileMs` 180,000. Waste: three whole-disk transfers.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AnEthernetCard_RunsStory14sOperations (60) | Every link operation over a real network and another emulator's card | c | External emulator and real network | Connect, read 2 tracks, put and get one file. Test the full list of operations with VirtualLinkRig and fake cards | 0.0 | 0.0 |

### CassoLinkUthernetBlockTests (CassoLinkUthernetBlockTests.cpp)

4 cases with no gate, all in memory (`FakeHostNetwork`, `MachineSocketStream`). Nothing requires a scenario test.

Waste: a flat 20M cycle boot (`kBootCycles`, line 49) runs before a wait loop that already exits early (`kWaitCycles` 40M), so the flat run isn't needed. Three tests read all 1,600 blocks; the UniDisk firmware takes about 56,600 of 93,704 cycles a block (validation.md), about 150M cycles each.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheUniDisk_IsReadThroughAnUthernetII | Block reads through a W5100 | a | UthernetProgramTests' rig plus a UniDisk | 64 blocks; no flat boot | 18.4 | 107.7 |
| AnEmptyVolume_IsReadThroughAnUthernetII | Runs of empty blocks | a | Same | 64 blocks; share the boot | 16.4 | 143.8 |
| TheUniDisk_IsReadThroughAnUthernetII_WithNoCrc | Reads with no CRC | a | Same | Same | 16.0 | 143.7 |
| AnApple2Plus_BootsTheLinkDisk_AndReadsATrack_ThroughAnUthernetII | The same path on a ][ plus | a | UthernetProgramTests' rig with a machine parameter | Make it a second machine for `AConnection_LoadsTheProgram_AndReadsAndWritesTheDisk` | 0.3 | 4.7 |

### CassoLinkUthernetVirtualDriveTests (CassoLinkUthernetVirtualDriveTests.cpp)

1 case with no gate. In memory except for Apple's ProDOS Users Disk, which isn't committed (`GuestSession::RequireProDosUsersDisk`). `kListenCap` and `kStepCap` are 100M cycles with early exits.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AProgramSavedToAVirtualDrive_IsInItsImageOnThePc (119) | ProDOS saves to a virtual drive over a W5100 | c | Runs Apple's ProDOS, whose disk isn't in the repo | Move the driver's block reads and writes to a W5100 variant of VirtualDriveDriverTests. Then retain this or its serial twin, `AProgramSavedToEachVirtualDrive_IsInItsImageOnThePc`, not both | 0.3 | 1.6 |

### UthernetLoopbackTests (UthernetLoopbackTests.cpp)

2 cases with no gate. Real Winsock on 127.0.0.1 with ephemeral ports. `PumpUntil` sleeps 1 ms at a time up to 5,000 ms, and finishes as soon as the data arrives. No waste.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TcpRoundTripThroughWinsock (71) | `Win32HostNetwork` TCP | c | The Win32 socket code itself. The rest is in W5100SocketBridgeTests | Fast already | 0.0 | 0.0 |
| UdpRoundTripThroughWinsock (135) | `Win32HostNetwork` UDP | c | Same | Fast already | 0.0 | 0.0 |

### UthernetSoftwareTests (UthernetSoftwareTests.cpp)

3 cases with no gate. They boot third-party disks that scripts/FetchNetworkDisks.ps1 downloads (`ip65.dsk`, `contiki-apple2-3.dsk`), and fail without them. docs/testing.md puts their cost at about a minute.

Waste: real sockets and `PacedRun`, which sleeps to match the real clock, aren't needed to check guest software. Every budget is a flat run: `kBootCycles` 30M, `kProgramLoadCycles` 30M (60M for IPCONFIG), `kMenuLoadCycles` 80M twice, and `kKeyCycles` 3M for each key. `WaitFor` allows 30,000 ms of real time.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Wget65DownloadsAFileThroughAHardwareSocket (316) | IP65's wget works on the W5100 | c | Third-party disk that isn't in the repo. Unit part: UthernetGuestTests | `FakeHostNetwork`, no pacing, `MachineIdle::RunUntilIdle` or screen checks in place of flat runs; share one boot snapshot with Telnet | 1.7 | 15.8 |
| Telnet65RoundTripWithALocalServer (365) | IP65's telnet | c | Same | Same | 1.2 | 9.6 |
| ContikiServesItsPageThroughAPortForward (435) | A guest server through a port forward | c | Same. Unit part: PortForwarderTests, TcpNatTests | Same; screen checks in place of the two 80M runs | 8.2 | 62.3 |

### TcpStreamTests (TcpStreamTests.cpp)

2 cases with no gate. Real `Win32TcpStream` on fixed ports 6597 and 6596. Each has a `Sleep (200)` on the real clock.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AStop_EndsAConnectThatGetsNoAnswer (33) | A stop ends a pending connect in under 1,000 ms | c | Win32 socket code | Request the stop after 20 ms. The connect slice is 100 ms (`s_kConnectSliceMs`) | 0.2 | 0.2 |
| ADroppingStream_DoesNotBlockWhenTheClientStopsReading (59) | Writes to a stalled client finish in under 5,000 ms | c | Same | Wait for the connection in place of `Sleep (200)`; write only enough to fill the socket buffers, not 32 x 64 KB | 0.7 | 1.0 |

### HostFirewallScenarioTests (HostFirewallTests.cpp)

1 case with no gate and no waits. Reads this PC's firewall settings through COM and changes nothing.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ThisPcsFirewall_IsRead (26) | The COM calls work | c | The Win32 firewall code itself. Logic is in FirewallCheckTests, FirewallMonitorTests and FirewallRemedyTests | Fast already | 0.0 | 0.1 |

### CassoLinkWin32SeamTests (CassoLinkWin32SeamTests.cpp)

2 cases with no gate. Real sockets on fixed ports 26530 and 26531, each with a 5 s deadline.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ATcpListenAndConnect_MoveBytesBothWays (58) | The factory's TCP listen and connect | c | Win32 socket code | 10 ms read slices, not 100 ms; an ephemeral port | 0.0 | 0.0 |
| AnAnnouncementOnThisPc_IsReceived (86) | A UDP announcement is received | c | Same | Check before the 100 ms sleep and poll every 5 ms; an ephemeral port | 0.1 | 0.5 |

### CassoLinkSessionScenarioTests (CassoLinkSessionScenarioTests.cpp)

Runs the real `CassoLinkSession` against the real assembled Apple program on an in-memory machine: ][, ][ plus, //e, enhanced //e (Super Serial Card, slot 2), //c, and //c Plus (port 2). Each test makes one `Rig` (two for TwoApples), which cold boots DOS 3.3's master to a prompt, types IN#2, runs the session's bootstrap, and fills an overlay guard area. The line is an in-process pair through `SteppedByteStream`, so the machine runs only when the session reads. There are no sockets and no temp files. The PC's side is on the session's real thread, and the test's thread waits on a condition variable.

Gate: tests with the `OnDemand_` prefix run only from a filter that contains `OnDemand` (`scripts/RunTests.ps1:319`, `FullyQualifiedName!~OnDemand_`). The six `TheSessionsBootstrap_` tests run with every scenario run.

Why a scenario test today: `GuestSession::RequireDos33Master()` (line 409, a fetched Apple disk), `SSC.rom` from the data folder (line 96), and the running time. The DOS master is not essential. It is only a way to get to a prompt and a disk to send. `PowerOnWithNoDisk` in CassoLinkWizardSetupTests.cpp:527 gets to `]` with no disk, and the ][ (old monitor, no autostart) needs Ctrl+B typed at `*`. The other disks are already made in memory (`Dos33Skeleton`, `ProDosSkeleton`) or committed (`UnitTest/Fixtures/CassoExplorer/dos33.dsk`).

Waste:
- One cold DOS boot and one full typed bootstrap per test, 35 rigs in all (34 cases, TwoApples has two). Only the six bootstrap tests are about the bootstrap. The others could start as `ProgramRig` does, with the shim written at $0300.
- The //c Plus rig waits for ROM 05's "UNABLE TO FIND A BOOTABLE DISK", then a flat 3 seconds of machine time (line 433), then the prompt.
- Whole-disk transfers: ReadAndWrite does three (read, write, read) for each of six machines. On the //c Plus each is 800K.
- Full Send polls with `sleep_for` of `kPollMs` = 200 ms (lines 813 and 935). Real-time limits: `kFullSendMs` 2 min, `kBlockSendMs` 10 min, `kFileMs` 10 min, `kBootstrapMs` 10 min, `kWholeDiskMs` 30 min. These are ceilings, but a hang costs that long, and `kFullSendMs` is wall time, so a loaded PC can fail the test.
- `RunBlockFullSend` sends two to four whole disks, plus a later one, for each of nine drive setups. The PC's Full Send logic is already in `UnitTest/CassoLink/FullSendBlockTests.cpp` with a scripted Apple. What only these tests prove is the Apple program's part for each controller: list the drive, read blocks, eject, see an empty drive, see an inserted disk.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| OnDemand_The800KProDosDisk_IsWrittenAndBoots_OnAnApple2cPlus | An 800K CassoLink ProDOS disk written over the link reads back the same and boots | d | Boot: `CassoLinkVirtualDriveTests::The800KDisk_BootsFromTheInternalDrive_OfAnApple2cPlus` boots the same `CassoLinkProDosDisk::Make` disk. Write and read back: OnDemand_ADiskIsReadAndWritten_OnAnApple2cPlus | Delete. The read-back is byte for byte, so the boot adds nothing | on demand |  |
| TheSessionsBootstrap_FindsAnApple2 | IN#2, the typed loader, and Ready with the model "Apple ][" | b | VirtualLinkRig | No DOS; Ctrl+B at the old monitor | 0.6 | 7.8 |
| TheSessionsBootstrap_FindsAnApple2Plus | Same, "Apple ][+" | b | VirtualLinkRig | No DOS | 0.7 | 7.3 |
| TheSessionsBootstrap_FindsAnApple2e | Same, "Apple //e" (the only bootstrap here on an unenhanced //e) | b | VirtualLinkRig | No DOS | 0.7 | 8.0 |
| TheSessionsBootstrap_FindsAnApple2eEnhanced | Same, "Apple //e enhanced" | b | VirtualLinkRig | No DOS | 1.0 | 7.5 |
| TheSessionsBootstrap_FindsAnApple2c | Same with Ctrl+A 14B, "Apple //c (ROM 4)" | b | VirtualLinkRig | No DOS | 1.0 | 8.3 |
| TheSessionsBootstrap_FindsAnApple2cPlus | Same, "Apple //c Plus" | b | VirtualLinkRig | Replace the flat 3 s after reset with a check for the prompt | 0.7 | 9.2 |
| OnDemand_FileOperations_OnAnApple2 | Catalog, read, write, rename, delete on drive 2 through the real program | b | VirtualLinkRig, shim preloaded | Small file; already only a few tracks | on demand |  |
| OnDemand_FileOperations_OnAnApple2Plus | Same | b | VirtualLinkRig | Same | on demand |  |
| OnDemand_FileOperations_OnAnApple2e | Same | b | VirtualLinkRig | Same | on demand |  |
| OnDemand_FileOperations_OnAnApple2eEnhanced | Same | b | VirtualLinkRig | Same | on demand |  |
| OnDemand_FileOperations_OnAnApple2c | Same | b | VirtualLinkRig | Same | on demand |  |
| OnDemand_FileOperations_OnAnApple2cPlus | Same on an 800K ProDOS disk through the block path | b | VirtualLinkRig | Same | on demand |  |
| OnDemand_TwoApples_TransferAtOnce | Two sessions in one process share no state | b | VirtualLinkRig, two instances | An operation of a few tracks or blocks on each, not a whole 800K read and two 140K transfers | on demand |  |
| OnDemand_ADiskIsReadAndWritten_OnAnApple2 | Read, write, and read back a disk | b | VirtualLinkRig | Three tracks (0, 17, 34) at the host level; one whole disk on one machine | on demand |  |
| OnDemand_ADiskIsReadAndWritten_OnAnApple2Plus | Same | b | VirtualLinkRig | Three tracks | on demand |  |
| OnDemand_ADiskIsReadAndWritten_OnAnApple2e | Same | b | VirtualLinkRig | Three tracks | on demand |  |
| OnDemand_ADiskIsReadAndWritten_OnAnApple2eEnhanced | Same | b | VirtualLinkRig | The one whole-disk case | on demand |  |
| OnDemand_ADiskIsReadAndWritten_OnAnApple2c | Same | b | VirtualLinkRig | Three tracks | on demand |  |
| OnDemand_ADiskIsReadAndWritten_OnAnApple2cPlus | Same over an 800K block device | b | VirtualLinkRig | First, middle, and last blocks | on demand |  |
| OnDemand_AFullSend_SendsBothDrives_OnAnApple2 | Full Send of both drives, its text screen rows, Q, the manifest | b | VirtualLinkRig | Send disks made in memory; replace the 200 ms poll with a step hook | on demand |  |
| OnDemand_AFullSend_SendsBothDrives_OnAnApple2Plus | Same | b | VirtualLinkRig | The ][ and ][ plus have the same screen path; one whole send, the other checks the screen rows only | on demand |  |
| OnDemand_AFullSend_SendsBothDrives_OnAnApple2e | Same | b | VirtualLinkRig | Screen rows only | on demand |  |
| OnDemand_AFullSend_SendsBothDrives_OnAnApple2eEnhanced | Same | b | VirtualLinkRig | The one whole send for the 80-column family | on demand |  |
| OnDemand_AFullSend_SendsBothDrives_OnAnApple2c | Same | b | VirtualLinkRig | Screen rows only | on demand |  |
| OnDemand_AFullSend_Sends35InchDisks_OnAnApple2cPlus | Full Send of two internal-type 3.5 drives, eject, and a disk inserted at the pause | b | VirtualLinkRig with block drives | Test list, a few blocks, eject, empty, insert at the host level, with no whole disk | on demand |  |
| OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2eEnhanced | Same with a Disk II and a UniDisk 3.5 card | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_SendsADiskIiAndAnApple35Card_OnAnApple2eEnhanced | Same with the Apple 3.5 card's two drives | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2c | Same with a UniDisk 3.5 on a //c's disk port | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_SendsA35AndADiskIic_OnAnApple2cPlus | Same with a Disk IIc on a //c Plus | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_SendsA35AndAUniDisk_OnAnApple2cPlus | Same with a UniDisk 3.5 on a //c Plus | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2Plus | Same on a ][ plus | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_SendsADiskIiAndAUniDisk_OnAnApple2e | Same on an unenhanced //e | b | VirtualLinkRig with block drives | Same | on demand |  |
| OnDemand_AFullSend_Sends400KDisks_OnAnApple35Card | Same with 400K disks, listed as 800 blocks | b | VirtualLinkRig with block drives | Make this the one whole block Full Send, since 400K is the smallest disk | on demand |  |

### CassoLinkWizardAdtProTests (CassoLinkWizardAdtProTests.cpp)

Boots ADTPro 2.1.0's client from its disk in an emulated enhanced //e, //e, or //c, follows the wizard's ADTPro page's steps as printed, and receives the CassoLink disk from the wizard's connection. ADTPro's disk is committed (`UnitTest/Fixtures/CassoLink/ADTPRO-2.1.0.DSK`) and is read through `FixtureProvider`, as unit tests read fixtures. No Apple master is needed. The Ethernet test uses `FakeHostNetwork`, not real sockets. Not on demand, no gate. A missing `SSC.rom` fails the //e serial test.

Why a scenario test today: running time, `SSC.rom`, and real-time polling. Nothing in it needs to stay out of UnitTest.

Waste:
- `kDsrMs` = 15,000 (line 75). The DSR test requires that nothing is transferred, so `done` never returns true, and `MachineTime::WaitUntil` returns only after the wall time and the machine time have both passed. The test costs at least 15 seconds of real time every run.
- `BootAdtPro` runs a flat 25 seconds of machine time (`kBootCycles`, lines 68 and 802), then `kMenuCycles` 6 s and `kScanCycles` 6 s. Each could end when the needed text is on the screen; the tests already have `IsShown`.
- Every test boots ADTPro from cold: six boots of the same disk. One boot per machine could be shared if the machine can be snapshotted.
- The three serial tests boot the received disk in a second machine (`AssertReceivedDiskConnects`, another flat 25 s, then up to `kReadyMs` 2 min). The received bytes were just compared with the offered ones, and that disk's boot is tested by TheFloppyEmulatorDisk tests in CassoLinkWizardSetupTests.
- A whole 140K transfer per route, limits 8 min serial, 3 min audio, 2 min Ethernet. ADTPro writes in chunks, so a few chunks prove the route.
- Line 1326 writes `CassoAdtProUdpCapture.txt` to the temp folder on every run. It is a fixture generator inside a test and has to go before a move.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheSerialRoute_SendsTheDisk_ToAnApple2eWithASuperSerialCard | The page's steps work in ADTPro and the disk arrives over a card | b | AdtProClientRig | Stop after a few chunks; drop the second boot | 2.9 | 13.2 |
| TheSerialRoute_SendsTheDisk_ToAnApple2cOnPort2 | Same on a //c's port 2 | b | AdtProClientRig | Same; retain the whole disk in only one of the serial tests | 2.2 | 12.2 |
| TheSerialRoute_SendsTheDisk_ToAnApple2cOnPort1 | Same on port 1 | b | AdtProClientRig | Same | 1.8 | 12.3 |
| TheSerialRoute_SendsNothing_ToAnApple2cOnPort1WithDsrNotReady | With DSR not ready, ADTPro sends nothing, and the page has the hint | b | AdtProClientRig | Wait in machine time only: a few seconds after the file name is typed. The hint text is already in `CassoLinkWizardTests::GetDsrHint_` tests | 15.5 | 18.6 |
| TheAudioRoute_SendsTheDisk_ToAnApple2e | ADTPro's audio client receives from the cassette connection | b | AdtProClientRig, audio line | A few chunks. This is the slowest line, so it gains the most | 3.6 | 31.7 |
| TheEthernetRoute_SendsTheDisk_ToAnApple2eWithAnUthernet2 | ADTPro's Ethernet client configured as the page prints receives over UDP | b | AdtProClientRig with FakeHostNetwork | A few chunks; remove the temp file | 1.6 | 25.3 |

### CassoLinkWizardExternalTests (CassoLinkWizardExternalTests.cpp)

The wizard's routes on models Casso does not emulate: a IIgs and an Apple /// in MAME, and an Uthernet or LANceGS in the WSL instance. Real processes, a real TCP or UDP socket, temp folders, and real time.

Gates, each of which logs and returns, so an ungated run counts as a pass:
- `if (EmulatorLink::GetSetting ("CASSO_IIGS_EMULATOR") != "mame")`
- `if (EmulatorLink::GetSetting ("CASSO_MAME_APPLE3").empty())`, and for the ADTPro test `|| source.empty()` with `CASSO_ADTPRO_SOS_DISK`
- `if (run != "lancegs" && run != "uthernet")` with `CASSO_NET_EMULATOR`

TheApple3SosDisk_IsMade_AtTheConnectionPagesSpeed has no gate and needs only the fetched `Disks/Apple/sos-demo.dsk`.

Waste:
- `StartMame` (line 468) does not pass `-nothrottle`, so MAME runs at the speed of the real machine. The Lua script has fixed frame waits on top: `kAdtProFrame` 25 s, `kFirstFrame` 15 s, `kStepFrames` 3 s per step.
- Timeouts: `kConnectMs` 3 min, `kBootstrapMs` 10 min, `kTypedMs` 3 min, `kTransferMs` 4 min, `kDiskMs` 5 and 10 min. Polls and connection retries sleep 500 ms (`kRetryMs`).
- Every test starts MAME again. The two "EndsReady" disk tests repeat the start of the 115,200-baud tests.
- The checklist, route, disk kind, disk size, and page step assertions don't need an emulator, and today they run only when a gate is set.
- The comment on TheEthernetCardDisk_EndsReady indicates that it fails with "uthernet", since the disk's gateway is the address's .1 and libslirp's is 10.0.2.2. That is a known failing mode.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheIIgsCableDisk_EndsReady | The saved 800K disk boots on a IIgs at 9,600 baud and links | d | TheIIgsCableDisk_At115200_CopiesFiles boots the same disk and waits for Ready; `CASSO_IIGS_BAUD=9600` sets this speed | Move the route, disk size, and disk kind assertions to `LinkWizardRoutesTests` first | 0.0 | 0.0 |
| TheIIgsCableDisk_At115200_CopiesFiles | The IIgs links at the page's first speed and copies files | c | External emulator (IIgs) | `-nothrottle`; drop the whole-disk read, which only logs a time and checks a size | 0.0 | 0.0 |
| TheIIgsCableSetup_EndsReady | The Setup page's steps and the 8530 loader work on a IIgs | c | External emulator. The steps are in `LinkWizardRoutesTests::BootstrapSteps_AppleIIgsModemPort_AreIn2AndCtrlA14B`; the 8530 code has unit tests (`ShimSccTests`, `UniversalSccTests`) | `-nothrottle`; type each step when the prompt is on the screen, not at fixed frames | 0.0 | 0.0 |
| TheApple3SosDisk_EndsReady | The SOS disk boots on an Apple /// and links | d | TheApple3SosDisk_At115200_CopiesFiles boots the same kind of disk; `CASSO_APPLE3_BAUD=9600` sets this speed | Move the route and disk kind assertions to `LinkWizardRoutesTests` first | 0.0 | 0.0 |
| TheApple3SosDisk_At115200_CopiesFiles | The /// links at 115,200 and copies files | c | External emulator (Apple ///) and Apple's SOS disk | `-nothrottle`; read a few blocks, not the whole drive | 0.0 | 0.0 |
| TheApple3SosDisk_IsMade_AtTheConnectionPagesSpeed | The SOS disk can be made at the page's first speed | d | `SosVolumeTests::CassoLinkSosDisk_IsMadeAt115200` and `LinkWizardRoutesTests::MakeSettings_Apple3AboveItsFastestSpeed_Is115200` | Delete. If the join matters, two lines in the SosVolume test cover it with its in-memory SOS disk | 0.0 | 0.1 |
| TheEthernetCardDisk_EndsReady | The saved disk links through a real card emulator over UDP | c | External emulator in WSL and real sockets | Shorter connect timeout; fix or remove the "uthernet" mode | 0.0 | 0.0 |
| TheApple3AdtProRoute_SendsTheSosDisk | ADTPro on a /// receives the SOS disk by the page's steps | c | External emulator and ADTPro's SOS disk from a user's path | `-nothrottle`; end the test after a few blocks | 0.0 | 0.0 |
| TheIIgsAdtProRoute_SendsTheDisk | ADTPro on a IIgs receives the disk by the page's steps | c | External emulator | Same. The step text assertions should be in `CassoLinkWizardTests` | 0.0 | 0.0 |

`-nothrottle` needs a trial, since the PC's timeouts are in real time and MAME's null modem has a buffer. `scripts/MameSnapshot.ps1` and `scripts/EmuTargets/Mame.ps1` already use the option.

### CassoLinkWizardSetupTests (CassoLinkWizardSetupTests.cpp)

Follows the wizard's Setup steps as printed, or boots the disk the wizard saves, on emulated ][ plus, //e, enhanced //e, //c, and //c Plus machines, over a card, a port, the cassette ports, an emulated Hayes modem, and an Uthernet II on `FakeHostNetwork`. All of it is in memory and on the machine's clock: there are no real sockets, sound devices, or temp files. Not on demand, no gate.

Why a scenario test today: `SSC.rom` from the data folder, the DOS master in `ReachPrompt` for some tests (line 543), and running time. The audio tests, both //c Plus tests, both tests on port 1, the //c saved disk tests, and the three Uthernet tests don't need a fetched disk or `SSC.rom` at all.

Waste:
- `BootFloppy` runs a flat 25 seconds of machine time (`kBootCycles`, line 1083) and `RunBlockDisk` a flat 60,000,000 cycles (line 1160). The saved disk's program is ready when its title is on the screen, so both can end on that.
- `PowerOnWithNoDisk` runs two flat 3-second waits (lines 531 and 533).
- `WaitUntil` (line 1442) polls with `sleep_for` of 100 ms and measures wall time, up to 4 or 10 minutes.
- Seven tests (four cable, two modem, and the Write page) boot the DOS master only to get to a prompt, then type IN#2 or the port's command. `RunCableSetup` has a `withDos` parameter that turns this off.
- TheWritePage writes and verifies a whole 140K disk, then boots it for another flat 25 seconds.

One thing the DOS boot does prove: IN#2 typed with DOS's input hooks in place. That deserves one thin scenario test on Apple's master (an enhanced //e, card in slot 2, to Ready). It can be one test for this file and CassoLinkSessionScenarioTests together.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot2 | The printed steps and bootstrap get to Ready, slot 2 | b | VirtualLinkRig. The thin scenario with DOS's hooks remains | `withDos` false | 0.7 | 7.7 |
| TheCableSetup_EndsReady_OnAnApple2eWithACardInSlot4 | Same, slot 4 | b | VirtualLinkRig | `withDos` false | 0.7 | 7.3 |
| TheCableSetup_EndsReady_OnAnApple2PlusWithACard | Same on a ][ plus | b | VirtualLinkRig | `withDos` false | 0.6 | 7.0 |
| TheCableSetup_EndsReady_OnAnApple2cPort2 | Same on a //c's port 2 | b | VirtualLinkRig | `withDos` false | 0.6 | 7.9 |
| TheCableSetup_EndsReady_OnAnApple2cPort1 | Same on port 1 | d | TheCableSetup_EndsReady_OnAnApple2cPort1WithDsrNotReady: the same steps, machine, and port with the harder DSR input | Delete | 0.5 | 6.3 |
| TheCableSetup_EndsReady_OnAnApple2cPort1WithDsrNotReady | The one-time setup ignores DSR on port 1 | b | VirtualLinkRig | End the resets at the prompt | 0.5 | 6.8 |
| TheCableSetup_EndsReady_OnAnApple2cPlusPort2 | Same on a //c Plus's port 2 | b | VirtualLinkRig | Same | 0.6 | 6.9 |
| TheCableSetup_EndsReady_OnAnApple2cPlusPort1 | Same on port 1 | b | VirtualLinkRig | Same | 1.1 | 11.8 |
| TheAudioSetup_EndsReady_OnAnApple2e | The cassette steps and the bootstrap's audio get to Ready | b | VirtualLinkRig, audio line (`EmulatedCassetteAudio`, already in UnitTest) | The tape's length is the cost; end at Ready | 1.2 | 15.0 |
| TheAudioSetup_EndsReady_OnAnApple2Plus | Same on a ][ plus | b | VirtualLinkRig, audio line | Same | 0.9 | 27.9 |
| TheModemSetup_EndsReady_OnAnApple2eWithACard | The modem steps dial, and the bootstrap runs over the connection | b | VirtualLinkRig with the file's `Modem` | `withDos` false | 0.7 | 9.4 |
| TheModemSetup_EndsReady_OnAnApple2cPort2 | Same on a //c | b | VirtualLinkRig with `Modem` | `withDos` false | 0.7 | 8.9 |
| TheFloppyEmulatorDisk_EndsReady_OnAnApple2eWithACard | The saved 140K disk boots and links | b | VirtualLinkRig | End the boot at the program's title. `CassoLinkBootDiskTests` covers the disk, not the wizard's settings | 0.6 | 5.6 |
| TheFloppyEmulatorDisk_EndsReady_OnAnApple2c | Same on a //c | b | VirtualLinkRig | Same | 0.4 | 5.8 |
| TheStorageCardDisk_EndsReady_OnAnApple2eWithACard | The saved 800K disk boots from a block device and links | b | VirtualLinkRig with block drives | End the boot at the title, as `CassoLinkBlockBootDiskTests` checks it | 1.2 | 16.2 |
| TheFloppyEmulatorDisk_EndsReady_OnAnApple2cPlus | Same from a //c Plus's internal drive | b | VirtualLinkRig with block drives | Same | 1.0 | 15.8 |
| TheModemDisk_DialsAndEndsReady_OnAnApple2eWithACard | The saved disk dials the PC by itself and links | b | VirtualLinkRig with `Modem` | Already ends at CONNECT. `CassoLinkBootDiskTests::AWifiModemLinkDisk_DialsThePc_AndConnects` has the dial without the wizard's settings | 1.0 | 8.1 |
| TheModemDisk_DialsOnPort2AndEndsReady_OnAnApple2c | Same on a //c, and port 1 is silent | b | VirtualLinkRig with `Modem` | Same | 0.9 | 9.7 |
| TheUthernetDisk_EndsReady_WithAnAddress | The saved disk listens and the wizard's connection connects | b | VirtualLinkRig with FakeHostNetwork (`UthernetProgramTests` has most of it) | End the boot when the card listens | 0.5 | 5.2 |
| TheUthernetDisk_EndsReady_WithAnAddress_InSlot4 | Same with the card in slot 4 | b | VirtualLinkRig with FakeHostNetwork | Same | 0.4 | 4.1 |
| TheUthernetDisk_EndsReady_WithNoAddress | The connection finds the Apple from its announcement | b | VirtualLinkRig with FakeHostNetwork | Same | 0.5 | 4.9 |
| TheWritePage_WritesADiskThatEndsReady_OnAnApple2eWithACard | The Write page's disk is written over the link and boots | b | VirtualLinkRig | Compare the written sectors with the disk that TheFloppyEmulatorDisk test boots, and drop the second boot | 3.3 | 26.5 |

### CassoLinkAdtProAudioScenarioTests (CassoLinkAdtProAudioTests.cpp)

ADTPro 2.1.0's audio client in an emulated //e, served by `CassoLinkHost` over the machine's cassette ports. Both disks are committed fixtures, the audio is `EmulatedCassetteAudio` from UnitTest, and the host, stream, and machine run on the test's one thread. No sockets, sleeps, threads, or fetched files. No gate.

Why a scenario test today: only its running time.

Waste: a flat 25-second boot (`kBootSeconds`), a flat 6-second menu wait twice, then a whole 140K disk over audio, with a limit of 1,200 seconds of machine time (`kDiskSeconds`). Two of the four run over a bare `AdtProAudioByteStream`. A search found no product code that makes one: this file is the only place that constructs it. The product opens `DualCassetteByteStream`.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheAudioClient_SendsADiskToThePc | The client's Send over the bare audio stream | d | TheAudioClient_SendsADisk_OverTheDualStream, the stream the product opens. `AdtProAudioCodecTests` covers the codec | Delete, or retain the stream's coverage with a captured burst | 4.2 | 41.5 |
| TheAudioClient_ReceivesADiskFromThePc | The client's Receive over the bare stream | d | TheAudioRoute_SendsTheDisk_ToAnApple2e in CassoLinkWizardAdtProTests | Delete | 4.5 | 55.1 |
| TheAudioClient_SendsADisk_OverTheDualStream | The client's Send over the stream the product opens | a | The file's `Rig`, whose parts are all in UnitTest already | Boot and menu end on their text; stop after the first chunks and compare those blocks. Without the trim it is too slow for the unit suite | 3.2 | 25.3 |
| TheAudioClient_ReceivesADisk_OverTheDualStream | The client's Receive over the same stream | d | TheAudioRoute_SendsTheDisk_ToAnApple2e: same client, stream, and direction, plus the wizard's settings | Delete | 3.9 | 36.4 |

### FullSendFileSystemCheckTests (FullSendFileSystemCheckTests.cpp)

Writes an image and a manifest to a real temp folder, boots the image with `ExplorerBootWorker::Check` on an emulated enhanced //e, and checks the verdict in the result, the manifest, and the dialog's text. Real files: the fetched DOS 3.3 master and `Choplifter.woz`, read with `GuestSession::FindGameImage` from the user's `Documents\Casso Disks`. No script fetches that file, so the third test fails on any PC without the owner's copy. No gate.

Why a scenario test today: `ExplorerBootWorker::Check` reads the image with `std::ifstream` and stores the thumbnail with `ThumbnailStore`, which works on the file system. The manifest already goes through `IDiskFileIo`.

Waste: one boot probe per test. The first two tests boot the same damaged disk and differ only in the manifest's status, so one boot report could serve both.

Partial unit coverage today: `DiskRepairTests` (repair), `FullSendManifestRenameTests::NoteBoot_WritesTheResult_AndReturnsTheRow`, and `FullSendDialogTests` (status text and Repair). Missing is `Check` itself, including the rule that a raw capture has no verdict of damage.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ADamagedDisk_ThatBoots_IsBad_AndItsRepairedCopyIsOk | A disk that boots with a bad VTOC is Bad, complete, and repairable | b | BootWorkerMemoryRig | `RepairFixtures::MakeDos33Bitmap` with a boot sector that draws and loops, as `BootProbeTests` makes one | 2.0 | 53.9 |
| ARawCapture_WithOddBookkeeping_HasNoVerdictOfDamage | The same damage on a raw capture has no verdict | b | BootWorkerMemoryRig | Same image | 1.8 | 14.6 |
| ACopyProtectedDisk_ThatBoots_HasNoStandardFileSystem_AndIsComplete | A protected disk that boots has no file system and is complete | b | BootWorkerMemoryRig | A made-up WOZ with a boot sector and no catalog, in place of Choplifter | 2.9 | 18.0 |

### GuestVisibleApple2cSerialTests (GuestVisibleApple2cSerialTests.cpp)

Boots an Apple //c from the fetched DOS master or the ProDOS Users Disk and captures what port 1 sends. Scenario today because of the fetched disks. 11.8 s. Waste: each typed line runs a flat `kLineCycles` 1,000,000 (:198), each loader character 3,100 (:203), each loader line 256,000 (:204), and the loader's reply gets a flat `kLoaderCycles` 3,000,000 (:205) with no check for the ready byte.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ListingSentToThePrinterPortIsPacedAtItsBaudRate | PR#1 sends a listing at the port's baud rate | a | RomBasicRig; PR#1 is //c firmware and doesn't need DOS | Get to BASIC by Ctrl+Reset, stop when the last byte is sent | 0.3 | 3.4 |
| LoaderTypedIntoPort1UnderDos_SendsItsReadyByteOnPort1 | The typed CassoLink loader works with DOS's I/O hooks connected | b | CommittedGuestRig (DOS 3.3) | Stop at the $A5 ready byte; share the boot | 0.4 | 3.8 |
| LoaderTypedIntoPort1UnderProDos_SendsItsReadyByteOnPort1 | The same under BASIC.SYSTEM's hooks | b | CommittedGuestRig (/APPLESOFT) | Same | 0.6 | 4.5 |

### GuestVisibleBasicTests (GuestVisibleBasicTests.cpp)

Compares Casso's Applesoft tokenizer and file placement with a DOS 3.3 guest. Scenario today because it reads the master. 11.5 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Tokenize_ProducesTheBytesApplesoftItselfStoresForTheSameListing | Tokenizer output equals what ROM Applesoft stores | d | BasicCorpusTests::TheCommittedListing_TokenizesToExactlyWhatApplesoftStored | Delete | 0.3 | 5.7 |
| Dos33_APlacedListing_IsWhatTheGuestLISTsAndWhatItRUNs | A placed BASIC file loads, lists, and runs in the guest | b | CommittedGuestRig (DOS 3.3) | Shared boot, disk swap | 0.3 | 5.6 |
| RoundTrip_TheMastersOwnGreeting_ComesBackByteForByte | Detokenize then tokenize is the identity on a real program | d | BasicCorpusTests::RoundTrip_TheFixture...; this test doesn't run a machine | Delete | 0.0 | 0.2 |

### GuestVisibleBasicToolsTests (GuestVisibleBasicToolsTests.cpp)

Types a listing into the guest, compares tokens, then runs the original and a renumbered copy. The Applesoft test cold boots DOS twice; the Integer test uses an empty-slot machine and no disk. 8.9 s. Waste: `kResetCycles` 4,000,000 flat (:46).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Applesoft_TokenizedListingMatchesTheGuestAndARenumberedProgramRunsTheSame | Applesoft tokens and renumbering match ROM Applesoft | a | RomBasicRig; no DOS command is used | Remove both DOS boots, use one machine | 0.9 | 6.8 |
| IntegerBasic_TokenizedListingMatchesTheGuestAndARenumberedProgramRunsTheSame | The same for Integer BASIC | a | RomBasicRig; already runs without a disk | Use one machine, stop at the prompt | 0.3 | 2.1 |

### GuestVisibleBootTests (GuestVisibleBootTests.cpp)

Sets a startup program on a disk image, boots it, and checks that the program ran. Scenario because of the fetched DOS master; the ProDOS test already uses the committed /APPLESOFT disk. 9.6 s. Waste: the ProDOS program ends in a jump to itself. That never gets to a prompt, so `RunUntilIdle` runs the full 40,000,000 cycles (`GuestSession.h:250`).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos33_ADiskToldToBootAProgram_RunsItWithNothingTyped | DOS runs the new greeting | b | CommittedGuestRig (DOS 3.3) | Stop at the program's signature bytes | 0.4 | 2.2 |
| Dos33_ABinaryForcedIntoTheGreeting_NeverRuns_WhichIsWhyItIsRefused | DOS can't run a binary greeting | b | CommittedGuestRig (DOS 3.3). Dos33StartupProgramTests has the host-side rule | Same boot as above | 0.1 | 0.8 |
| ProDos_ADiskToldToBootASystemProgram_LaunchesItInsteadOfTheOldOne | ProDOS launches the first .SYSTEM file | b | CommittedGuestRig (/APPLESOFT) | Stop on the signature at $300, not on idle | 1.0 | 6.6 |

### GuestVisibleDirectBootTests (GuestVisibleDirectBootTests.cpp)

Builds a DOS-less boot image in memory and runs it. Four of the five tests use no disk file. 6.9 s. Boots already stop on a program counter.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ADirectBootImage_RunsThePayloadWithNoOperatingSystemAnywhereOnTheDisk | The boot loader runs its payload | a | BootSectorRig | Already stops early | 0.0 | 1.1 |
| APayloadLongerThanOneTrack_ArrivesWholeAndInOrder | Multi-track load order | a | BootSectorRig | Already stops early | 0.1 | 1.0 |
| AnEntryAwayFromTheLoadAddress_IsWhereTheGuestStarts | The entry address is used | a | BootSectorRig | Already stops early | 0.1 | 1.8 |
| APayloadTooLargeForTheBootPath_IsRefusedBeforeAnyDiskExists | Oversize payload is an error | d | DirectBootTests::Build_OneByteOverTheCapacity_IsRefusedWithTheCapacityStated | Delete | 0.0 | 0.0 |
| ADirectBoot_ReachesTheProgramInUnderAQuarterOfWhatTheDos33RouteSpends | Direct boot is much faster than DOS | b | CommittedGuestRig for the DOS half | Or check the direct boot against a fixed cycle limit, which makes it (a) | 0.2 | 3.0 |

### GuestVisibleDiskAccessTests (GuestVisibleDiskAccessTests.cpp)

Boots DOS, then runs CATALOG, SAVE, and RUN with an instruction trace that marks RWTS sector calls. 19.4 s for one test. Waste: `kCommandCycles` 20,000,000 (:39) is single-stepped for each of three commands with no early exit, although a typed line settles in about 1,200,000 cycles by the MachineIdle.h comment.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| CatalogSaveAndRunMarkTheSectorsInRwtsCalls | Sector accesses are attributed to RWTS calls | b | CommittedGuestRig (DOS 3.3; its RWTS matches the master) | Stop each trace when the prompt returns | 1.1 | 19.4 |

### GuestVisibleFluxTests (GuestVisibleFluxTests.cpp)

Converts the master to a flux image, boots it, and saves to it. 26.3 s. Waste: all 35 tracks are converted, and the first test boots twice. DOS, the catalog, and one file occupy only a few tracks.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos33BootsSavesAndCatalogsOnAFluxDisk | A guest reads and writes flux tracks, and the save persists | b | CommittedGuestRig, or GuestSectorRig for the read and write half | Flux for tracks 0 to 2, 17, and one data track; verify the save from the host | 1.0 | 13.8 |
| Dos33LoadsAFilePutOnAFluxDiskFromOutside | A host write to flux is readable by a guest | b | GuestSectorRig | One track | 0.4 | 5.9 |
| Dos33BootsAndSavesOnAFluxDiskMadeByCreate | A newly created flux disk works in a guest | b | CommittedGuestRig | Same reduced tracks | 0.4 | 6.6 |

### GuestVisibleInspectorEditTests (GuestVisibleInspectorEditTests.cpp)

Applies Disk Inspector edits while a guest reads or writes the disk. 55.5 s. The Explorer pair cold boots two machines each. Waste: the reading loop checks its bytes in Applesoft; its ceilings are 20,000 steps of 10,000 cycles (:721, :722) and 400,000 steps of 500 cycles (:723, :724). A short 6502 compare loop needs a small part of that.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AGuestLoadsTheBytesAnAppliedEditPutInAFile | The guest reads edited bytes | b | GuestSectorRig | Read one sector | 0.4 | 6.3 |
| AGuestWritingInALoopEndsAnApplyWait | A guest write ends a waiting apply | b | GuestSectorRig. Mostly in InspectorRequestQueueTests::AGuestWriteEndsTheWaitWithTheReasonAndChangesNothing | One sector write loop | 0.7 | 10.0 |
| ASavedFileIsTheOnlyDifferenceFromTheDiskAsInserted | Compare lists only what the guest saved | b | CommittedGuestRig (needs a DOS SAVE). DiskComparisonTests::AFileOnlyInOneImage has the host half | Shared boot | 0.4 | 6.2 |
| AGuestReadingInALoopSeesAllOldOrAllNewBytes | An apply is atomic to a reading guest | b | GuestSectorRig | 6502 read and compare loop | 0.7 | 10.5 |
| AnExplorerApplyEndsAsExplorerFileCommandsDo | Explorer edits and file commands end the same way in a running machine | b | GuestSectorRig with SharedImageRig-style seams | No DOS; both machines boot one sector | 0.8 | 10.8 |
| AnExplorerApplyOverUnsavedGuestWritesEndsAsFileCommandsDo | The same with unsaved guest writes | b | Same | Same | 1.0 | 11.7 |

### GuestVisibleJoyportTests (GuestVisibleJoyportTests.cpp)

Boots committed disks from `Apple2/Demos` and `Disks/Casso` and drives the BASIC test programs through the Joyport. No fetched disk. 24.6 s. A search of both program listings found no DOS command and no CALL, so DOS is only the loader. Waste: a cold DOS boot in each test, `kRedrawCycles` 3,000,000 flat (:44), and polls of `kStepCycles` 400,000 for up to 200 steps (:211, :214).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheReadoutDiskReadsEverySwitchOfBothJacks | The readout program displays all switches | a | RomBasicRig with the committed listing embedded; overlaps JoyportMachineTests | Poke the tokenized program, no DOS | 0.4 | 2.2 |
| TheTestProgramPassesEveryAtariJoystickStep | The test program passes every step | a | RomBasicRig | Same | 0.6 | 3.7 |
| ThePaddleTestPassesFromTheMenu | The paddle test succeeds | a | RomBasicRig | Same | 0.6 | 3.6 |
| TheSkipKeyPassesOverPaddlesThatAreNotThere | The skip key works | a | RomBasicRig | Same | 0.6 | 3.5 |
| TheBeepOptionStartsOffAndTheMenuTogglesIt | The beep option toggles | a | RomBasicRig | Poll the screen after the key, not 3,000,000 flat | 0.5 | 3.5 |
| AFailedStepIsTriedAgainNotRestarted | A failed step repeats | a | RomBasicRig | Poke the program's timeout counter near its end | 0.9 | 8.0 |

Retain one check that each committed .dsk contains the same tokenized program as its listing; that doesn't need a machine.

### GuestVisibleKermitTests (GuestVisibleKermitTests.cpp)

Installs and configures Kermit-65 from its fetched third-party disk on several machines, then types a command. 99.1 s, the slowest test in the group. Waste: a flat `kSettleCycles` 2,000,000 (:136) after each of about 18 prompts on each of three machines, on top of an 80,000,000 ceiling per wait (:135).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| KermitRunsItsInitFileAndACommandTypedAtItsPrompt | Kermit reads the init file Casso writes and accepts a typed command | c | Third-party disk with Apple's ProDOS, fetched | One machine; replace the settle with a prompt-ready check; seed the configured file so the installer isn't run. Test the init file's text in a unit test | 6.7 | 99.1 |

### GuestVisibleMerlinTests (GuestVisibleMerlinTests.cpp)

Boots the committed Merlin disks after Casso puts a source file on them, and Merlin loads it. 9.8 s. Already polls every 250,000 cycles and exits early. Merlin is the oracle, so no synthetic guest can replace it.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| MerlinLoadsASourcePutBackOntoItsProDosDisk | Merlin reads Casso's source conversion on ProDOS | b | CommittedGuestRig (Merlin side a) | Already exits early | 1.0 | 4.6 |
| MerlinLoadsASourcePutBackOntoItsDos33Disk | The same on DOS 3.3 | b | CommittedGuestRig (Merlin DOS disk) | Already exits early | 1.1 | 5.2 |

### GuestVisiblePascalTests (GuestVisiblePascalTests.cpp)

Boots Apple Pascal from a fetched CiderPress test disk and opens a placed text file. 8.3 s. Already exits early.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ApplePascalsEditorOpensATextFilePutFromThePc | Apple Pascal reads Casso's text conversion | c | Apple Pascal is copyrighted, fetched, and not committed | Already early exit. The put and conversion bytes can be asserted in a unit test | 1.0 | 8.3 |

### GuestVisiblePlacementTests (GuestVisiblePlacementTests.cpp)

Places files on DOS and ProDOS images and has the guest catalog and BLOAD them. 33.2 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos33_APlacedBinary_IsCatalogedByTheGuestAndBloadsToItsAddress | DOS reads a placed binary | b | CommittedGuestRig (DOS 3.3) | Shared boot, disk swap | 1.0 | 14.4 |
| ProDos_APlacedBinary_IsCatalogedAsBinByTheGuestAndBloadsToItsAuxAddress | ProDOS reads a placed binary and its aux type | b | CommittedGuestRig (/APPLESOFT) | Shared boot | 1.5 | 13.4 |
| Dos33_TheStockMastersLockedGreeting_IsRefused_AndTheGuestAgreesItIsLocked | A locked file isn't overwritten, and DOS lists it as locked | b | CommittedGuestRig. DiskPutCommandTests (:507) already has the rejection | Only the guest's `*A` catalog row is new; add it to the first test | 0.8 | 5.4 |

### GuestVisibleProDosTextTests (GuestVisibleProDosTextTests.cpp)

Uses only the committed /APPLESOFT disk. 9.3 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| BasicSystem_ReadsPlainAndHighBitText_AndWritesPlainText | BASIC.SYSTEM reads both text forms and writes plain text | b | CommittedGuestRig (/APPLESOFT) | Shared boot | 1.9 | 9.3 |

### GuestVisibleSharedImageTests (GuestVisibleSharedImageTests.cpp)

Changes an image outside the emulator while a guest runs, then loads the new program. 3.9 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| AProgramRebuiltOutsideTheEmulatorIsLoadableByTheRunningGuest | A running guest reads the reloaded image | b | GuestSectorRig with SharedImageRig seams. SharedImageReloadTests covers the store side | Read one sector before and after | 0.6 | 3.9 |

### GuestVisibleSuperSerialCardTests (GuestVisibleSuperSerialCardTests.cpp)

Runs Apple's Super Serial Card firmware through PR#2 and IN#2 with files on the connector under `%TEMP%\CassoScenario`. 71.4 s. Scenario because of the fetched DOS master, the SSC ROM (fetched to the data folder, not to `UnitTest/Fixtures`), and the temporary files. No test needs DOS. Waste: 17 cold DOS boots in the class, a flat 1,000,000 per line (:312), and 3,000,000 for each delayed listing and file input (:313, :316).

All six are (a) once `FetchRoms.ps1` also puts SSC.rom in `UnitTest/Fixtures`, as it does for the other ROMs. Replace the temp files with the `RecordingSerialEndpoint` that SuperSerialCardMachineTests already uses.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ListingInPrinterModeIsWrittenToTheFileAndTheScreen | Printer mode echoes and sends | a | RomBasicRig + RecordingSerialEndpoint | No DOS, one machine; stop at the last byte | 1.3 | 12.1 |
| ListingInPrinterModeWithTheScreenOffIsWrittenOnlyToTheFile | Screen echo can be turned off | a | Same | Same | 0.5 | 5.7 |
| ListingAtEightyCharactersIsNotEchoedEvenToAnEightyColumnScreen | The 80-character width turns echo off | a | Same | Same | 0.5 | 6.0 |
| LineTypedInCommunicationsModeComesBackThroughALoopbackPlug | Loopback works through the firmware | a | Same, with a loopback endpoint | Stop when the line returns | 1.1 | 10.1 |
| ProgramInAFileOnTheConnectorIsEnteredInCommunicationsMode | IN#2 enters a program | a | Same, with scripted input | Stop when the input is used up and the prompt returns | 1.2 | 12.2 |
| FirmwareCommandsSetTheBaudRateDataFormatAndParity | Ctrl+I commands program the ACIA | a | Same | 25.4 s now for 6 boots; reset the card between cases on one machine | 2.6 | 25.4 |

### GuestVisibleTextScreenTests (GuestVisibleTextScreenTests.cpp)

Boots DOS, types PR#3, and scrapes the 80-column screen. 1.5 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos33_PR3ThenPrint_ScrapesEveryColumn | The scraper reads what the 80-column firmware wrote | a | RomBasicRig; TextScreenScraperTests covers the bank logic | No DOS | 0.4 | 1.5 |

### GuestVisibleTwoImgTests (GuestVisibleTwoImgTests.cpp)

Puts the master in three 2IMG containers, boots, saves, and boots again. Six cold boots, 31.3 s. TwoImgMountTests compares every mounted track with the bare image, writes a track as the guest does, and compares the entire saved file, including header, comment, and creator data (`VerifyWriteBack`, :292 on). I read that code. Once the tracks are identical, a DOS boot adds nothing about 2IMG. For nibbles, the save check is `SecondSave_TwoImgNibbles_HasTheFirstSavesWrites`.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos33_DosOrder_BootsAndSaves | DOS-order 2IMG boots and saves | d | TwoImgMountTests: DosOrder_MountsAsTheDskIsMounted, GuestWrite_DosOrder_ChangesOnlyItsSectors | Delete | 0.8 | 10.4 |
| Dos33_ProDosOrder_BootsAndSaves | ProDOS-order 2IMG boots and saves | d | TwoImgMountTests: ProDosOrder_MountsAsThePoIsMounted, GuestWrite_ProDosOrder_ChangesOnlyItsSectors | Delete | 1.2 | 10.2 |
| Dos33_Nibbles_BootsAndSaves | Nibble 2IMG boots and saves | d | TwoImgMountTests: Nibbles_MountAsTheNibIsMounted, SecondSave_TwoImgNibbles_HasTheFirstSavesWrites | Delete | 0.9 | 10.7 |

### StockDiskBootScenarioTests (StockDiskBootTests.cpp)

Runs BootProbe, BootCheck, and ExplorerBootWorker on the fetched master, with real temporary files and a worker thread. 54.4 s. Waste: default `BootProbe::Limits` (1,000,000 per slice, 60 booted slices, 20 settled slices) make a successful probe run 60,000,000 cycles or more. `BootProbe::Probe` takes a Limits argument and `ExplorerBootWorker::SetLimits` exists, so smaller limits don't need a design change.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Probe_OfTheDosMaster_IsBooted_WithItsFrameAndRows | A booted probe reports a frame and text rows | d | BootProbeTests::Probe_ThatWaitsForAKey_BootsAndKeepsTheScreenBeforeIt | Add nonblank frame and row asserts to a BootProbeTests case, then delete | 2.1 | 13.2 |
| AMachineThatCantBeBuilt_IsPassedOver_AndListed | A machine that fails to build is skipped and listed | a | BootSectorRig in BootCheckTests | Synthetic boot sector, small Limits | 2.0 | 13.2 |
| AQueuedImage_IsBooted_AndItsThumbnailStored | The worker stores a result and thumbnail | b | ThumbnailFileSeam + BootSectorRig | Call `Check` directly with small Limits; no thread wait | 2.0 | 14.2 |
| ARawCapture_TakesTheNameGivenToItsFingerprint | A capture gets its given name | b | ThumbnailFileSeam + BootSectorRig | Same | 1.9 | 13.8 |

### BlankProDosBootTests (BlankProDosBootTests.cpp)

Boots a blank ProDOS disk built in memory and reads its message. No files. 5.7 s. Waste: the guest stops in a loop at $0822, which isn't a prompt, so `RunUntilIdle` spends the full 40,000,000 (:34).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| BlankProDosDisk_PrintsUnableToLoadProDos | The blank disk's boot block prints its message | a | BootSectorRig | Stop at PC $0822 | 0.3 | 5.7 |

### ProDosDeleteBootTests (ProDosDeleteBootTests.cpp)

Deletes QUIT.SYSTEM from ProDOS 2.4.3 and boots into BASIC. 3.2 s. The disk comes from `AssetBootstrap::EnsureStockBootDisk`, which can download it from the network during a test.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| StockDisk_BootsAfterQuitSystemIsDeleted | A directory with a deleted entry boots to the next .SYSTEM file | b | CommittedGuestRig (/APPLESOFT): put a small system file first, delete it, boot | Stop at the BASIC prompt | 0.4 | 3.2 |

### LaunchBootTests (LaunchBootTests.cpp)

Places an image as a command-line launch would, then boots it on every model that takes it. 90.0 s. ProDOS is only the payload. Floppy35BootTests and BlockDeviceBootTests already boot ProDOS on these cards (both scenario tests, reviewed elsewhere). Waste: up to six models per test, an 80,000,000 cap per boot (:39), 32 MB images built and copied, and an 800K WOZ encoded for one boot block.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| A140KDisk_BootsOnEachModel | Each model boots a 5.25" launch | a | BootSectorRig | Synthetic boot sector, stop at its PC | 1.1 | 8.1 |
| An800KDisk_BootsOnEachModelWithAUniDiskCard | Each model boots an 800K launch | a | BootSectorRig (800K boot block) | Same; 30.8 s now | 3.7 | 30.8 |
| A35InchWoz_BootsWhereAn800KImageDoes | A 3.5" WOZ goes to the same drive | a | BootSectorRig | 34.4 s now. LaunchPlacementTests has placement for each model; boot one //e and one //c Plus | 3.7 | 34.4 |
| A32MBHardDisk_BootsOnEachModelWithSlots | A hard disk launch boots | a | BootSectorRig with FakeDiskFileIo | Sparse or small volume | 0.2 | 1.3 |
| A32MBHardDisk_BootChecks_OnThePlacedCard | Boot check uses the card the launch places | a | BootSectorRig with small Limits | 15.4 s now, mostly default Limits | 1.8 | 15.4 |

### LanguageCardBootTests (LanguageCardBootTests.cpp)

Boots a ][+ or ][ with the language card from fetched disks. Not in the timing file. Waste: each key runs a flat 2,000,000 (:35).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2Plus_ProDosUsersDisk_StartsBasic | ProDOS 1.x runs in the ][+ language card | b | CommittedGuestRig (/APPLESOFT), if its ProDOS version runs on a ][+ (not verified) | Stop at the prompt | 0.9 |  |
| Apple2Plus_ProDos243_StartsBasic | ProDOS 2.4.3 runs on a 64K ][+ | c | ProDOS 2.4.3 is fetched, not committed | Stop at the first screen; one key | 1.7 |  |
| Apple2Plus_WithoutTheCard_ProDosStops | ProDOS stops on a 48K ][+ | c | The 2.4.3 message needs that disk. The ProDOS 1.x half can use CommittedGuestRig | Stop when the message is on screen | 1.1 |  |
| Apple2_Dos33LoadsApplesoftIntoTheCard | The master's greeting loads Applesoft into the card | c | Needs the master's HELLO and FPBASIC files, which the committed DOS disks lack. LanguageCardTests covers the banking | Stop at the `]` prompt | 0.3 |  |

### MemoryExpansionBootTests (MemoryExpansionBootTests.cpp)

Boots ProDOS with the slot memory card, then types BASIC lines to use /RAM. 18.3 s. Waste, all five classes: `kResetCycles` 10,000,000 flat (:40), 500,000-cycle menu polls (:103, :390), a 60,000,000 cap (:39), and a boot plus about ten typed lines for each size.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2Plus_ProDosUsesTheRamDisk | ProDOS finds and uses the slot card | b | CommittedGuestRig (/APPLESOFT) | One guest case for the slot card | 0.6 | 4.4 |
| Apple2e_ProDosUsesTheRamDisk | The same on a //e | d | The ][+ case above, plus MemoryExpansionFirmwareTests on both models | Delete once the ][+ case has moved | 0.8 | 6.5 |
| Apple2eEnhanced_CardInSlot7DoesNotStopTheDiskBoot | The boot scan continues past the card | d | MemoryExpansionFirmwareTests::Boot_WithNothingToBootContinuesTheScan | Delete | 0.9 | 7.4 |

### MemoryExpansionSizeBootTests (MemoryExpansionBootTests.cpp)

The same boot with other card sizes. 15.9 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2eEnhanced_ProDosUsesA256KRamDisk | 256K size is reported | d | MemoryExpansionFirmwareTests: Build_EverySlotAndSizeHasTheIdBytes, ProDos_StatusReturnsTheBlockCount | Delete | 0.9 | 7.7 |
| Apple2eEnhanced_ProDosUsesA8MBRamDisk | 8 MB size is reported | d | Same | Delete; check that a read and write above 1 MB is in the unit test first | 0.9 | 8.3 |

### MemoryExpansionApple2cBootTests (MemoryExpansionBootTests.cpp)

The //c's built-in memory expansion under ProDOS. 30.5 s for five boots. The //c ROM has the ProDOS driver, so a unit test can call its entry directly, as MemoryExpansionFirmwareTests::CallProDos does for the slot card.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2c_ProDosUsesA256KRamDisk | The ROM sizes 256K | a | MemoryExpansionFirmwareTests rig on an Apple2c | Direct driver call, no boot | 0.7 | 6.7 |
| Apple2c_ProDosUsesA512KRamDisk | The ROM sizes 512K | a | Same | Same | 0.7 | 6.8 |
| Apple2c_ProDosUsesA768KRamDisk | The ROM sizes 768K | a | Same | Same | 0.7 | 6.7 |
| Apple2c_ProDosUsesA1024KRamDisk | ProDOS uses the //c RAM disk | b | CommittedGuestRig (/APPLESOFT); the one full //c case | Stop at the prompt | 0.6 | 6.4 |
| Apple2c_WithoutTheMemoryHasNoRamDisk | Without the memory there is no RAM disk | a | MemoryExpansionFirmwareTests rig on an Apple2c | Direct driver call | 0.4 | 3.9 |

### MemoryExpansionApple2cPlusBootTests (MemoryExpansionBootTests.cpp)

28.7 s for one boot, about four times a //c boot.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2cPlus_ProDosUsesTheRamDisk | ProDOS uses the //c Plus RAM disk | b | CommittedGuestRig (/APPLESOFT) | Replace the 10,000,000 reset with an early exit | 2.9 | 28.7 |

### MemoryExpansionStockDiskTests (MemoryExpansionBootTests.cpp)

ProDOS 2.4.3 lists the RAM disk in its launcher. 4.9 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2eEnhanced_ProDos24ListsTheRamDisk | ProDOS 2.4.3 finds the RAM disk | c | ProDOS 2.4.3 is fetched, not committed | Retain this one; 2.1 s | 0.3 | 2.1 |
| Apple2c_ProDos24ListsTheRamDisk | The same on a //c | d | The test above plus Apple2c_ProDosUsesA1024KRamDisk | Delete | 0.3 | 2.9 |

### NoSlotClockBootTests (NoSlotClockBootTests.cpp)

Installs Casso's clock driver on a ProDOS image, boots, and checks the date. 118.2 s, the most expensive class in the group. Waste: `kBootCycles` 80,000,000 (:41) through `RunUntilIdle`. The ProDOS launcher and the Users Disk menu don't end at a bare prompt, so the idle test probably never passes and the full cap runs. That is inferred from the code, not measured. The //c Plus test alone takes 41.9 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2e_ProDosReadsTheClock | The driver sets the ProDOS date | b | CommittedGuestRig (/APPLESOFT) + CassoNscInstaller; driver must fit in 8 free blocks (not checked) | Stop when the date bytes at $BF90 change | 1.7 | 6.8 |
| Apple2eEnhanced_ProDosReadsTheClock | The same with ProDOS 2.4.3 as shipped | c | ProDOS 2.4.3 is fetched; retain as the one check of the patched stock disk | Stop when the launcher is on screen and the motor is off | 2.0 | 7.8 |
| Apple2c_ProDosReadsTheClock | The driver finds the clock on a //c | b | CommittedGuestRig | Same as the //e row | 1.3 | 5.8 |
| Apple2cPlus_ProDosReadsTheClock | The driver works at 4 MHz | b | CommittedGuestRig | Same; largest saving | 5.8 | 41.9 |
| Apple2e_UsersDisk_ProDosReadsTheClock | The driver works on ProDOS 1.x | d | Apple2e_ProDosReadsTheClock once it runs on /APPLESOFT | Delete after that move, if that disk is ProDOS 1.x | 1.9 | 16.0 |
| Apple2c_UsersDisk_ProDosReadsTheClock | The same on a //c | d | Apple2c_ProDosReadsTheClock once it runs on /APPLESOFT | Same | 1.3 | 12.6 |
| Apple2PlusWithLanguageCard_BootsWithoutAClock | The driver doesn't stop a machine without a clock | b | CommittedGuestRig | Stop at the prompt | 1.4 | 10.6 |
| Apple2eWithClockOff_BootsWithoutAClock | The same with the clock turned off | b | CommittedGuestRig | Stop at the prompt | 2.0 | 16.7 |

### ProtectedDiskBootScenarioTests (ProtectedDiskBootTests.cpp)

Boots a commercial game's WOZ from `Documents\Casso Disks`. It isn't fetched by any script, and a missing file fails the test. 30.1 s. Waste: default BootProbe Limits.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| RockysBoots_BootsOnTheApple2c | The protection check passes on the IWM | c | Commercial software from the owner's folder | Smaller Limits; skip when absent. Add a unit test with a synthetic track that has the same timing bits | 1.4 | 15.4 |
| RockysBoots_BootsOnTheEnhancedApple2e | The same on the Disk II card | c | Same | Same | 1.4 | 14.7 |

### BasicCorpusFixtureTests (BasicCorpusFixtureTests.cpp)

Types the committed listing into ROM Applesoft and compares with the committed tokens. No disk. 11.7 s. It reads the committed files from the repo and writes a temporary dump when they differ. DemoAssets already embeds both files. Waste: at least 1,000,000 cycles of idle detection per typed line.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheCommittedFixture_IsWhatApplesoftStoresForTheCommittedListing | The committed tokens really came from Applesoft | a | RomBasicRig + DemoAssets | Move on when the prompt returns, not on idle. This is the oracle for the deleted tokenizer test, so retain it | 1.1 | 11.7 |

### Apple2cPlusTests (Apple2cPlusTests.cpp)

Checks the //c Plus accelerator with no disk and no files. 76.0 s. Waste: the Escape test runs `kBoot` 30,000,000 (:135) four times and takes 55.0 s.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| DelayLoop_RunsFourTimesAsFast | The accelerator speeds up a loop | a | TestMachine | 1.1 s | 0.1 | 1.1 |
| OpenAppleReset_ReadsTheKeyWhileTheHoldIsOn | The pressed key is read during reset | a | TestMachine; OpenAppleResetTests is the neighbor | Stop at the first button read | 1.0 | 19.9 |
| EscapeAtPowerOnOrReset_TurnsTheAcceleratorOff | Escape turns the accelerator off | a | TestMachine | Stop when the firmware has written the accelerator setting | 2.6 | 55.0 |

### Apple2cSelfTestTests (Apple2cSelfTestTests.cpp)

Runs the //c ROM's self-test. No disk, no files. 29.3 s. Waste: `kPowerOnCycles` 10,000,000 flat (:28); then checks every 1,000,000 up to 100,000,000 (:29, :31).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2c_BothAppleKeysPassTheSelfTest | The self-test succeeds | a | TestMachine | Stop power-on at the BASIC or drive message | 0.4 | 7.4 |
| Apple2c_WithMemoryExpansion_BothAppleKeysPassTheSelfTest | The same with expansion memory | a | TestMachine | Same | 0.4 | 7.9 |
| ClosedAppleAloneDoesNotStartTheSelfTest | One key isn't enough | a | TestMachine | 13.9 s for two machines; use one and stop at the normal boot | 0.8 | 13.9 |

### Apple2cPlusSelfTestTests (Apple2cSelfTestTests.cpp)

The same on a //c Plus. 21.9 s. The self-test itself may be most of that; it wasn't measured separately.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2cPlus_BothAppleKeysPassTheSelfTest | The self-test succeeds | a | TestMachine | Early exit at power-on | 0.7 | 11.4 |
| Apple2cPlus_WithMemoryExpansion_BothAppleKeysPassTheSelfTest | The same with expansion memory | a | TestMachine | Same | 0.7 | 10.5 |

### A2PicoCardTests (A2PicoCardTests.cpp)

Converts the Users Disk for an A2Pico card and boots the result. 0.5 s. Scenario because of the fetched disk.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| UsersDisk_IsWrittenAsAPoSetAsADriveAndBoots | The converted image is in the right order and boots | a | BootSectorRig; A2PicoCardActionsTests::ConvertA2PicoImage_WritesAProDosVolumeAsAPo already compares every block | Boot a synthetic volume whose boot block checks a later block | 0.1 | 0.5 |

### BlockDeviceBootTests (BlockDeviceBootTests.cpp)

Runs `TestMachine` with the SCSI card or ProFile card over `FakeDiskFileIo`, so no real file is opened except the boot disk's bytes: Apple's ProDOS Users Disk (fetched, `RequireProDosUsersDisk`), or the committed Merlin Pro ProDOS disk. It is a scenario test because of those bytes. Most tests only check that ProDOS's banner appears, which proves that the card's firmware reads blocks. A boot block built in memory proves the same thing. One test is on demand by name (`OnDemand_`), and downloads ProDOS 2.4.3 if it is absent (line 311).

Waste: 21 machines built for 15 cases, none shared. Boots do exit early, in 100,000-cycle slices up to `kBootCap` = 60,000,000 (lines 41, 108). Fixed runs with no exit: `kReadyCycles` = 62,000,000 (555, 577), and `kVolumeCycles` = 1,000,000 per Tab key (292, 365). `HardDisks_RefuseAFloppySizeImage` reads Apple's disk when only its size matters (156). `ScsiCard_DelayBeforeTheFloppyBoots` makes a 32 MB blank image and copies it into the fake file system for all three setups, though only one uses it (660, 673), and it steps one instruction at a time (687).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| HardDisks_RefuseAFloppySizeImage | A 140K or 800K image doesn't mount on a hard disk, with the reason in the media problems | a | TestMachine + FakeDiskFileIo | Use a zero-filled 143,360-byte image instead of Apple's disk | 0.0 | 0.0 |
| HardDisks_MountAnImageOfAnyOtherSize | 64-block and 2,880-block images mount | a | TestMachine + FakeDiskFileIo, no change needed | Already doesn't run any cycles | 0.0 | 0.0 |
| CassoFirmware_BootsProDosFromAHardDisk | Casso's SCSI firmware boots a disk and no SCSI command runs | b | BootPayloadRig | Marker payload, stop when the marker byte appears | 0.0 | 0.0 |
| CassoFirmware_BootSlotStartsTheCardOnII | `bootSlot` 7 starts the card on a ][ | d | Covered by LaunchBootTests.A32MBHardDisk_BootsOnEachModelWithSlots, whose ][ case is a slot 7 SCSI card on Casso's firmware | Retain the assertion there | 0.0 | 0.1 |
| OnDemand_ProDos24_BootsWithThreeScsiDrives | ProDOS 2.4.3 moves the third drive to a free slot and Bitsy Bye lists it | c | ProDOS 2.4.3 is downloaded Apple/third-party software, and its slot remapping is the subject | Stop each Tab as soon as a volume name is on screen. CassoBlockFirmwareTests.SmartPort_ReportsEveryUnit and SmartPort_ReadsAndWritesAnyUnit already cover the firmware side | on demand |  |
| ScsiCard_BootsProDosFromAHardDisk | Apple's SCSI ROM boots a disk at ID 6 with READ(6) | d | Covered by LaunchBootTests.A32MBHardDisk_BootChecks_OnThePlacedCard, which also checks the command log per ID | Delete | 0.0 | 0.4 |
| ScsiCard_GuestWritesReachTheImageAndTwoIdsAreOnline | ProDOS creates a directory, the volume is clean, and a second ID is online | c | Real ProDOS from a disk file. Retain this as the one ProDOS write test for the block device cards | Driver-level writes go to BootPayloadRig. Here, one boot and two commands is enough | 0.3 | 3.2 |
| ProFile_BootsProDosAndWrites | The 5 MB ProFile boots and its ROM's driver writes | b | BootPayloadRig: payload writes one block through the ProDOS block driver | Compare the image's block, no BASIC needed | 0.3 | 3.2 |
| ProFile10_Boots | The 10 MB ROM (341-0299-B) boots | b | BootPayloadRig | Marker payload | 0.0 | 0.2 |
| ProFile_RealTimingBootsWhenReady | The slot scan passes over a drive that isn't ready, and PR#5 boots it later | b | BootPayloadRig. ProFileTests.RealTiming already covers the drive's 60 s | `ProFileDrive::SetRealTiming` takes the CPU clock rate as a parameter. A rate of 20,000 Hz makes the drive ready after 1,200,000 cycles instead of 60,000,000 | 0.7 | 11.0 |
| ProFile_BootsOnEachHostMachine | PR#5 boots the card on a ][+ and a //e | b | BootPayloadRig | Marker payload. Two machines remain | 0.0 | 0.2 |
| ScsiCard_BootsOnEachHostMachine | PR#7 boots the card on a ][+ and a //e | b | BootPayloadRig | Marker payload. Two machines remain | 0.1 | 0.8 |
| ScsiCard_DelayBeforeTheFloppyBoots | The Disk II ROM is entered within 20,000,000 cycles in three setups | a | TestMachine + FakeDiskFileIo | Shrink the blank image. The test logs a figure and asserts almost nothing, so replace the cap with the real bound for each setup | 0.1 | 1.9 |
| ScsiCard_PassesToTheFloppyWithNoBootableDisk | An empty card, or a blank hard disk, lets slot 6 boot | b | BootPayloadRig with a DirectBootBuilder floppy | Marker payload, 2,048-block blank is fine | 0.2 | 3.1 |
| AsShipped_BootsTheFloppyWithNoScsiCard | The stock //e and enhanced //e have no SCSI card and boot slot 6 | b | BootPayloadRig with a DirectBootBuilder floppy | The configuration half doesn't need cycles at all. LaunchBootTests.A140KDisk_BootsOnEachModel also boots both | 0.4 | 6.3 |

### Floppy35BootTests (Floppy35BootTests.cpp)

Runs the UniDisk 3.5 card, the //c and //c Plus disk ports and the 3.5 controller card with Apple's firmware, over `FakeDiskFileIo`. The disks are the ProDOS Users Disk or the DOS 3.3 master (both fetched) or the Merlin Pro disk, padded to 800K. It is a scenario test because of those bytes, and one test needs a fetched copy-protected WOZ (`TrollSportsMath.woz`, asserted present at line 1389, so it fails and doesn't skip). None are on demand.

Waste: 39 machines for 33 cases, and none are shared. Most of them boot ProDOS 1.0 only to look for its banner. Boots exit early in 100,000-cycle slices, up to `kBootCap` = 80,000,000 (51, 113). Fixed runs with no exit: `kIdle` = 8,000,000 on each of three machines (837), `kRanFirst` = 20,000,000 (534), `kIdleCycles` = 5,200,000 (693), `kDeselectCycles` = 3,000,000 (368), and 4,000,000 after the eject call (435). The hi-res hash check has 1,000,000-cycle slices (1358). `Make800K` and the block-order map are copied in BlockDeviceBootTests and LaunchBootTests.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| LironCard_BootsProDosFromAUniDisk | An enhanced //e boots from a UniDisk card | d | LaunchBootTests.An800KDisk_BootsOnEachModelWithAUniDiskCard | Delete | 0.7 | 7.0 |
| LironCard_BootsTheCassoLinkBlockBootDisk | The CassoLink 800K boot disk starts from a UniDisk | d | Unit test CassoLinkBlockBootDiskTests.TheBlockDisk_BootsTheUniversalStage_FromAUniDisk, which checks more (the version) | Delete. The unit test runs a fixed 60,000,000 cycles with no exit, so add the early exit to it | 0.7 | 6.3 |
| Apple2cPlus_BootsTheCassoLinkBlockBootDisk | The same from the //c Plus's internal drive | d | Unit test CassoLinkBlockBootDiskTests.TheBlockDisk_BootsTheUniversalStage_OnAnApple2cPlus | Delete. Same note | 0.4 | 5.1 |
| LironCard_BootsOnTheOtherHosts | PR#5 boots the card on a ][+ and a //e | b | BootPayloadRig | Marker payload. LaunchBootTests boots both hosts too, but by boot slot and not by PR#5 | 1.3 | 14.9 |
| LironCard_BootSlotStartsTheCardOnIIPlus | `bootSlot` 7 starts the card on a ][+ | d | LaunchBootTests.An800KDisk_BootsOnEachModelWithAUniDiskCard, ][+ case | Delete | 0.5 | 8.0 |
| LironCard_TwoChainedUniDisksAreOnline | Two chained drives get bus IDs $81 and $82 | b | BootPayloadRig | Stop when both ID bytes are set, no operating system needed | 1.0 | 9.2 |
| LironCard_EmptyDrivePassesToTheFloppy | An empty UniDisk passes the boot to slot 6 | b | BootPayloadRig with a DirectBootBuilder floppy | Marker payload | 0.1 | 0.8 |
| LironCard_GuestWriteAndEject | A write gets to the image after deselect, and CONTROL code 4 ejects | b | BootPayloadRig: payload writes a block, then calls SmartPort CONTROL | Stop when the image changes and when `HasDisk` is false, instead of 3,000,000 and 4,000,000 fixed cycles | 1.9 | 25.2 |
| Apple2c_BootsProDosFromAUniDiskOnTheDiskPort | The //c boots a UniDisk on its disk port | d | LaunchBootTests.An800KDisk_BootsOnEachModelWithAUniDiskCard, //c case | Delete, moving the drive-count assertion to a unit test | 0.7 | 9.7 |
| Apple2c_FloppyBehindAUniDiskIsDriveTwo | The floppy at the end of the chain is drive 2 | b | BootPayloadRig: payload selects drive 2 and reads a known sector. DiskPortRoutingTests.Apple2c_DriveTwoIsTheBusWithAUniDisk covers part | No DOS boot, SAVE or CATALOG. A real DOS write stays covered by Apple2cPlus_SavesToTheExternalFloppy | 1.3 | 12.3 |
| Apple2c_WithAProtectedDiskInDriveTwo_GetsPastTheSmartPortProbe | The ROM's power-on probe ends with a protected disk in drive 2 | a | TestMachine with two zero-filled disks: the banner appears before anything is read | Already capped at 3,000,000 cycles | 0.0 | 0.2 |
| Apple2cPlus_SecondPowerCycleStartsAtOnce | The disk port's clock survives a second power cycle | a | TestMachine, no disk | Reduce the 20,000,000-cycle run, after confirming that a shorter run fails without the fix | 1.2 | 12.9 |
| Apple2cPlus_BootsFromTheInternalDrive | ROM 05 boots the internal drive | d | LaunchBootTests.An800KDisk_BootsOnEachModelWithAUniDiskCard (//c Plus case), and unit test BootProbeTests.Probe_OfAn800KBootBlock_BootsOnTheIIcPlus | Delete | 0.3 | 6.0 |
| StockDisk800K_Boots | The volume `StockDisk800K::Build` makes is bootable in two drives | b | BootPayloadRig: a ProDosSkeleton volume with the loader in block 0 and the payload in block 1, run through StockDisk800K::Build | StockDisk800KTests already checks that the boot blocks are copied. One drive is enough | 0.6 | 8.2 |
| Apple2cPlus_FastLoad_MaxCoversTheSlowdown_InternalDrive | Max covers every disk slowdown in a load, then stays off | b | BootPayloadRig with a payload of many blocks, then an idle loop | Shorten the 5,200,000-cycle idle to a little over the governor's window, which FloppyTurboGovernorTests covers | 1.5 | 18.7 |
| Apple2cPlus_FastLoad_MaxCoversTheSlowdown_DiskPort525 | The same for a 5.25-inch drive | b | BootPayloadRig with a multi-track DirectBootBuilder floppy | Same | 0.7 | 9.4 |
| Apple2cPlus_EmptyDrivesStayStopped | No motor runs with no disk | a | TestMachine + FakeDiskFileIo, no disk needed | Already exits early | 0.0 | 0.7 |
| Apple2cPlus_InternalDriveStopsAfterANonBootableDisk | The motor stops after a non-bootable disk | a | TestMachine + FakeDiskFileIo, the disk is zeros | Already exits early | 0.0 | 0.9 |
| MotorsStopWhenIdleAfterABoot | Each 3.5-inch drive's motor stops when idle, on three machines | b | BootPayloadRig: payload reads a block, then loops | Stop as soon as the motor is off instead of 8,000,000 cycles on each machine | 3.2 | 40.3 |
| Apple2cPlus_BootsFromAnExternalFloppy | ROM 05 boots slot 6 with the internal drive empty | b | BootPayloadRig with a DirectBootBuilder floppy | Marker payload | 0.3 | 2.7 |
| Apple2cPlus_BootsAWriteProtectedFloppy | The same with the sense line high | b | BootPayloadRig with a DirectBootBuilder floppy | Combine with the test above as a second case | 0.3 | 2.6 |
| Apple2cPlus_SavesToTheExternalFloppy | DOS 3.3's RWTS writes at the right speed on the accelerated machine | c | The timing of DOS's write code is the subject, and the DOS 3.3 master can't be embedded | One boot and one SAVE. Check the image instead of a CATALOG | 1.9 | 23.8 |
| Apple2cPlus_SavesAFileOfManyBlocksToTheInternalDrive | ROM 05 writes many blocks without overrunning a sector gap | b | BootPayloadRig: payload writes 32 blocks through the ROM's block driver | Every block is compared, which is stronger than today's block count of 33 | 5.1 | 47.5 |
| Apple2cPlus_BootsTheInternalDriveAheadOfTheFloppy | Boot order with a disk in both | b | BootPayloadRig, a different marker on each disk | Marker payload | 0.6 | 6.7 |
| Apple2cPlus_BootsAFloppyBehindAnEmptyUniDisk | An empty UniDisk passes the port through | b | BootPayloadRig with a DirectBootBuilder floppy | Marker payload | 0.4 | 3.3 |
| Apple2cPlus_BootsFromAnExternalApple35Drive | The external Apple 3.5 Drive boots | b | BootPayloadRig | Marker payload | 0.3 | 5.7 |
| Apple2cPlus_UniDiskBehindAnApple35DriveIsOnline | The UniDisk becomes unit 3 | b | BootPayloadRig | Stop when the ID byte is set | 0.5 | 7.5 |
| Apple2cPlus_BootsAFloppyBehindAnEmptyApple35Drive | An empty Apple 3.5 Drive passes the port through | b | BootPayloadRig with a DirectBootBuilder floppy | Marker payload | 0.2 | 2.9 |
| Apple35Card_BootsProDosFrom800K | The 3.5 controller card boots an 800K disk | d | StockDisk800K_Boots and MotorsStopWhenIdleAfterABoot boot the same machine from the same card | Delete, moving the firmware assertion to one of them | 0.1 | 1.4 |
| Apple35Card_GuestWriteReachesImage | GCR written through the SWIM decodes to the blocks written | b | BootPayloadRig: payload writes a block | Compare the image's block | 0.6 | 9.0 |
| Apple35Card_BootsAWoz35Image | The card boots a 3.5-inch WOZ | b | BootPayloadRig + Woz35Builder | Marker payload. LaunchBootTests.A35InchWoz_BootsWhereAn800KImageDoes covers the UniDisk and the //c Plus, not this card | 0.2 | 2.2 |
| Apple35Card_DiskCopy42OnAnUnenhancedIIe | A DiskCopy 4.2 image boots, and a guest write updates its checksum correctly | b | BootPayloadRig + DiskCopy42Container | BlockDeviceMediaTests.DiskCopyChecksums covers the checksum with no machine | 0.6 | 8.8 |
| TrollSportsMath_ProtectedWozRunsOnTheDrivesItSupports | A copy-protected disk runs on two drives and falls to BASIC on a third | c | Copyrighted third-party software whose protection is the subject | Three independent boots of up to 60,000,000 cycles. Split into three tests so the shards run them in parallel, and check the hash every 100,000 cycles | 2.5 | 32.3 |

### SiderChdTests (SiderChdTests.cpp)

Runs MAME's `chdman.exe` as a child process on real files under the temp folder, with a limit of 10 minutes per run (42). It returns early when `chdman.exe` is not in `%LOCALAPPDATA%\Programs\MAME` or when a Sider image is absent: "SKIPPED: chdman.exe is not in ..." (58) and "SKIPPED: {} is not on this machine" (75). Those early returns are reported as passes.

Waste: two images of about 20 MB and 10 MB, each compressed with seven codec choices, one after another (140, 162): 14 chdman runs, where the unit suite's `ChdImageTests` already covers zlib, LZMA, Huffman, FLAC and Zstandard hunks from bytes in memory. The ProDOS test uses a 32 MB volume (200).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ChdmanFilesOfTheDefaultImage_ReadByteIdentical | Casso reads chdman's files, seven codecs | c | External program (chdman) and real files | Make a small raw disk in memory instead of the 20 MB image, and run the codecs in parallel | 0.0 | 0.0 |
| ChdmanFilesOfThe10MbImage_ReadByteIdentical | The same with two heads | c | External program | Run the default codec only. Only the geometry differs | 0.0 | 0.0 |
| ChdmanFileOfAProDosDisk_OpensAsTheVolume | A 512-byte-sector CHD opens as ProDOS, and a write survives chdman's extract | c | External program | Use a few thousand blocks. ChdImageTests.BlockChd_PacksWith512ByteSectorsAndOpensAsProDos covers Casso's side | 1.1 | 7.7 |
| CassoWrittenChd_PassesChdmanVerifyAndExtracts | chdman accepts a CHD Casso wrote | c | External program | Use the synthetic Sider drive in ChdImageTests so the MAME-made image isn't needed | 0.0 | 0.0 |
| SiderDriveWrite_IsSavedIntoTheChdFile | A block written by an attached drive is in the CHD after eject, and the rest is the same | a | TestMachine + FakeDiskFileIo, with the synthetic Sider drive from ChdImageTests. The chdman verify at the end is optional today | No cycles are run. CassoWrittenChd covers the verify | 0.0 | 0.0 |

### SiderInstallTests (SiderInstallTests.cpp)

Runs an enhanced //e with the Sider card in slot 7 over `FakeDiskFileIo`, with SiderWare, DOS 3.3, ProDOS and Apple Pascal. The images are read from `ScenarioTests/Fixtures/Sider`, which git doesn't track. Gate: `ReadFixture` logs "SKIPPED: ScenarioTests\Fixtures\Sider\{} is not on this machine" (125) and each test returns, which is reported as a pass.

Every one of the 12 cases needs `default.raw`, `default-10mb.raw` or `variant.raw`. The review checkout has only the five SiderWare disks, so all 12 would pass there without checking anything. This breaks the project rule that a test that can't get to its data fails. `scripts/MakeSiderReferenceImages.ps1` makes `default.raw` and `variant.raw` with MAME, and I found no script that makes `default-10mb.raw` (specs/054 research.md line 268 covers extracting it from a CHD).

Waste, with fixed runs that have no early exit:
- `InstallOnBlankDrive`: 40,000,000 (471) + 40,000,000 (472) + six screens of `kScreenCycles` = 60,000,000 each (477 to 480) + 20,000,000 (490), a minimum of 460,000,000 cycles before the install's work, plus up to eight steps of 20,000,000 (482).
- `Install_SecondDrive`: 40,000,000 (610) + 360,000,000 (617) + 20,000,000 (629), a minimum of 420,000,000, then a second boot.
- Both ProDOS tests: 80,000,000 after the B key (347, 704).
- Pascal: six steps of 20,000,000 (741 to 751).
- Each test boots to the Sider menu again: 10 of the 12 boot, and most of those take the same path into DOS.
- The two install tests and the second-drive test write a whole drive to compare a 256-byte partition table.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Boot_ShowsTheMainMenu | The reference drive boots to the menu | d | Every Dos_ test calls BootToMenu, which asserts the same menu. SiderMameTests.MameInstall_BootsInCasso covers it too | Delete | 0.0 | 0.0 |
| Dos_CatalogListsVolume3 | DOS catalogs volume 3 | d | Dos_SavedFileIsInTheImage catalogs volume 3 after the same boot | Delete, moving "DISK VOLUME 003" there | 0.0 | 0.0 |
| ProDos_HasBothVolumesOnline | /HARD1 and /HARD2 are online with the table's sizes | d | ProDos_BothUnitsAreOnTheFirstDrive checks both sizes with a second drive attached | Delete | 0.0 | 0.0 |
| Dos_SavedFileIsInTheImage | A file DOS saves is in the image | c | SiderWare and DOS 3.3 are third-party software | Combine with Dos_FileAddedByCassoIsListed and Dos_SecondDriveAbsent_IsAnIoError in one DOS boot | 0.0 | 0.0 |
| Dos_FileAddedByCassoIsListed | DOS lists a file Casso wrote | c | Same | Same boot | 0.0 | 0.0 |
| Install_Blank20MbDrive_MatchesTheReference | The unmodified installer completes on 20 MB and writes the reference table | c | Third-party installer is the subject | Wait for each screen's text instead of 60,000,000 cycles a screen. Drop if Install_SecondDrive stays, which runs the same installer | 0.0 | 0.0 |
| Install_Blank10MbDrive_MatchesTheReference | The same on 10 MB | c | Same | Same. On demand only: DefaultImage_MatchesTheInstalledDrive covers the 10 MB layout | 0.0 | 0.0 |
| DefaultImage_MatchesTheInstalledDrive | SiderDefaultImage builds the installed drive byte for byte at both sizes | c | SiderWare disks and the installed image are third-party files | Already about a second (specs/054 validation.md line 174). This is the best value in the class | 0.0 | 0.1 |
| Install_SecondDrive_WritesOnlyTheSecondImage | An install on drive 2 selects ID bit $02 and doesn't change drive 1 | c | Third-party installer | Wait for screen text. SiderCardTests.TwoDrives_IdBitSelectsEachController covers the card | 0.0 | 0.0 |
| Dos_SecondDriveAbsent_IsAnIoError | DOS reports an I/O error for an absent second drive | c | DOS 3.3's response is the subject | Same DOS boot as above. SiderCardTests.OneDrive_SecondIdBitSelectsNothing covers the card | 0.0 | 0.0 |
| ProDos_BothUnitsAreOnTheFirstDrive | ProDOS's two units are both on drive 1, by ID bit $01 | c | ProDOS Users Disk | Use RunUntilIdle instead of the fixed 80,000,000 | 0.0 | 0.0 |
| Pascal_FilerListsTheSiderUnits | Apple Pascal's Filer lists units 9 to 12 | c | Apple Pascal 1.3 is a fetched disk | Wait for each prompt instead of six fixed 20,000,000 steps | 0.0 | 0.0 |

All of these tests could use an image built at class setup by `SiderDefaultImage::Build` from the SiderWare disks and the fixture ROM's monitor. That removes the need for MAME on every test except DefaultImage_MatchesTheInstalledDrive. The monitor used must be the one the installer copied, and I didn't check that the enhanced //e fixture ROM produces identical bytes.

### BootRuleHarnessTests (BootRuleHarnessTests.cpp)

Runs `BootProbe` over a folder of the user's disk images on every machine the boot check uses, on all but two cores, and writes TSV files. On demand twice over: the `OnDemand_` prefix, and environment variables ("NOT RUN: set CASSO_BOOT_RULES_CORPUS and CASSO_BOOT_RULES_OUT to record", 423). `endedSlices = slices + 1` (314) turns off the probe's early exit on purpose, so most probes can run to the 120 slices of 1,000,000 cycles in `BootProbe::Limits`.

These are data-collection tools, not tests. Neither one checks a verdict.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| OnDemand_Record | Nothing. It saves probe slices for a corpus | c | The user's disk collection, real files | Move it to a script or a CassoCli command, out of the test DLL | on demand |  |
| OnDemand_Verify | Nothing. It writes verdicts for shortened runs | c | Same | Same | on demand |  |

### BootScoreTests (BootScoreTests.cpp)

Runs the boot check over the 92 rows of `BootInventory.tsv` (60 booted, 9 did-not-boot, 15 not-bootable, 8 not-tested). 11 rows are in the repository folder (8 tracked demos and 3 fetched Apple disks) and the rest are under the owner's Downloads folder. A missing disk is skipped (435, 522), and the test fails only when no disk at all was found (439, 543). Threads run on all cores but two, at below-normal priority.

Waste and defects:
- `ScoreBootCheckOnInventory` never checks its score. Mismatches, false passes and false failures are logged (453 to 482) and nothing asserts on them, so a regression in every disk passes.
- Each probe can run 120 slices of 1,000,000 cycles, on more than one machine model.
- `Casso/Disks/ProDOS 2.4.3 800K.po` is in the inventory twice.
- The file is read and hashed again for the second test.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ScoreBootCheckOnInventory | Logs how many verdicts match | c | Real commercial and user disks | Assert zero false passes and a minimum score. Run the tracked demos by default and the rest on demand. BootProbeTests and BootCheckTests cover the rules with disks built in memory | 0.4 | 112.0 |
| UnemulatedHardwareMatchesTheInventory | The Apple ///, IIgs and Z-80 rule is right for every disk | c | Same. No machine runs, so the cost is reading files | Fine as is. UnemulatedHardwareTests covers each rule in memory | 1.0 | 6.7 |

### Woz35FileTests (Woz35FileTests.cpp)

Builds an 800K ProDOS volume in memory as a 3.5-inch WOZ, runs the `disk put` command over `FakeDiskFileIo`, and reads the file back. No real file, clock or machine. Nothing in it needs the scenario suite. A 70,000-byte file (37) is larger than needed.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Put_WritesAFileToA35InchWoz | A file put on a 3.5-inch WOZ reads back identical | a | FakeDiskFileIo + Woz35Builder, as DiskPutCommandTests does for other formats | A 1,024-byte file. LargeVolumeTests.Save_A35InchWoz_ChangesOnlyTheBlocksTrack covers the save itself | 0.4 | 5.9 |

### PerformanceTests (EmulationPerformanceTests.cpp)

Release-only timings against `QueryPerformanceCounter`. In Debug the class has only a method that logs a message. Cost is small: 6,100,000 cycles, 1,000,000 idle probes, and 4,400,000 engine cycles.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| CycleEmulation_MeetsBudget | 1,000,000 cycles take at most 97.75 ms | c | Real clock: speed is the subject | Already short. Take the fastest of a few runs so a busy host doesn't fail it | 0.1 |  |
| SharedImageIdleProbe_CostsNothingTheUserCanFeel | The per-frame change check costs almost nothing | a | SharedImageRig: assert that a check with no pending change doesn't read a file or make an identity call, and reads the clock once | Counts replace the clock. `ApplyPendingReload` already has that structure | 0.1 |  |
| DiskEngine_FluxPlaybackCostsAboutWhatBitsDo | Flux playback takes at most 1.5 times bit playback | c | Real clock | Already short. According to its comment, a tight budget is checked manually | 0.1 |  |
| CycleEmulation_SkippedInDebug | Nothing: it logs a line | d | No test to duplicate. It is an empty pass | Delete, and exclude the class from Debug builds |  |  |

### IdleDevicePerformanceTests (IdleDevicePerformanceTests.cpp)

Builds machines with idle storage cards and no images. Two of the three tests count instructions or compare state and never read a clock.

Waste: `EveryCardIdle_CostIsBounded` calls `CompareRuns` six times. Each call runs two machines through 2,000,000 settling cycles and seven runs of 4,000,000, so 60,000,000 cycles a call and 360,000,000 in all. Only the first call's ratio is asserted (291). The other five calls (279 to 289) only log.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| EveryCardIdle_SkippedPassesEndWhereRunPassesEnd | Skipped idle passes end with the same CPU registers and RAM | a | TestMachine + FakeDiskFileIo | Cut the 12,000,000-cycle run to a few hundred thousand. Apple35ControllerCardTests.DeviceCpu_SkippedIdlePassesEndWhereRunPassesEnd covers the mechanism on a synthetic loop, and this one covers the real firmware's loops | 0.8 | 3.7 |
| EveryCardIdle_DeviceCpusSkipTheirIdleLoops | Idle card CPUs run under one instruction per 100 Apple cycles | a | TestMachine + FakeDiskFileIo | 400,000 cycles produces the same ratio | 0.1 | 0.4 |
| EveryCardIdle_CostIsBounded | All idle cards cost less than twice the machine's time | c | Real clock | Remove the five per-card comparisons that assert nothing: 360,000,000 cycles become 60,000,000 | 3.7 | 15.6 |

### InspectorPerformanceTests (InspectorPerformanceTests.cpp)

Release-only timings with disks built in memory. In Debug each test logs a line and passes. The unit suite already has clock-based tests for the same targets, against the no-real-clock rule: `FileMapTests.TheMapIsBuiltWellWithinATenthOfASecond`, `DiskComparisonTests.TwoDisksCompareWellWithinASecond`, `DiskComparisonTests.OneHundredSixtyFluxTracksCompareWithinFiveSeconds` and `DiskAnalyzerTests.AnalyzingA140KDiskTakesUnder100Milliseconds`. The owner should pick one suite for them.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| MappingADamagedVolumeTakesUnder100Milliseconds | SC-015: a map builds in 100 ms, four file systems | d | FileMapTests.TheMapIsBuiltWellWithinATenthOfASecond has the same 100 ms target, for an undamaged DOS 3.3 disk only | If the damaged case matters, change that test's disk | 0.1 | 0.0 |
| PublishingTheDriveStateCostsUnder2PercentOfAFrame | SC-005: publishing costs under 2% of a frame | c | Real clock | 700 frames of emulation is about 12,000,000 cycles. 100 frames is enough. InspectorStatusPublisherTests covers behavior | 0.3 | 0.0 |
| AnalyzingAFluxTrackFitsItsShareOfASecond | SC-003: a flux track analyzes in 25 ms | c | Real clock | Already one track. The count of four analyzed quarter tracks can go to DiskAnalyzerTests | 0.0 | 0.0 |
| ComparingAFluxTrackFitsItsShareOfTheTargets | SC-021: comparison time | d | DiskComparisonTests.OneHundredSixtyFluxTracksCompareWithinFiveSeconds and TwoDisksCompareWellWithinASecond | Delete | 0.0 | 0.0 |
| PaintingThePlatterAndStripFitsAFrameAtEveryZoom | SC-004: painting fits a frame at each zoom | a | MockDxuiPainter, as in PlatterViewTests: assert an upper limit on paint calls at each zoom | The call count is what grows with a regression, and it doesn't need a clock | 0.0 | 0.0 |

### PickerTimingTests (PickerTimingTests.cpp)

Writes 500 real images to the temp folder, lists them twice through `CassoExplorerBrowser` with the Win32 file system, and polls the worker with `sleep_for (1 ms)` for up to 60 seconds (89, 101). The times are only logged, and written to `%TEMP%\CassoPickerTiming.txt` (146), which is left behind. Not on demand.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| FiveHundredImages_AreListedWithBothColumns | A folder's images get both columns | d | Unit tests ImageVolumeFactsTests.FolderListingFillsTheColumnsInTheBackground and PickerColumnTests.ReturningToAFolderReadsNothing | Delete. If the timing is needed, make it an on-demand script | 0.4 | 4.0 |

### CollectionScaleTests (CollectionScaleTests.cpp)

Builds 5,000 gzipped images in memory over `FakeDiskFileIo`, walks them and finds the 100 planted copies. The clock is read only for a limit of 300 seconds (38, 127). specs/033 tasks.md line 1977 has 8 s in Release for this test. Debug will be slower.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| FiveThousandImages_ListedAndEveryCopyFound_InUnderFiveMinutes | Every image is listed, every copy is found and nothing else | a | FakeDiskFileIo, as CollectionToolsTests does | 60 images with 10 copies and no clock. CollectionToolsTests.FindDuplicates_FindsTheCopiesInEveryContainer covers the matching, and this adds "nothing else is reported". Retain 5,000 as an on-demand run if SC-064 must stay measurable | 14.0 | 134.4 |

### TapeRecordingTests (TapeRecordingTests.cpp)

Renders a recording in memory, feeds it into the emulated cassette input and loads it through the ROM. No real files. The only platform code is Media Foundation, for MP3 and for the decoder object. The unit suite already uses the same encoder and decoder (`TapeRecordingWriterTests.Mp3_ReadsBack`), and that conflicts with the "no COM" rule, so the owner should rule on both together.

Waste: seven cold boots of `kColdBootCycles` = 5,000,000 with no exit (40, 67), and each recording runs in full, at about 1,000,000 cycles per second of tape, leader included. `TapeRomLoadTests` in the unit suite has the same procedure with a separate encoder.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Applesoft_LoadsAndRunsFromWav | The ][+ ROM loads and runs a WAV Casso wrote | a | TestMachine, the same procedure as TapeRomLoadTests | RunUntilIdle for the boot | 0.3 | 1.9 |
| Applesoft_LoadsAndRunsFromMp3 | The same from MP3 | a | Same, with MfTapeAudioEncoder/Decoder as in TapeRecordingWriterTests | Could be one binary load per format, since the format and the file type are independent | 0.8 | 2.6 |
| Applesoft_LoadsAndRunsFromOgg | The same from Ogg Vorbis | a | Same | Same | 0.4 | 2.2 |
| Binary_LoadsFromWav | The Monitor's READ loads a binary | a | Same | A subset of TapeRomLoadTests.MonitorReadLoadsOnTheIIPlus, except for who wrote the recording | 0.2 | 1.3 |
| Binary_LoadsFromMp3 | The same from MP3 | a | Same | 256 bytes is already short | 0.6 | 1.6 |
| Binary_LoadsFromOgg | The same from Ogg Vorbis | a | Same | Same | 0.3 | 1.5 |
| IntegerBasic_LoadsAndRunsOnTheII | Integer BASIC loads and runs on a ][ | a | Same | RunUntilIdle for the boot | 0.5 | 2.0 |

A smaller set covers the same ground: Applesoft from WAV, binary from MP3, binary from Ogg, and Integer BASIC from WAV.

### GutenbergTests (GutenbergTests.cpp)

Boots Gutenberg, Jr. (fetched, fails when absent) on a //e, has it format a data disk, writes a document with Casso, then has Gutenberg open, edit and save it.

Waste: every wait is a fixed `RunCycles`. The waits add up to 570,000,000 cycles (lines 96 to 113 and 177 to 201), and 68 keys at 300,000 cycles add 20,400,000 more. Gutenberg draws text on the hi-res page, so screen text can't end a wait. The drive's motor turning off, or the sector content on drive 2, can.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ADocumentCassoWrites_OpensAndSavesInGutenberg | Gutenberg reads and saves Casso's document, and the free map stays right | c | Third-party program | End each wait when the motor has been off for a set time. GutenbergVolumeTests covers the volume format, including Write_OneSectorOnABlankDisk_IsWhatGutenbergWrites, so formatting inside Gutenberg could be dropped by starting from a disk Casso formats, if Casso can format one | 5.7 | 38.4 |

### VisiCalcTests (VisiCalcTests.cpp)

On demand by name, and it also returns early ("SKIPPED: the VisiCalc disks are not on this machine", 157 and 174). Boots VisiCalc 2.08 once and loads every sheet on two disks. According to its header, it takes several minutes.

Waste: every wait uses `MachineIdle::RunUntilIdle`, which ends early only when the bottom non-blank row is at most two characters, a BASIC prompt. VisiCalc's bottom row is a sheet row, so the exit can happen only by luck, and each wait probably spends its whole cap: 60,000,000 for the boot, and about 128,000,000 for each sheet (four typed steps at 2,000,000 and two waits of `kLoadCycles` = 60,000,000), and more when the goto is repeated.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| OnDemand_CompanionSheets_MatchVisiCalcAfterARecalculation | Casso's evaluator draws each sheet as VisiCalc 2.08 does | c | Third-party program and sheets | Wait for the motor to be off and the screen to stop changing, with no prompt rule. Save VisiCalc's 20 rows for each sheet once as test data, and compare Casso's evaluator to them in VisiCalcEvaluatorTests | on demand |  |

### GameDataTests (GameDataTests.cpp)

Two kinds of test. The decode tests read a real game disk and decode it, with no machine, in little time. The guest tests boot a game, run it and decode the save. Stock disks come from `RequireFetchedDisk`, which fails when a disk is absent. Others come from `FindTestDisk`, which logs "SKIPPED" and returns a pass (206, 284, 465, 615, 730). The three Ultima tests have the `OnDemand_` prefix, though they only decode files.

Waste:
- `SaveInfocomGame` (599) has no early exit: `kBootCycles` = 150,000,000, then `kStepCycles` = 20,000,000 and `kToAnswer` = 6,000,000 after each step, `kPerKey` = 900,000, and `kMoreCycles` = 30,000,000 for [MORE]. Added up: Zork II about 371,000,000 cycles, Cutthroats about 415,000,000, Spellbreaker about 442,000,000, and Zork III about 336,000,000. In total that is about 1.56 billion.
- The Wizardry character test runs two fixed waits of 60,000,000 (293, 365) and 98 keys at 600,000 cycles, 66 of them for the bonus points.
- `RunUntilScreenShows` has 1,000,000-cycle slices here (131), ten times the size used elsewhere.
- Zork I is booted three times to the same screen.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| WizardryI_HasTheProvingGroundsWithNoCharacters | The real scenario file is recognized with an empty roster | c | Copyrighted third-party data. WizardryScenarioTests covers the decoder with built data | Already fast. One test over the three stock disks is enough | 0.0 | 0.0 |
| WizardryII_ListsTheSavedParty | A real saved party decodes | c | Same | Already fast | 0.0 | 0.0 |
| WizardryIII_HasTheLegacyOfLlylgamyn | The third scenario is recognized | c | Same | Already fast | 0.0 | 0.0 |
| WizardryI_PlayedDisk_ListsThePartyAndTheirItems | The owner's disk with a saved party decodes | c | The owner's disk | Already fast. It should fail or be on demand instead of passing when the disk is absent | 0.0 | 0.0 |
| WizardryI_ACharacterMadeInTheGame_DecodesAsItsSheet | A character the game writes decodes as the game displays it | c | Third-party program | Wait for text after the title and for the motor after leaving. Press + only until the screen's points get to 0. A saved copy of the roster record can go in WizardryRosterTests | 2.1 | 14.9 |
| ZorkI_DecodesAsTheGameRuns | The story file is found and its object tree is right | c | Copyrighted story data. ZMachineStoryTests covers the decoder | Already fast | 0.0 | 0.1 |
| WizardryV_PlayerDataHasTheRoster | The Wizardry V roster decodes | c | Third-party data | Already fast. Same note on the skip | 0.0 | 0.0 |
| ZorkI_BootsToWestOfHouse | Zork I boots and prints the first room | d | ZorkI_ASaveIsSummarizedWithoutTheStoryDisk starts with the same mount, power cycle and AssertZorkReachesWestOfHouse | Delete | 0.2 | 1.3 |
| ZorkI_BootsThroughGuestSessionMount | The same through the test helper, which mounts after the power cycle | d | The save test covers the product's behavior, and what remains is a test of GuestSession::Mount | Delete, or check the text window bytes after RESET with no disk | 0.2 | 1.3 |
| ZorkI_ASaveIsSummarizedWithoutTheStoryDisk | A save made in the game is summarized from its disk alone | c | Third-party program. InfocomSaveTests covers the reader with built saves | Wait for the ">" prompt instead of 6,000,000 cycles after each line | 1.2 | 8.7 |
| ZorkII_ASaveHasTheLampCarriedAndTheSwordHere | The same for Zork II | c | Same | Wait for each prompt. Better: save drive 2's sectors once and decode them, with no guest | 4.5 | 53.0 |
| Cutthroats_ThePlayerInBedHasTheWatch | A timed story, with the player in bed | c | Same | Same | 5.1 | 72.0 |
| Spellbreaker_ThePlayerHasTheSpellBook | A later interpreter's save | c | Same | Same | 5.4 | 76.3 |
| ZorkIII_AnEarlyInterpretersSaveIsFound | An early interpreter's save position | c | Same | Same | 5.8 | 40.3 |
| OnDemand_UltimaIII_PlayerDiskHasThePartyAndTheRoster | The owner's Ultima III disk decodes | c | The owner's disk. Ultima3SaveTests covers the decoder | Reads one file, so the on-demand prefix saves nothing | on demand |  |
| OnDemand_UltimaIV_ASaveMatchesTheGamesZtats | A real Ultima IV save decodes as the game displays it | c | Third-party disk. Ultima4SaveTests covers the decoder | Same | on demand |  |
| OnDemand_UltimaIV_OtherSavesHaveTheirParties | Three more saves decode | c | Same | Same. Missing disks are passed over one at a time, so it can pass with no disk checked | on demand |  |

A saved game is a few sectors of the game's output. If the owner accepts a short save record written out as bytes in a test source file, the four Infocom guest tests become unit tests in `InfocomSaveTests`, and one on-demand guest test verifies the procedure. The save data contains proper nouns from the story, so the decision is the owner's.

### ArchiveTests (ArchiveTests.cpp)

Expands CiderPress II sample archives and compares each fork with cp2's extraction, or writes archives and runs `cp2.exe test` on them. Gate: logs "SKIPPED: ... run scripts/FetchCiderPressTestFiles.ps1" and passes. It is a scenario test because the archives are third-party files and cp2 is an external program. Waste: the two extraction tests need `UnitTest/Fixtures/CiderPress/extracted`, which this checkout and the main repo don't have, so they pass without checking anything. `WrittenArchives_PassCiderPressTest` starts cp2 four times through `_wpopen` with no timeout, and an early return skips the temp folder cleanup.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TestFilesSdk_EveryForkMatchesCiderPressExtraction | ShrinkIt expansion matches another implementation | c | Third-party archive with cp2's extraction as the independent reference | Store a hash per fork instead of an extracted folder, so it can't skip | 0.0 | 0.0 |
| IconEdAcu_EveryForkMatchesCiderPressExtraction | AppleLink expansion matches another implementation | c | Same | Same | 0.0 | 0.0 |
| TestBadAcu_ReportsTheShortForksThatFailTheirCrc | A bad CRC is reported on forks under the long-fork limit | b | ArchiveByteBuilder: ACU entries of 255, 256, and 257 bytes. AppleLinkArchiveTests already has `Parse_ReportsABadCrcOnAShortFork` and `Parse_SkipsTheCrcOfALongFork`; add the boundary there | In memory | 0.0 | 0.0 |
| DosFilesDoGz_OpensAsDos33 | A gzipped DOS image opens | d | ArchiveVolumeTests::Gzip_OpensTheImageInside | | 0.0 | 0.0 |
| Archives_EveryRecordExpandsWithItsCrc | Every record of 9 real archives expands with a good CRC | c | Real compressor output from other programs | Check every archive present; today it returns at the first missing one | 0.0 | 0.1 |
| WrittenArchives_PassCiderPressTest | cp2 accepts archives Casso writes | c | External program is the check | One cp2 call over the folder, a timeout, and cleanup on every path | 0.9 | 1.8 |

### BlockCountTests (BlockCountTests.cpp)

Counts block reads when Explorer lists or copies on large volumes. Everything is in memory; it is a scenario test only for its size and time. Waste: `MakeFull32MbVolume` (178) writes a file 40 times and copies the 32 MB image each time, about 1.3 GB of copying, and runs twice in the class. The HFS test allocates 1 GB, copies it 8 times, and writes it back through the cache. The card tests use a card of 2 x 65,536 blocks (64 MB).

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Full32MbProDos_ListsAndCopiesInFewerThan64Blocks | Listing and copying read under 64 blocks | a | In-memory store with a read counter | A volume a tenth the size with the same directory, or one static image for the class | 1.6 | 49.1 |
| OneGigabyteHfs_ListsAndCopiesInFewerThan64Blocks | The same on a 1 GB HFS volume | b | SparseBlockStore: only written blocks use memory | No 1 GB buffer and no full write-back | 2.5 | 15.5 |
| CopyOntoAFullCardPartition_ReadsOnlyTheBlocksItTouches | A copy onto a card partition reads only what it changes | a | PhysicalCardsTests' fake card host. Add the counter to PhysicalCardsTests::CardVolumeEdit_CopiesAFileOntoAPartitionOfACard | That test's `kCardBlocks` of 4,096 in place of 131,072 | 1.6 | 34.5 |
| CopyOntoAnHfsCardPartition_ReadsOnlyTheBlocksItTouches | The same for HFS | a | Same rig | Same | 0.1 | 0.3 |

### BlockModeTests (BlockModeTests.cpp)

Builds the inspector's block map for ProDOS, HFS, partitioned, and hybrid images, mostly CiderPress samples. Gate: logs a skip and passes. Most tests don't need a real image: `BlockVolumeBuilder.h` and `PartitionCard.h` already build the same layouts. `kMaxStepMs` is 100 ms of CPU time over 500 steps.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ProDosSimpleSparse_MapAgreesWithTheCatalog | The block map and the catalog match, with sparse files | a | BlockVolumeBuilder (ProDOS), plus one sparse file | In memory | 0.0 | 0.1 |
| BootBlocks_HaveTheLoaderOfEachFileSystem | Each file system's boot loader is recognized | c | Compares Apple's boot loader bytes. The HFS "None" case can be a unit test | One image per loader | 0.0 | 0.0 |
| StockImages_EveryVolumeIsOkAndNeedsNoRepair | No false damage reports on 16 real images | c | Real-world disks are the point | Drop to one per file system. The 120 MB gzip is most of the work and PartitionTests opens it too | 0.9 | 12.1 |
| HfsSimpleGsos_MapAgreesWithTheCatalog | The HFS map matches the catalog | a | BlockVolumeBuilder (HFS) | In memory | 0.0 | 0.1 |
| MultiPart_HasABandAndAVolumeForEachPartition | Each partition has a band and a volume | a | PartitionCard; overlaps BlockInspectorModelTests::PartitionMap_HasBandsAndAVolumeOverTheOuterBlocks | In memory | 0.0 | 0.1 |
| DosMasterAndMultiPart_ListTheProDosVolumeAroundTheDosVolumes | The outer ProDOS volume is listed | a | PartitionLayoutTests' DOS Master builder | In memory | 0.0 | 0.2 |
| Dos800Samples_HaveTwoSectorVolumesWithTheirVtocs | Two DOS volumes on 800K, each with its VTOC | a | PartitionCard::MakeUniDosDisk | In memory | 0.0 | 0.6 |
| MicroDriveCard_AStepToAPartitionsBlockTakesUnderATenthOfASecond | A step on a large card is quick | a | A synthetic card. Better as a count of blocks read than a time; precedent for a time is FileMapTests::TheMapIsBuiltWellWithinATenthOfASecond | Fewer than 500 steps | 0.9 | 13.8 |
| ProDos32Mb_AStepTakesUnderATenthOfASecond | The same on a 32 MB volume | a | Already in memory | It copies the 32 MB image for each of 20 writes; send them through one BlockBuffer | 0.3 | 8.1 |

### CassoExplorerFileContentsTests (CassoExplorerFileContentsTests.cpp)

Finds the text of files for a contents search. Runs real temp files, the registry lookup for an IFilter, and the real CassoExplorer.exe filter process, on temp files and the committed sample.docx, sample.pdf, and sample.jpg. Gate: logs "NOT RUN: no IFilter is registered for". Waste: setup writes 6 temp files for all 23 cases, including those that use none, and each format test starts a new filter process. The 10,000 ms waits are ceilings, not sleeps. Text decoding is already in FileContentsTextTests.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| GetReader_PlainTextFilter_IsDirect | Windows' text filter means a direct read | b | FileContentsSeams (fake registry lookup) | In memory | 0.0 | 0.0 |
| GetReader_NullFilter_IsNone | The null filter doesn't return contents | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| GetReader_Zip_IsNone | A zip isn't read | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| GetReader_NoFilterAndTextStart_IsDirect | Text with no filter is read directly | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| GetReader_NoFilterAndBinaryStart_IsNone | Binary with no filter isn't read | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| GetReader_EmptyFileWithNoFilter_IsNone | An empty file isn't read | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_Txt_HasLowercasedText | Text loads in lowercase | b | FileContentsSeams (fake file bytes) | In memory | 0.0 | 0.0 |
| Load_Markdown_HasText | Markdown loads | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_Utf16Log_HasText | UTF-16 loads | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_Docx_HasText | The real Word filter returns text | c | Needs the registered IFilter and its COM server | One filter process for the three format tests | 0.0 | 0.2 |
| Load_Pdf_HasText | The real PDF filter returns text | c | Same | Same | 0.1 | 0.1 |
| Load_Jpg_HasMetadataText | The real picture metadata returns text | c | Same | Same | 0.1 | 0.2 |
| Load_Dll_HasNoText | A DLL has no contents | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_Zip_HasNoText | A zip has no contents | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_BinaryWithNoFilter_HasNoText | Unknown binary has no contents | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_EmptyTxt_HasNoText | An empty file loads with no text | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_MissingTxt_Fails | A missing file fails | b | FileContentsSeams | In memory | 0.0 | 0.0 |
| Load_LargeTxt_StopsAtTheLimit | The size limit applies | b | FileContentsSeams, with a smaller limit passed in | No large file | 0.1 | 0.4 |
| Load_FilteredFiles_ShareOneProcess | Several files use one process | c | Real child process. A scripted process can take the counting | Retain one real-process test and combine this with the format tests | 0.1 | 0.1 |
| Load_FilterFailure_CostsThatFileOnly | One failed file doesn't stop the rest | c | Real process and pipe. The policy can move to FileContentsSeams | Same process as above | 0.0 | 0.1 |
| Load_FilterPastTheLimit_CostsThatFileOnly | A slow filter is ended | c | Real process ended at a deadline (`SetFilterTimeout (1)`). The deadline policy can move to virtual time | Already short | 0.1 | 0.1 |
| Load_FilterProcessEnded_NextFileReadsInANewProcess | A dead process is replaced | c | Real process death | Combine with the test above | 0.1 | 0.2 |
| Destructor_EndsTheFilterProcess | No process is left running | c | Real process lifetime | Make it the last step of the combined test | 0.1 | 0.1 |

### CassoExplorerShellSearchTests (CassoExplorerShellSearchTests.cpp)

Runs Casso Explorer's search over a real temp folder through COM, the shell's zip folder, and the property system. Parsing and matching rules are already in SearchExpressionTests and SearchQueryTests, so many of these repeat a rule through a real folder. Waste: one test writes an 8 MB file. Gate for the measurement: "NOT RUN: set CASSO_MEASURE_SEARCH to measure".

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Search_AllSubfolders_FindsNamesBelowTheFolder | A search walks subfolders | c | Retain as the one test of the real folder walk | Milliseconds | 0.0 | 0.1 |
| Search_ContentsAreOnByDefault | Contents are searched by default | b | FakeSearchFolder | In memory | 0.0 | 0.0 |
| Search_Contents_MatchesWordByWord | Words match by their beginnings | b | FakeSearchFolder; rule is in SearchExpressionTests | In memory | 0.0 | 0.0 |
| Search_OtherProperty_IsLookedUpByItsDisplayName | A property is found by its Windows display name | c | Windows property system | Milliseconds | 0.1 | 0.1 |
| Search_Syntax_CombinesTermsWithOrNotAndRegularExpressions | OR, NOT, and regular expressions work in a search | b | FakeSearchFolder; rule is in SearchExpressionTests | In memory | 0.0 | 0.1 |
| Search_CurrentFolder_LeavesSubfoldersOut | Scope is limited to one folder | b | FakeSearchFolder | In memory | 0.0 | 0.0 |
| Search_SystemFilesOff_LeavesThemOut | System files are left out | b | FakeSearchFolder with attributes | In memory | 0.0 | 0.0 |
| Search_Zipped_FindsAFileInAZip_WithItsPath | A file inside a zip is found | c | The shell's zip folder | Milliseconds | 0.0 | 0.1 |
| Search_Contents_FindsAnsiAndUtf16 | Both encodings match | b | FakeSearchFolder | In memory | 0.0 | 0.0 |
| Search_Contents_FindsAWordNearTheEndOfALargeFile | A match across the last read is found | b | FakeSearchFolder with a small read size | No 8 MB file | 0.0 | 0.2 |
| Search_Filters_TestSizeKindAndDate | Size, kind, and date filters work | b | FakeSearchFolder with a fixed "today" | In memory | 0.1 | 0.1 |
| Search_FilterAlone_ListsWhatPasses | A filter with no words lists files | b | FakeSearchFolder | In memory | 0.0 | 0.1 |
| Search_ShowsTheFolderAsTheShellDisplaysIt | The folder column matches Windows | c | The shell's display name for a folder | Milliseconds | 0.0 | 0.0 |
| SavedSearch_HasTheQueryAndTheFolders | A saved search file has the query and folders | a | Static `MakeSavedSearch` returns a string | In memory | 0.0 | 0.0 |
| DriveProperties_GroupByWindowsRanges | Drive sizes group as Windows groups them | c | Reads C:\. RowGroupingTests::DriveRanges_AreWindowsLabels has the labels | Milliseconds | 0.0 | 0.0 |
| HomeItems_HaveIdsForCopyAndProperties | Items in Home have shell ids | c | Reads the user's Home folder, and passes when it is empty | Fail or log when there are no items | 0.3 | 0.3 |
| Measure_WindowsFolder_NameSearchAndFirstContentsResults | First results arrive within 2,000 ms | c | A real walk of C:\Windows, on demand only | Make it a script, not a test | 0.0 | 0.0 |

### CatalogReproductionTest (CatalogReproductionTest.cpp)

Boots an Apple2e from Apple's DOS 3.3 master or the ProDOS Users Disk and types commands. A missing disk fails. It is a scenario test because Apple's operating systems are the check and their disks are fetched files. Budgets are `kDos33ColdBootCycles` 200,000,000 (a comment has 12.2M measured) and `kCatalogCycles` 60,000,000 for each typed line. Both stop early through `MachineIdle`, so the waste is one cold boot per test. The first four tests boot the same disk. No machine snapshot was found in the tree. The `AssertSucceeded (hr, "BuildApple2eWithDisk2...")` lines check an `hr` that is always S_OK.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| DOS33_CATALOG_DoesNotErrorOnMasterDisk | DOS reads the disk with no I/O error | c | Apple's DOS is the check. The motor-off and stepper bugs behind it could be Disk2Controller unit tests | SharedBoot | 1.9 | 15.3 |
| DOS33_SAVE_RoundTripsToDsk | A SAVE gets to the .dsk and lists after a remount | c | Same. GuestVisibleTwoImgTests does the same save, flush, and reboot on 2IMG | SharedBoot; one table with the 2IMG and WOZ formats | 0.8 | 8.0 |
| DOS33_SAVE_ToBuiltBlankWoz_SurvivesRemount | DOS saves to a WOZ Casso made | c | Same | SharedBoot | 1.0 | 7.5 |
| DOS33_SAVE_RespectsImageWriteProtect | DOS reports WRITE PROTECTED | c | Same. DiskWritePathTests covers the controller side | SharedBoot | 0.8 | 5.5 |
| BootableDos33Woz_BootsToCleanPrompt | A bootable DOS WOZ Casso made boots | c | Same | Combine with the blank WOZ test above: one boot covers both | 0.2 | 1.9 |
| BootableProDosWoz_BootsToBasicPrompt | A bootable ProDOS WOZ Casso made boots | c | Apple's ProDOS is the check | One boot, early exit already | 0.4 | 4.4 |

### DeskModelAssetTests (DeskModelAssetTests.cpp)

Loads the committed 3D models from `Resources/Models` by a path made from `__FILE__`. The only reason it is a scenario test is that it reads files. Defect: `ReadText` returns "" for a missing file, so the last two tests succeed when the models are absent.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| EachDrive_LoadsWithItsLampAndSlot | Each drive model loads with a lamp and slot | b | EmbeddedModels | In memory | 0.6 | 8.3 |
| EveryModelColor_IsAFinishOrClearOfOne | Model colors match a finish | b | EmbeddedModels | In memory | 0.0 | 0.0 |
| OnlyTheRecorder_HasChromeParts | Only the recorder has chrome | b | EmbeddedModels | In memory | 0.0 | 0.0 |

### DisassemblerCorpusTests (DisassemblerCorpusTests.cpp)

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| EverySourceInTheRepository_RoundTrips | Every .a65 in the tree (35 tracked) assembles, disassembles, and assembles to the same bytes in two dialects | c | The input is the repository. Sources in string literals can take the core of it as unit tests | Run sources in parallel | 0.3 | 4.0 |
| TraceFileFromTheCpu_AddsTheRoutineThatRan | The CPU's trace file is accepted as a hint | b | A stream overload of `Cpu::DumpTraceToFile`. Near DisasmCommandTests::Run_PassesTheHintsAndTheTrace | In memory. Today it writes a temp file with a fixed name | 0.0 | 0.0 |

### DiskCommandRealDiskTests (DiskCommandRealDiskTests.cpp)

Runs `DiskCommandRunner` on the committed Merlin disks through `FakeDiskFileIo`. No machine, no gate, no host writes. It is a scenario test only because it reads fixture files. The fixture matters where a test needs a duplicate name, catalog headings, or a DOS image on tracks 0 to 2; the rest need any disk with a file on it. Create makes 800K and 32M images.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Get_ByIndex_ReadsThatEntry_AndASharedNameAloneIsRefused | An index selects between files with one name | b | CatalogDiskBuilder | In memory | 0.0 | 0.0 |
| Get_WithNoOutputFile_ReturnsPayloadForStandardOutput | get writes to standard output | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| Get_WithOutputFile_WritesThroughTheSeam | get writes the output file | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| Get_PayloadCorrectnessStopsAtTheSeam_NotAtTheHostEdge | The fixture has 29 LF characters | d | VolumeOracleTests::Oracle_MakeDump_MatchesIndependentExtraction compares every byte | | 0.0 | 0.0 |
| Get_ReportsTheLoadAddressOnTheErrorStream | The load address goes to stderr | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| Get_WithText_ConvertsFromAppleTextToHostText | Text conversion on get | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| Get_WithBasicOnAFileThatIsNoProgram_IsRefusedRatherThanRenderingGarbage | A non-program isn't listed as BASIC | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| Get_WithText_ToANamedFile_ConvertsThereToo | Text conversion into a file | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| List_RealDisk_RendersEveryCatalogEntryIncludingHeadings | Heading entries are listed | b | CatalogDiskBuilder | In memory | 0.0 | 0.0 |
| List_ShowsAnIndexOnlyBesideNamesSeveralEntriesShare | Index appears only for a shared name | b | CatalogDiskBuilder | In memory | 0.0 | 0.0 |
| List_Recurse_AlignsTheColumnsToTheLongestPath | Column width follows the longest path | a | DiskRunnerFixtures (ProDOS) plus put | In memory | 0.0 | 0.0 |
| List_WithRecurse_WritesAFullPathPerRow | Each row has a full path | a | Same | In memory | 0.0 | 0.0 |
| ADos33NameKeepsItsSlashes | A slash in a DOS name isn't a folder | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| List_SaysNotBootable_OnlyWhenTheBootTracksAreEmpty | The bootable note | a | DiskRunnerFixtures, RepairFixtures::MakeDos33 | In memory | 0.0 | 0.0 |
| List_ProDosVolume_UsesItsOwnShape | The ProDOS listing layout | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| List_OfAProDosVolume_CarriesEofAndAux_WithNoFlagToAskForThem | EOF and aux type columns | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| List_OfADos33Volume_IsUnchangedByTheProDosColumns | DOS listing has no ProDOS columns | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| Boot_SetsTheNameTheGuestReadsAtBootTime_InTheCommittedImage | boot writes the greeting | b | CatalogDiskBuilder; Dos33VolumeTests covers the volume call | In memory | 0.0 | 0.0 |
| Boot_ABinaryOnADos33Volume_IsRefused_AndTheGreetingIsUntouched | A binary can't be the greeting | b | CatalogDiskBuilder | In memory | 0.0 | 0.0 |
| Boot_ANameTheVolumeDoesNotHold_IsRefusedNamingTheMissingFile | The message has the missing name | b | CatalogDiskBuilder | In memory | 0.0 | 0.1 |
| Boot_ProDos_AFileTheBootPathCannotLaunch_IsRefusedInWords | Only a SYS file can start | b | CatalogDiskBuilder with a PRODOS stub | In memory | 0.0 | 0.1 |
| Boot_ProDos_ASystemProgramPlacedByPut_OvertakesTheOneTheDiskLaunchesNow | A new system program goes first | b | Same | In memory | 0.0 | 0.0 |
| Create_MakesALargeProDosVolumeBootable | Large bootable volumes are created | b | CatalogDiskBuilder as the source disk | Retain 800K; use one block over the floppy limit in place of 32M | 0.0 | 0.1 |
| PutVerbatim_RoundTripsTheFILEBytes_NotTheImageBytes | A verbatim put returns the same file bytes | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |
| PutVerbatim_ReusesTheSpaceItFreed_AssertedSeparatelyFromTheBytes | A put over a file reuses its sectors | a | DiskRunnerFixtures | In memory | 0.0 | 0.0 |

### DiskFileCommitScenarioTests (DiskFileCommitScenarioTests.cpp)

Writes real temp files through `DiskFileCommit::WriteFileAtomically`. No gate; milliseconds. Each folder name is fixed (`CassoTwoWriterTests`, `CassoAtomicCommitTests`, `CassoAbandonedTempTests`), so two parallel runs can collide. Design point: this function is a second commit path. It calls `CreateFileW`, `WriteFile`, and `fs::rename` directly, while the command line uses `DurableCommit` over `IDiskFileIo`, which DurableCommitTests covers with a fake. The emulator's path has no `FlushFileBuffers` call. Moving it onto `DurableCommit` would let two of these tests be unit tests.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| WriteFileAtomically_ReplacesTargetAndLeavesNoTempBehind | A real replace works | c | Win32 write and rename | Milliseconds | 0.0 | 0.0 |
| WriteFileAtomically_UnwritableTarget_LeavesOriginalIntact | The Win32 error code is returned | c | The code comes from Windows | Milliseconds | 0.0 | 0.0 |
| AWriteThatFailsLeavesTheImageByteForByte | A failed write doesn't change the old image | b | FakeDiskFileIo, once the function uses DurableCommit. Then DurableCommitTests::AFailureAtAnyStepLeavesTheTargetAndNoTemporary covers it | In memory | 0.1 | 0.1 |
| ACommitIsVisibleOnlyAsAWholeVersion | The new bytes are whole and no temp file is left | d | The same checks as WriteFileAtomically_ReplacesTargetAndLeavesNoTempBehind | | 0.0 | 0.0 |
| ATemporaryLeftByAKilledWriterIsSteppedPastRatherThanAdopted | A leftover temp file is skipped | b | Same as the failed write; then DurableCommitTests::AnAbandonedTemporaryIsSteppedOver covers it | In memory | 0.0 | 0.0 |
| Flush_ToRealFile_WritesThroughAtomicPath | A store flush with no sink gets to a real file | c | The production file path; a comment notes it has no other coverage | Milliseconds | 0.0 | 0.1 |

### Dos32Tests (Dos32Tests.cpp)

Reads 13-sector disks from CiderPress and boots DOS 3.2.1 on emulated machines. Gate: logs a skip and passes. The three extraction tests always skip in this checkout. Waste: `Dos321MasterNib_BootsOnIIc` always runs 30,000,000 cycles (459). `Dos321MasterD13_BootsAndSavesAProgram_OnEachMachine` makes 10 cold boots (5 machines, 2 each). The INIT test has `kInitCap` 200,000,000 in 1,000,000 slices. Machines are built before the skip check. The cp2 test (`kCp2TimeoutMs` 60,000) doesn't remove its folder when cp2 is absent.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Dos321MasterD13_EveryFileMatchesCiderPressExtraction | Files on a D13 match cp2 | c | Independent extraction | One table over the three images with stored hashes | 0.0 | 0.1 |
| Dos321MasterNib_EveryFileMatchesCiderPressExtraction | The same from a nibble image | c | Same | Same | 0.0 | 1.0 |
| Dos32MasterWoz_EveryFileMatchesCiderPressExtraction | The same from a WOZ | c | Same | Same | 0.0 | 0.8 |
| Dos32BlankD13_IsAnInitializedDosVolume | A disk DOS 3.2 formatted is accepted | c | Real DOS output | Combine with the next one | 0.0 | 0.0 |
| Dos321BlankNib_IsAnInitializedDosVolume | The same from a nibble image | c | Same | Same | 0.0 | 0.8 |
| Dos321MasterNib_FileWrittenAndSaved_ReadsBackFromTheSavedImage | A file written to a 13-sector image reads back | a | StampDiskFixtures::MakeThirteenSector or Dos32VolumeTests' builder | In memory | 0.1 | 1.6 |
| Dos32BlankD13_ChangedByCasso_PassesCiderPressTest | cp2 accepts a 13-sector disk Casso changed | c | External program | One cp2 call | 0.2 | 0.7 |
| Dos321MasterNib_BootsOnIIc | A //c boots DOS 3.2.1 from a nibble image | c | Apple's DOS | Stop when $03D0 has $4C | 0.3 | 5.8 |
| Dos321MasterD13_BootsAndSavesAProgram_OnEachMachine | Each model boots and saves on 13 sectors | c | Apple's DOS on each ROM | Second boot on one machine only: 6 boots in place of 10 | 3.5 | 25.1 |
| BlankD13_InitializedByDos321_SavesAndBoots | DOS 3.2.1's INIT writes a bootable disk | c | Apple's DOS writes the address and data fields | Reuse the booted machine from the test above | 3.1 | 18.7 |

### DurableCommitFileTests (DurableCommitFileTests.cpp)

Checks `Win32DiskFileIo` on real temp files. The logic above it is already in DurableCommitTests with a fake. Right size as is.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| FlushingAWrittenFileSucceeds | FlushFileBuffers works with the handle rights used | c | Win32 behavior | Milliseconds | 0.0 | 0.0 |
| MetadataGoesToTheNewFile | Attributes and times are copied | c | Win32 and NTFS behavior | Milliseconds | 0.0 | 0.0 |
| RenameWithoutReplacingNeverOverwrites | The rename fails on an existing file | c | Win32 behavior | Milliseconds | 0.0 | 0.0 |
| ACommitKeepsAHiddenImageHiddenAndLeavesNoTemporary | A hidden image stays hidden | c | CREATE_ALWAYS on a hidden file fails only on real Windows | Milliseconds | 0.0 | 0.0 |

### FileMapStockDiskTests (FileMapStockDiskTests.cpp)

Maps two of Apple's disks and requires zero findings. FileMapTests covers synthetic volumes. FileSystemVerdictTests analyzes the same two disks again.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TheDos33SystemMasterMapsWithNoFindings | No false findings on Apple's DOS master | c | Real disk is the point | Fold into the FileSystemVerdictTests collection: one analysis per disk | 0.0 | 0.2 |
| TheProDosUsersDiskMapsWithNoFindings | No false findings on Apple's ProDOS disk | c | Same | Same | 0.0 | 0.2 |

### FileSystemVerdictTests (FileSystemVerdictTests.cpp)

Repairs planted damage, then checks a list of 32 disks including the owner's games in `Documents\Casso Disks` and `Downloads\Casso\TestDisks`. `kCollectionMin` is 30, so it fails on any PC without them.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| EveryPlantedKindIsRepairedToTheImageBeforeTheDamage | Each repair restores the image | d | DiskRepairTests::EachRepairedCopyIsTheImageBeforeTheDamage and TheCopyIsWrittenBesideTheImageAndTheImageIsNotChanged use the same RepairFixtures | | 0.3 | 2.2 |
| TheCollectionHasNoProtectedDiskBadAndEveryStandardDiskOk | No false damage on copy-protected or stock disks | c | Real protected disks are the point | Analyze disks in parallel | 1.0 | 7.0 |

### FileTypeFixtureTests (FileTypeFixtureTests.cpp)

Decodes every identified file on 11 images (5 committed, the rest fetched and skipped by log). CPU limit `kDecodeLimitMs` 500, or 2,000 under ASan. `CASSO_FILETYPE_EXPORT` writes the results.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TestFiles_EveryIdentifiedFileDecodes | Real files of many types decode | c | Files made by other programs. Each format has unit tests | Decode images in parallel; skip the export branch in the test | 0.3 | 3.9 |

### FormatStampRealDiskTests (FormatStampRealDiskTests.cpp)

Decodes 5 images (4 fetched) with and without a format stamp. A missing image fails. Each test loads and stamps all the images again.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| EveryImage_ReadsNoWorseWithItsStamp | A stamp never makes a real disk read worse | c | Real protected formats. StampedDecodeTests has the synthetic side | One test with the next: load and stamp each image once | 0.4 | 9.5 |
| EveryImage_ReadsTheSameWithAWrongStamp | A wrong stamp is harmless | c | Same | Same | 0.4 | 6.4 |
| SavedWrite_LeavesAStampThatMatchesTheTracks | A save refreshes the stamp | a | StampDiskFixtures; near FormatStampRefresherTests::SaveAndLoad_HasTheRefreshedStamp | In memory | 0.1 | 0.8 |

### ImageClassifierScenarioTests (ImageClassifierScenarioTests.cpp)

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| RuleMatchesEveryMountOfTheFixtureImages | The drive rule matches a real mount | d | DriveRuleMountAgreementTests::RuleMatchesEveryMount runs the same comparison on synthetic images. This one mounts about 55 images on 4 drives each | If a real header turns up a new case, add it to the unit test | 0.0 | 0.2 |

### LargeVolumeTests (LargeVolumeTests.cpp)

Reads and writes 800K to 64 MB volumes against cp2. Gate: logs a skip and passes. The five "Matches" tests always skip in this checkout. Waste: `FillHfs` makes 44 whole-image copies, about 2.8 GB on the 64 MB volume. cp2 timeout is 60,000 ms.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| SimpleSparse800K_EachFileMatchesCiderPress | Sparse ProDOS files match cp2 | c | Independent extraction | One table for the five images with stored hashes | 0.0 | 0.0 |
| ProDos2mg_EachForkMatchesCiderPress | ProDOS forks in 2IMG match cp2 | c | Same | Same | 0.0 | 0.0 |
| DiskCopy42Hfs_EachForkMatchesCiderPress | HFS forks in DiskCopy match cp2 | c | Same | Same | 0.0 | 0.0 |
| Pascal800K_EachFileMatchesCiderPress | Pascal files match cp2 | c | Same | Same | 0.0 | 0.1 |
| GsOsHfs800K_EachForkMatchesCiderPress | GS/OS HFS forks match cp2 | c | Same | Same | 0.0 | 0.0 |
| GsOsHfsPastOneMegabyte_IsListedAndReadByTheBlock | A large HFS volume is read by the block | a | HfsWriter::Format plus FakeDiskFileIo's `bytesReadAt`; precedent DiskCreateCommandTests::Put_ChangesAVolumeOver32MBByTheBlock | In memory | 0.0 | 0.0 |
| Blank800KAndSparse800K_CopyInANewFolderAndOut | A folder copies in and out | a | ProDosSkeleton 800K | In memory | 0.0 | 0.1 |
| Casso32MbVolume_ReadsTheSameInCiderPress | cp2 reads Casso's 32 MB ProDOS volume | c | External program | Write files through one BlockBuffer | 0.2 | 0.4 |
| CassoHfsVolumes_ReadTheSameInCiderPress | cp2 reads Casso's HFS volumes | c | External program | Same, and a volume smaller than 64 MB | 1.1 | 2.0 |
| GsOsHfs800K_WrittenByCassoReadsInCiderPress | cp2 reads a GS/OS volume Casso changed | c | External program | One cp2 call | 0.3 | 0.4 |
| HfsCatalogs_AreInTheOrderCassoSorts | Casso's HFS sort order matches GS/OS's | c | Real GS/OS catalogs | Milliseconds | 0.0 | 0.0 |

### NestedContainerTests (NestedContainerTests.cpp)

Already runs on `InMemoryFileSystem` and `FakeDiskFileIo`; only the bytes come from CiderPress samples. A missing sample fails.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| OpenRow_AnArchiveOnAnImage_OpensInPlace | An archive inside an image opens | a | Archive bytes as in ArchiveVolumeTests, on a ProDosSkeleton image | In memory | 0.0 | 0.0 |

### PartitionTests (PartitionTests.cpp)

Lists partitions on CiderPress samples and on Sider images made by MAME, and opens the PC's raw drives. Gate: logs a skip and passes. No `ScenarioTests/Fixtures/Sider/*.raw` files are in this checkout or the main repo, so all six Sider tests are reported as passes there without running. `SiderImageBuilder` already builds the same layouts in memory.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| MicroDrive120Mb_HasTenProDosVolumes | A real MicroDrive card lists | c | Real card. Layout logic is in PartitionLayoutTests | One table for the seven sample cards | 0.9 | 12.5 |
| AmDosSample_HasTwoDosVolumes | A real AmDOS disk lists | c | Same | Same | 0.0 | 0.1 |
| UniDosSample_HasTwoDosVolumes | A real UniDOS disk lists | c | Same | Same | 0.0 | 0.1 |
| OzDosSample_HasTwoDosVolumesInHalfBlocks | A real OzDOS disk lists | c | Same | Same | 0.0 | 0.1 |
| OzDosHalf_IsOneVolumeAndNotPartitioned | Half an OzDOS disk is one volume | a | PartitionCard builder | In memory | 0.0 | 0.1 |
| DosMaster140x5_HasFiveDosVolumes | A real DOS Master layout lists | c | Same as MicroDrive | Same table | 0.0 | 0.1 |
| DosMaster160x5Plus_HasFiveDosVolumes | A real DOS Master layout lists | c | Same | Same table | 0.0 | 0.1 |
| DosMaster400x2Plus_HasTwoDosVolumes | A real DOS Master layout lists | c | Same | Same table | 0.0 | 0.1 |
| DosProDosHybrid_HasBothVolumes | Both sides of a hybrid are found | d | HybridVolumeTests::DetectFilesystems_Hybrid_ReturnsDosThenProDos | | 0.0 | 0.0 |
| DosProDosHybrid_FileWrittenToEachVolume_FilesOfTheOtherAreIntact | A write to one side doesn't change the other | d | HybridVolumeTests::Hybrid_FileWrittenToEachSide_BothReadBack | | 0.0 | 0.1 |
| SiderDefaultImage_EveryPartitionIsListed | A drive formatted by the real Sider software lists | c | Real SiderWare output | Fail when the image is missing | 0.0 | 0.0 |
| SiderDefault10MbImage_EveryPartitionIsListed | The 10 MB layout lists | a | SiderImageBuilder | In memory | 0.0 | 0.0 |
| SiderVariantImage_EveryPartitionIsListed | A custom layout lists | a | SiderImageBuilder::VariantDrive | In memory | 0.0 | 0.0 |
| SiderDefaultImageAsHdv_EveryPartitionIsListed | The same bytes in .hdv list | a | SiderImageBuilder | In memory | 0.0 | 0.0 |
| SiderDefaultImage_FileWrittenToEachKindOfPartition_ReadsBackIdentical | A file goes onto each kind of partition | a | SiderImageBuilder plus FakeDiskFileIo | In memory | 0.0 | 0.0 |
| SiderDefaultImage_DosVolumeExtractedAndFloppyWritten_ListTheirFiles | Partition extract and replace | d | ExplorerPartitionTests::Copy_SiderPartitionOfEachKindIsItsReadPartitionBytes and Replace_SiderSmallVolumeFromAFloppyImage_ChangesThatPartitionOnly | | 0.0 | 0.0 |
| PhysicalDrives_FixedDriveIsDeniedAndEveryDriveHasASize | Windows drives report a size, and a fixed drive can't be opened | c | Win32RawDevice on real drives | Milliseconds | 0.0 | 0.0 |

### ProDosFileDateTests (ProDosFileDateTests.cpp)

Boots ProDOS with a ThunderClock or No Slot Clock and checks the date on a saved file. Disks: ProDOS 2.4.3 through `AssetBootstrap::EnsureStockBootDisk`, which may download it, and Apple's Users Disk. It is a scenario test because ProDOS's clock driver is the check. Waste: 7 cold boots; the disk image is rebuilt for each; NEW and a typed program line precede each SAVE. ThunderClockCardTests and CassoNscInstallerTests cover the parts.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Apple2Plus_ThunderClock_ProDos243 | ProDOS 2.4.3 stamps a file from a ThunderClock | c | Apple's clock driver | One static image for the class; SAVE with no typed program | 0.7 | 5.3 |
| Apple2Plus_ThunderClock_UsersDisk | The same with Apple's ProDOS | c | Same | Same | 0.9 | 7.8 |
| Apple2eEnhanced_ThunderClock_ProDos243 | The same on an enhanced //e | c | Same | Candidate to drop: the card and driver are those of the //+ test | 0.8 | 6.4 |
| Apple2eEnhanced_NoSlotClock_ProDos243 | A No Slot Clock stamps a file | c | Same | Same | 0.9 | 7.6 |
| Apple2eEnhanced_NoSlotClock_UsersDisk | The same with Apple's ProDOS | c | Same | Same | 1.4 | 13.0 |
| Apple2eEnhanced_BothClocks_ProDos243 | Both clocks together work | c | Same | Same | 0.8 | 7.2 |
| Apple2Plus_ThunderClock_ProDos243YearsCovered | The driver's year table | c | ProDOS's table | Reuse the first test's boot: 1,886 days x `kCallCycles` 3,000 is about 5.7M cycles after it | 0.4 | 3.3 |

### ProDosVolumeRealDiskTests (ProDosVolumeRealDiskTests.cpp)

Edits a committed Merlin ProDOS image in memory. A scenario test only because it reads a fixture. VolumeOracleTests already reads the real disks.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Volume_SetStartupProgram_OnARealDisk_OvertakesTheProgramItWouldHaveLaunched | The chosen program goes first | a | ProDosVolumeFixtures; near ProDosStartupProgramTests::Volume_SetStartupProgram_PutsTheChosenProgramInFrontOfEveryOtherSystemFile | In memory | 0.0 | 0.0 |
| Volume_Delete_OnARealDisk_ReturnsExactlyWhatItSaysItReturned | A delete frees the blocks it reports | a | ProDosVolumeFixtures | In memory | 0.0 | 0.0 |
| Volume_Write_ASaplingSizedFile_MatchesTheShapeRealProDosGaveOne | Casso uses as many blocks as ProDOS did | a | ProDosVolumeFixtures with ProDOS's figure as a constant: 29,798 bytes is 60 blocks | In memory | 0.0 | 0.0 |
| Volume_Write_OntoARealDisk_LeavesEveryExistingEntryWhereItWas | A new file goes into a directory hole | a | ProDosVolumeFixtures; make the hole with a delete | In memory | 0.0 | 0.0 |

### RdosTests (RdosTests.cpp)

Compares game save disks with cp2's extraction. Gate: logs a skip and passes. All three always skip in this checkout. RdosVolumeTests covers synthetic disks.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Rdos33SaveDisk_EveryFileMatchesCiderPressExtraction | Files from RDOS 3.3 match cp2 | c | Real SSI disks and an independent extraction | One table with stored hashes | 0.0 | 0.0 |
| Rdos3SaveDisk_EveryFileMatchesCiderPressExtraction | Files from RDOS 3 match cp2 | c | Same | Same | 0.0 | 0.0 |
| Rdos32SaveDisk_EveryFileMatchesCiderPressExtraction | Files from RDOS 3.2 match cp2 | c | Same | Same | 0.0 | 0.0 |

### RealPascalCpmDiskTests (RealPascalCpmDiskTests.cpp)

Reads and boots Pascal and CP/M disks from `Downloads\Casso Full Send`. Gate: logs a skip and passes. Waste: each of the three Pascal boots always runs its full 40,000,000 cycles, because `MachineIdle` stops early only when the last nonblank row is 2 characters or fewer, and Pascal never displays such a prompt. The "FE:" wait at 289 is another 40,000,000. Machines are built before the skip check.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ApplePascalDiskListsAndReads | A real Pascal disk lists and reads | c | Real disk. PascalVolumeTests has synthetic ones | Milliseconds | 0.0 | 0.0 |
| TheApplePascalDiskPrintsItsLoadersMessage | The real boot disk starts | c | Apple's loader | RunUntilText | 0.6 | 7.3 |
| ACreatedPascalDiskBootsThroughTheRealLoader | A Pascal disk Casso made gets to the loader | c | Apple's loader | RunUntilText | 0.6 | 7.1 |
| ADiskMadeFromTheStockBootDiskBootsAndItsFilerListMatches | Apple's Filer lists a disk Casso made | c | Apple's Filer | RunUntilText for the prompt and for "FE:". It also covers the two boots above, which could go | 0.0 | 0.0 |
| CpmDataDiskListsAndReads | A real CP/M data disk reads | c | Real disk | Milliseconds | 0.0 | 0.0 |
| CpmBootDiskListsAndReads | A real CP/M boot disk reads | c | Real disk | Milliseconds | 0.0 | 0.0 |

### ResourceForkTests (ScenarioTests/ResourceForkTests.cpp)

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| TeachDocument_KeepsBothForksAcrossVolumesAndThePc | Both forks survive copies between volumes and the PC | d | UnitTest ResourceForkTests::Write_ReadsBackBothForksAndTheFinderInfo plus AppleSingleCodecTests. If the full chain matters, add it there on built volumes | | 0.0 | 0.2 |

### Rw18RealDiskTests (Rw18RealDiskTests.cpp)

Decodes the owner's Prince of Persia WOZ files, from `CASSO_RW18_DISKS` or Downloads. A missing file fails. Rw18DecoderTests covers synthetic disks of both layouts.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| SideAHasASixteenSectorTrackZeroAndThirtyFourGoodRw18Tracks | A real RW18 disk decodes | c | Real protected disk | Combine the two sides | 0.0 | 0.2 |
| SideBHasThirtyFiveGoodRw18Tracks | Side B decodes | c | Same | Same | 0.0 | 0.2 |

### SharedPrefsFileTests (SharedPrefsFileTests.cpp)

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ReadsAndReplacesAtOnce_AllSucceed | Two copies of Casso can read and replace the prefs file at once | c | Win32 sharing rules with a real second thread | It always runs 3 seconds (42) but needs only 100 reads and writes. Stop at the count | 3.0 | 3.0 |

### SosTests (SosTests.cpp)

Reads Apple's SOS masters and boots one. A missing disk fails.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| SystemUtilities_ListsEveryFileAndStartsAnAppleIII | Apple's SOS disk lists and is recognized as bootable | c | Real disk | Combine with the next one | 0.0 | 0.0 |
| SystemDemo_ListsEveryFileInDirectoryBlocksOfTwelve | Directory blocks of 12 entries list | c | Real disk; SosVolumeTests has the synthetic case | Same | 0.0 | 0.0 |
| SystemDemo_AFileWrittenToItIsListedAndTheVolumeChecksClean | A write to a 12-entry directory works | d | SosVolumeTests::TwelveEntriesABlock_FilesAreWrittenAndListedWithinTheCount | | 0.0 | 0.0 |
| ProDosAndSos_StartsAnAppleIIWithProDosInCasso | A disk with both systems boots on an Apple II | c | Apple's ProDOS | One boot | 0.5 | 2.4 |
| CopyFromSosToProDos_KeepsTheTypeAndAuxType | Type and aux type are preserved | a | SosVolumeTests' builder and ProDosVolumeFixtures | In memory | 0.0 | 0.0 |

### ThumbnailRecordTests (ThumbnailRecordTests.cpp)

Stores boot-check entries in NTFS alternate streams of temp files. `ThumbnailStore` calls `std::filesystem`, `ifstream`, and `CreateFileW` directly, so nothing can be faked. UnitTest's ThumbnailStoreTests and DiskImagePicturesTests write real temp files with streams for the same reason, against the unit test rule.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| ARecordWithNoThumbnail_IsFound_AndItsStreamsAreWrittenOnce | A real stream is written once and the image's times are preserved | c | NTFS streams and file times | Milliseconds | 0.0 | 0.0 |
| ARecordStream_IsTakenIntoAnotherCache | A stream is copied into a new cache | b | FakeStreamFiles | In memory | 0.0 | 0.0 |
| ARecordWithNoThumbnail_ReplacesTheBootedOne_AndKeepsTheUsers | A user's thumbnail isn't replaced | b | FakeStreamFiles | In memory | 0.0 | 0.0 |
| ARecordFromAnOlderBootCheck_IsCheckedAgain | An old record is checked again | b | FakeStreamFiles | In memory | 0.0 | 0.0 |
| APictureForARecordWithNoThumbnail_IsTheResultAlone | The picture has the result only | b | FakeStreamFiles | In memory | 0.0 | 0.0 |

### WozEditRealImageTests (WozEditRealImageTests.cpp)

Edits WOZ details of the owner's games in `Documents\Casso Disks`. Gate: logs a skip and passes, so on any other PC these check nothing.

| Test | Proves | Class | Rig or reason | How to make fast | Release s | Debug s |
|---|---|---|---|---|---|---|
| Woz2_Edits_LoadAndReadBack_WithTheTracksUntouched | Edits don't change the tracks | d | WozLoaderTests::ApplyEdits_ChangesInfoAndAddsMeta_LeavingEveryOtherByteAlone | | 0.4 | 1.6 |
| Woz1_TakesMetaAndWriteProtection_ButNotTheVersion2Fields | WOZ 1 accepts only its fields | d | WozLoaderTests::ApplyEdits_Version1Info_TakesMetaButNotTheLaterFields | | 0.0 | 0.0 |
| Woz2_Details_HaveBothHeadings_AndAValuePerLine | The details text has both sections | a | WozLoader::BuildSyntheticV2 plus ApplyEdits to add META | In memory | 0.0 | 0.0 |
| HardHatMack_MetaAsTheEditorSavesIt_KeepsEveryValue | A META save preserves every value | a | Same, with that disk's META text as a literal | In memory | 0.0 | 0.0 |
| Choplifter_Details_ListCustomKeysAsStored_UnderCustom | Custom keys are listed as stored | a | Same, with custom keys | In memory | 0.0 | 0.0 |

