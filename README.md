<p align="center">
  <img src="docs/logo.svg" alt="efiduck logo" width="220">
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

While the motherboard itself is usually identified properly in SMBIOS Type 2 (*Base Board*), operating systems and device inventories (such as Windows Account *Devices*, `msinfo32`, `fwupdmgr`, and `/sys/class/dmi/id/product_name`) frequently read Type 1 and display `System Product Name`.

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
product_name = "Jupiter Workstation - TUF X570-PLUS/BR"
version      = 1.0
sku_number   = JUPITER-X570
family       = Custom Desktop

# WARNING: Changing serial_number may affect Windows activation or device tracking.
# serial_number = JUPITER-0001

# Set to false to silence UEFI console messages during boot
verbose = true
```

> **Tip:** `systemd` (`hostnamectl`) sanitizes parentheses `(` `)` into underscores `_`. Avoid parentheses in `product_name` if you want identical formatting across `dmidecode`, `hostnamectl`, and Windows.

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
sudo apt install gcc-mingw-w64-x86-64 gcc make qemu-system-x86 ovmf sbsigntool mtools xorriso
```

### Build Targets

```bash
make              # Builds build/efiduck.efi (~9.5 KB EFI Boot Service Driver)
make tester       # Also builds build/efiduck-test.efi (interactive real-hardware tester)
make iso          # Builds build/efiduck-test.iso (UEFI-bootable test ISO for Ventoy / VMs)
make test         # Native C unit tests with AddressSanitizer + UBSan
make e2e          # Automated QEMU + OVMF test (verifies EFI_SMBIOS_PROTOCOL + raw ConfigurationTable)
make e2e-secboot  # Automated QEMU + OVMF test with Secure Boot enforced (signed via sbsign)
make check        # Runs test + e2e + e2e-secboot
```

---

## Secure Boot: UEFI `db` vs. MOK (Linux + Windows Dual-Boot)

Understanding **where** your signing key is trusted is essential when running Secure Boot on a Linux/Windows dual-boot system:

| Key Store | Trusted By | Works With |
| :--- | :--- | :--- |
| **UEFI `db`** *(BIOS Key Management → Append)* | The motherboard's UEFI firmware directly | `DriverOrder`, UEFI Shell, Ventoy ISO boot, Windows Boot Manager, and Linux (`shimx64.efi`) |
| **MOK** *(`mokutil --import`)* | Only `shimx64.efi` (and loaders started *after* `shim`, such as rEFInd-via-shim or GRUB) | rEFInd launched through `shimx64.efi` — **not** `DriverOrder` or pre-shim UEFI Shell |

### Option A — Enroll Your Own Key in UEFI `db` (Recommended for Dual-Boot & `DriverOrder`)

1. **Generate a dedicated local signing key** (keep the `.key` file root-only and offline — never commit it to Git):
   ```bash
   sudo mkdir -p /etc/efiduck/keys && sudo chmod 700 /etc/efiduck/keys
   sudo openssl req -newkey rsa:2048 -nodes \
     -keyout /etc/efiduck/keys/efiduck-db.key \
     -new -x509 -sha256 -days 3650 \
     -subj "/CN=efiduck UEFI Secure Boot Key/" \
     -out /etc/efiduck/keys/efiduck-db.crt
   sudo chmod 600 /etc/efiduck/keys/efiduck-db.key
   sudo openssl x509 -in /etc/efiduck/keys/efiduck-db.crt -outform DER \
     -out /etc/efiduck/keys/efiduck-db.cer
   ```
   *(Most UEFI firmwares, including ASUS BIOS, accept `.cer` DER certificates directly; if your BIOS requires an `.esl` EFI Signature List, convert with `cert-to-efi-sig-list` from `efitools`.)*

2. **Sign `efiduck.efi` (and optionally `efiduck-test.efi`):**
   ```bash
   sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
     --cert /etc/efiduck/keys/efiduck-db.crt \
     --output build/efiduck-signed.efi build/efiduck.efi
   sudo sbverify --cert /etc/efiduck/keys/efiduck-db.crt build/efiduck-signed.efi
   ```

3. **Append to UEFI `db` in BIOS Setup:**
   - Copy `efiduck-db.cer` to a FAT32 USB drive.
   - Enter BIOS Setup → **Secure Boot** → **Key Management** → **Authorized Signatures (`db`)**.
   - Choose **`Append`** / **`Update`** (**NEVER** *Delete* or *Replace*, or you will remove Microsoft's UEFI CA certificates and break Windows / Linux shim boot!).
   - Select `efiduck-db.cer` and confirm.

### Option B — Enroll in MOK (Linux / rEFInd behind `shimx64.efi`)

If you load `efiduck.efi` from **rEFInd launched through `shimx64.efi`**, you can enroll your `.cer` via `mokutil` without touching BIOS `db` (and without changing PCR 7):

```bash
sudo mokutil --import /etc/efiduck/keys/efiduck-db.cer
# Reboot and complete enrollment in MokManager
```

> **Note on Linux `shim_lock`:** When Secure Boot is enabled, Debian/Ubuntu's signed `grubx64.efi` requires `shimx64.efi` to run first to register the `EFI_SHIM_LOCK_PROTOCOL`. Chainloading `grubx64.efi` directly under Secure Boot will fail with `shim_lock protocol not found`; always chainload `\EFI\Debian\shimx64.efi` (which `efiduck-test.efi` does automatically).

---

## Safe Testing & Deployment on Real Hardware

### 1. Zero-Setup Test via Bootable ISO (Ventoy / USB / VM)

Before touching your main EFI System Partition or NVRAM, build `efiduck-test.iso` and drop it straight onto a **Ventoy** drive:

```bash
make iso
# Or with your Secure Boot signed binaries:
make iso \
  ISO_DRIVER=build/efiduck-signed.efi \
  ISO_TESTER=build/efiduck-test-signed.efi \
  ISO_CONF=/path/to/your/efiduck.conf
```

Booting `efiduck-test.iso` displays:
- **`[BEFORE]`** original SMBIOS Type 1 fields
- Loads sibling `efiduck.efi` + `efiduck.conf`
- **`[AFTER]`** updated fields from **both** `EFI_SMBIOS_PROTOCOL` and the raw UEFI `ConfigurationTable`
- A 1-key menu to chainload **Debian** (`shimx64.efi`), **Windows** (`bootmgfw.efi`), or return to Ventoy.

### 2. Automatic Loading via rEFInd (Verified on ASUS X570 + Secure Boot)

If your motherboard ignores UEFI `DriverOrder` (common on consumer ASUS/AMI boards), **rEFInd** reliably loads `efiduck.efi` from `drivers_x64/` before launching Linux or Windows:

1. Install rEFInd (`sudo apt install refind` — choose *not* to auto-overwrite `BootOrder` if you want to test safely first).
2. If Secure Boot is enabled, sign both `refind_x64.efi` and `efiduck.efi` with your `efiduck-db.key` (enrolled in UEFI `db`):
   ```bash
   sudo mkdir -p /boot/efi/EFI/refind/drivers_x64
   sudo sbsign --key /etc/efiduck/keys/efiduck-db.key --cert /etc/efiduck/keys/efiduck-db.crt \
     --output /boot/efi/EFI/refind/refind_x64.efi /usr/share/refind/refind/refind_x64.efi
   sudo cp build/efiduck-signed.efi /boot/efi/EFI/refind/drivers_x64/efiduck.efi
   sudo cp testdata/efiduck.conf /boot/efi/EFI/refind/drivers_x64/efiduck.conf
   ```
3. Set `verbose = false` in `efiduck.conf` once tested — rEFInd pauses briefly whenever a loaded driver prints to stdout; disabling verbose output makes loading instant and silent.
4. Add a `refind.conf` entry pointing Debian to `\EFI\Debian\shimx64.efi` (for Secure Boot `shim_lock`) and Windows to `\EFI\Microsoft\Boot\bootmgfw.efi`.
5. Register with `efibootmgr` (making sure the entry is included in `BootOrder` so `BootNext` and the firmware boot menu recognize it).

### 3. Automatic Loading via UEFI `DriverOrder`

On server/workstation firmwares that honor UEFI `DriverOrder`, copy signed `efiduck.efi` and `efiduck.conf` to `/boot/efi/EFI/efiduck/` and register a UEFI driver entry (adjust `--disk` and `--part` to your ESP):

```bash
sudo mkdir -p /boot/efi/EFI/efiduck
sudo cp build/efiduck-signed.efi /boot/efi/EFI/efiduck/efiduck.efi
sudo cp testdata/efiduck.conf /boot/efi/EFI/efiduck/efiduck.conf

sudo efibootmgr --driver --create --disk /dev/nvme1n1 --part 1 \
  --label "efiduck" --loader '\EFI\efiduck\efiduck.efi'
```

To remove it at any time:
```bash
sudo efibootmgr --driver -b 0000 -B
```

*(Note: Some consumer UEFI firmwares — including ASUS TUF GAMING X570-PLUS/BR BIOS 5031 — ignore `DriverOrder` entries during boot. Use **rEFInd** or **`efiduck-chain.efi`** on those boards.)*

### Note on TPM / Full-Disk Encryption

- **Linux LUKS + TPM2 (`clevis` / `systemd-cryptenroll`):**
  - SMBIOS tables are measured into **PCR 1**. If your TPM unlock is bound only to **PCR 7** (Secure Boot), patching SMBIOS does not break auto-unlock.
  - However, **appending a new key to UEFI `db`** changes **PCR 7** once. On your first Linux boot after enrolling the key, enter your manual LUKS passphrase and re-seal the TPM slot:
    ```bash
    sudo clevis luks regen -d /dev/nvme1n1p2 -s 2
    ```
- **Windows BitLocker:** Suspend BitLocker (and keep your 48-digit recovery key handy) before enrolling keys or testing SMBIOS overrides if BitLocker is enabled.

---

## Tested Hardware

| Motherboard | Firmware / BIOS | Secure Boot | Operating Systems Verified |
| :--- | :--- | :--- | :--- |
| **ASUS TUF GAMING X570-PLUS/BR** | AMI Aptio V — BIOS `5031` | Enabled (custom key appended to `db`) | Debian 13 (trixie) + Windows 11 Pro (via rEFInd `drivers_x64/` & test ISO; board ignores `DriverOrder`) |
| **QEMU q35 + OVMF** | EDK II OVMF 4M | Both Disabled & Enforced (`sbsign`) | Automated CI E2E harness |

---

## Project Layout

```text
include/
  uefi.h              Minimal UEFI 2.10 & PI 1.7 protocol definitions + ABI _Static_asserts
  smbios.h            SMBIOS Type 1 packed record layout and view API
  config.h            Allocation-free efiduck.conf parser API
  efi_path.h          UTF-16 sibling path resolver API
  efi_console.h       UEFI console output helpers
src/
  driver.c            Boot Service Driver entry point (efi_main)
  smbios.c            Portable SMBIOS Type 1 string resolver
  config.c            Freestanding key=value config parser
  efi_path.c          UTF-16 sibling path resolver
  efi_console.c       Console formatting helpers
tools/
  efiduck_test.c      Interactive real-hardware UEFI tester (efiduck-test.efi / ISO)
tests/
  common/             Shared UEFI DevicePath & SMBIOS test helpers
  unit/test_main.c    Native C unit test suite (ASan + UBSan)
  e2e/runner.c        UEFI E2E harness (verifies protocol + raw ConfigurationTable in OVMF)
testdata/
  efiduck.conf        Sample configuration used by unit, E2E, and ISO builds
docs/
  logo.svg            Minimalist transparent vector logo
  logo.png            1024x1024 transparent PNG render
```

---

## License

Released under the [MIT License](LICENSE).
