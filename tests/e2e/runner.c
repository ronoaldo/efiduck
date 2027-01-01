#include "uefi.h"
#include "smbios.h"
#include "efi_console.h"
#include "efi_test_helpers.h"

static int str8_eq(const char *a, const char *b) {
    if (a == NULL || b == NULL) {
        return 0;
    }
    while (*a != '\0' && *b != '\0') {
        if (*a != *b) {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int assert_field(
    EFI_SYSTEM_TABLE *st,
    const CHAR16 *source,
    const CHAR16 *name,
    const char *actual,
    const char *expected
) {
    if (str8_eq(actual, expected)) {
        return 1;
    }
    efi_print(st, L"[e2e-runner] FAIL (");
    efi_print(st, source);
    efi_print(st, L") ");
    efi_print(st, name);
    efi_print(st, L": expected '");
    efi_print_ascii(st, expected);
    efi_print(st, L"', got '");
    efi_print_ascii(st, actual);
    efi_print(st, L"'\r\n");
    return 0;
}

static int verify_patched_view(EFI_SYSTEM_TABLE *st, const CHAR16 *source, const SmbiosType1View *v) {
    int ok = 1;
    ok &= assert_field(st, source, L"Manufacturer",  v->manufacturer,  "ASUSTeK COMPUTER INC.");
    ok &= assert_field(st, source, L"Product Name",  v->product_name,  "Jupiter Workstation (TUF X570-PLUS/BR)");
    ok &= assert_field(st, source, L"Version",       v->version,       "1.0");
    ok &= assert_field(st, source, L"Serial Number", v->serial_number, "System Serial Number");
    ok &= assert_field(st, source, L"SKU Number",    v->sku_number,    "JUPITER-X570");
    ok &= assert_field(st, source, L"Family",        v->family,        "Custom Desktop");
    return ok;
}

/*
 * E2E Harness (UEFI Application):
 *   1. Confirms initial unpatched SMBIOS Type 1 ("System Product Name")
 *   2. Loads and starts \EFI\drivers\efiduck.efi (matching DriverOrder / rEFInd)
 *   3. Verifies patched SMBIOS Type 1 via BOTH EFI_SMBIOS_PROTOCOL and raw
 *      UEFI ConfigurationTable (what Linux & Windows consume)
 *   4. Powers off QEMU cleanly
 */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st) {
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_GUID loaded_image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_GUID device_path_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
    EFI_LOADED_IMAGE_PROTOCOL *self_image = NULL;
    EFI_DEVICE_PATH_PROTOCOL *esp_dp = NULL;
    EFI_DEVICE_PATH_PROTOCOL *driver_dp = NULL;
    EFI_HANDLE driver_handle = NULL;
    EFI_STATUS status;

    efi_print(st, L"\r\n=== [e2e-runner] Starting efiduck E2E Test ===\r\n");

    SmbiosType1View before;
    if (!efi_read_smbios_type1_via_protocol(st, &before)) {
        efi_print(st, L"[e2e-runner] FAIL: Could not read SMBIOS Type 1 before driver\r\n");
        goto shutdown;
    }
    if (!assert_field(st, L"BEFORE", L"Product Name", before.product_name, "System Product Name")) {
        goto shutdown;
    }
    efi_print(st, L"[e2e-runner] BEFORE Product Name: ");
    efi_print_ascii(st, before.product_name);
    efi_print(st, L"\r\n");

    status = bs->HandleProtocol(image_handle, &loaded_image_guid, (VOID **)&self_image);
    if (EFI_ERROR(status)) {
        efi_print(st, L"[e2e-runner] FAIL: HandleProtocol(LoadedImage) -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto shutdown;
    }

    status = bs->HandleProtocol(self_image->DeviceHandle, &device_path_guid, (VOID **)&esp_dp);
    if (EFI_ERROR(status)) {
        efi_print(st, L"[e2e-runner] FAIL: HandleProtocol(DevicePath) -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto shutdown;
    }

    driver_dp = efi_build_file_device_path(bs, esp_dp, L"\\EFI\\drivers\\efiduck.efi");
    if (driver_dp == NULL) {
        efi_print(st, L"[e2e-runner] FAIL: efi_build_file_device_path returned NULL\r\n");
        goto shutdown;
    }

    status = bs->LoadImage(FALSE, image_handle, driver_dp, NULL, 0, &driver_handle);
    if (EFI_ERROR(status)) {
        efi_print(st, L"[e2e-runner] FAIL: LoadImage -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto shutdown;
    }

    status = bs->StartImage(driver_handle, NULL, NULL);
    if (EFI_ERROR(status)) {
        efi_print(st, L"[e2e-runner] FAIL: StartImage -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto shutdown;
    }

    SmbiosType1View after_proto;
    if (!efi_read_smbios_type1_via_protocol(st, &after_proto)) {
        efi_print(st, L"[e2e-runner] FAIL: Could not read SMBIOS via protocol after driver\r\n");
        goto shutdown;
    }
    if (!verify_patched_view(st, L"EFI_SMBIOS_PROTOCOL", &after_proto)) {
        goto shutdown;
    }

    SmbiosType1View after_table;
    if (!efi_read_smbios_type1_via_config_table(st, &after_table)) {
        efi_print(st, L"[e2e-runner] FAIL: Could not read raw SMBIOS ConfigurationTable\r\n");
        goto shutdown;
    }
    if (!verify_patched_view(st, L"ConfigurationTable", &after_table)) {
        goto shutdown;
    }

    efi_print(st, L"[e2e-runner] AFTER Product Name (raw table): ");
    efi_print_ascii(st, after_table.product_name);
    efi_print(st, L"\r\n");
    efi_print(st, L"[e2e-runner] PASS: SMBIOS Type 1 patched in both EFI_SMBIOS_PROTOCOL and ConfigurationTable!\r\n");

shutdown:
    if (driver_dp != NULL) {
        bs->FreePool(driver_dp);
    }
    efi_print(st, L"=== [e2e-runner] Shutting down QEMU ===\r\n");
    st->RuntimeServices->ResetSystem(EfiResetShutdown, EFI_SUCCESS, 0, NULL);
    return EFI_SUCCESS;
}
