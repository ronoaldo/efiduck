#include "efi_test_helpers.h"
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

EFI_DEVICE_PATH_PROTOCOL *efi_build_file_device_path(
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

BOOLEAN efi_extract_image_filepath(
    const EFI_DEVICE_PATH_PROTOCOL *dp,
    CHAR16 *out,
    UINTN out_cap
) {
    if (dp == NULL || out == NULL || out_cap < 2) {
        return FALSE;
    }

    UINTN pos = 0;
    const UINT8 *cursor = (const UINT8 *)dp;

    while (1) {
        const EFI_DEVICE_PATH_PROTOCOL *node = (const EFI_DEVICE_PATH_PROTOCOL *)cursor;
        UINT16 len = dp_node_length(node);
        if (len < 4) {
            break;
        }
        if (node->Type == EFI_DP_TYPE_END && node->SubType == EFI_DP_SUBTYPE_END_ENTIRE) {
            break;
        }
        if (node->Type == EFI_DP_TYPE_MEDIA && node->SubType == EFI_DP_SUBTYPE_FILEPATH) {
            const CHAR16 *seg = (const CHAR16 *)(cursor + 4);
            UINTN seg_chars = (UINTN)(len - 4) / sizeof(CHAR16);

            if (pos > 0 && out[pos - 1] != L'\\' && seg_chars > 0 && seg[0] != L'\\') {
                if (pos + 1 >= out_cap) {
                    return FALSE;
                }
                out[pos++] = L'\\';
            }

            for (UINTN i = 0; i < seg_chars && seg[i] != 0; i++) {
                if (pos + 1 >= out_cap) {
                    return FALSE;
                }
                out[pos++] = seg[i];
            }
        }
        cursor += len;
    }

    out[pos] = 0;
    return pos > 0;
}

int efi_read_smbios_type1_via_protocol(EFI_SYSTEM_TABLE *st, SmbiosType1View *out) {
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

int efi_read_smbios_type1_via_config_table(EFI_SYSTEM_TABLE *st, SmbiosType1View *out) {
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
        if (type == 127) {
            break;
        }
        const uint8_t *s = p + len;
        while (s + 1 < end && !(s[0] == 0 && s[1] == 0)) {
            s++;
        }
        p = s + 2;
    }

    return 0;
}

static VOID print_kv(EFI_SYSTEM_TABLE *st, const CHAR16 *label, const char *val) {
    efi_print(st, L"  ");
    efi_print(st, label);
    efi_print(st, L": ");
    efi_print_ascii(st, val);
    efi_print(st, L"\r\n");
}

VOID efi_print_smbios_type1_view(EFI_SYSTEM_TABLE *st, const SmbiosType1View *v) {
    print_kv(st, L"Manufacturer ", v->manufacturer);
    print_kv(st, L"Product Name ", v->product_name);
    print_kv(st, L"Version      ", v->version);
    print_kv(st, L"Serial Number", v->serial_number);
    print_kv(st, L"SKU Number   ", v->sku_number);
    print_kv(st, L"Family       ", v->family);
}
