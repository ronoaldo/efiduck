#ifndef EFIDUCK_UEFI_H
#define EFIDUCK_UEFI_H

#include <stdint.h>
#include <stddef.h>

/* Calling convention: Microsoft x64 ABI (default with x86_64-w64-mingw32-gcc) */
#ifndef EFIAPI
#define EFIAPI __attribute__((ms_abi))
#endif

typedef uint8_t  BOOLEAN;
typedef uint8_t  UINT8;
typedef uint16_t UINT16;
typedef uint32_t UINT32;
typedef uint64_t UINT64;
typedef uint64_t UINTN;
typedef uint16_t CHAR16;
typedef char     CHAR8;
typedef void     VOID;
typedef VOID    *EFI_HANDLE;
typedef UINTN    EFI_STATUS;

#define TRUE  1
#define FALSE 0

/* High bit set indicates an error in UEFI (64-bit) */
#define EFI_ERROR_BIT          ((UINTN)1ULL << 63)
#define EFI_ENCODE_ERROR(code) (EFI_ERROR_BIT | (UINTN)(code))
#define EFI_ERROR(status)      (((status) & EFI_ERROR_BIT) != 0)

#define EFI_SUCCESS            0
#define EFI_LOAD_ERROR         EFI_ENCODE_ERROR(1)
#define EFI_INVALID_PARAMETER  EFI_ENCODE_ERROR(2)
#define EFI_UNSUPPORTED        EFI_ENCODE_ERROR(3)
#define EFI_BUFFER_TOO_SMALL   EFI_ENCODE_ERROR(5)
#define EFI_OUT_OF_RESOURCES   EFI_ENCODE_ERROR(9)
#define EFI_NOT_FOUND          EFI_ENCODE_ERROR(14)

typedef struct {
    UINT32 Data1;
    UINT16 Data2;
    UINT16 Data3;
    UINT8  Data4[8];
} EFI_GUID;

typedef struct {
    UINT64 Signature;
    UINT32 Revision;
    UINT32 HeaderSize;
    UINT32 CRC32;
    UINT32 Reserved;
} EFI_TABLE_HEADER;

/* Memory types used for AllocatePool */
typedef enum {
    EfiReservedMemoryType,
    EfiLoaderCode,
    EfiLoaderData,
    EfiBootServicesCode,
    EfiBootServicesData,
    EfiRuntimeServicesCode,
    EfiRuntimeServicesData
} EFI_MEMORY_TYPE;

/* Reset types for RuntimeServices->ResetSystem */
typedef enum {
    EfiResetCold,
    EfiResetWarm,
    EfiResetShutdown,
    EfiResetPlatformSpecific
} EFI_RESET_TYPE;

/* Search type for BootServices->LocateHandleBuffer */
typedef enum {
    AllHandles,
    ByRegisterNotify,
    ByProtocol
} EFI_LOCATE_SEARCH_TYPE;

/* Forward declarations */
typedef struct _EFI_SIMPLE_TEXT_INPUT_PROTOCOL  EFI_SIMPLE_TEXT_INPUT_PROTOCOL;
typedef struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL;
typedef struct _EFI_BOOT_SERVICES               EFI_BOOT_SERVICES;
typedef struct _EFI_RUNTIME_SERVICES            EFI_RUNTIME_SERVICES;
typedef struct _EFI_SYSTEM_TABLE                EFI_SYSTEM_TABLE;
typedef struct _EFI_DEVICE_PATH_PROTOCOL        EFI_DEVICE_PATH_PROTOCOL;
typedef struct _EFI_SMBIOS_PROTOCOL             EFI_SMBIOS_PROTOCOL;
typedef struct _EFI_SIMPLE_FILE_SYSTEM_PROTOCOL EFI_SIMPLE_FILE_SYSTEM_PROTOCOL;
typedef struct _EFI_FILE_PROTOCOL               EFI_FILE_PROTOCOL;

typedef struct {
    UINT16 ScanCode;
    CHAR16 UnicodeChar;
} EFI_INPUT_KEY;

#define EFI_SCAN_ESC 0x0017

struct _EFI_SIMPLE_TEXT_INPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, BOOLEAN ExtendedVerification);
    EFI_STATUS (EFIAPI *ReadKeyStroke)(EFI_SIMPLE_TEXT_INPUT_PROTOCOL *This, EFI_INPUT_KEY *Key);
    VOID               *WaitForKey;
};

struct _EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL {
    EFI_STATUS (EFIAPI *Reset)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, BOOLEAN ExtendedVerification);
    EFI_STATUS (EFIAPI *OutputString)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, const CHAR16 *String);
    EFI_STATUS (EFIAPI *TestString)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This, const CHAR16 *String);
    VOID *QueryMode;
    VOID *SetMode;
    VOID *SetAttribute;
    EFI_STATUS (EFIAPI *ClearScreen)(EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *This);
    VOID *SetCursorPosition;
    VOID *EnableCursor;
    VOID *Mode;
};

struct _EFI_DEVICE_PATH_PROTOCOL {
    UINT8 Type;
    UINT8 SubType;
    UINT8 Length[2];
};

#define EFI_DEVICE_PATH_PROTOCOL_GUID \
    { 0x09576E91, 0x6D3F, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }

#define EFI_DP_TYPE_MEDIA          0x04
#define EFI_DP_SUBTYPE_FILEPATH    0x04
#define EFI_DP_TYPE_END            0x7F
#define EFI_DP_SUBTYPE_END_ENTIRE  0xFF

typedef struct {
    UINT32                    Revision;
    EFI_HANDLE                ParentHandle;
    EFI_SYSTEM_TABLE         *SystemTable;
    EFI_HANDLE                DeviceHandle;
    EFI_DEVICE_PATH_PROTOCOL *FilePath;
    VOID                     *Reserved;
    UINT32                    LoadOptionsSize;
    VOID                     *LoadOptions;
    VOID                     *ImageBase;
    UINT64                    ImageSize;
    UINT32                    ImageCodeType;
    UINT32                    ImageDataType;
    EFI_STATUS       (EFIAPI *Unload)(EFI_HANDLE ImageHandle);
} EFI_LOADED_IMAGE_PROTOCOL;

#define EFI_LOADED_IMAGE_PROTOCOL_GUID \
    { 0x5B1B31A1, 0x9562, 0x11D2, { 0x8E, 0x3F, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }

/*
 * UEFI 2.10 Section 13.4 & 13.5 - Simple File System & File Protocols
 */
#define EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID \
    { 0x964E5B22, 0x6459, 0x11D2, { 0x8E, 0x39, 0x00, 0xA0, 0xC9, 0x69, 0x72, 0x3B } }

#define EFI_FILE_MODE_READ 0x0000000000000001ULL

struct _EFI_FILE_PROTOCOL {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *Open)(
        EFI_FILE_PROTOCOL  *This,
        EFI_FILE_PROTOCOL **NewHandle,
        const CHAR16       *FileName,
        UINT64              OpenMode,
        UINT64              Attributes
    );
    EFI_STATUS (EFIAPI *Close)(EFI_FILE_PROTOCOL *This);
    EFI_STATUS (EFIAPI *Delete)(EFI_FILE_PROTOCOL *This);
    EFI_STATUS (EFIAPI *Read)(
        EFI_FILE_PROTOCOL *This,
        UINTN             *BufferSize,
        VOID              *Buffer
    );
    VOID *Write;
    VOID *GetPosition;
    VOID *SetPosition;
    VOID *GetInfo;
    VOID *SetInfo;
    VOID *Flush;
};

struct _EFI_SIMPLE_FILE_SYSTEM_PROTOCOL {
    UINT64 Revision;
    EFI_STATUS (EFIAPI *OpenVolume)(
        EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *This,
        EFI_FILE_PROTOCOL              **Root
    );
};

/*
 * UEFI PI 1.7 - EFI_SMBIOS_PROTOCOL
 */
typedef UINT16 EFI_SMBIOS_HANDLE;
typedef UINT8  EFI_SMBIOS_TYPE;

#define SMBIOS_HANDLE_PI_RESERVED ((EFI_SMBIOS_HANDLE)0xFFFE)

typedef struct __attribute__((packed)) {
    EFI_SMBIOS_TYPE   Type;
    UINT8             Length;
    EFI_SMBIOS_HANDLE Handle;
} EFI_SMBIOS_TABLE_HEADER;

#define EFI_SMBIOS_PROTOCOL_GUID \
    { 0x03583FF6, 0xCB36, 0x4940, { 0x94, 0x7E, 0xB9, 0xB3, 0x9F, 0x4A, 0xFA, 0xF7 } }

/* UEFI Configuration Table GUIDs for published SMBIOS Entry Points */
#define EFI_SMBIOS_TABLE_GUID \
    { 0xEB9D2D31, 0x2D88, 0x11D3, { 0x9A, 0x16, 0x00, 0x90, 0x27, 0x3F, 0xC1, 0x4D } }

#define EFI_SMBIOS3_TABLE_GUID \
    { 0xF2FD1544, 0x9794, 0x4A2C, { 0x99, 0x2E, 0xE5, 0xBB, 0xCF, 0x20, 0xE3, 0x94 } }

struct _EFI_SMBIOS_PROTOCOL {
    EFI_STATUS (EFIAPI *Add)(
        const EFI_SMBIOS_PROTOCOL *This,
        EFI_HANDLE                 ProducerHandle,
        EFI_SMBIOS_HANDLE         *SmbiosHandle,
        EFI_SMBIOS_TABLE_HEADER   *Record
    );
    EFI_STATUS (EFIAPI *UpdateString)(
        const EFI_SMBIOS_PROTOCOL *This,
        EFI_SMBIOS_HANDLE         *SmbiosHandle,
        UINTN                     *StringNumber,
        CHAR8                     *String
    );
    EFI_STATUS (EFIAPI *Remove)(
        const EFI_SMBIOS_PROTOCOL *This,
        EFI_SMBIOS_HANDLE          SmbiosHandle
    );
    EFI_STATUS (EFIAPI *GetNext)(
        const EFI_SMBIOS_PROTOCOL  *This,
        EFI_SMBIOS_HANDLE          *SmbiosHandle,
        EFI_SMBIOS_TYPE            *Type,
        EFI_SMBIOS_TABLE_HEADER   **Record,
        EFI_HANDLE                 *ProducerHandle
    );
    UINT8 MajorVersion;
    UINT8 MinorVersion;
};

struct _EFI_RUNTIME_SERVICES {
    EFI_TABLE_HEADER Hdr;

    /* Time Services */
    VOID *GetTime;
    VOID *SetTime;
    VOID *GetWakeupTime;
    VOID *SetWakeupTime;

    /* Virtual Memory Services */
    VOID *SetVirtualAddressMap;
    VOID *ConvertPointer;

    /* Variable Services */
    VOID *GetVariable;
    VOID *GetNextVariableName;
    VOID *SetVariable;

    /* Miscellaneous Services */
    VOID *GetNextHighMonotonicCount;
    VOID (EFIAPI *ResetSystem)(
        EFI_RESET_TYPE ResetType,
        EFI_STATUS     ResetStatus,
        UINTN          DataSize,
        VOID          *ResetData
    );
};

struct _EFI_BOOT_SERVICES {
    EFI_TABLE_HEADER Hdr;

    /* Task Priority Services */
    VOID *RaiseTPL;
    VOID *RestoreTPL;

    /* Memory Services */
    VOID *AllocatePages;
    VOID *FreePages;
    VOID *GetMemoryMap;
    EFI_STATUS (EFIAPI *AllocatePool)(EFI_MEMORY_TYPE PoolType, UINTN Size, VOID **Buffer);
    EFI_STATUS (EFIAPI *FreePool)(VOID *Buffer);

    /* Event & Timer Services */
    VOID *CreateEvent;
    VOID *SetTimer;
    EFI_STATUS (EFIAPI *WaitForEvent)(UINTN NumberOfEvents, VOID **Event, UINTN *Index);
    VOID *SignalEvent;
    VOID *CloseEvent;
    VOID *CheckEvent;

    /* Protocol Handler Services */
    VOID *InstallProtocolInterface;
    VOID *ReinstallProtocolInterface;
    VOID *UninstallProtocolInterface;
    EFI_STATUS (EFIAPI *HandleProtocol)(EFI_HANDLE Handle, EFI_GUID *Protocol, VOID **Interface);
    VOID *Reserved;
    VOID *RegisterProtocolNotify;
    VOID *LocateHandle;
    VOID *LocateDevicePath;
    VOID *InstallConfigurationTable;

    /* Image Services */
    EFI_STATUS (EFIAPI *LoadImage)(
        BOOLEAN                   BootPolicy,
        EFI_HANDLE                ParentImageHandle,
        EFI_DEVICE_PATH_PROTOCOL *DevicePath,
        VOID                     *SourceBuffer,
        UINTN                     SourceSize,
        EFI_HANDLE               *ImageHandle
    );
    EFI_STATUS (EFIAPI *StartImage)(
        EFI_HANDLE  ImageHandle,
        UINTN      *ExitDataSize,
        CHAR16    **ExitData
    );
    VOID *Exit;
    EFI_STATUS (EFIAPI *UnloadImage)(EFI_HANDLE ImageHandle);
    VOID *ExitBootServices;

    /* Miscellaneous Services */
    VOID *GetNextMonotonicCount;
    EFI_STATUS (EFIAPI *Stall)(UINTN Microseconds);
    VOID *SetWatchdogTimer;

    /* DriverSupport Services */
    VOID *ConnectController;
    VOID *DisconnectController;

    /* Open and Close Protocol Services */
    VOID *OpenProtocol;
    VOID *CloseProtocol;
    VOID *OpenProtocolInformation;

    /* Library Services */
    VOID *ProtocolsPerHandle;
    EFI_STATUS (EFIAPI *LocateHandleBuffer)(
        EFI_LOCATE_SEARCH_TYPE  SearchType,
        EFI_GUID               *Protocol,
        VOID                   *SearchKey,
        UINTN                  *NoHandles,
        EFI_HANDLE            **Buffer
    );
    EFI_STATUS (EFIAPI *LocateProtocol)(EFI_GUID *Protocol, VOID *Registration, VOID **Interface);
    VOID *InstallMultipleProtocolInterfaces;
    VOID *UninstallMultipleProtocolInterfaces;

    /* 32-bit CRC Services */
    VOID *CalculateCrc32;

    /* Miscellaneous Services */
    VOID (EFIAPI *CopyMem)(VOID *Destination, const VOID *Source, UINTN Length);
    VOID (EFIAPI *SetMem)(VOID *Buffer, UINTN Size, UINT8 Value);
    VOID *CreateEventEx;
};

typedef struct {
    EFI_GUID VendorGuid;
    VOID    *VendorTable;
} EFI_CONFIGURATION_TABLE;

struct _EFI_SYSTEM_TABLE {
    EFI_TABLE_HEADER                 Hdr;
    CHAR16                          *FirmwareVendor;
    UINT32                           FirmwareRevision;
    EFI_HANDLE                       ConsoleInHandle;
    EFI_SIMPLE_TEXT_INPUT_PROTOCOL  *ConIn;
    EFI_HANDLE                       ConsoleOutHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *ConOut;
    EFI_HANDLE                       StandardErrorHandle;
    EFI_SIMPLE_TEXT_OUTPUT_PROTOCOL *StdErr;
    EFI_RUNTIME_SERVICES            *RuntimeServices;
    EFI_BOOT_SERVICES               *BootServices;
    UINTN                            NumberOfTableEntries;
    EFI_CONFIGURATION_TABLE         *ConfigurationTable;
};

/*
 * Compile-time ABI offset checks against UEFI 2.10 & PI 1.7 (x86_64).
 * Prevents silent pointer misalignment in protocol vtables.
 */
_Static_assert(sizeof(EFI_TABLE_HEADER) == 24, "EFI_TABLE_HEADER size mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, ConIn) == 48, "EFI_SYSTEM_TABLE.ConIn offset mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, ConOut) == 64, "EFI_SYSTEM_TABLE.ConOut offset mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, RuntimeServices) == 88, "EFI_SYSTEM_TABLE.RuntimeServices offset mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, BootServices) == 96, "EFI_SYSTEM_TABLE.BootServices offset mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, NumberOfTableEntries) == 104, "EFI_SYSTEM_TABLE.NumberOfTableEntries offset mismatch");
_Static_assert(offsetof(EFI_SYSTEM_TABLE, ConfigurationTable) == 112, "EFI_SYSTEM_TABLE.ConfigurationTable offset mismatch");

_Static_assert(offsetof(EFI_SIMPLE_TEXT_INPUT_PROTOCOL, ReadKeyStroke) == 8, "ConIn.ReadKeyStroke offset mismatch");
_Static_assert(offsetof(EFI_SIMPLE_TEXT_INPUT_PROTOCOL, WaitForKey) == 16, "ConIn.WaitForKey offset mismatch");

_Static_assert(offsetof(EFI_RUNTIME_SERVICES, ResetSystem) == 24 + 10 * 8, "EFI_RUNTIME_SERVICES.ResetSystem offset mismatch");

_Static_assert(offsetof(EFI_BOOT_SERVICES, AllocatePool) == 24 + 5 * 8, "EFI_BOOT_SERVICES.AllocatePool offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, WaitForEvent) == 24 + 9 * 8, "EFI_BOOT_SERVICES.WaitForEvent offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, HandleProtocol) == 24 + 16 * 8, "EFI_BOOT_SERVICES.HandleProtocol offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, LoadImage) == 24 + 22 * 8, "EFI_BOOT_SERVICES.LoadImage offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, StartImage) == 24 + 23 * 8, "EFI_BOOT_SERVICES.StartImage offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, LocateHandleBuffer) == 24 + 36 * 8, "EFI_BOOT_SERVICES.LocateHandleBuffer offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, LocateProtocol) == 24 + 37 * 8, "EFI_BOOT_SERVICES.LocateProtocol offset mismatch");
_Static_assert(offsetof(EFI_BOOT_SERVICES, CopyMem) == 24 + 41 * 8, "EFI_BOOT_SERVICES.CopyMem offset mismatch");

_Static_assert(offsetof(EFI_LOADED_IMAGE_PROTOCOL, DeviceHandle) == 24, "EFI_LOADED_IMAGE_PROTOCOL.DeviceHandle offset mismatch");
_Static_assert(offsetof(EFI_LOADED_IMAGE_PROTOCOL, FilePath) == 32, "EFI_LOADED_IMAGE_PROTOCOL.FilePath offset mismatch");

_Static_assert(offsetof(EFI_SIMPLE_FILE_SYSTEM_PROTOCOL, OpenVolume) == 8, "EFI_SIMPLE_FILE_SYSTEM_PROTOCOL.OpenVolume offset mismatch");
_Static_assert(offsetof(EFI_FILE_PROTOCOL, Open) == 8, "EFI_FILE_PROTOCOL.Open offset mismatch");
_Static_assert(offsetof(EFI_FILE_PROTOCOL, Close) == 16, "EFI_FILE_PROTOCOL.Close offset mismatch");
_Static_assert(offsetof(EFI_FILE_PROTOCOL, Read) == 32, "EFI_FILE_PROTOCOL.Read offset mismatch");

_Static_assert(sizeof(EFI_SMBIOS_TABLE_HEADER) == 4, "EFI_SMBIOS_TABLE_HEADER size mismatch");
_Static_assert(offsetof(EFI_SMBIOS_PROTOCOL, Add) == 0, "EFI_SMBIOS_PROTOCOL.Add offset mismatch");
_Static_assert(offsetof(EFI_SMBIOS_PROTOCOL, UpdateString) == 8, "EFI_SMBIOS_PROTOCOL.UpdateString offset mismatch");
_Static_assert(offsetof(EFI_SMBIOS_PROTOCOL, Remove) == 16, "EFI_SMBIOS_PROTOCOL.Remove offset mismatch");
_Static_assert(offsetof(EFI_SMBIOS_PROTOCOL, GetNext) == 24, "EFI_SMBIOS_PROTOCOL.GetNext offset mismatch");
_Static_assert(offsetof(EFI_SMBIOS_PROTOCOL, MajorVersion) == 32, "EFI_SMBIOS_PROTOCOL.MajorVersion offset mismatch");
_Static_assert(offsetof(EFI_SMBIOS_PROTOCOL, MinorVersion) == 33, "EFI_SMBIOS_PROTOCOL.MinorVersion offset mismatch");

#endif /* EFIDUCK_UEFI_H */
