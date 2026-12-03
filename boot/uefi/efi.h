/*
 * efi.h -- minimale UEFI-Definitionen (UEFI Spec 2.x)
 * Reihenfolge der Mitglieder = ABI. Offsets sind unten per _Static_assert
 * festgenagelt (Spec: Kap. 4 System Table, Kap. 7 Boot Services, Kap. 13 Dateien).
 */
#ifndef EFI_H
#define EFI_H

#include <stdint.h>
#include <stddef.h>

#define EFIAPI __attribute__((ms_abi))

typedef uint8_t   BOOLEAN;
typedef uint16_t  CHAR16;
typedef uint32_t  UINT32;
typedef uint64_t  UINT64;
typedef uint64_t  UINTN;
typedef UINTN     EFI_STATUS;
typedef void     *EFI_HANDLE;

#define EFI_SUCCESS        0ULL
#define EFI_ERR(n)         (0x8000000000000000ULL | (n))
#define EFI_INVALID_PARAMETER  EFI_ERR(2)
#define EFI_BUFFER_TOO_SMALL   EFI_ERR(5)
#define EFI_ERROR(s)       (((EFI_STATUS)(s)) >> 63)       /* Bit 63 = Fehler */

typedef struct { UINT32 a; uint16_t b, c; uint8_t d[8]; } EFI_GUID;

typedef struct {
    UINT64 Signature; UINT32 Revision, HeaderSize, CRC32, Reserved;
} EFI_TABLE_HEADER;

/* ---- Text-Ausgabe ---- */
typedef struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
struct EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, BOOLEAN);
    EFI_STATUS (EFIAPI *OutputString)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *, const CHAR16 *);
    void *TestString, *QueryMode, *SetMode, *SetAttribute,
         *ClearScreen, *SetCursorPosition, *EnableCursor, *Mode;
};

#define EfiLoaderData 2                       /* EFI_MEMORY_TYPE */

/* EFI_MEMORY_TYPE (Auswahl; vollstaendige Liste: Spec Kap. 7.2) */
#define EfiReservedMemoryType       0
#define EfiLoaderCode               1
/* EfiLoaderData = 2 (oben) */
#define EfiBootServicesCode         3
#define EfiBootServicesData         4
#define EfiRuntimeServicesCode      5
#define EfiRuntimeServicesData      6
#define EfiConventionalMemory       7
#define EfiUnusableMemory           8
#define EfiACPIReclaimMemory        9
#define EfiACPIMemoryNVS            10
#define EfiMemoryMappedIO           11
#define EfiMemoryMappedIOPortSpace  12
#define EfiPalCode                  13
#define EfiPersistentMemory         14
#define EfiUnacceptedMemory         15

/* Ein Eintrag der UEFI-Memory-Map. ACHTUNG: Schrittweite beim Durchlaufen ist
 * der von GetMemoryMap gelieferte DescriptorSize, NICHT sizeof() dieser Struktur. */
typedef struct {
    UINT32 Type;            /*  0 */
    UINT32 Pad;             /*  4 */
    UINT64 PhysicalStart;   /*  8 */
    UINT64 VirtualStart;    /* 16 */
    UINT64 NumberOfPages;   /* 24  (4-KiB-Seiten) */
    UINT64 Attribute;       /* 32 */
} EFI_MEMORY_DESCRIPTOR;

/* EFI_ALLOCATE_TYPE */
#define AllocateAnyPages    0
#define AllocateMaxAddress  1
#define AllocateAddress     2


typedef struct {
    EFI_TABLE_HEADER Hdr;                                                    /*   0 */
    void *RaiseTPL, *RestoreTPL;                                             /*  24, 32 */
    EFI_STATUS (EFIAPI *AllocatePages)(UINT32 Type, UINT32 MemoryType,
                                       UINTN Pages, UINT64 *Memory);          /*  40 */
    EFI_STATUS (EFIAPI *FreePages)(UINT64 Memory, UINTN Pages);              /*  48 */
    EFI_STATUS (EFIAPI *GetMemoryMap)(UINTN *MemoryMapSize, EFI_MEMORY_DESCRIPTOR *Map,
                                      UINTN *MapKey, UINTN *DescriptorSize,
                                      UINT32 *DescriptorVersion);             /*  56 */
    EFI_STATUS (EFIAPI *AllocatePool)(UINT32 PoolType, UINTN Size, void **Buffer);  /* 64 */
    EFI_STATUS (EFIAPI *FreePool)(void *Buffer);                             /*  72 */
    void *CreateEvent, *SetTimer, *WaitForEvent, *SignalEvent,
         *CloseEvent, *CheckEvent;                                           /*  80..120 */
    void *InstallProtocolInterface, *ReinstallProtocolInterface,
         *UninstallProtocolInterface;                                        /* 128..144 */
    EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE, const EFI_GUID *, void **);     /* 152 */
    void *Reserved, *RegisterProtocolNotify, *LocateHandle, *LocateDevicePath,
         *InstallConfigurationTable, *LoadImage, *StartImage, *Exit,
         *UnloadImage;                                                       /* 160..224 */
    void *ExitBootServices;                                                  /* 232 */
    void *GetNextMonotonicCount;                                             /* 240 */
    EFI_STATUS (EFIAPI *Stall)(UINTN Microseconds);                          /* 248 */
    EFI_STATUS (EFIAPI *SetWatchdogTimer)(UINTN Timeout, UINT64 Code, UINTN DataSize, CHAR16 *Data); /* 256 */
} EFI_BOOT_SERVICES;

typedef struct {
    EFI_TABLE_HEADER Hdr;                      /*   0 */
    CHAR16 *FirmwareVendor;                    /*  24 */
    UINT32  FirmwareRevision;                  /*  32 */
    EFI_HANDLE ConsoleInHandle;                /*  40 */
    void   *ConIn;                             /*  48 */
    EFI_HANDLE ConsoleOutHandle;               /*  56 */
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;   /*  64 */
    EFI_HANDLE StandardErrorHandle;            /*  72 */
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *StdErr;   /*  80 */
    void   *RuntimeServices;                   /*  88 */
    EFI_BOOT_SERVICES *BootServices;           /*  96 */
    UINTN   NumberOfTableEntries;              /* 104 */
    void   *ConfigurationTable;                /* 112 */
} EFI_SYSTEM_TABLE;

/* ---- Loaded Image: sagt uns, von welchem Geraet wir gestartet wurden ---- */
typedef struct {
    UINT32 Revision;            /*  0 */
    EFI_HANDLE ParentHandle;    /*  8 */
    EFI_SYSTEM_TABLE *SystemTable; /* 16 */
    EFI_HANDLE DeviceHandle;    /* 24 */
} EFI_LOADED_IMAGE_PROTOCOL;    /* (weitere Felder spaeter) */

/* ---- Dateisystem ---- */
typedef struct EFI_FILE_PROTOCOL EFI_FILE_PROTOCOL;
struct EFI_FILE_PROTOCOL {
    UINT64 Revision;                                                          /*  0 */
    EFI_STATUS (EFIAPI *Open)(EFI_FILE_PROTOCOL *, EFI_FILE_PROTOCOL **New,
                              const CHAR16 *Name, UINT64 Mode, UINT64 Attr);  /*  8 */
    EFI_STATUS (EFIAPI *Close)(EFI_FILE_PROTOCOL *);                          /* 16 */
    void *Delete;                                                             /* 24 */
    EFI_STATUS (EFIAPI *Read)(EFI_FILE_PROTOCOL *, UINTN *Size, void *Buf);   /* 32 */
    void *Write, *GetPosition, *SetPosition;                                  /* 40..56 */
    EFI_STATUS (EFIAPI *GetInfo)(EFI_FILE_PROTOCOL *, const EFI_GUID *Type,
                                 UINTN *Size, void *Buf);                     /* 64 */
};

typedef struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;
struct EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
    UINT64 Revision;                                                          /* 0 */
    EFI_STATUS (EFIAPI *OpenVolume)(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *,
                                    EFI_FILE_PROTOCOL **Root);                /* 8 */
};

typedef struct {                 /* EFI_FILE_INFO, nur der feste Anfang */
    UINT64 Size;                 /*  0  Groesse der ganzen Struktur */
    UINT64 FileSize;             /*  8  Dateigroesse in Byte */
    UINT64 PhysicalSize;         /* 16 */
    uint8_t Times[48];           /* 24  3 x EFI_TIME (je 16 Byte) */
    UINT64 Attribute;            /* 72 */
    CHAR16 FileName[];           /* 80 */
} EFI_FILE_INFO;

#define EFI_FILE_MODE_READ  1ULL

static const EFI_GUID EFI_LOADED_IMAGE_PROTOCOL_GUID =
    { 0x5B1B31A1, 0x9562, 0x11d2, { 0x8E,0x3F,0x00,0xA0,0xC9,0x69,0x72,0x3B } };
static const EFI_GUID EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID =
    { 0x964E5B22, 0x6459, 0x11d2, { 0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B } };
static const EFI_GUID EFI_FILE_INFO_GUID =
    { 0x09576E92, 0x6D3F, 0x11d2, { 0x8E,0x39,0x00,0xA0,0xC9,0x69,0x72,0x3B } };

/* ---- ABI-Offsets festnageln ---- */
_Static_assert(offsetof(EFI_SYSTEM_TABLE, ConOut) == 64, "ConOut");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, BootServices) == 96, "BootServices");
_Static_assert(offsetof(EFI_BOOT_SERVICES, AllocatePool) == 64, "AllocatePool");
_Static_assert(offsetof(EFI_BOOT_SERVICES, AllocatePages) == 40, "AllocatePages");
_Static_assert(offsetof(EFI_BOOT_SERVICES, FreePages) == 48, "FreePages");
_Static_assert(offsetof(EFI_BOOT_SERVICES, FreePool) == 72, "FreePool");
_Static_assert(offsetof(EFI_BOOT_SERVICES, HandleProtocol) == 152, "HandleProtocol");
_Static_assert(offsetof(EFI_BOOT_SERVICES, ExitBootServices) == 232, "ExitBootServices");
_Static_assert(offsetof(EFI_BOOT_SERVICES, Stall) == 248, "Stall");
_Static_assert(offsetof(EFI_BOOT_SERVICES, SetWatchdogTimer) == 256, "SetWatchdogTimer");
_Static_assert(offsetof(EFI_LOADED_IMAGE_PROTOCOL, DeviceHandle) == 24, "DeviceHandle");
_Static_assert(offsetof(EFI_FILE_PROTOCOL, Open) == 8, "File.Open");
_Static_assert(offsetof(EFI_FILE_PROTOCOL, GetInfo) == 64, "File.GetInfo");
_Static_assert(offsetof(EFI_FILE_PROTOCOL, Read) == 32, "File.Read");
_Static_assert(offsetof(EFI_FILE_INFO, FileSize) == 8, "FileInfo.FileSize");
_Static_assert(offsetof(EFI_FILE_INFO, FileName) == 80, "FileInfo.FileName");

#endif
