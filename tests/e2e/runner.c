#include "uefi.h"
#include "smbios.h"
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

static int guid_eq(const EFI_GUID *a, const EFI_GUID *b) {
    if (a->Data1 != b->Data1 || a->Data2 != b->Data2 || a->Data3 != b->Data3) {
        return 0;
    }
    for (int i = 0; i < 8; i++) {
        if (a->Data4[i] != b->Data4[i]) {
            return 0;
        }
    }
    return 1;
}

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

static int read_smbios_type1_via_protocol(EFI_SYSTEM_TABLE *st, SmbiosType1View *out) {
    EFI_GUID smbios_guid = EFI_SMBIOS_PROTOCOL_GUID;
    EFI_SMBIOS_PROTOCOL *smbios = NULL;
    if (EFI_ERROR(st->BootServices->LocateProtocol(&smbios_guid, NULL, (VOID **)&smbios)) || smbios == NULL) {
        return 0;
    }

    EFI_SMBIOS_HANDLE handle = SMBIOS_HANDLE_PI_RESERVED;
    EFI_SMBIOS_TYPE type = SMBIOS_TYPE_SYSTEM_INFORMATION;
    EFI_SMBIOS_TABLE_HEADER *record = NULL;
    if (EFI_ERROR(smbios->GetNext(smbios, &handle, &type, &record, NULL)) || record == NULL) {
        return 0;
    }

    return smbios_parse_type1((const uint8_t *)record, out);
}

/*
 * Walks the raw published SMBIOS table from EFI_SYSTEM_TABLE->ConfigurationTable
 * (the exact memory table consumed by Linux /sys/class/dmi/id and Windows)
 * to confirm that EFI_SMBIOS_PROTOCOL.UpdateString() updated it too.
 */
static int read_smbios_type1_via_config_table(EFI_SYSTEM_TABLE *st, SmbiosType1View *out) {
    EFI_GUID smbios3_guid = EFI_SMBIOS3_TABLE_GUID;
    EFI_GUID smbios2_guid = EFI_SMBIOS_TABLE_GUID;

    const uint8_t *table_base = NULL;
    UINTN table_size = 0;

    for (UINTN i = 0; i < st->NumberOfTableEntries; i++) {
        const EFI_CONFIGURATION_TABLE *ct = &st->ConfigurationTable[i];
        if (guid_eq(&ct->VendorGuid, &smbios3_guid) && ct->VendorTable != NULL) {
            const uint8_t *ep = (const uint8_t *)ct->VendorTable;
            if (ep[0] == '_' && ep[1] == 'S' && ep[2] == 'M' && ep[3] == '3' && ep[4] == '_') {
                uint32_t max_sz = 0;
                uint64_t addr = 0;
                st->BootServices->CopyMem(&max_sz, ep + 12, sizeof(max_sz));
                st->BootServices->CopyMem(&addr, ep + 16, sizeof(addr));
                table_base = (const uint8_t *)(UINTN)addr;
                table_size = max_sz;
                break;
            }
        }
    }

    if (table_base == NULL) {
        for (UINTN i = 0; i < st->NumberOfTableEntries; i++) {
            const EFI_CONFIGURATION_TABLE *ct = &st->ConfigurationTable[i];
            if (guid_eq(&ct->VendorGuid, &smbios2_guid) && ct->VendorTable != NULL) {
                const uint8_t *ep = (const uint8_t *)ct->VendorTable;
                if (ep[0] == '_' && ep[1] == 'S' && ep[2] == 'M' && ep[3] == '_') {
                    uint16_t sz = 0;
                    uint32_t addr = 0;
                    st->BootServices->CopyMem(&sz, ep + 22, sizeof(sz));
                    st->BootServices->CopyMem(&addr, ep + 24, sizeof(addr));
                    table_base = (const uint8_t *)(UINTN)addr;
                    table_size = sz;
                    break;
                }
            }
        }
    }

    if (table_base == NULL || table_size < 4) {
        return 0;
    }

    const uint8_t *p = table_base;
    const uint8_t *end = table_base + table_size;

    while (p + 4 <= end) {
        uint8_t type = p[0];
        uint8_t len = p[1];
        if (len < 4 || p + len > end) {
            break;
        }
        if (type == SMBIOS_TYPE_SYSTEM_INFORMATION) {
            return smbios_parse_type1(p, out);
        }
        if (type == 127) { /* End-of-table structure */
            break;
        }
        /* Advance past formatted area + NUL-terminated string section */
        const uint8_t *s = p + len;
        while (s + 1 < end && !(s[0] == 0 && s[1] == 0)) {
            s++;
        }
        p = s + 2;
    }

    return 0;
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
    if (!read_smbios_type1_via_protocol(st, &before)) {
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

    driver_dp = build_file_device_path(bs, esp_dp, L"\\EFI\\drivers\\efiduck.efi");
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

    SmbiosType1View after_proto;
    if (!read_smbios_type1_via_protocol(st, &after_proto)) {
        efi_print(st, L"[e2e-runner] FAIL: Could not read SMBIOS via protocol after driver\r\n");
        goto shutdown;
    }
    if (!verify_patched_view(st, L"EFI_SMBIOS_PROTOCOL", &after_proto)) {
        goto shutdown;
    }

    SmbiosType1View after_table;
    if (!read_smbios_type1_via_config_table(st, &after_table)) {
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
