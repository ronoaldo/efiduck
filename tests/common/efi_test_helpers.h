#ifndef EFIDUCK_EFI_TEST_HELPERS_H
#define EFIDUCK_EFI_TEST_HELPERS_H

#include "uefi.h"
#include "smbios.h"

int efi_read_smbios_type1_via_protocol(EFI_SYSTEM_TABLE *st, SmbiosType1View *out);
int efi_read_smbios_type1_via_config_table(EFI_SYSTEM_TABLE *st, SmbiosType1View *out);
VOID efi_print_smbios_type1_view(EFI_SYSTEM_TABLE *st, const SmbiosType1View *v);

int efi_assert_patched_testdata(EFI_SYSTEM_TABLE *st, const CHAR16 *source, const SmbiosType1View *v);

#endif /* EFIDUCK_EFI_TEST_HELPERS_H */
