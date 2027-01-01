#ifndef EFIDUCK_EFI_PATH_H
#define EFIDUCK_EFI_PATH_H

#include <stddef.h>
#include <stdint.h>

/*
 * Given a UEFI UTF-16 file path (e.g. "\EFI\drivers\efiduck.efi"), replaces
 * the filename component with `sibling_name` (e.g. "efiduck.conf") into `out`
 * (capacity `out_cap` UTF-16 code units, including NUL terminator).
 *
 * Returns 1 on success, 0 on invalid arguments or buffer overflow.
 */
int efiduck_sibling_path16(
    const uint16_t *image_path,
    const uint16_t *sibling_name,
    uint16_t       *out,
    size_t          out_cap
);

#endif /* EFIDUCK_EFI_PATH_H */
