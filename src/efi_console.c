#include "efi_console.h"

VOID efi_print(EFI_SYSTEM_TABLE *st, const CHAR16 *msg) {
    if (st != NULL && st->ConOut != NULL && msg != NULL) {
        st->ConOut->OutputString(st->ConOut, msg);
    }
}

VOID efi_print_ascii(EFI_SYSTEM_TABLE *st, const char *s) {
    if (st == NULL || st->ConOut == NULL) {
        return;
    }
    if (s == NULL) {
        efi_print(st, L"<not set>");
        return;
    }

    CHAR16 buf[64];
    UINTN pos = 0;
    while (*s != '\0') {
        unsigned char c = (unsigned char)*s++;
        buf[pos++] = (c >= 0x20 && c <= 0x7E) ? (CHAR16)c : L'?';
        if (pos == (sizeof(buf) / sizeof(buf[0])) - 1) {
            buf[pos] = 0;
            st->ConOut->OutputString(st->ConOut, buf);
            pos = 0;
        }
    }
    if (pos > 0) {
        buf[pos] = 0;
        st->ConOut->OutputString(st->ConOut, buf);
    }
}

VOID efi_print_hex64(EFI_SYSTEM_TABLE *st, UINT64 val) {
    static const CHAR16 hex[] = L"0123456789ABCDEF";
    CHAR16 buf[19];
    buf[0] = L'0';
    buf[1] = L'x';
    for (int i = 0; i < 16; i++) {
        buf[2 + i] = hex[(val >> ((15 - i) * 4)) & 0xF];
    }
    buf[18] = 0;
    efi_print(st, buf);
}

VOID efi_print_u32(EFI_SYSTEM_TABLE *st, UINT32 val) {
    CHAR16 buf[12];
    int pos = 0;

    if (val == 0) {
        efi_print(st, L"0");
        return;
    }

    CHAR16 tmp[12];
    while (val > 0) {
        tmp[pos++] = (CHAR16)(L'0' + (val % 10));
        val /= 10;
    }
    for (int i = 0; i < pos; i++) {
        buf[i] = tmp[pos - 1 - i];
    }
    buf[pos] = 0;
    efi_print(st, buf);
}
