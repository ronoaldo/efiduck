#include "uefi.h"
#include "smbios.h"
#include "efi_console.h"
#include "efi_test_helpers.h"

/*
 * E2E Chainload Target (UEFI Application):
 * Launched BY efiduck-chain.efi in QEMU + OVMF to prove that:
 *   1. efiduck-chain.efi successfully patched SMBIOS Type 1 in RAM
 *   2. efiduck-chain.efi successfully chainloaded the configured target
 *   3. Both EFI_SMBIOS_PROTOCOL and raw ConfigurationTable reflect the patch
 */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st) {
    (void)image_handle;

    efi_print(st, L"=== [e2e-chain-target] Launched by efiduck-chain.efi ===\r\n");

    SmbiosType1View proto_view;
    if (!efi_read_smbios_type1_via_protocol(st, &proto_view)) {
        efi_print(st, L"[e2e-chain-target] FAIL: Could not read SMBIOS via protocol\r\n");
        goto shutdown;
    }
    if (!efi_assert_patched_testdata(st, L"EFI_SMBIOS_PROTOCOL", &proto_view)) {
        goto shutdown;
    }

    SmbiosType1View raw_view;
    if (!efi_read_smbios_type1_via_config_table(st, &raw_view)) {
        efi_print(st, L"[e2e-chain-target] FAIL: Could not read raw ConfigurationTable\r\n");
        goto shutdown;
    }
    if (!efi_assert_patched_testdata(st, L"ConfigurationTable", &raw_view)) {
        goto shutdown;
    }

    efi_print(st, L"[e2e-chain-target] Verified Product Name: ");
    efi_print_ascii(st, raw_view.product_name);
    efi_print(st, L"\r\n");
    efi_print(st, L"[e2e-chain-target] PASS: Chainloaded cleanly with patched SMBIOS!\r\n");

shutdown:
    efi_print(st, L"=== [e2e-chain-target] Shutting down QEMU ===\r\n");
    st->RuntimeServices->ResetSystem(EfiResetShutdown, EFI_SUCCESS, 0, NULL);
    return EFI_SUCCESS;
}
