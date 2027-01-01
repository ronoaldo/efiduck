EFI_CC      := x86_64-w64-mingw32-gcc
HOST_CC     := gcc
BUILD_DIR   := build
ESP_DIR     := $(BUILD_DIR)/esp
ESP_SB_DIR  := $(BUILD_DIR)/esp-secboot
ESP_CH_DIR  := $(BUILD_DIR)/esp-chain
ESP_CSB_DIR := $(BUILD_DIR)/esp-chain-secboot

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

CORE_SRCS   := src/efi_core.c src/smbios.c src/config.c src/efi_path.c src/efi_console.c
DRIVER_SRCS := src/driver.c $(CORE_SRCS)
CHAIN_SRCS  := src/chainloader.c $(CORE_SRCS)
RUNNER_SRCS := tests/e2e/runner.c tests/common/efi_test_helpers.c $(CORE_SRCS)
TARGET_SRCS := tests/e2e/chain_target.c tests/common/efi_test_helpers.c src/smbios.c src/efi_console.c
TESTER_SRCS := tools/efiduck_test.c tests/common/efi_test_helpers.c $(CORE_SRCS)
UNIT_SRCS   := tests/unit/test_main.c src/smbios.c src/config.c src/efi_path.c
HEADERS     := include/uefi.h include/smbios.h include/config.h include/efi_path.h include/efi_core.h include/efi_console.h tests/common/efi_test_helpers.h

DRIVER_EFI  := $(BUILD_DIR)/efiduck.efi
CHAIN_EFI   := $(BUILD_DIR)/efiduck-chain.efi
RUNNER_EFI  := $(BUILD_DIR)/e2e-runner.efi
TARGET_EFI  := $(BUILD_DIR)/e2e-chain-target.efi
TESTER_EFI  := $(BUILD_DIR)/efiduck-test.efi
UNIT_BIN    := $(BUILD_DIR)/unit-tests

SMBIOS_QEMU_ARGS := -smbios type=1,manufacturer="System manufacturer",product="System Product Name",version="System Version",serial="System Serial Number",sku="SKU",family="To be filled by O.E.M."

.PHONY: all clean test e2e e2e-secboot e2e-chain e2e-chain-secboot check logo-png tester iso

all: $(DRIVER_EFI) $(CHAIN_EFI)

tester: $(DRIVER_EFI) $(TESTER_EFI)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(DRIVER_EFI): $(DRIVER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) $(DRIVER_SRCS) $(DRIVER_LDFLAGS) -o $@

$(CHAIN_EFI): $(CHAIN_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) $(CHAIN_SRCS) $(APP_LDFLAGS) -o $@

$(RUNNER_EFI): $(RUNNER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) -Itests/common $(RUNNER_SRCS) $(APP_LDFLAGS) -o $@

$(TARGET_EFI): $(TARGET_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) -Itests/common $(TARGET_SRCS) $(APP_LDFLAGS) -o $@

$(TESTER_EFI): $(TESTER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) -Itests/common $(TESTER_SRCS) $(APP_LDFLAGS) -o $@

$(UNIT_BIN): $(UNIT_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(HOST_CC) $(HOST_CFLAGS) $(UNIT_SRCS) -o $@

# Run native C unit tests (with AddressSanitizer + UBSan)
test: $(UNIT_BIN)
	./$(UNIT_BIN)

# Run automated End-to-End test for Boot Service Driver (standard UEFI)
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

# Run automated End-to-End test for Boot Service Driver with Secure Boot enforced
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

# Run automated End-to-End test for Chainloader (efiduck-chain.efi -> target.efi)
e2e-chain: $(CHAIN_EFI) $(TARGET_EFI) testdata/efiduck.conf
	@rm -rf $(ESP_CH_DIR) $(BUILD_DIR)/e2e-chain.log
	@mkdir -p $(ESP_CH_DIR)/EFI/BOOT $(ESP_CH_DIR)/EFI/test
	@cp $(CHAIN_EFI) $(ESP_CH_DIR)/EFI/BOOT/BOOTX64.EFI
	@cp $(TARGET_EFI) $(ESP_CH_DIR)/EFI/test/target.efi
	@cp testdata/efiduck.conf $(ESP_CH_DIR)/EFI/BOOT/efiduck.conf
	@printf '\nchainload = \\EFI\\test\\target.efi\n' >> $(ESP_CH_DIR)/EFI/BOOT/efiduck.conf
	@cp $(OVMF_VARS) $(BUILD_DIR)/OVMF_VARS_CH.fd
	@timeout $(QEMU_TIMEOUT) $(QEMU) $(KVM_FLAG) \
		-machine q35 \
		-m 256M \
		-display none \
		-vga none \
		-net none \
		-serial file:$(BUILD_DIR)/e2e-chain.log \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS_CH.fd \
		-drive format=raw,file=fat:rw:$(ESP_CH_DIR) \
		$(SMBIOS_QEMU_ARGS) \
		</dev/null
	@tr -d '\r' < $(BUILD_DIR)/e2e-chain.log | sed 's/\x1b\[[0-9;=]*[a-zA-Z]//g'
	@grep -q "\[e2e-chain-target\] PASS:" $(BUILD_DIR)/e2e-chain.log

# Run automated End-to-End test for Chainloader with Secure Boot enforced
e2e-chain-secboot: $(CHAIN_EFI) $(TARGET_EFI) testdata/efiduck.conf
	@rm -rf $(ESP_CSB_DIR) $(BUILD_DIR)/e2e-chain-secboot.log $(BUILD_DIR)/snakeoil.key
	@mkdir -p $(ESP_CSB_DIR)/EFI/BOOT $(ESP_CSB_DIR)/EFI/test
	@openssl pkey -in $(SNAKEOIL_KEY) -passin pass:snakeoil -out $(BUILD_DIR)/snakeoil.key 2>/dev/null
	@$(SBSIGN) --key $(BUILD_DIR)/snakeoil.key --cert $(SNAKEOIL_CERT) --output $(ESP_CSB_DIR)/EFI/BOOT/BOOTX64.EFI $(CHAIN_EFI)
	@$(SBSIGN) --key $(BUILD_DIR)/snakeoil.key --cert $(SNAKEOIL_CERT) --output $(ESP_CSB_DIR)/EFI/test/target.efi $(TARGET_EFI)
	@rm -f $(BUILD_DIR)/snakeoil.key
	@cp testdata/efiduck.conf $(ESP_CSB_DIR)/EFI/BOOT/efiduck.conf
	@printf '\nchainload = \\EFI\\test\\target.efi\n' >> $(ESP_CSB_DIR)/EFI/BOOT/efiduck.conf
	@cp $(OVMF_SECBOOT_VARS) $(BUILD_DIR)/OVMF_VARS_CSB.fd
	@timeout $(QEMU_TIMEOUT) $(QEMU) $(KVM_FLAG) \
		-machine q35,smm=on \
		-m 256M \
		-display none \
		-vga none \
		-net none \
		-global driver=cfi.pflash01,property=secure,value=on \
		-serial file:$(BUILD_DIR)/e2e-chain-secboot.log \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_SECBOOT_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS_CSB.fd \
		-drive format=raw,file=fat:rw:$(ESP_CSB_DIR) \
		$(SMBIOS_QEMU_ARGS) \
		</dev/null
	@tr -d '\r' < $(BUILD_DIR)/e2e-chain-secboot.log | sed 's/\x1b\[[0-9;=]*[a-zA-Z]//g'
	@grep -q "\[e2e-chain-target\] PASS:" $(BUILD_DIR)/e2e-chain-secboot.log

check: test e2e e2e-secboot e2e-chain e2e-chain-secboot

# Build a UEFI-bootable test ISO (works in Ventoy, VMs, and USB sticks)
ISO_DRIVER  ?= $(DRIVER_EFI)
ISO_TESTER  ?= $(TESTER_EFI)
ISO_CONF    ?= testdata/efiduck.conf
ISO_OUT     ?= $(BUILD_DIR)/efiduck-test.iso

iso: $(ISO_DRIVER) $(ISO_TESTER) $(ISO_CONF) | $(BUILD_DIR)
	@rm -f $(BUILD_DIR)/efiboot.img $(ISO_OUT)
	@rm -rf $(BUILD_DIR)/iso-root
	@mkdir -p $(BUILD_DIR)/iso-root/EFI/BOOT
	@dd if=/dev/zero of=$(BUILD_DIR)/efiboot.img bs=1M count=4 status=none
	@mformat -i $(BUILD_DIR)/efiboot.img -v EFIDUCK ::
	@mmd -i $(BUILD_DIR)/efiboot.img ::/EFI ::/EFI/BOOT
	@mcopy -i $(BUILD_DIR)/efiboot.img $(ISO_TESTER) ::/EFI/BOOT/BOOTX64.EFI
	@mcopy -i $(BUILD_DIR)/efiboot.img $(ISO_DRIVER) ::/EFI/BOOT/efiduck.efi
	@mcopy -i $(BUILD_DIR)/efiboot.img $(ISO_CONF) ::/EFI/BOOT/efiduck.conf
	@cp $(ISO_TESTER) $(BUILD_DIR)/iso-root/EFI/BOOT/BOOTX64.EFI
	@cp $(ISO_DRIVER) $(BUILD_DIR)/iso-root/EFI/BOOT/efiduck.efi
	@cp $(ISO_CONF) $(BUILD_DIR)/iso-root/EFI/BOOT/efiduck.conf
	@xorriso -as mkisofs \
		-quiet \
		-R -J -V "EFIDUCK_TEST" \
		-e efiboot.img \
		-no-emul-boot \
		-append_partition 2 0xef $(BUILD_DIR)/efiboot.img \
		-o $(ISO_OUT) \
		-graft-points \
		/=$(BUILD_DIR)/iso-root \
		/efiboot.img=$(BUILD_DIR)/efiboot.img
	@ls -lh $(ISO_OUT)

# Render high-resolution 1024x1024 transparent PNG from docs/logo.svg
logo-png: docs/logo.svg | $(BUILD_DIR)
	rsvg-convert -w 860 docs/logo.svg -o $(BUILD_DIR)/logo_raw.png
	magick -size 1024x1024 xc:none $(BUILD_DIR)/logo_raw.png -gravity center -composite PNG32:docs/logo.png
	rm -f $(BUILD_DIR)/logo_raw.png

clean:
	rm -rf $(BUILD_DIR)
