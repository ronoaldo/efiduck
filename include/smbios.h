#ifndef EFI_CUSTOM_VENDOR_SMBIOS_H
#define EFI_CUSTOM_VENDOR_SMBIOS_H

#include <stdint.h>
#include <stddef.h>

/* DMTF DSP0134 - SMBIOS Type 1: System Information */
#define SMBIOS_TYPE_SYSTEM_INFORMATION 1

#define SMBIOS_TYPE1_MIN_LEN_2_0  8
#define SMBIOS_TYPE1_MIN_LEN_2_1 25
#define SMBIOS_TYPE1_MIN_LEN_2_4 27

typedef struct __attribute__((packed)) {
    uint8_t  type;
    uint8_t  length;
    uint16_t handle;
    uint8_t  manufacturer_idx;  /* 0x04 - 1-based string index */
    uint8_t  product_name_idx;  /* 0x05 - 1-based string index */
    uint8_t  version_idx;       /* 0x06 - 1-based string index */
    uint8_t  serial_number_idx; /* 0x07 - 1-based string index */
    uint8_t  uuid[16];          /* 0x08..0x17 */
    uint8_t  wake_up_type;      /* 0x18 */
    uint8_t  sku_number_idx;    /* 0x19 - 1-based string index (SMBIOS 2.4+) */
    uint8_t  family_idx;        /* 0x1A - 1-based string index (SMBIOS 2.4+) */
} SmbiosType1Record;

_Static_assert(sizeof(SmbiosType1Record) == 27, "SmbiosType1Record must be 27 bytes");
_Static_assert(offsetof(SmbiosType1Record, manufacturer_idx) == 0x04, "manufacturer_idx offset");
_Static_assert(offsetof(SmbiosType1Record, product_name_idx) == 0x05, "product_name_idx offset");
_Static_assert(offsetof(SmbiosType1Record, version_idx) == 0x06, "version_idx offset");
_Static_assert(offsetof(SmbiosType1Record, serial_number_idx) == 0x07, "serial_number_idx offset");
_Static_assert(offsetof(SmbiosType1Record, sku_number_idx) == 0x19, "sku_number_idx offset");
_Static_assert(offsetof(SmbiosType1Record, family_idx) == 0x1A, "family_idx offset");

/* Parsed read-only view of an SMBIOS Type 1 record */
typedef struct {
    uint16_t    handle;
    uint8_t     length;
    uint8_t     manufacturer_idx;
    uint8_t     product_name_idx;
    uint8_t     version_idx;
    uint8_t     serial_number_idx;
    uint8_t     sku_number_idx;
    uint8_t     family_idx;
    const char *manufacturer;
    const char *product_name;
    const char *version;
    const char *serial_number;
    const char *sku_number;
    const char *family;
} SmbiosType1View;

/*
 * Resolves a 1-based SMBIOS string index inside the unformatted string area
 * immediately following the formatted section (record + formatted_len).
 * Returns NULL if string_index == 0 or if the index is not found.
 */
const char *smbios_get_string(const uint8_t *record, uint8_t formatted_len, uint8_t string_index);

/*
 * Parses an SMBIOS Type 1 record into `out`.
 * Returns 1 on success, 0 if record is NULL, wrong type, or truncated.
 */
int smbios_parse_type1(const uint8_t *record, SmbiosType1View *out);

#endif /* EFI_CUSTOM_VENDOR_SMBIOS_H */
