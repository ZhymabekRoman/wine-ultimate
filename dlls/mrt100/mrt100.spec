@ stdcall GetManagedRuntimeService(ptr ptr)
# test hooks: SEH-guarded qword probe/write behind the sweeper's pointer validation
@ stdcall WINE_Mrt100TestReadQword(ptr ptr)
@ stdcall WINE_Mrt100TestWriteQword(ptr ptr)
@ stdcall WINE_Mrt100TestSweeperSleepMs(ptr ptr ptr)
