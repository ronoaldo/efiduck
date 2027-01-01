#include "uefi.h"
#include "smbios.h"
#include "efi_console.h"

static VOID print_field(EFI_SYSTEM_TABLE *st, const CHAR16 *label, uint8_t idx, const char *val) {
    efi_print(st, L"  ");
    efi_print(st, label);
    efi_print(st, L" [idx=");
    efi_print_u32(st, idx);
    efi_print(st, L"]: ");
    efi_print_ascii(st, val);
    efi_print(st, L"\r\n");
}

/*
 * efi-custom-vendor: UEFI Boot Service Driver
 *
 * Stage 2: Locate EFI_SMBIOS_PROTOCOL, read SMBIOS Type 1 (System Information),
 * and display all current string fields in a fail-safe manner.
 */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st) {
    (void)image_handle;

    if (st == NULL || st->BootServices == NULL) {
        return EFI_SUCCESS;
    }

    efi_print(st, L"[efi-custom-vendor] Boot Service Driver loaded (Stage 2)\r\n");

    EFI_GUID smbios_guid = EFI_SMBIOS_PROTOCOL_GUID;
    EFI_SMBIOS_PROTOCOL *smbios = NULL;
    EFI_STATUS status = st->BootServices->LocateProtocol(&smbios_guid, NULL, (VOID **)&smbios);
    if (EFI_ERROR(status) || smbios == NULL) {
        efi_print(st, L"[efi-custom-vendor] WARN: EFI_SMBIOS_PROTOCOL not available (");
        efi_print_hex64(st, status);
        efi_print(st, L"), skipping.\r\n");
        return EFI_SUCCESS;
    }

    efi_print(st, L"[efi-custom-vendor] SMBIOS Protocol v");
    efi_print_u32(st, smbios->MajorVersion);
    efi_print(st, L".");
    efi_print_u32(st, smbios->MinorVersion);
    efi_print(st, L"\r\n");

    EFI_SMBIOS_HANDLE handle = SMBIOS_HANDLE_PI_RESERVED;
    EFI_SMBIOS_TYPE type = SMBIOS_TYPE_SYSTEM_INFORMATION;
    EFI_SMBIOS_TABLE_HEADER *record = NULL;

    status = smbios->GetNext(smbios, &handle, &type, &record, NULL);
    if (EFI_ERROR(status) || record == NULL) {
        efi_print(st, L"[efi-custom-vendor] WARN: SMBIOS Type 1 record not found (");
        efi_print_hex64(st, status);
        efi_print(st, L"), skipping.\r\n");
        return EFI_SUCCESS;
    }

    SmbiosType1View view;
    if (!smbios_parse_type1((const uint8_t *)record, &view)) {
        efi_print(st, L"[efi-custom-vendor] WARN: Invalid SMBIOS Type 1 record, skipping.\r\n");
        return EFI_SUCCESS;
    }

    efi_print(st, L"[efi-custom-vendor] Current SMBIOS Type 1 (handle=");
    efi_print_hex64(st, view.handle);
    efi_print(st, L", len=");
    efi_print_u32(st, view.length);
    efi_print(st, L"):\r\n");

    print_field(st, L"Manufacturer ", view.manufacturer_idx,  view.manufacturer);
    print_field(st, L"Product Name ", view.product_name_idx,  view.product_name);
    print_field(st, L"Version      ", view.version_idx,       view.version);
    print_field(st, L"Serial Number", view.serial_number_idx, view.serial_number);
    print_field(st, L"SKU Number   ", view.sku_number_idx,    view.sku_number);
    print_field(st, L"Family       ", view.family_idx,        view.family);

    return EFI_SUCCESS;
}
