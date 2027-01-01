#ifndef EFIDUCK_EFI_CORE_H
#define EFIDUCK_EFI_CORE_H

#include "uefi.h"
#include "config.h"

/* Shared UEFI DevicePath helpers (zero duplication across driver/chainloader/tests) */
EFI_DEVICE_PATH_PROTOCOL *efiduck_build_file_device_path(
    EFI_BOOT_SERVICES *bs,
    const EFI_DEVICE_PATH_PROTOCOL *device_dp,
    const CHAR16 *file_path
);

BOOLEAN efiduck_extract_image_filepath(
    const EFI_DEVICE_PATH_PROTOCOL *dp,
    CHAR16 *out,
    UINTN out_cap
);

/*
 * Core efiduck workflow shared by both efiduck.efi (Boot Service Driver) and
 * efiduck-chain.efi (UEFI Application Chainloader):
 *   1. Loads efiduck.conf from ESP (sibling or \EFI\efiduck\efiduck.conf)
 *   2. Applies configured SMBIOS Type 1 string overrides in RAM
 *   3. Populates `out_cfg` (optional) so chainloader can inspect chainload/verbose
 */
BOOLEAN efiduck_run_smbios_patch(
    EFI_HANDLE image_handle,
    EFI_SYSTEM_TABLE *st,
    EfiduckConfig *out_cfg
);

#endif /* EFIDUCK_EFI_CORE_H */
