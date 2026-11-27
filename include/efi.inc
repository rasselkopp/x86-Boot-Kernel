struc EFI_SYSTEM_TABLE
    .Hdr                  resb 24
    .FirmwareVendor       resq 1
    .FirmwareRevision     resd 1
                          resd 1      ; Padding
    .ConsoleInHandle      resq 1
    .ConIn                resq 1
    .ConsoleOutHandle     resq 1
    .ConOut               resq 1      ; = 0x40
    .StandardErrorHandle  resq 1
    .StdErr               resq 1
    .RuntimeServices      resq 1
    .BootServices         resq 1      ; = 0x60
    .NumberOfTableEntries resq 1
    .ConfigurationTable   resq 1
endstruc

struc EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL
    .Reset              resq 1
    .OutputString       resq 1
    .TestString         resq 1
    .QueryMode          resq 1
    .SetMode            resq 1
    .SetAttribute       resq 1
    .ClearScreen        resq 1
    .SetCursorPosition  resq 1
    .EnableCursor       resq 1
    .Mode               resq 1
endstruc

struc EFI_BOOT_SERVICES
    ; EFI_TABLE_HEADER
    .Hdr                            resb 24

    ; Task Priority Services
    .RaiseTPL                       resq 1
    .RestoreTPL                     resq 1

    ; Memory Services
    .AllocatePages                  resq 1
    .FreePages                      resq 1
    .GetMemoryMap                   resq 1
    .AllocatePool                   resq 1
    .FreePool                       resq 1

    ; Event & Timer Services
    .CreateEvent                    resq 1
    .SetTimer                       resq 1
    .WaitForEvent                   resq 1
    .SignalEvent                    resq 1
    .CloseEvent                     resq 1
    .CheckEvent                     resq 1

    ; Protocol Handler Services
    .InstallProtocolInterface       resq 1
    .ReinstallProtocolInterface     resq 1
    .UninstallProtocolInterface    resq 1
    .HandleProtocol                 resq 1
    .Reserved                       resq 1
    .RegisterProtocolNotify         resq 1
    .LocateHandle                   resq 1
    .LocateDevicePath               resq 1
    .InstallConfigurationTable      resq 1

    ; Image Services
    .LoadImage                      resq 1
    .StartImage                     resq 1
    .Exit                           resq 1
    .UnloadImage                    resq 1
    .ExitBootServices               resq 1

    ; Miscellaneous Services
    .GetNextMonotonicCount          resq 1
    .Stall                          resq 1
    .SetWatchdogTimer               resq 1

    ; Driver Support Services
    .ConnectController              resq 1
    .DisconnectController           resq 1

    ; Open and Close Protocol Services
    .OpenProtocol                   resq 1
    .CloseProtocol                  resq 1
    .OpenProtocolInformation        resq 1
    .ProtocolsPerHandle             resq 1
    .LocateHandleBuffer             resq 1
    .LocateProtocol                 resq 1
    .InstallMultipleProtocolInterfaces   resq 1
    .UninstallMultipleProtocolInterfaces resq 1

    ; CRC32 Services
    .CalculateCrc32                 resq 1

    ; Memory Services
    .CopyMem                        resq 1
    .SetMem                         resq 1

    ; Extended Services
    .CreateEventEx                  resq 1
endstruc

struc EFI_RUNTIME_SERVICES
    ; EFI_TABLE_HEADER
    .Hdr                       resb 24

    ; Time Services
    .GetTime                   resq 1
    .SetTime                   resq 1
    .GetWakeupTime             resq 1
    .SetWakeupTime             resq 1

    ; Virtual Memory Services
    .SetVirtualAddressMap      resq 1
    .ConvertPointer            resq 1

    ; Variable Services
    .GetVariable               resq 1
    .GetNextVariableName       resq 1
    .SetVariable               resq 1

    ; Miscellaneous Services
    .GetNextHighMonotonicCount resq 1
    .ResetSystem               resq 1

    ; Capsule Services
    .UpdateCapsule             resq 1
    .QueryCapsuleCapabilities  resq 1

    ; Variable Services
    .QueryVariableInfo         resq 1
endstruc

struc EFI_TIME
    .Year        resw 1
    .Month       resb 1
    .Day         resb 1
    .Hour        resb 1
    .Minute      resb 1
    .Second      resb 1
    .Pad1        resb 1
    .Nanosecond  resd 1
    .TimeZone    resw 1
    .Daylight    resb 1
    .Pad2        resb 1
endstruc
