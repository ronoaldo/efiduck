#include "efi_core.h"
#include "smbios.h"
#include "efi_path.h"
#include "efi_console.h"

#define EFIDUCK_MAX_CONF_BYTES 4096
#define EFIDUCK_MAX_PATH_CHARS 256

static UINT16 dp_node_len(const EFI_DEVICE_PATH_PROTOCOL *node) {
    return (UINT16)((UINT16)node->Length[0] | ((UINT16)node->Length[1] << 8));
}

static UINTN str16_len(const CHAR16 *s) {
    UINTN n = 0;
    while (s[n] != 0) {
        n++;
    }
    return n;
}

EFI_DEVICE_PATH_PROTOCOL *efiduck_build_file_device_path(
    EFI_BOOT_SERVICES *bs,
    const EFI_DEVICE_PATH_PROTOCOL *device_dp,
    const CHAR16 *file_path
) {
    if (bs == NULL || device_dp == NULL || file_path == NULL) {
        return NULL;
    }

    UINTN prefix_len = 0;
    const UINT8 *cursor = (const UINT8 *)device_dp;
    while (1) {
        const EFI_DEVICE_PATH_PROTOCOL *node = (const EFI_DEVICE_PATH_PROTOCOL *)cursor;
        UINT16 len = dp_node_len(node);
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

BOOLEAN efiduck_extract_image_filepath(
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
        UINT16 len = dp_node_len(node);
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

static EFI_STATUS read_file_from_root(
    EFI_FILE_PROTOCOL *root,
    const CHAR16 *path,
    CHAR8 *buf,
    UINTN max_bytes,
    UINTN *out_bytes
) {
    EFI_FILE_PROTOCOL *file = NULL;
    EFI_STATUS status = root->Open(root, &file, path, EFI_FILE_MODE_READ, 0);
    if (EFI_ERROR(status) || file == NULL) {
        return status;
    }

    UINTN to_read = max_bytes;
    status = file->Read(file, &to_read, buf);
    file->Close(file);

    if (!EFI_ERROR(status)) {
        *out_bytes = to_read;
    }
    return status;
}

static BOOLEAN load_config(
    EFI_HANDLE image_handle,
    EFI_SYSTEM_TABLE *st,
    EfiduckConfig *cfg,
    CHAR16 *loaded_path,
    UINTN loaded_path_cap
) {
    EFI_BOOT_SERVICES *bs = st->BootServices;
    EFI_GUID loaded_image_guid = EFI_LOADED_IMAGE_PROTOCOL_GUID;
    EFI_GUID fs_guid = EFI_SIMPLE_FILE_SYSTEM_PROTOCOL_GUID;
    EFI_LOADED_IMAGE_PROTOCOL *loaded = NULL;
    EFI_SIMPLE_FILE_SYSTEM_PROTOCOL *fs = NULL;
    EFI_FILE_PROTOCOL *root = NULL;

    EFI_STATUS status = bs->HandleProtocol(image_handle, &loaded_image_guid, (VOID **)&loaded);
    if (EFI_ERROR(status) || loaded == NULL || loaded->DeviceHandle == NULL) {
        return FALSE;
    }

    status = bs->HandleProtocol(loaded->DeviceHandle, &fs_guid, (VOID **)&fs);
    if (EFI_ERROR(status) || fs == NULL) {
        return FALSE;
    }

    status = fs->OpenVolume(fs, &root);
    if (EFI_ERROR(status) || root == NULL) {
        return FALSE;
    }

    CHAR8 *buf = NULL;
    if (EFI_ERROR(bs->AllocatePool(EfiBootServicesData, EFIDUCK_MAX_CONF_BYTES, (VOID **)&buf))) {
        root->Close(root);
        return FALSE;
    }

    CHAR16 image_path[EFIDUCK_MAX_PATH_CHARS];
    CHAR16 sibling_path[EFIDUCK_MAX_PATH_CHARS];
    UINTN bytes_read = 0;
    BOOLEAN ok = FALSE;

    if (efiduck_extract_image_filepath(loaded->FilePath, image_path, EFIDUCK_MAX_PATH_CHARS) &&
        efiduck_sibling_path16(image_path, L"efiduck.conf", sibling_path, EFIDUCK_MAX_PATH_CHARS)) {
        if (!EFI_ERROR(read_file_from_root(root, sibling_path, buf, EFIDUCK_MAX_CONF_BYTES, &bytes_read))) {
            ok = TRUE;
            UINTN i = 0;
            while (sibling_path[i] != 0 && i + 1 < loaded_path_cap) {
                loaded_path[i] = sibling_path[i];
                i++;
            }
            loaded_path[i] = 0;
        }
    }

    if (!ok) {
        const CHAR16 *fallback = L"\\EFI\\efiduck\\efiduck.conf";
        if (!EFI_ERROR(read_file_from_root(root, fallback, buf, EFIDUCK_MAX_CONF_BYTES, &bytes_read))) {
            ok = TRUE;
            UINTN i = 0;
            while (fallback[i] != 0 && i + 1 < loaded_path_cap) {
                loaded_path[i] = fallback[i];
                i++;
            }
            loaded_path[i] = 0;
        }
    }

    if (ok) {
        efiduck_config_parse(buf, bytes_read, cfg);
    }

    bs->FreePool(buf);
    root->Close(root);
    return ok;
}

static VOID apply_string_override(
    EFI_SYSTEM_TABLE *st,
    const EFI_SMBIOS_PROTOCOL *smbios,
    EFI_SMBIOS_HANDLE handle,
    const CHAR16 *label,
    uint8_t string_idx,
    int has_value,
    char *new_value,
    int verbose
) {
    if (!has_value) {
        return;
    }

    if (string_idx == 0) {
        if (verbose) {
            efi_print(st, L"[efiduck] WARN: ");
            efi_print(st, label);
            efi_print(st, L" has no existing SMBIOS string slot (idx=0), skipping.\r\n");
        }
        return;
    }

    EFI_SMBIOS_HANDLE h = handle;
    UINTN idx = (UINTN)string_idx;
    EFI_STATUS status = smbios->UpdateString(smbios, &h, &idx, new_value);

    if (verbose) {
        if (EFI_ERROR(status)) {
            efi_print(st, L"[efiduck] WARN: UpdateString(");
            efi_print(st, label);
            efi_print(st, L") failed -> ");
            efi_print_hex64(st, status);
            efi_print(st, L"\r\n");
        } else {
            efi_print(st, L"[efiduck] Patched ");
            efi_print(st, label);
            efi_print(st, L" -> ");
            efi_print_ascii(st, new_value);
            efi_print(st, L"\r\n");
        }
    }
}

BOOLEAN efiduck_run_smbios_patch(
    EFI_HANDLE image_handle,
    EFI_SYSTEM_TABLE *st,
    EfiduckConfig *out_cfg
) {
    if (st == NULL || st->BootServices == NULL) {
        return FALSE;
    }

    EfiduckConfig local_cfg;
    EfiduckConfig *cfg = (out_cfg != NULL) ? out_cfg : &local_cfg;
    efiduck_config_init(cfg);

    CHAR16 conf_path[EFIDUCK_MAX_PATH_CHARS];
    conf_path[0] = 0;

    if (!load_config(image_handle, st, cfg, conf_path, EFIDUCK_MAX_PATH_CHARS)) {
        efi_print(st, L"[efiduck] No efiduck.conf found; keeping original SMBIOS.\r\n");
        return FALSE;
    }

    if (cfg->verbose) {
        efi_print(st, L"[efiduck] Loaded config: ");
        efi_print(st, conf_path);
        efi_print(st, L" (fields=");
        efi_print_u32(st, cfg->parsed_fields);
        efi_print(st, L")\r\n");
    }

    if (cfg->parsed_fields == 0) {
        return TRUE;
    }

    EFI_GUID smbios_guid = EFI_SMBIOS_PROTOCOL_GUID;
    EFI_SMBIOS_PROTOCOL *smbios = NULL;
    EFI_STATUS status = st->BootServices->LocateProtocol(&smbios_guid, NULL, (VOID **)&smbios);
    if (EFI_ERROR(status) || smbios == NULL) {
        if (cfg->verbose) {
            efi_print(st, L"[efiduck] WARN: EFI_SMBIOS_PROTOCOL unavailable (");
            efi_print_hex64(st, status);
            efi_print(st, L"), skipping.\r\n");
        }
        return TRUE;
    }

    EFI_SMBIOS_HANDLE handle = SMBIOS_HANDLE_PI_RESERVED;
    EFI_SMBIOS_TYPE type = SMBIOS_TYPE_SYSTEM_INFORMATION;
    EFI_SMBIOS_TABLE_HEADER *record = NULL;

    status = smbios->GetNext(smbios, &handle, &type, &record, NULL);
    if (EFI_ERROR(status) || record == NULL) {
        if (cfg->verbose) {
            efi_print(st, L"[efiduck] WARN: SMBIOS Type 1 not found (");
            efi_print_hex64(st, status);
            efi_print(st, L"), skipping.\r\n");
        }
        return TRUE;
    }

    SmbiosType1View view;
    if (!smbios_parse_type1((const uint8_t *)record, &view)) {
        if (cfg->verbose) {
            efi_print(st, L"[efiduck] WARN: Invalid SMBIOS Type 1 record, skipping.\r\n");
        }
        return TRUE;
    }

    apply_string_override(st, smbios, view.handle, L"Manufacturer",  view.manufacturer_idx,  cfg->has_manufacturer,  cfg->manufacturer,  cfg->verbose);
    apply_string_override(st, smbios, view.handle, L"Product Name",  view.product_name_idx,  cfg->has_product_name,  cfg->product_name,  cfg->verbose);
    apply_string_override(st, smbios, view.handle, L"Version",       view.version_idx,       cfg->has_version,       cfg->version,       cfg->verbose);
    apply_string_override(st, smbios, view.handle, L"Serial Number", view.serial_number_idx, cfg->has_serial_number, cfg->serial_number, cfg->verbose);
    apply_string_override(st, smbios, view.handle, L"SKU Number",    view.sku_number_idx,    cfg->has_sku_number,    cfg->sku_number,    cfg->verbose);
    apply_string_override(st, smbios, view.handle, L"Family",        view.family_idx,        cfg->has_family,        cfg->family,        cfg->verbose);

    return TRUE;
}
