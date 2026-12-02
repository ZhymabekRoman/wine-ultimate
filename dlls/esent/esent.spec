@ stub DebugExtensionInitialize
@ stub DebugExtensionNotify
@ stub DebugExtensionUninitialize
@ stub JetAddColumn
@ stub JetAddColumnA
@ stdcall JetAddColumnW(ptr ptr wstr ptr ptr long ptr)
@ stub JetAttachDatabase2
@ stub JetAttachDatabase2A
@ stdcall JetAttachDatabase2W(ptr wstr long long)
@ stub JetAttachDatabase
@ stub JetAttachDatabaseA
@ stdcall JetAttachDatabaseW(ptr wstr long)
@ stub JetAttachDatabaseWithStreaming
@ stub JetAttachDatabaseWithStreamingA
@ stub JetAttachDatabaseWithStreamingW
@ stub JetBackup
@ stub JetBackupA
@ stub JetBackupInstance
@ stub JetBackupInstanceA
@ stub JetBackupInstanceW
@ stub JetBackupW
@ stub JetBeginDatabaseIncrementalReseed
@ stub JetBeginDatabaseIncrementalReseedA
@ stub JetBeginDatabaseIncrementalReseedW
@ stub JetBeginExternalBackup
@ stub JetBeginExternalBackupInstance
@ stub JetBeginSession
@ stub JetBeginSessionA
@ stdcall JetBeginSessionW(ptr ptr wstr wstr)
@ stub JetBeginSurrogateBackup
@ stdcall JetBeginTransaction2(ptr long)
@ stdcall JetBeginTransaction3(ptr int64 long)
@ stdcall JetBeginTransaction(ptr)
@ stdcall JetCloseDatabase(ptr long long)
@ stub JetCloseFile
@ stub JetCloseFileInstance
@ stdcall JetCloseTable(ptr ptr)
@ stdcall JetCommitTransaction(ptr long)
@ stub JetCompact
@ stub JetCompactA
@ stub JetCompactW
@ stub JetComputeStats
@ stub JetConfigureProcessForCrashDump
@ stub JetConvertDDL
@ stub JetConvertDDLA
@ stub JetConvertDDLW
@ stub JetCreateDatabase2
@ stub JetCreateDatabase2A
@ stdcall JetCreateDatabase2W(ptr wstr long ptr long)
@ stub JetCreateDatabase
@ stub JetCreateDatabaseA
@ stdcall JetCreateDatabaseW(ptr wstr wstr ptr long)
@ stub JetCreateDatabaseWithStreaming
@ stub JetCreateDatabaseWithStreamingA
@ stub JetCreateDatabaseWithStreamingW
@ stub JetCreateIndex2
@ stub JetCreateIndex2A
@ stdcall JetCreateIndex2W(ptr ptr ptr long)
@ stub JetCreateIndex3A
@ stub JetCreateIndex3W
@ stdcall JetCreateIndex4W(ptr ptr ptr long)
@ stub JetCreateIndex
@ stub JetCreateIndexA
@ stub JetCreateIndexW
@ stub JetCreateInstance2
@ stub JetCreateInstance2A
@ stdcall JetCreateInstance2W(ptr wstr wstr long)
@ stub JetCreateInstance
@ stub JetCreateInstanceA
@ stdcall JetCreateInstanceW(ptr wstr)
@ stub JetCreateTable
@ stub JetCreateTableA
@ stub JetCreateTableColumnIndex2
@ stub JetCreateTableColumnIndex2A
@ stdcall JetCreateTableColumnIndex2W(ptr long ptr)
@ stub JetCreateTableColumnIndex3A
@ stub JetCreateTableColumnIndex3W
@ stdcall JetCreateTableColumnIndex4W(ptr long ptr)
@ stub JetCreateTableColumnIndex
@ stub JetCreateTableColumnIndexA
@ stdcall JetCreateTableColumnIndexW(ptr long ptr)
@ stdcall JetCreateTableW(ptr long wstr long long ptr)
@ stub JetDBUtilities
@ stub JetDBUtilitiesA
@ stub JetDBUtilitiesW
@ stub JetDatabaseScan
@ stub JetDefragment2
@ stub JetDefragment2A
@ stub JetDefragment2W
@ stub JetDefragment3
@ stub JetDefragment3A
@ stub JetDefragment3W
@ stub JetDefragment
@ stub JetDefragmentA
@ stdcall JetDefragmentW(ptr long wstr ptr ptr long)
@ stdcall JetDelete(ptr ptr)
@ stub JetDeleteColumn2
@ stub JetDeleteColumn2A
@ stdcall JetDeleteColumn2W(ptr ptr wstr long)
@ stub JetDeleteColumn
@ stub JetDeleteColumnA
@ stub JetDeleteColumnW
@ stub JetDeleteIndex
@ stub JetDeleteIndexA
@ stdcall JetDeleteIndexW(ptr ptr wstr)
@ stub JetDeleteTable
@ stub JetDeleteTableA
@ stdcall JetDeleteTableW(ptr long wstr)
@ stub JetDetachDatabase2
@ stub JetDetachDatabase2A
@ stdcall JetDetachDatabase2W(ptr wstr long)
@ stub JetDetachDatabase
@ stub JetDetachDatabaseA
@ stdcall JetDetachDatabaseW(ptr wstr)
@ stdcall JetDupCursor(ptr ptr ptr long)
@ stub JetDupSession
@ stub JetEnableFaultInjection
@ stub JetEnableMultiInstance
@ stub JetEnableMultiInstanceA
@ stub JetEnableMultiInstanceW
@ stub JetEndDatabaseIncrementalReseed
@ stub JetEndDatabaseIncrementalReseedA
@ stub JetEndDatabaseIncrementalReseedW
@ stub JetEndExternalBackup
@ stub JetEndExternalBackupInstance2
@ stub JetEndExternalBackupInstance
@ stdcall JetEndSession(ptr long)
@ stub JetEndSurrogateBackup
@ stub JetEnumerateColumns
@ stub JetEscrowUpdate
@ stub JetExternalRestore2
@ stub JetExternalRestore2A
@ stub JetExternalRestore2W
@ stub JetExternalRestore
@ stub JetExternalRestoreA
@ stub JetExternalRestoreW
@ stub JetFreeBuffer
@ stub JetGetAttachInfo
@ stub JetGetAttachInfoA
@ stub JetGetAttachInfoInstance
@ stub JetGetAttachInfoInstanceA
@ stub JetGetAttachInfoInstanceW
@ stub JetGetAttachInfoW
@ stdcall JetGetBookmark(ptr ptr ptr long ptr)
@ stub JetGetColumnInfo
@ stub JetGetColumnInfoA
@ stdcall JetGetColumnInfoW(ptr long wstr wstr ptr long long)
@ stub JetGetCounter
@ stub JetGetCurrentIndex
@ stub JetGetCurrentIndexA
@ stdcall JetGetCurrentIndexW(ptr ptr ptr long)
@ stub JetGetCursorInfo
@ stub JetGetDatabaseFileInfo
@ stub JetGetDatabaseFileInfoA
@ stdcall JetGetDatabaseFileInfoW(wstr ptr long long)
@ stub JetGetDatabaseInfo
@ stub JetGetDatabaseInfoA
@ stub JetGetDatabaseInfoW
@ stub JetGetDatabasePages
@ stub JetGetIndexInfo
@ stub JetGetIndexInfoA
@ stub JetGetIndexInfoW
@ stub JetGetInstanceInfo
@ stub JetGetInstanceInfoA
@ stub JetGetInstanceInfoW
@ stub JetGetInstanceMiscInfo
@ stub JetGetLS
@ stub JetGetLock
@ stub JetGetLogFileInfo
@ stub JetGetLogFileInfoA
@ stub JetGetLogFileInfoW
@ stub JetGetLogInfo
@ stub JetGetLogInfoA
@ stub JetGetLogInfoInstance2
@ stub JetGetLogInfoInstance2A
@ stub JetGetLogInfoInstance2W
@ stub JetGetLogInfoInstance
@ stub JetGetLogInfoInstanceA
@ stub JetGetLogInfoInstanceW
@ stub JetGetLogInfoW
@ stub JetGetMaxDatabaseSize
@ stub JetGetObjectInfo
@ stub JetGetObjectInfoA
@ stdcall JetGetObjectInfoW(ptr long long wstr wstr ptr long long)
@ stub JetGetPageInfo2
@ stub JetGetPageInfo
@ stdcall JetGetRecordPosition(ptr ptr ptr long)
@ stub JetGetRecordSize2
@ stub JetGetRecordSize
@ stub JetGetResourceParam
@ stub JetGetSecondaryIndexBookmark
@ stub JetGetSessionInfo
@ stub JetGetSystemParameter
@ stub JetGetSystemParameterA
@ stub JetGetSystemParameterW
@ stub JetGetTableColumnInfo
@ stub JetGetTableColumnInfoA
@ stdcall JetGetTableColumnInfoW(ptr ptr wstr ptr long long)
@ stub JetGetTableIndexInfo
@ stub JetGetTableIndexInfoA
@ stdcall JetGetTableIndexInfoW(ptr ptr wstr ptr long long)
@ stub JetGetTableInfo
@ stub JetGetTableInfoA
@ stdcall JetGetTableInfoW(ptr ptr ptr long long)
@ stub JetGetThreadStats
@ stub JetGetTruncateLogInfoInstance
@ stub JetGetTruncateLogInfoInstanceA
@ stub JetGetTruncateLogInfoInstanceW
@ stdcall JetGetVersion(ptr ptr)
@ stdcall JetGotoBookmark(ptr ptr ptr long)
@ stub JetGotoPosition
@ stub JetGotoSecondaryIndexBookmark
@ stub JetGrowDatabase
@ stub JetIdle
@ stub JetIndexRecordCount
@ stdcall JetInit2(ptr long)
@ stub JetInit3
@ stub JetInit3A
@ stdcall JetInit3W(ptr ptr long)
@ stdcall JetInit(ptr)
@ stub JetIntersectIndexes
@ stdcall JetMakeKey(ptr ptr ptr long long)
@ stdcall JetMove(ptr ptr long long)
@ stub JetOSSnapshotAbort
@ stub JetOSSnapshotEnd
@ stub JetOSSnapshotFreeze
@ stub JetOSSnapshotFreezeA
@ stub JetOSSnapshotFreezeW
@ stub JetOSSnapshotGetFreezeInfo
@ stub JetOSSnapshotGetFreezeInfoA
@ stub JetOSSnapshotGetFreezeInfoW
@ stub JetOSSnapshotPrepare
@ stub JetOSSnapshotPrepareInstance
@ stub JetOSSnapshotThaw
@ stub JetOSSnapshotTruncateLog
@ stub JetOSSnapshotTruncateLogInstance
@ stub JetOpenDatabase
@ stub JetOpenDatabaseA
@ stdcall JetOpenDatabaseW(ptr wstr wstr ptr long)
@ stub JetOpenFile
@ stub JetOpenFileA
@ stub JetOpenFileInstance
@ stub JetOpenFileInstanceA
@ stub JetOpenFileInstanceW
@ stub JetOpenFileSectionInstance
@ stub JetOpenFileSectionInstanceA
@ stub JetOpenFileSectionInstanceW
@ stub JetOpenFileW
@ stub JetOpenTable
@ stub JetOpenTableA
@ stdcall JetOpenTableW(ptr long wstr ptr long long ptr)
@ stdcall JetOpenTempTable2(ptr ptr long long long ptr ptr)
@ stdcall JetOpenTempTable3(ptr ptr long ptr long ptr ptr)
@ stdcall JetOpenTempTable(ptr ptr long long ptr ptr)
@ stdcall JetOpenTemporaryTable(ptr ptr)
@ stub JetPatchDatabasePages
@ stub JetPatchDatabasePagesA
@ stub JetPatchDatabasePagesW
@ stub JetPrepareToCommitTransaction
@ stdcall JetPrepareUpdate(ptr ptr long)
@ stub JetPrereadKeys
@ stub JetReadFile
@ stub JetReadFileInstance
@ stub JetRegisterCallback
@ stub JetRemoveLogfileA
@ stub JetRemoveLogfileW
@ stub JetRenameColumn
@ stub JetRenameColumnA
@ stdcall JetRenameColumnW(ptr ptr wstr wstr long)
@ stub JetRenameTable
@ stub JetRenameTableA
@ stub JetRenameTableW
@ stub JetResetCounter
@ stub JetResetSessionContext
@ stdcall JetResetTableSequential(ptr ptr long)
@ stub JetRestore2
@ stub JetRestore2A
@ stub JetRestore2W
@ stub JetRestore
@ stub JetRestoreA
@ stub JetRestoreInstance
@ stub JetRestoreInstanceA
@ stub JetRestoreInstanceW
@ stub JetRestoreW
@ stdcall JetRetrieveColumn(ptr ptr long ptr long ptr long ptr)
@ stdcall JetRetrieveColumns(ptr ptr ptr long)
@ stub JetRetrieveKey
@ stub JetRetrieveTaggedColumnList
@ stdcall JetRollback(ptr long)
@ stdcall JetSeek(ptr ptr long)
@ stdcall JetSetColumn(ptr ptr long ptr long long ptr)
@ stub JetSetColumnDefaultValue
@ stub JetSetColumnDefaultValueA
@ stub JetSetColumnDefaultValueW
@ stdcall JetSetColumns(ptr ptr ptr long)
@ stub JetSetCurrentIndex2
@ stub JetSetCurrentIndex2A
@ stdcall JetSetCurrentIndex2W(ptr ptr wstr long)
@ stub JetSetCurrentIndex3
@ stub JetSetCurrentIndex3A
@ stub JetSetCurrentIndex3W
@ stub JetSetCurrentIndex4
@ stub JetSetCurrentIndex4A
@ stdcall JetSetCurrentIndex4W(ptr ptr wstr ptr long long)
@ stub JetSetCurrentIndex
@ stub JetSetCurrentIndexA
@ stdcall JetSetCurrentIndexW(ptr ptr wstr)
@ stub JetSetDatabaseSize
@ stub JetSetDatabaseSizeA
@ stub JetSetDatabaseSizeW
@ stdcall JetSetIndexRange(ptr ptr long)
@ stub JetSetLS
@ stub JetSetMaxDatabaseSize
@ stub JetSetResourceParam
@ stub JetSetSessionContext
@ stub JetSetSystemParameter
@ stub JetSetSystemParameterA
@ stdcall JetSetSystemParameterW(ptr ptr long ptr wstr)
@ stdcall JetSetTableSequential(ptr ptr long)
@ stub JetSnapshotStart
@ stub JetSnapshotStartA
@ stub JetSnapshotStartW
@ stub JetSnapshotStop
@ stub JetStopBackup
@ stub JetStopBackupInstance
@ stub JetStopService
@ stub JetStopServiceInstance
@ stdcall JetStopServiceInstance2(ptr long)
@ stdcall JetGetErrorInfoW(ptr ptr long long long)
@ stdcall JetTerm2(ptr long)
@ stdcall JetTerm(ptr)
@ stub JetTest
@ stub JetTracing
@ stub JetTruncateLog
@ stub JetTruncateLogInstance
@ stub JetUnregisterCallback
@ stdcall JetUpdate2(ptr ptr ptr long ptr long)
@ stdcall JetUpdate(ptr ptr ptr long ptr)
@ stub JetUpgradeDatabase
@ stub JetUpgradeDatabaseA
@ stub JetUpgradeDatabaseW
