#include "uefi.h"
#include "smbios.h"
#include "efi_core.h"
#include "efi_path.h"
#include "efi_console.h"
#include "efi_test_helpers.h"

#define TESTER_MAX_PATH 256

static EFI_STATUS wait_for_key(EFI_SYSTEM_TABLE *st, EFI_INPUT_KEY *key) {
    if (st->ConIn == NULL) {
        return EFI_UNSUPPORTED;
    }
    UINTN idx = 0;
    EFI_STATUS status = st->BootServices->WaitForEvent(1, &st->ConIn->WaitForKey, &idx);
    if (EFI_ERROR(status)) {
        return status;
    }
    return st->ConIn->ReadKeyStroke(st->ConIn, key);
}

/*
 * Searches FAT SimpleFileSystem handles (skipping `skip_handle`, i.e., the USB
 * drive itself) for `rel_path` (e.g. \EFI\Debian\grubx64.efi) and chainloads it.
 */
static EFI_STATUS find_and_chainload(
    EFI_HANDLE parent_image,
    EFI_SYSTEM_TABLE *st,
    EFI_HANDLE skip_handle,
    const CHAR16 *rel_path
) {
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_GUID dp_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
    EFI_HANDLE *handles = NULL;
    UINTN count = 0;

    EFI_STATUS status = bs->LocateHandleBuffer(ByProtocol, &fs_guid, NULL, &count, &handles);
    if (EFI_ERROR(status) || handles == NULL) {
        return status;
    }

    EFI_STATUS result = EFI_NOT_FOUND;

    for (UINTN i = 0; i < count; i++) {
        if (handles[i] == skip_handle) {
            continue;
        }

        EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
        if (EFI_ERROR(bs->HandleProtocol(handles[i], &fs_guid, (VOID **)&fs)) || fs == NULL) {
            continue;
        }

        EFI_FILE_PROTOCOL *root = NULL;
        if (EFI_ERROR(fs->OpenVolume(fs, &root)) || root == NULL) {
            continue;
        }

        EFI_FILE_PROTOCOL *probe = NULL;
        EFI_STATUS open_st = root->Open(root, &probe, rel_path, EFI_FILE_MODE_READ, 0);
        if (!EFI_ERROR(open_st) && probe != NULL) {
            probe->Close(probe);
            root->Close(root);

            EFI_DEVICE_PATH_PROTOCOL *vol_dp = NULL;
            if (EFI_ERROR(bs->HandleProtocol(handles[i], &dp_guid, (VOID **)&vol_dp)) || vol_dp == NULL) {
                result = EFI_LOAD_ERROR;
                break;
            }

            EFI_DEVICE_PATH_PROTOCOL *target_dp = efiduck_build_file_device_path(bs, vol_dp, rel_path);
            if (target_dp == NULL) {
                result = EFI_OUT_OF_RESOURCES;
                break;
            }

            EFI_HANDLE child = NULL;
            result = bs->LoadImage(TRUE, parent_image, target_dp, NULL, 0, &child);
            bs->FreePool(target_dp);

            if (!EFI_ERROR(result)) {
                efi_print(st, L"[efiduck-test] Launching ");
                efi_print(st, rel_path);
                efi_print(st, L"...\r\n");
                result = bs->StartImage(child, NULL, NULL);
            }
            break;
        }

        root->Close(root);
    }

    bs->FreePool(handles);
    return result;
}

/*
 * efiduck-test.efi (Interactive Real-Hardware Tester)
 *
 * Launch directly from Ventoy (F6 Custom Menu or F2 Browse) with zero typing:
 *   1. Displays current (BEFORE) SMBIOS Type 1
 *   2. Loads sibling efiduck.efi from the same directory on the USB volume
 *   3. Displays patched (AFTER) SMBIOS Type 1 from both Protocol & raw Table
 *   4. Lets you press [1] Boot Debian, [2] Boot Windows, or [ESC/Q] Exit
 */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st) {
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_GUID loaded_image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_GUID device_path_guid = EFI_DEVICE_PATH_PROTOCOL_GUID;
    EFI_LOADED_IMAGE_PROTOCOL *self_image = NULL;
    EFI_DEVICE_PATH_PROTOCOL *usb_dp = NULL;
    EFI_DEVICE_PATH_PROTOCOL *driver_dp = NULL;
    EFI_HANDLE driver_handle = NULL;
    EFI_STATUS status;

    if (st->ConOut != NULL) {
        st->ConOut->ClearScreen(st->ConOut);
    }

    efi_print(st, L"=====================================================\r\n");
    efi_print(st, L"  efiduck - Real-Hardware Interactive Tester\r\n");
    efi_print(st, L"=====================================================\r\n\r\n");

    SmbiosType1View before;
    if (efi_read_smbios_type1_via_protocol(st, &before)) {
        efi_print(st, L"[BEFORE] SMBIOS Type 1:\r\n");
        efi_print_smbios_type1_view(st, &before);
    } else {
        efi_print(st, L"[BEFORE] WARN: Could not read SMBIOS Type 1 via protocol.\r\n");
    }

    efi_print(st, L"\r\n[RUN] Loading sibling efiduck.efi...\r\n");

    status = bs->HandleProtocol(image_handle, &loaded_image_guid, (VOID **)&self_image);
    if (EFI_ERROR(status) || self_image == NULL) {
        efi_print(st, L"  ERROR: HandleProtocol(LoadedImage) -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto menu;
    }

    status = bs->HandleProtocol(self_image->DeviceHandle, &device_path_guid, (VOID **)&usb_dp);
    if (EFI_ERROR(status) || usb_dp == NULL) {
        efi_print(st, L"  ERROR: HandleProtocol(DevicePath) -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto menu;
    }

    CHAR16 self_path[TESTER_MAX_PATH];
    CHAR16 driver_path[TESTER_MAX_PATH];
    if (!efiduck_extract_image_filepath(self_image->FilePath, self_path, TESTER_MAX_PATH) ||
        !efiduck_sibling_path16(self_path, L"efiduck.efi", driver_path, TESTER_MAX_PATH)) {
        efi_print(st, L"  WARN: Could not resolve sibling path, using \\efiduck-test\\efiduck.efi\r\n");
        const CHAR16 *fallback = L"\\efiduck-test\\efiduck.efi";
        UINTN i = 0;
        while (fallback[i] != 0) {
            driver_path[i] = fallback[i];
            i++;
        }
        driver_path[i] = 0;
    }

    driver_dp = efiduck_build_file_device_path(bs, usb_dp, driver_path);
    if (driver_dp == NULL) {
        efi_print(st, L"  ERROR: Could not build device path for efiduck.efi\r\n");
        goto menu;
    }

    status = bs->LoadImage(FALSE, image_handle, driver_dp, NULL, 0, &driver_handle);
    bs->FreePool(driver_dp);
    driver_dp = NULL;

    if (EFI_ERROR(status)) {
        efi_print(st, L"  ERROR: LoadImage(");
        efi_print(st, driver_path);
        efi_print(st, L") -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto menu;
    }

    status = bs->StartImage(driver_handle, NULL, NULL);
    if (EFI_ERROR(status)) {
        efi_print(st, L"  ERROR: StartImage -> ");
        efi_print_hex64(st, status);
        efi_print(st, L"\r\n");
        goto menu;
    }

    efi_print(st, L"\r\n[AFTER - EFI_SMBIOS_PROTOCOL] SMBIOS Type 1:\r\n");
    SmbiosType1View after_proto;
    if (efi_read_smbios_type1_via_protocol(st, &after_proto)) {
        efi_print_smbios_type1_view(st, &after_proto);
    } else {
        efi_print(st, L"  WARN: Could not read via protocol.\r\n");
    }

    efi_print(st, L"\r\n[AFTER - Raw ConfigurationTable] (what Linux/Windows read):\r\n");
    SmbiosType1View after_raw;
    if (efi_read_smbios_type1_via_config_table(st, &after_raw)) {
        efi_print_smbios_type1_view(st, &after_raw);
    } else {
        efi_print(st, L"  WARN: Could not read raw SMBIOS ConfigurationTable.\r\n");
    }

menu:
    efi_print(st, L"\r\n-----------------------------------------------------\r\n");
    efi_print(st, L"  [1] Boot Debian  (\\EFI\\Debian\\shimx64.efi)\r\n");
    efi_print(st, L"  [2] Boot Windows (\\EFI\\Microsoft\\Boot\\bootmgfw.efi)\r\n");
    efi_print(st, L"  [Q / ESC] Return to Ventoy / Boot Menu\r\n");
    efi_print(st, L"-----------------------------------------------------\r\n");

    if (st->ConIn != NULL) {
        st->ConIn->Reset(st->ConIn, FALSE);
    }

    EFI_HANDLE skip = (self_image != NULL) ? self_image->DeviceHandle : NULL;

    while (1) {
        EFI_INPUT_KEY key;
        if (EFI_ERROR(wait_for_key(st, &key))) {
            break;
        }

        if (key.UnicodeChar == L'1') {
            status = find_and_chainload(image_handle, st, skip, L"\\EFI\\Debian\\shimx64.efi");
            if (status == EFI_NOT_FOUND) {
                status = find_and_chainload(image_handle, st, skip, L"\\EFI\\Debian\\grubx64.efi");
            }
            if (EFI_ERROR(status)) {
                efi_print(st, L"[efiduck-test] Debian launch failed -> ");
                efi_print_hex64(st, status);
                efi_print(st, L"\r\n");
            }
        } else if (key.UnicodeChar == L'2') {
            status = find_and_chainload(image_handle, st, skip, L"\\EFI\\Microsoft\\Boot\\bootmgfw.efi");
            if (EFI_ERROR(status)) {
                efi_print(st, L"[efiduck-test] Windows launch failed -> ");
                efi_print_hex64(st, status);
                efi_print(st, L"\r\n");
            }
        } else if (key.ScanCode == EFI_SCAN_ESC || key.UnicodeChar == L'q' || key.UnicodeChar == L'Q') {
            break;
        }
    }

    return EFI_SUCCESS;
}
