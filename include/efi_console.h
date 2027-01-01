#ifndef EFI_CUSTOM_VENDOR_EFI_CONSOLE_H
#define EFI_CUSTOM_VENDOR_EFI_CONSOLE_H

#include "uefi.h"

VOID efi_print(EFI_SYSTEM_TABLE *st, const CHAR16 *msg);
VOID efi_print_ascii(EFI_SYSTEM_TABLE *st, const char *s);
VOID efi_print_hex64(EFI_SYSTEM_TABLE *st, UINT64 val);
VOID efi_print_u32(EFI_SYSTEM_TABLE *st, UINT32 val);

#endif /* EFI_CUSTOM_VENDOR_EFI_CONSOLE_H */
