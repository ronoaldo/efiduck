#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "smbios.h"
#include "config.h"
#include "efi_path.h"

static int tests_run = 0;

#define RUN_TEST(fn)                     \
    do {                                 \
        fn();                            \
        tests_run++;                     \
        printf("  PASS: %s\n", #fn);     \
    } while (0)

/* ---- SMBIOS Type 1 Tests ---- */

static void test_smbios_type1_full_2_4(void) {
    /* 27-byte formatted Type 1 record + 6 NUL-terminated strings + extra NUL */
    uint8_t buf[256];
    memset(buf, 0, sizeof(buf));

    SmbiosType1Record *rec = (SmbiosType1Record *)buf;
    rec->type              = SMBIOS_TYPE_SYSTEM_INFORMATION;
    rec->length            = 27;
    rec->handle            = 0x0001;
    rec->manufacturer_idx  = 1;
    rec->product_name_idx  = 2;
    rec->version_idx       = 3;
    rec->serial_number_idx = 4;
    rec->sku_number_idx    = 5;
    rec->family_idx        = 6;

    const char strings[] =
        "System manufacturer\0"
        "System Product Name\0"
        "System Version\0"
        "System Serial Number\0"
        "SKU\0"
        "To be filled by O.E.M.\0";
    memcpy(buf + 27, strings, sizeof(strings)); /* includes double NUL terminator */

    SmbiosType1View view;
    assert(smbios_parse_type1(buf, &view) == 1);
    assert(view.handle == 0x0001);
    assert(view.length == 27);
    assert(strcmp(view.manufacturer,  "System manufacturer") == 0);
    assert(strcmp(view.product_name,  "System Product Name") == 0);
    assert(strcmp(view.version,       "System Version") == 0);
    assert(strcmp(view.serial_number, "System Serial Number") == 0);
    assert(strcmp(view.sku_number,    "SKU") == 0);
    assert(strcmp(view.family,        "To be filled by O.E.M.") == 0);
}

static void test_smbios_type1_legacy_2_0(void) {
    /* 8-byte SMBIOS 2.0 Type 1 record (no UUID, SKU, or Family) */
    uint8_t buf[128];
    memset(buf, 0, sizeof(buf));

    buf[0] = SMBIOS_TYPE_SYSTEM_INFORMATION;
    buf[1] = 8;
    buf[2] = 0x10;
    buf[3] = 0x00;
    buf[4] = 1; /* manufacturer */
    buf[5] = 0; /* product_name unset */
    buf[6] = 2; /* version */
    buf[7] = 9; /* out-of-range index */

    const char strings[] = "DIY Corp\0v1\0";
    memcpy(buf + 8, strings, sizeof(strings));

    SmbiosType1View view;
    assert(smbios_parse_type1(buf, &view) == 1);
    assert(view.handle == 0x0010);
    assert(view.length == 8);
    assert(strcmp(view.manufacturer, "DIY Corp") == 0);
    assert(view.product_name == NULL);
    assert(strcmp(view.version, "v1") == 0);
    assert(view.serial_number == NULL);
    assert(view.sku_number_idx == 0 && view.sku_number == NULL);
    assert(view.family_idx == 0 && view.family == NULL);
}

static void test_smbios_invalid_and_empty_strings(void) {
    SmbiosType1View view;
    assert(smbios_parse_type1(NULL, &view) == 0);

    uint8_t wrong_type[32] = { 2, 27 }; /* Type 2 = Baseboard, not Type 1 */
    assert(smbios_parse_type1(wrong_type, &view) == 0);

    uint8_t truncated[16] = { 1, 4 }; /* Too short */
    assert(smbios_parse_type1(truncated, &view) == 0);

    /* Valid Type 1 with empty string area (\0\0) */
    uint8_t empty_strings[32];
    memset(empty_strings, 0, sizeof(empty_strings));
    empty_strings[0] = 1;
    empty_strings[1] = 27;
    empty_strings[4] = 1; /* points into empty string area */
    assert(smbios_parse_type1(empty_strings, &view) == 1);
    assert(view.manufacturer == NULL);
}

/* ---- Config Parser Tests ---- */

static void test_config_parse_crlf_bom_quotes_aliases(void) {
    const char raw[] =
        "\xEF\xBB\xBF"
        "# Comment line\r\n"
        "; Semicolon comment\r\n"
        "   \r\n"
        "Manufacturer = \"Ronoaldo Custom\"\r\n"
        "product = 'Jupiter Workstation'\r\n"
        "VERSION=2.0\r\n"
        "serial = SN-42\r\n"
        "SKU = JUP-01\r\n"
        "Family = Custom Rig\r\n"
        "verbose = false\r\n"
        "uuid = should-be-ignored";

    EfiduckConfig cfg;
    assert(efiduck_config_parse(raw, sizeof(raw) - 1, &cfg) == 1);
    assert(cfg.has_manufacturer && strcmp(cfg.manufacturer, "Ronoaldo Custom") == 0);
    assert(cfg.has_product_name && strcmp(cfg.product_name, "Jupiter Workstation") == 0);
    assert(cfg.has_version      && strcmp(cfg.version,      "2.0") == 0);
    assert(cfg.has_serial_number && strcmp(cfg.serial_number, "SN-42") == 0);
    assert(cfg.has_sku_number   && strcmp(cfg.sku_number,   "JUP-01") == 0);
    assert(cfg.has_family       && strcmp(cfg.family,       "Custom Rig") == 0);
    assert(cfg.verbose == 0);
    assert(cfg.parsed_fields == 6);
    assert(cfg.unknown_keys == 1); /* uuid is intentionally unsupported */
}

static void test_config_parse_empty_and_overlong_values(void) {
    const char raw[] =
        "manufacturer = \n"
        "product_name = AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA\n"
        "version = v1\x01\x02\x7F-ok\n"
        "malformed_line_without_equals\n";

    EfiduckConfig cfg;
    assert(efiduck_config_parse(raw, sizeof(raw) - 1, &cfg) == 1);
    assert(cfg.has_manufacturer == 0);
    assert(cfg.has_product_name == 1);
    assert(strlen(cfg.product_name) == EFIDUCK_MAX_STR_LEN);
    assert(cfg.has_version == 1);
    assert(strcmp(cfg.version, "v1-ok") == 0); /* non-printable bytes stripped */
    assert(cfg.parsed_fields == 2);
    assert(cfg.unknown_keys == 1);
    assert(cfg.verbose == 1);
}

static void test_config_parse_testdata_file(void) {
    FILE *f = fopen("testdata/efiduck.conf", "rb");
    assert(f != NULL);
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    assert(sz > 0);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc((size_t)sz);
    assert(buf != NULL);
    assert(fread(buf, 1, (size_t)sz, f) == (size_t)sz);
    fclose(f);

    EfiduckConfig cfg;
    assert(efiduck_config_parse(buf, (size_t)sz, &cfg) == 1);
    free(buf);

    assert(cfg.has_manufacturer && strcmp(cfg.manufacturer, "ASUSTeK COMPUTER INC.") == 0);
    assert(cfg.has_product_name && strcmp(cfg.product_name, "Jupiter Workstation (TUF X570-PLUS/BR)") == 0);
    assert(cfg.has_version      && strcmp(cfg.version,      "1.0") == 0);
    assert(cfg.has_sku_number   && strcmp(cfg.sku_number,   "JUPITER-X570") == 0);
    assert(cfg.has_family       && strcmp(cfg.family,       "Custom Desktop") == 0);
    assert(cfg.has_serial_number == 0);
    assert(cfg.verbose == 1);
    assert(cfg.parsed_fields == 5);
    assert(cfg.unknown_keys == 0);
}

static void test_config_null_and_empty_inputs(void) {
    assert(efiduck_config_parse("product=x", 9, NULL) == 0);

    EfiduckConfig cfg;
    assert(efiduck_config_parse(NULL, 0, &cfg) == 1);
    assert(cfg.parsed_fields == 0);
    assert(cfg.verbose == 1);
}

static int eq16(const uint16_t *a, const char *ascii) {
    size_t i = 0;
    while (a[i] != 0 && ascii[i] != '\0') {
        if (a[i] != (uint16_t)(unsigned char)ascii[i]) {
            return 0;
        }
        i++;
    }
    return a[i] == 0 && ascii[i] == '\0';
}

static void test_efi_sibling_path_resolution(void) {
    const uint16_t sib[] = { 'e','f','i','d','u','c','k','.','c','o','n','f', 0 };
    uint16_t out[64];

    /* Typical \EFI\drivers\efiduck.efi -> \EFI\drivers\efiduck.conf */
    const uint16_t p1[] = { '\\','E','F','I','\\','d','r','i','v','e','r','s','\\','e','f','i','d','u','c','k','.','e','f','i', 0 };
    assert(efiduck_sibling_path16(p1, sib, out, 64) == 1);
    assert(eq16(out, "\\EFI\\drivers\\efiduck.conf"));

    /* Bare filename efiduck.efi -> \efiduck.conf */
    const uint16_t p2[] = { 'e','f','i','d','u','c','k','.','e','f','i', 0 };
    assert(efiduck_sibling_path16(p2, sib, out, 64) == 1);
    assert(eq16(out, "\\efiduck.conf"));

    /* Forward slashes normalized to backslashes */
    const uint16_t p3[] = { '/','E','F','I','/','e','f','i','d','u','c','k','.','e','f','i', 0 };
    assert(efiduck_sibling_path16(p3, sib, out, 64) == 1);
    assert(eq16(out, "\\EFI\\efiduck.conf"));

    /* Buffer too small fails cleanly */
    assert(efiduck_sibling_path16(p1, sib, out, 10) == 0);
    assert(efiduck_sibling_path16(p1, NULL, out, 64) == 0);
}

static void test_config_parse_chainload(void) {
    const char raw1[] =
        "product_name = Jupiter\n"
        "chainload = /EFI/Debian/shimx64.efi\n";

    EfiduckConfig cfg;
    assert(efiduck_config_parse(raw1, sizeof(raw1) - 1, &cfg) == 1);
    assert(cfg.has_product_name && strcmp(cfg.product_name, "Jupiter") == 0);
    assert(cfg.has_chainload == 1);
    assert(strcmp(cfg.chainload, "\\EFI\\Debian\\shimx64.efi") == 0);
    assert(cfg.parsed_fields == 1); /* chainload does not count as SMBIOS field */

    /* Relative path without leading slash gets normalized with leading '\' */
    const char raw2[] = "chainload = \"EFI/Microsoft/Boot/bootmgfw.efi\"\r\n";
    assert(efiduck_config_parse(raw2, sizeof(raw2) - 1, &cfg) == 1);
    assert(cfg.has_chainload == 1);
    assert(strcmp(cfg.chainload, "\\EFI\\Microsoft\\Boot\\bootmgfw.efi") == 0);
    assert(cfg.parsed_fields == 0);

    /* Empty chainload stays unset */
    const char raw3[] = "chainload =   \n";
    assert(efiduck_config_parse(raw3, sizeof(raw3) - 1, &cfg) == 1);
    assert(cfg.has_chainload == 0);
}

int main(void) {
    printf("Running efiduck unit tests...\n");
    RUN_TEST(test_smbios_type1_full_2_4);
    RUN_TEST(test_smbios_type1_legacy_2_0);
    RUN_TEST(test_smbios_invalid_and_empty_strings);
    RUN_TEST(test_config_parse_crlf_bom_quotes_aliases);
    RUN_TEST(test_config_parse_empty_and_overlong_values);
    RUN_TEST(test_config_parse_testdata_file);
    RUN_TEST(test_config_null_and_empty_inputs);
    RUN_TEST(test_efi_sibling_path_resolution);
    RUN_TEST(test_config_parse_chainload);
    printf("All %d unit tests passed!\n", tests_run);
    return 0;
}
