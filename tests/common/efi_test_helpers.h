#ifndef EFIDUCK_EFI_TEST_HELPERS_H
#define EFIDUCK_EFI_TEST_HELPERS_H

#include "uefi.h"
#include "smbios.h"

EFI_DEVICE_PATH_PROTOCOL *efi_build_file_device_path(
    EFI_BOOT_SERVICES *bs,
    const EFI_DEVICE_PATH_PROTOCOL *device_dp,
    const CHAR16 *file_path
);

BOOLEAN efi_extract_image_filepath(
    const EFI_DEVICE_PATH_PROTOCOL *dp,
    CHAR16 *out,
    UINTN out_cap
);

int efi_read_smbios_type1_via_protocol(EFI_SYSTEM_TABLE *st, SmbiosType1View *out);
int efi_read_smbios_type1_via_config_table(EFI_SYSTEM_TABLE *st, SmbiosType1View *out);
VOID efi_print_smbios_type1_view(EFI_SYSTEM_TABLE *st, const SmbiosType1View *v);

#endif /* EFIDUCK_EFI_TEST_HELPERS_H */
