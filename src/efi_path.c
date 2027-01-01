#include "efi_path.h"

static size_t len16(const uint16_t *s) {
    size_t n = 0;
    while (s[n] != 0) {
        n++;
    }
    return n;
}

int efiduck_sibling_path16(
    const uint16_t *image_path,
    const uint16_t *sibling_name,
    uint16_t       *out,
    size_t          out_cap
) {
    if (sibling_name == NULL || out == NULL || out_cap < 2) {
        return 0;
    }

    size_t sib_len = len16(sibling_name);
    if (sib_len == 0) {
        return 0;
    }

    size_t dir_len = 0;
    if (image_path != NULL) {
        size_t img_len = len16(image_path);
        size_t last_sep = 0;
        int found_sep = 0;
        for (size_t i = 0; i < img_len; i++) {
            if (image_path[i] == (uint16_t)'\\' || image_path[i] == (uint16_t)'/') {
                last_sep = i;
                found_sep = 1;
            }
        }
        if (found_sep) {
            dir_len = last_sep + 1; /* include trailing separator */
        }
    }

    /* Ensure leading backslash if no directory prefix was found */
    size_t need_leading_bs = (dir_len == 0) ? 1 : 0;
    size_t total = need_leading_bs + dir_len + sib_len;
    if (total + 1 > out_cap) {
        return 0;
    }

    size_t pos = 0;
    if (need_leading_bs) {
        out[pos++] = (uint16_t)'\\';
    } else {
        for (size_t i = 0; i < dir_len; i++) {
            uint16_t c = image_path[i];
            out[pos++] = (c == (uint16_t)'/') ? (uint16_t)'\\' : c;
        }
    }

    for (size_t i = 0; i < sib_len; i++) {
        out[pos++] = sibling_name[i];
    }
    out[pos] = 0;
    return 1;
}
