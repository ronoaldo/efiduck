#include "uefi.h"
#include "efi_console.h"

static UINT16 dp_node_length(const EFI_DEVICE_PATH_PROTOCOL *node) {
    return (UINT16)((UINT16)node->Length[0] | ((UINT16)node->Length[1] << 8));
}

static UINTN str16_len(const CHAR16 *s) {
    UINTN n = 0;
    while (s[n] != 0) {
        n++;
    }
    return n;
}

/*
 * Builds a complete EFI Device Path by appending a FilePath media node
 * (e.g. \EFI\drivers\efi-custom-vendor.efi) to the parent device's Device Path.
 */
static EFI_DEVICE_PATH_PROTOCOL *build_file_device_path(
    EFI_BOOT_SERVICES *bs,
    const EFI_DEVICE_PATH_PROTOCOL *device_dp,
    const CHAR16 *file_path
) {
    UINTN prefix_len = 0;
    const UINT8 *cursor = (const UINT8 *)device_dp;
    while (1) {
        const EFI_DEVICE_PATH_PROTOCOL *node = (const EFI_DEVICE_PATH_PROTOCOL *)cursor;
        UINT16 len = dp_node_length(node);
        if (len < 4) {
            return NULL;
        }
        if (node->Type == EFI_DP_TYPE_END && node->SubType == EFI_DP_SUBTYPE_END_ENTIRE) {
            break;
        }
        prefix_len += len;
        cursor += len;
    }

    UINTN path_bytes = (str16_len(file_path) + 1) * sizeof(CHAR16);
    UINT16 file_node_len = (UINT16)(4 + path_bytes);
    UINTN total_len = prefix_len + file_node_len + 4;

    UINT8 *buf = NULL;
    if (EFI_ERROR(bs->AllocatePool(EfiBootServicesData, total_len, (VOID **)&buf))) {
        return NULL;
    }

    bs->CopyMem(buf, device_dp, prefix_len);

    UINT8 *file_node = buf + prefix_len;
    file_node[0] = EFI_DP_TYPE_MEDIA;
    file_node[1] = EFI_DP_SUBTYPE_FILEPATH;
    file_node[2] = (UINT8)(file_node_len & 0xFF);
    file_node[3] = (UINT8)((file_node_len >> 8) & 0xFF);
    bs->CopyMem(file_node + 4, file_path, path_bytes);

    UINT8 *end_node = file_node + file_node_len;
    end_node[0] = EFI_DP_TYPE_END;
    end_node[1] = EFI_DP_SUBTYPE_END_ENTIRE;
    end_node[2] = 4;
    end_node[3] = 0;

    return (EFI_DEVICE_PATH_PROTOCOL *)buf;
}

/*
 * E2E Harness (UEFI Application):
 * Loads and starts \EFI\drivers\efi-custom-vendor.efi via standard UEFI
 * BootServices (matching how DriverOrder / rEFInd loads drivers), reports
 * status on the console, and powers off the VM cleanly.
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

    efi_print(st, L"\r\n=== [e2e-runner] Starting UEFI Driver E2E Test ===\r\n");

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

    driver_dp = build_file_device_path(bs, esp_dp, L"\\EFI\\drivers\\efi-custom-vendor.efi");
    if (driver_dp == NULL) {
        efi_print(st, L"[e2e-runner] FAIL: build_file_device_path returned NULL\r\n");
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

    efi_print(st, L"[e2e-runner] PASS: Driver loaded and started successfully!\r\n");

shutdown:
    if (driver_dp != NULL) {
        bs->FreePool(driver_dp);
    }
    efi_print(st, L"=== [e2e-runner] Shutting down QEMU ===\r\n");
    st->RuntimeServices->ResetSystem(EfiResetShutdown, EFI_SUCCESS, 0, NULL);
    return EFI_SUCCESS;
}
