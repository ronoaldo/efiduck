<p align="center">
  <img src="docs/logo.jpg" alt="efiduck logo" width="240">
</p>

<h1 align="center">efiduck</h1>

<p align="center">
  <strong>Zero-dependency UEFI Boot Service Driver to duck-type your DIY PC's SMBIOS Type 1 identity in RAM — without ever touching your motherboard's SPI Flash.</strong>
</p>

---

## Why `efiduck`?

Consumer retail motherboards (especially DIY boards) often ship with generic SMBIOS Type 1 (*System Information*) placeholders:

```text
Manufacturer:  System manufacturer
Product Name:  System Product Name
Version:       System Version
Serial Number: System Serial Number
Family:        To be filled by O.E.M.
```

While the motherboard itself is usually identified properly in SMBIOS Type 2 (*Base Board*), operating systems and device inventories (such as Windows Account *Devices*, `fwupdmgr`, and `/sys/class/dmi/id/product_name`) frequently read Type 1 and display `System Product Name`.

Modifying the motherboard's SPI Flash / NVRAM with leaked vendor tools is risky, often blocked by firmware write-protection, and can be wiped on BIOS updates.

**`efiduck` takes a safer approach:** it is a tiny (~9.5 KB) freestanding **UEFI Boot Service Driver** written in pure C with **zero external dependencies**. At boot time, it reads a plain-text `efiduck.conf` file from your EFI System Partition (ESP) and updates the SMBIOS Type 1 strings **in RAM only** using the standard UEFI PI `EFI_SMBIOS_PROTOCOL.UpdateString()` API.

*If it boots like a custom workstation and quacks like a custom workstation...*

---

## Safety & Design Principles

- **RAM-only (non-persistent):** Never writes to your motherboard's SPI Flash or NVRAM. Powering off or removing `efiduck.efi` restores factory SMBIOS completely.
- **Fail-safe by design:** If `efiduck.conf` is missing, malformed, or `EFI_SMBIOS_PROTOCOL` is unavailable, `efiduck` logs a warning and returns `EFI_SUCCESS` so your boot is never blocked.
- **UUID is intentionally read-only:** `efiduck` ignores any `uuid` key in `efiduck.conf` to avoid breaking OS hardware identity or Windows activation.
- **Zero external dependencies:** No EDK II checkout, no `gnu-efi`, no dynamic allocations (`malloc`). Compiles cleanly with `x86_64-w64-mingw32-gcc` and includes compile-time `_Static_assert(offsetof(...))` checks against the UEFI 2.10 & PI 1.7 ABI.
- **Secure Boot friendly:** Produces a clean, stripped PE32+ EFI binary ready to sign with `sbsign`. Because configuration lives in `efiduck.conf`, you can update strings without recompiling or re-signing the driver.

---

## Configuration (`efiduck.conf`)

Place `efiduck.conf` in the same directory as `efiduck.efi` on your EFI System Partition (or at `\EFI\efiduck\efiduck.conf` as a fallback). See [testdata/efiduck.conf](testdata/efiduck.conf) for a full example:

```ini
# Leave any field commented or empty to keep the firmware's original value.
manufacturer = ASUSTeK COMPUTER INC.
product_name = "Jupiter Workstation (TUF X570-PLUS/BR)"
version      = 1.0
sku_number   = JUPITER-X570
family       = Custom Desktop

# WARNING: Changing serial_number may affect Windows activation or device tracking.
# serial_number = JUPITER-0001

# Set to false to silence UEFI console messages during boot
verbose = true
```

| Key | Alias | SMBIOS Type 1 Field | Max Length |
| :--- | :--- | :--- | :--- |
| `manufacturer` | — | Manufacturer | 64 ASCII chars |
| `product_name` | `product` | Product Name | 64 ASCII chars |
| `version` | — | Version | 64 ASCII chars |
| `serial_number` | `serial` | Serial Number *(use with caution)* | 64 ASCII chars |
| `sku_number` | `sku` | SKU Number | 64 ASCII chars |
| `family` | — | Family | 64 ASCII chars |
| `verbose` | — | Console logging (`true` / `false`) | boolean |

---

## Building & Testing

### Prerequisites (Debian / Ubuntu)

```bash
sudo apt install gcc-mingw-w64-x86-64 gcc make qemu-system-x86 ovmf sbsigntool
```

### Build the UEFI Driver

```bash
make
# Output: build/efiduck.efi (~9.5 KB PE32+ EFI Boot Service Driver)
```

### Run Unit & End-to-End Tests

```bash
make test         # Native C unit tests with AddressSanitizer + UBSan
make e2e          # Automated QEMU + OVMF test (verifies EFI_SMBIOS_PROTOCOL + raw ConfigurationTable)
make e2e-secboot  # Automated QEMU + OVMF test with Secure Boot enforced (signed via sbsign)
make check        # Runs all of the above
```

---

## Signing for Secure Boot

If your system has UEFI Secure Boot enabled, sign `build/efiduck.efi` with your own enrolled signing key (e.g., Machine Owner Key / custom `db` key):

```bash
sbsign --key /path/to/db.key --cert /path/to/db.crt \
  --output build/efiduck-signed.efi build/efiduck.efi
```

---

## Safe Testing & Deployment on Real Hardware

> **Tip:** Before installing to your main EFI System Partition, always test on a **FAT32 USB flash drive** first! Because `efiduck` only patches RAM, unplugging the USB stick and rebooting guarantees an instant rollback.

### 1. Safe First Test (UEFI Shell on USB)
1. Copy `efiduck.efi` (signed if Secure Boot is enabled) and `efiduck.conf` to a FAT32 USB drive (e.g., `\EFI\drivers\`).
2. Boot into a UEFI Shell and run:
   ```shell
   fs0:
   load \EFI\drivers\efiduck.efi
   smbiosview -t 1
   ```
3. Boot your OS from the UEFI Shell (or exit to boot menu) and inspect `sudo dmidecode -t 1` on Linux or `msinfo32` on Windows.

### 2. Automatic Loading via rEFInd (Recommended)
Copy `efiduck.efi` and `efiduck.conf` into rEFInd's driver folder on your ESP (typically `/boot/efi/EFI/refind/drivers_x64/`). rEFInd automatically loads every `.efi` driver in that folder before launching Linux or Windows.

### 3. Automatic Loading via UEFI `DriverOrder`
Some motherboards support UEFI `Driver####` NVRAM entries via `efibootmgr`:
```bash
sudo efibootmgr --driver --create --disk /dev/nvme1n1 --part 1 \
  --label "efiduck" --loader '\EFI\drivers\efiduck.efi'
```
*(Note: Some consumer UEFI firmwares ignore `DriverOrder` entries during fast boot; in those cases, rEFInd is the most reliable loader. Always keep a Live USB handy when modifying NVRAM boot/driver entries.)*

### Note on TPM / Full-Disk Encryption
- **Linux LUKS + TPM2 (`clevis` / `systemd-cryptenroll`):** SMBIOS tables are measured into **PCR 1**. If your TPM unlock is bound only to **PCR 7** (Secure Boot), patching SMBIOS does not affect automatic unlock. If bound to PCR 1, re-enroll after finalizing `efiduck.conf`.
- **Windows BitLocker:** Suspend BitLocker (and keep your 48-digit recovery key handy) before testing SMBIOS overrides if BitLocker is enabled.

---

## Project Layout

```text
include/
  uefi.h          Minimal UEFI 2.10 & PI 1.7 protocol definitions + ABI _Static_asserts
  smbios.h        SMBIOS Type 1 packed record layout and view API
  config.h        Allocation-free efiduck.conf parser API
  efi_path.h      UTF-16 sibling path resolver API
  efi_console.h   UEFI console output helpers
src/
  driver.c        Boot Service Driver entry point (efi_main)
  smbios.c        Portable SMBIOS Type 1 string resolver
  config.c        Freestanding key=value config parser
  efi_path.c      UTF-16 sibling path resolver
  efi_console.c   Console formatting helpers
tests/
  unit/test_main.c  Native C unit test suite (ASan + UBSan)
  e2e/runner.c      UEFI E2E harness (verifies protocol + raw ConfigurationTable in OVMF)
testdata/
  efiduck.conf    Sample configuration used by unit and E2E tests
```

---

## License

Released under the [MIT License](LICENSE).
