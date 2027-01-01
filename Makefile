EFI_CC      := x86_64-w64-mingw32-gcc
HOST_CC     := gcc
BUILD_DIR   := build
ESP_DIR     := $(BUILD_DIR)/esp
ESP_SB_DIR  := $(BUILD_DIR)/esp-secboot

OVMF_CODE          ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS          ?= /usr/share/OVMF/OVMF_VARS_4M.fd
OVMF_SECBOOT_CODE  ?= /usr/share/OVMF/OVMF_CODE_4M.secboot.fd
OVMF_SECBOOT_VARS  ?= /usr/share/OVMF/OVMF_VARS_4M.snakeoil.fd
SNAKEOIL_KEY       ?= /usr/share/ovmf/PkKek-1-snakeoil.key
SNAKEOIL_CERT      ?= /usr/share/ovmf/PkKek-1-snakeoil.pem
SBSIGN             ?= sbsign
QEMU               ?= qemu-system-x86_64
QEMU_TIMEOUT       ?= 60
KVM_FLAG           := $(shell [ -r /dev/kvm ] && [ -w /dev/kvm ] && echo "-enable-kvm")

EFI_CFLAGS  := -Iinclude \
               -ffreestanding \
               -fno-stack-protector \
               -fno-stack-check \
               -fshort-wchar \
               -mno-red-zone \
               -Wall -Wextra -Werror \
               -O2

HOST_CFLAGS := -Iinclude \
               -std=c11 \
               -Wall -Wextra -Werror \
               -fsanitize=address,undefined \
               -g

# Subsystem 11 = EFI_BOOT_SERVICE_DRIVER (-s strips symbol table for clean PE/COFF signing)
DRIVER_LDFLAGS := -nostdlib -s -Wl,--subsystem,11 -e efi_main
# Subsystem 10 = EFI_APPLICATION
APP_LDFLAGS    := -nostdlib -s -Wl,--subsystem,10 -e efi_main

DRIVER_SRCS := src/driver.c src/smbios.c src/config.c src/efi_path.c src/efi_console.c
RUNNER_SRCS := tests/e2e/runner.c src/smbios.c src/efi_console.c
UNIT_SRCS   := tests/unit/test_main.c src/smbios.c src/config.c src/efi_path.c
HEADERS     := include/uefi.h include/smbios.h include/config.h include/efi_path.h include/efi_console.h

DRIVER_EFI  := $(BUILD_DIR)/efiduck.efi
RUNNER_EFI  := $(BUILD_DIR)/e2e-runner.efi
UNIT_BIN    := $(BUILD_DIR)/unit-tests

SMBIOS_QEMU_ARGS := -smbios type=1,manufacturer="System manufacturer",product="System Product Name",version="System Version",serial="System Serial Number",sku="SKU",family="To be filled by O.E.M."

.PHONY: all clean test e2e e2e-secboot check logo-png

all: $(DRIVER_EFI)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(DRIVER_EFI): $(DRIVER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) $(DRIVER_SRCS) $(DRIVER_LDFLAGS) -o $@

$(RUNNER_EFI): $(RUNNER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) $(RUNNER_SRCS) $(APP_LDFLAGS) -o $@

$(UNIT_BIN): $(UNIT_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CFLAGS) $(UNIT_SRCS) -o $@

# Run native C unit tests (with AddressSanitizer + UBSan)
test: $(UNIT_BIN)
	./$(UNIT_BIN)

# Run automated End-to-End test in QEMU + OVMF (standard UEFI)
e2e: $(DRIVER_EFI) $(RUNNER_EFI) testdata/efiduck.conf
	@rm -rf $(ESP_DIR) $(BUILD_DIR)/e2e.log
	@mkdir -p $(ESP_DIR)/EFI/BOOT $(ESP_DIR)/EFI/drivers
	@cp $(RUNNER_EFI) $(ESP_DIR)/EFI/BOOT/BOOTX64.EFI
	@cp $(DRIVER_EFI) $(ESP_DIR)/EFI/drivers/efiduck.efi
	@cp testdata/efiduck.conf $(ESP_DIR)/EFI/drivers/efiduck.conf
	@cp $(OVMF_VARS) $(BUILD_DIR)/OVMF_VARS.fd
	@timeout $(QEMU_TIMEOUT) $(QEMU) $(KVM_FLAG) \
		-machine q35 \
		-m 256M \
		-display none \
		-vga none \
		-net none \
		-serial file:$(BUILD_DIR)/e2e.log \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS.fd \
		-drive format=raw,file=fat:rw:$(ESP_DIR) \
		$(SMBIOS_QEMU_ARGS) \
		</dev/null
	@tr -d '\r' < $(BUILD_DIR)/e2e.log | sed 's/\x1b\[[0-9;=]*[a-zA-Z]//g'
	@grep -q "\[e2e-runner\] PASS:" $(BUILD_DIR)/e2e.log

# Run automated End-to-End test in QEMU + OVMF with Secure Boot enforced (sbsign)
e2e-secboot: $(DRIVER_EFI) $(RUNNER_EFI) testdata/efiduck.conf
	@rm -rf $(ESP_SB_DIR) $(BUILD_DIR)/e2e-secboot.log $(BUILD_DIR)/snakeoil.key
	@mkdir -p $(ESP_SB_DIR)/EFI/BOOT $(ESP_SB_DIR)/EFI/drivers
	@openssl pkey -in $(SNAKEOIL_KEY) -passin pass:snakeoil -out $(BUILD_DIR)/snakeoil.key 2>/dev/null
	@$(SBSIGN) --key $(BUILD_DIR)/snakeoil.key --cert $(SNAKEOIL_CERT) --output $(ESP_SB_DIR)/EFI/BOOT/BOOTX64.EFI $(RUNNER_EFI)
	@$(SBSIGN) --key $(BUILD_DIR)/snakeoil.key --cert $(SNAKEOIL_CERT) --output $(ESP_SB_DIR)/EFI/drivers/efiduck.efi $(DRIVER_EFI)
	@rm -f $(BUILD_DIR)/snakeoil.key
	@cp testdata/efiduck.conf $(ESP_SB_DIR)/EFI/drivers/efiduck.conf
	@cp $(OVMF_SECBOOT_VARS) $(BUILD_DIR)/OVMF_VARS_SECBOOT.fd
	@timeout $(QEMU_TIMEOUT) $(QEMU) $(KVM_FLAG) \
		-machine q35,smm=on \
		-m 256M \
		-display none \
		-vga none \
		-net none \
		-global driver=cfi.pflash01,property=secure,value=on \
		-serial file:$(BUILD_DIR)/e2e-secboot.log \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_SECBOOT_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS_SECBOOT.fd \
		-drive format=raw,file=fat:rw:$(ESP_SB_DIR) \
		$(SMBIOS_QEMU_ARGS) \
		</dev/null
	@tr -d '\r' < $(BUILD_DIR)/e2e-secboot.log | sed 's/\x1b\[[0-9;=]*[a-zA-Z]//g'
	@grep -q "\[e2e-runner\] PASS:" $(BUILD_DIR)/e2e-secboot.log

check: test e2e e2e-secboot

# Render high-resolution 1024x1024 transparent PNG from docs/logo.svg
logo-png: docs/logo.svg | $(BUILD_DIR)
	rsvg-convert -w 860 docs/logo.svg -o $(BUILD_DIR)/logo_raw.png
	magick -size 1024x1024 xc:none $(BUILD_DIR)/logo_raw.png -gravity center -composite PNG32:docs/logo.png
	rm -f $(BUILD_DIR)/logo_raw.png

clean:
	rm -rf $(BUILD_DIR)
