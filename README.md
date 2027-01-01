<p align="center">
  <img src="docs/logo.svg" alt="efiduck logo" width="220">
</p>

<h1 align="center">efiduck</h1>

<p align="center">
  <em>English | <a href="README.pt-BR.md">Português (PT-BR)</a></em>
</p>

<p align="center">
  Tiny zero-dependency UEFI driver and chainloader to customize your DIY PC's SMBIOS Type 1 identity in RAM, without ever touching your motherboard's SPI Flash.
</p>

---

## Why I built this

If you have ever built a PC with a retail motherboard (in my case, an ASUS TUF Gaming X570-PLUS/BR), you have probably noticed that Windows, `fwupdmgr`, and `/sys/class/dmi/id/product_name` all report your machine as:

```text
Manufacturer:  System manufacturer
Product Name:  System Product Name
Version:       System Version
Serial Number: System Serial Number
Family:        To be filled by O.E.M.
```

The motherboard itself is properly identified in SMBIOS Type 2 (*Base Board*), while Type 1 (*System Information*) is left with generic placeholders meant for OEM system builders.

Flashing those strings permanently into the motherboard's SPI Flash requires proprietary vendor tools (distributed under NDA), often hits firmware write-protection locks, and can get wiped on the next BIOS update. I wanted a cleaner, safer, open-source workaround that never writes to the motherboard flash at all.

**`efiduck`** is a tiny freestanding C project (~11–12 KB PE32+ EFI binaries, zero external dependencies) that reads a plain-text `efiduck.conf` from your EFI System Partition and updates SMBIOS Type 1 **in RAM only** at boot time using the standard UEFI `EFI_SMBIOS_PROTOCOL.UpdateString()` API.

*If it boots like a custom workstation and quacks like a custom workstation...*

---

## How it works (and why it stays safe)

We build two small UEFI binaries from the same shared core, plus an interactive hardware tester:

- **`efiduck.efi`** (UEFI Boot Service Driver, subsystem 11): designed to be loaded automatically by **rEFInd** (`drivers_x64/`) or by UEFI firmwares that honor `DriverOrder`.
- **`efiduck-chain.efi`** (UEFI Application Chainloader, subsystem 10): a minimal pre-loader for boards that ignore `DriverOrder` (like my ASUS X570) when you want to keep GRUB, systemd-boot, or Windows Boot Manager directly in `BootOrder`.
- **`efiduck-test.efi` / `efiduck-test.iso`**: an interactive UEFI tester you can drop onto a Ventoy drive (or boot in a VM) to test whether your motherboard accepts `EFI_SMBIOS_PROTOCOL.UpdateString()` before touching your main ESP.

A few safety choices are built in by design:

- Everything happens strictly in RAM. Power off or remove the `.efi` file and your firmware is back to factory defaults.
- If `efiduck.conf` is missing, has invalid syntax, or `EFI_SMBIOS_PROTOCOL` is unavailable, `efiduck.efi` simply logs a warning and returns `EFI_SUCCESS` so boot is never blocked.
- The `uuid` field is intentionally ignored. Touching the system UUID (or serial number) can affect Windows digital activation and device identity, so `efiduck` leaves UUID read-only.
- No EDK II checkout, no `gnu-efi`, and no `malloc`. Protocol layouts are checked at compile time with `_Static_assert(offsetof(...))` against UEFI 2.10 and PI 1.7.

---

## Configuration (`efiduck.conf`)

Put `efiduck.conf` right next to `efiduck.efi` or `efiduck-chain.efi` on your EFI System Partition (if not found there, it falls back to `\EFI\efiduck\efiduck.conf`). You can start from [testdata/efiduck.conf](testdata/efiduck.conf):

```ini
# Leave any field commented or empty to keep the firmware's original value.
manufacturer = ASUSTeK COMPUTER INC.
product_name = "Jupiter Workstation - TUF X570-PLUS/BR"
version      = 1.0
sku_number   = JUPITER-X570
family       = Custom Desktop

# Used by efiduck-chain.efi to launch your real bootloader
chainload    = \EFI\Debian\shimx64.efi

# WARNING: Changing serial_number may affect Windows activation or device tracking.
# serial_number = JUPITER-0001

# Set to false once tested (also prevents rEFInd from pausing on driver output)
verbose = false
```

Quick tip: `systemd` (`hostnamectl`) turns parentheses `(` `)` into underscores `_`. Avoiding parentheses in `product_name` keeps the string consistent across `dmidecode`, `hostnamectl`, and Windows.

| Key | Alias | SMBIOS Type 1 Field | Limit |
| :--- | :--- | :--- | :--- |
| `manufacturer` | | Manufacturer | 64 ASCII chars |
| `product_name` | `product` | Product Name | 64 ASCII chars |
| `version` | | Version | 64 ASCII chars |
| `serial_number` | `serial` | Serial Number (use with caution) | 64 ASCII chars |
| `sku_number` | `sku` | SKU Number | 64 ASCII chars |
| `family` | | Family | 64 ASCII chars |
| `chainload` | | Next UEFI bootloader path for `efiduck-chain.efi` | 128 ASCII chars |
| `verbose` | | Console logging (`true` / `false`) | boolean |

### Finding your `chainload` path

There is no single bootloader path shared by all operating systems, so `efiduck-chain.efi` takes it explicitly in `efiduck.conf`. On Linux, you can check your current bootloader path in one command:

```bash
efibootmgr -v
```

Look at `BootCurrent` and copy whatever is inside `File(...)`. Common values:

| OS / Bootloader | Typical `chainload` path |
| :--- | :--- |
| Debian (Secure Boot) | `\EFI\Debian\shimx64.efi` |
| Ubuntu / Linux Mint (Secure Boot) | `\EFI\ubuntu\shimx64.efi` |
| Fedora (Secure Boot) | `\EFI\fedora\shimx64.efi` |
| systemd-boot (Arch, Pop!_OS, etc.) | `\EFI\systemd\systemd-bootx64.efi` |
| Windows | `\EFI\Microsoft\Boot\bootmgfw.efi` |

---

## Building and testing

On Debian or Ubuntu, install the toolchain and QEMU/OVMF packages:

```bash
sudo apt install gcc-mingw-w64-x86-64 gcc make qemu-system-x86 ovmf sbsigntool mtools xorriso
```

Then build and run the full test suite:

```bash
make                   # Builds build/efiduck.efi and build/efiduck-chain.efi
make tester            # Also builds build/efiduck-test.efi
make iso               # Builds build/efiduck-test.iso (Ventoy / VM ready)
make test              # Native C unit tests under ASan + UBSan
make e2e               # QEMU + OVMF E2E test for efiduck.efi
make e2e-secboot       # QEMU + OVMF E2E test for efiduck.efi with Secure Boot enforced
make e2e-chain         # QEMU + OVMF E2E test for efiduck-chain.efi
make e2e-chain-secboot # QEMU + OVMF E2E test for efiduck-chain.efi with Secure Boot enforced
make check             # Runs unit tests + all 4 QEMU/OVMF E2E suites
```

---

## Secure Boot: UEFI `db` vs. MOK (Linux + Windows dual-boot)

One thing that tripped me up until I tested it on real hardware is the difference between **UEFI `db`** and **MOK**:

| Key store | Trusted by | Where it works |
| :--- | :--- | :--- |
| **UEFI `db`** (BIOS Key Management -> Append) | The motherboard firmware directly | `efiduck-chain.efi`, `DriverOrder`, rEFInd loaded directly, UEFI Shell, Ventoy ISO, Windows, and Linux |
| **MOK** (`mokutil --import`) | Only `shimx64.efi` (and loaders started *after* `shim`) | rEFInd launched via `shimx64.efi` (does **not** authorize `efiduck-chain.efi` or `DriverOrder`) |

### Signing with your own local key (UEFI `db`)

Keeping your signing key local on your own machine is the safest approach (you never have to trust a third-party key in your firmware):

1. Generate a dedicated X.509 signing key (keep `.key` root-only and outside Git):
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
   *(Most firmwares, including ASUS BIOS, accept `.cer` DER files directly. If your BIOS requires an `.esl` EFI Signature List, convert it with `cert-to-efi-sig-list` from `efitools`.)*

2. Sign the EFI binaries and verify the signatures:
   ```bash
   sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
     --cert /etc/efiduck/keys/efiduck-db.crt \
     --output build/efiduck-signed.efi build/efiduck.efi
   sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
     --cert /etc/efiduck/keys/efiduck-db.crt \
     --output build/efiduck-chain-signed.efi build/efiduck-chain.efi

   sudo sbverify --cert /etc/efiduck/keys/efiduck-db.crt build/efiduck-signed.efi
   sudo sbverify --cert /etc/efiduck/keys/efiduck-db.crt build/efiduck-chain-signed.efi
   ```

3. Copy `efiduck-db.cer` to a FAT32 USB drive, enter BIOS Setup -> **Secure Boot** -> **Key Management** -> **Authorized Signatures (`db`)**, and choose **Append** (never Delete or Replace, so Microsoft's UEFI CAs stay intact for Windows and Linux `shim`).

### Using MOK instead (rEFInd behind `shimx64.efi`)

If you run rEFInd behind `shimx64.efi`, you can enroll your certificate via `mokutil` without modifying BIOS `db`:

```bash
sudo mokutil --import /etc/efiduck/keys/efiduck-db.cer
```

When Secure Boot is enabled on Debian/Ubuntu, remember to always chainload `\EFI\Debian\shimx64.efi` instead of `grubx64.efi` directly. Otherwise GRUB will fail to boot Linux with `shim_lock protocol not found`, because `shimx64.efi` is what registers `EFI_SHIM_LOCK_PROTOCOL`.

---

## Testing and installing on real hardware

### 1. Safe first test via `efiduck-test.iso` (Ventoy or VM)

Before touching your main ESP, let's build the test ISO and drop it onto a Ventoy USB drive:

```bash
make iso
# Or with your Secure Boot signed binaries:
make iso \
  ISO_DRIVER=build/efiduck-signed.efi \
  ISO_TESTER=build/efiduck-test-signed.efi \
  ISO_CONF=/path/to/efiduck.conf
```

Booting `efiduck-test.iso` shows `[BEFORE]` SMBIOS Type 1 values, loads `efiduck.efi`, displays `[AFTER]` from both `EFI_SMBIOS_PROTOCOL` and the raw UEFI `ConfigurationTable`, and lets you press `1` to boot Debian (`shimx64.efi`), `2` to boot Windows (`bootmgfw.efi`), or `Q`/`ESC` to go back to Ventoy.

### 2. Automatic boot via `efiduck-chain.efi` (keeps GRUB / systemd-boot / Windows)

This works on every UEFI motherboard (even boards that ignore `DriverOrder`):

```bash
sudo mkdir -p /boot/efi/EFI/efiduck
sudo cp build/efiduck-chain-signed.efi /boot/efi/EFI/efiduck/efiduck-chain.efi
sudo cp /path/to/your/efiduck.conf /boot/efi/EFI/efiduck/efiduck.conf

# Create the boot entry (adjust --disk and --part to your ESP)
sudo efibootmgr --create --disk /dev/nvme1n1 --part 1 \
  --label "efiduck (chain)" --loader '\EFI\efiduck\efiduck-chain.efi'
```

Tip: test the new entry once with `sudo efibootmgr --bootnext <NUM>` before making it the first entry in `BootOrder`, and always keep your original bootloader entry right after it in `BootOrder` as a fallback.

### 3. Automatic boot via rEFInd (`drivers_x64/`)

If you already use rEFInd (or want a graphical boot manager you can theme):

```bash
sudo mkdir -p /boot/efi/EFI/refind/drivers_x64
# If Secure Boot is enabled, sign refind_x64.efi with the same efiduck-db.key:
sudo sbsign --key /etc/efiduck/keys/efiduck-db.key \
  --cert /etc/efiduck/keys/efiduck-db.crt \
  --output /boot/efi/EFI/refind/refind_x64.efi \
  /usr/share/refind/refind/refind_x64.efi

sudo cp build/efiduck-signed.efi /boot/efi/EFI/refind/drivers_x64/efiduck.efi
sudo cp /path/to/your/efiduck.conf /boot/efi/EFI/refind/drivers_x64/efiduck.conf
```

Set `verbose = false` in `efiduck.conf` once you confirm it works (rEFInd pauses briefly whenever a loaded driver prints text to the console).

### 4. UEFI `DriverOrder` (for firmwares that support it)

```bash
sudo efibootmgr --driver --create --disk /dev/nvme1n1 --part 1 \
  --label "efiduck" --loader '\EFI\efiduck\efiduck.efi'
```

Note that many consumer boards (including my ASUS TUF Gaming X570-PLUS/BR on BIOS 5031) silently ignore `DriverOrder` entries during boot. If yours does, use `efiduck-chain.efi` or rEFInd instead.

### Note on TPM / disk encryption

- **Linux LUKS + TPM2 (`clevis` / `systemd-cryptenroll`):** SMBIOS tables are measured into **PCR 1**. If your TPM unlock is bound only to **PCR 7** (Secure Boot), patching SMBIOS will not break auto-unlock. However, appending a new key to UEFI `db` changes PCR 7 once; on your next Linux boot, enter your manual LUKS passphrase and re-seal the slot (for example: `sudo clevis luks regen -d /dev/nvme1n1p2 -s 2`).
- **Windows BitLocker:** suspend BitLocker and keep your 48-digit recovery key handy before enrolling Secure Boot keys or testing SMBIOS overrides.

---

## Tested hardware

| Motherboard | Firmware / BIOS | Secure Boot | Verified setups |
| :--- | :--- | :--- | :--- |
| ASUS TUF GAMING X570-PLUS/BR | AMI Aptio V (BIOS 5031) | Enabled (custom key appended to `db`) | Debian 13 + Windows 11 Pro via `efiduck-chain.efi`, rEFInd `drivers_x64/`, and `efiduck-test.iso` (board ignores `DriverOrder`) |
| QEMU q35 + OVMF | EDK II OVMF 4M | Disabled and Enforced (`sbsign`) | Automated CI E2E suites for driver and chainloader |

---

## Project layout

```text
include/          Minimal UEFI 2.10 / PI 1.7 headers, SMBIOS/config/path/core APIs
src/              Freestanding C implementation (driver.c, chainloader.c, efi_core.c, smbios.c, config.c)
tools/            Interactive real-hardware UEFI tester (efiduck_test.c)
tests/            Native C unit tests (ASan/UBSan) and QEMU/OVMF E2E harnesses
testdata/         Sample efiduck.conf used by unit, E2E, and ISO builds
docs/             Minimalist transparent SVG and 1024x1024 PNG logos
```

---

## License

Released under the [MIT License](LICENSE). Happy Hacking!
