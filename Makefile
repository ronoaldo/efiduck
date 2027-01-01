EFI_CC      := x86_64-w64-mingw32-gcc
BUILD_DIR   := build
ESP_DIR     := $(BUILD_DIR)/esp

OVMF_CODE   ?= /usr/share/OVMF/OVMF_CODE_4M.fd
OVMF_VARS   ?= /usr/share/OVMF/OVMF_VARS_4M.fd
QEMU        ?= qemu-system-x86_64
KVM_FLAG    := $(shell [ -r /dev/kvm ] && [ -w /dev/kvm ] && echo "-enable-kvm")

EFI_CFLAGS  := -Iinclude \
               -ffreestanding \
               -fno-stack-protector \
               -fno-stack-check \
               -fshort-wchar \
               -mno-red-zone \
               -Wall -Wextra -Werror \
               -O2

# Subsystem 11 = EFI_BOOT_SERVICE_DRIVER
DRIVER_LDFLAGS := -nostdlib -Wl,--subsystem,11 -e efi_main
# Subsystem 10 = EFI_APPLICATION
APP_LDFLAGS    := -nostdlib -Wl,--subsystem,10 -e efi_main

DRIVER_SRCS := src/driver.c src/smbios.c src/efi_console.c
RUNNER_SRCS := tests/e2e/runner.c src/efi_console.c
HEADERS     := include/uefi.h include/smbios.h include/efi_console.h

DRIVER_EFI  := $(BUILD_DIR)/efi-custom-vendor.efi
RUNNER_EFI  := $(BUILD_DIR)/e2e-runner.efi

.PHONY: all clean e2e

all: $(DRIVER_EFI)

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(DRIVER_EFI): $(DRIVER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) $(DRIVER_SRCS) $(DRIVER_LDFLAGS) -o $@

$(RUNNER_EFI): $(RUNNER_SRCS) $(HEADERS) | $(BUILD_DIR)
	$(EFI_CC) $(EFI_CFLAGS) $(RUNNER_SRCS) $(APP_LDFLAGS) -o $@

# Run automated End-to-End test in QEMU + OVMF (headless serial console)
e2e: $(DRIVER_EFI) $(RUNNER_EFI)
	@rm -rf $(ESP_DIR) $(BUILD_DIR)/e2e.log
	@mkdir -p $(ESP_DIR)/EFI/BOOT $(ESP_DIR)/EFI/drivers
	@cp $(RUNNER_EFI) $(ESP_DIR)/EFI/BOOT/BOOTX64.EFI
	@cp $(DRIVER_EFI) $(ESP_DIR)/EFI/drivers/efi-custom-vendor.efi
	@cp $(OVMF_VARS) $(BUILD_DIR)/OVMF_VARS.fd
	@timeout 30 $(QEMU) $(KVM_FLAG) \
		-machine q35 \
		-m 256M \
		-display none \
		-vga none \
		-net none \
		-serial file:$(BUILD_DIR)/e2e.log \
		-drive if=pflash,format=raw,readonly=on,file=$(OVMF_CODE) \
		-drive if=pflash,format=raw,file=$(BUILD_DIR)/OVMF_VARS.fd \
		-drive format=raw,file=fat:rw:$(ESP_DIR) \
		-smbios type=1,manufacturer="System manufacturer",product="System Product Name",version="System Version",serial="System Serial Number",sku="SKU",family="To be filled by O.E.M." \
		</dev/null
	@tr -d '\r' < $(BUILD_DIR)/e2e.log | sed 's/\x1b\[[0-9;=]*[a-zA-Z]//g'
	@grep -q "Manufacturer .*System manufacturer" $(BUILD_DIR)/e2e.log
	@grep -q "Product Name .*System Product Name" $(BUILD_DIR)/e2e.log
	@grep -q "SKU Number   .*SKU" $(BUILD_DIR)/e2e.log
	@grep -q "Family       .*To be filled by O.E.M." $(BUILD_DIR)/e2e.log
	@grep -q "\[e2e-runner\] PASS:" $(BUILD_DIR)/e2e.log

clean:
	rm -rf $(BUILD_DIR)
