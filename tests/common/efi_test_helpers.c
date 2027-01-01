#include "efi_test_helpers.h"
#include "efi_console.h"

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
    efi_print(st, L"[e2e] FAIL (");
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

int efi_assert_patched_testdata(EFI_SYSTEM_TABLE *st, const CHAR16 *source, const SmbiosType1View *v) {
    int ok = 1;
    ok &= assert_field(st, source, L"Manufacturer",  v->manufacturer,  "ASUSTeK COMPUTER INC.");
    ok &= assert_field(st, source, L"Product Name",  v->product_name,  "Jupiter Workstation (TUF X570-PLUS/BR)");
    ok &= assert_field(st, source, L"Version",       v->version,       "1.0");
    ok &= assert_field(st, source, L"Serial Number", v->serial_number, "System Serial Number");
    ok &= assert_field(st, source, L"SKU Number",    v->sku_number,    "JUPITER-X570");
    ok &= assert_field(st, source, L"Family",        v->family,        "Custom Desktop");
    return ok;
}
