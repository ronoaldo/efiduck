#include "efi_core.h"
#include "efi_console.h"

static VOID ascii_to_utf16(const char *src, CHAR16 *dst, UINTN dst_cap) {
    UINTN i = 0;
    while (src[i] != '\0' && i + 1 < dst_cap) {
        dst[i] = (CHAR16)(unsigned char)src[i];
        i++;
    }
    dst[i] = 0;
}

static EFI_STATUS try_chainload_on_handle(
    EFI_HANDLE parent_image,
    EFI_SYSTEM_TABLE *st,
    EFI_HANDLE dev_handle,
    const CHAR16 *rel_path
) {
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_GUID dp_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;

    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    if (EFI_ERROR(bs->HandleProtocol(dev_handle, &fs_guid, (VOID **)&fs)) || fs == NULL) {
        return EFI_NOT_FOUND;
    }

    EFI_FILE_PROTOCOL *root = NULL;
    if (EFI_ERROR(fs->OpenVolume(fs, &root)) || root == NULL) {
        return EFI_NOT_FOUND;
    }

    EFI_FILE_PROTOCOL *probe = NULL;
    EFI_STATUS status = root->Open(root, &probe, rel_path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(status) || probe == NULL) {
        root->Close(root);
        return EFI_NOT_FOUND;
    }
    probe->Close(probe);
    root->Close(root);

    EFI_DEVICE_PATH_PROTOCOL *vol_dp = NULL;
    if (EFI_ERROR(bs->HandleProtocol(dev_handle, &dp_guid, (VOID **)&vol_dp)) || vol_dp == NULL) {
        return EFI_LOAD_ERROR;
    }

    EFI_DEVICE_PATH_PROTOCOL *target_dp = efiduck_build_file_device_path(bs, vol_dp, rel_path);
    if (target_dp == NULL) {
        return EFI_OUT_OF_RESOURCES;
    }

    EFI_HANDLE child = NULL;
    status = bs->LoadImage(TRUE, parent_image, target_dp, NULL, 0, &child);
    bs->FreePool(target_dp);

    if (EFI_ERROR(status)) {
        return status;
    }

    return bs->StartImage(child, NULL, NULL);
}

/*
 * efiduck-chain.efi — UEFI Application Chainloader ("mini bootloader", subsystem 10)
 *
 * Works on every UEFI motherboard (even boards that ignore DriverOrder) without
 * requiring rEFInd:
 *   1. Reads efiduck.conf and patches SMBIOS Type 1 strings in RAM
 *   2. Chainloads the configured `chainload = \EFI\...` bootloader (e.g. shimx64.efi)
 *   3. Returns an error on failure so firmware falls through to the next BootOrder entry
 */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st) {
    if (st == NULL || st->BootServices == NULL) {
        return EFI_UNSUPPORTED;
    }

    EfiduckConfig cfg;
    efiduck_config_init(&cfg);
    efiduck_run_smbios_patch(image_handle, st, &cfg);

    if (!cfg.has_chainload) {
        efi_print(st, L"[efiduck-chain] WARN: No 'chainload = ...' configured in efiduck.conf.\r\n");
        return EFI_NOT_FOUND;
    }

    CHAR16 target_path[EFIDUCK_MAX_PATH_LEN + 1];
    ascii_to_utf16(cfg.chainload, target_path, EFIDUCK_MAX_PATH_LEN + 1);

    if (cfg.verbose) {
        efi_print(st, L"[efiduck-chain] Chainloading ");
        efi_print(st, target_path);
        efi_print(st, L"...\r\n");
    }

    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_GUID loaded_image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_LOADED_IMAGE_PROTOCOL *self_image = NULL;
    EFI_HANDLE self_dev = NULL;

    /* 1. Try our own ESP volume first (fast path, zero disk scanning) */
    if (!EFI_ERROR(bs->HandleProtocol(image_handle, &loaded_image_guid, (VOID **)&self_image)) &&
        self_image != NULL && self_image->DeviceHandle != NULL) {
        self_dev = self_image->DeviceHandle;
        EFI_STATUS status = try_chainload_on_handle(image_handle, st, self_dev, target_path);
        if (status != EFI_NOT_FOUND) {
            if (EFI_ERROR(status) && cfg.verbose) {
                efi_print(st, L"[efiduck-chain] ERROR: Chainload failed -> ");
                efi_print_hex64(st, status);
                efi_print(st, L"\r\n");
            }
            return status;
        }
    }

    /* 2. Fallback: scan other FAT SimpleFileSystem handles */
    EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_HANDLE *handles = NULL;
    UINTN count = 0;

    if (!EFI_ERROR(bs->LocateHandleBuffer(ByProtocol, &fs_guid, NULL, &count, &handles)) && handles != NULL) {
        for (UINTN i = 0; i < count; i++) {
            if (handles[i] == self_dev) {
                continue;
            }
            EFI_STATUS status = try_chainload_on_handle(image_handle, st, handles[i], target_path);
            if (status != EFI_NOT_FOUND) {
                bs->FreePool(handles);
                if (EFI_ERROR(status) && cfg.verbose) {
                    efi_print(st, L"[efiduck-chain] ERROR: Chainload failed -> ");
                    efi_print_hex64(st, status);
                    efi_print(st, L"\r\n");
                }
                return status;
            }
        }
        bs->FreePool(handles);
    }

    if (cfg.verbose) {
        efi_print(st, L"[efiduck-chain] ERROR: Target not found: ");
        efi_print(st, target_path);
        efi_print(st, L"\r\n");
    }
    return EFI_NOT_FOUND;
}
