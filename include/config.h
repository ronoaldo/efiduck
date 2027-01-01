#ifndef EFIDUCK_CONFIG_H
#define EFIDUCK_CONFIG_H

#include <stddef.h>
#include <stdint.h>

/*
 * DMTF DSP0134 (SMBIOS specification) recommends string lengths <= 64 bytes.
 * Fixed buffers keep the parser 100% allocation-free for freestanding UEFI.
 */
#define EFIDUCK_MAX_STR_LEN  64
#define EFIDUCK_MAX_PATH_LEN 128

typedef struct {
    int  has_manufacturer;
    char manufacturer[EFIDUCK_MAX_STR_LEN + 1];

    int  has_product_name;
    char product_name[EFIDUCK_MAX_STR_LEN + 1];

    int  has_version;
    char version[EFIDUCK_MAX_STR_LEN + 1];

    int  has_serial_number;
    char serial_number[EFIDUCK_MAX_STR_LEN + 1];

    int  has_sku_number;
    char sku_number[EFIDUCK_MAX_STR_LEN + 1];

    int  has_family;
    char family[EFIDUCK_MAX_STR_LEN + 1];

    /* Optional chainload target for efiduck-chain.efi (e.g. \EFI\Debian\shimx64.efi) */
    int  has_chainload;
    char chainload[EFIDUCK_MAX_PATH_LEN + 1];

    int  verbose;
    unsigned int parsed_fields;
    unsigned int unknown_keys;
} EfiduckConfig;

/* Initializes config to safe defaults (no fields set, verbose = 1). */
void efiduck_config_init(EfiduckConfig *cfg);

/*
 * Parses key=value text configuration (LF or CRLF, optional UTF-8 BOM,
 * '#' or ';' comments, optional quotes).
 *
 * Returns 1 if cfg != NULL and parsing completed (even if file is empty),
 * 0 only if cfg == NULL.
 */
int efiduck_config_parse(const char *data, size_t len, EfiduckConfig *cfg);

#endif /* EFIDUCK_CONFIG_H */
