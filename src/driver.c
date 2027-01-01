#include "efi_core.h"

/*
 * efiduck.efi — UEFI Boot Service Driver (subsystem 11)
 *
 * Designed for rEFInd (drivers_x64/) or UEFI firmwares that honor DriverOrder.
 * Always returns EFI_SUCCESS so boot is never interrupted.
 */
EFI_STATUS EFIAPI efi_main(EFI_HANDLE image_handle, EFI_SYSTEM_TABLE *st) {
    efiduck_run_smbios_patch(image_handle, st, NULL);
    return EFI_SUCCESS;
}
