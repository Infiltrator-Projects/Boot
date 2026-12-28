# Compiles BOOT's firmware entry and menu/loader modules as an EFI image.
# Its output is a build artifact; the native installer separately owns
# source pinning, ESP placement, and firmware entry registration.

SRCDIR = .

VPATH = $(SRCDIR)

ARCH            = $(shell uname -m | sed s,i[3456789]86,ia32,)

TARGET	= boot.efi

ifeq ($(ARCH),ia32)
  LIBEG = build32
  TARGET = boot_ia32.efi
endif

ifeq ($(ARCH),x86_64)
  LIBEG = build64
  TARGET = boot_x64.efi
endif

ifeq ($(ARCH),aarch64)
  LIBEG = build
  TARGET = boot_aa64.efi
endif

LOCAL_GNUEFI_CFLAGS  = -I$(SRCDIR) -I$(SRCDIR)/../include \
                       -I$(SRCDIR)/../graphics -I$(SRCDIR)/../security
LOCAL_LDFLAGS   = -L$(SRCDIR)/../graphics/ -L$(SRCDIR)/../security/ \
                  -L$(SRCDIR)/../efi/ -L$(SRCDIR)/../compression
LOCAL_LIBS      = -leg -lmok -lEfiLib -lgzip

OBJS            = config.o driver_support.o gpt.o \
                  install.o launch_efi.o launch_legacy.o lib.o \
                  linux.o log.o lvm2.o main.o menu.o mystrings.o pointer.o scan.o \
                  screen.o theme.o

# Release builds include the additive Common V2 path; legacy-only builds omit it.
# Use the canonical, pinned Libraries include path; no copied ABI header.
ifneq ($(strip $(COMMON_V2_INCLUDE)),)
ifeq ($(ARCH),x86_64)
  LOCAL_GNUEFI_CFLAGS += -DBOOT_COMMON_V2 -I$(COMMON_V2_INCLUDE)
  OBJS += common_v2_elf.o common_v2_memory.o common_v2_module.o \
          common_v2_uefi.o common_v2_uefi_storage.o common_v2.o
endif
endif

include $(SRCDIR)/../Make.common

all: $(TARGET)
# Resolve BOOT's references against the firmware support archives at the ELF
# link. The objcopy rule below carries the loaded data and relocation sections
# forward into the executable firmware image.
$(filter common_v2%.o,$(OBJS)): common_v2_core.h common_v2.h common_v2_internal.h
common_v2_uefi_storage.o: common_v2_uefi_pool.h

$(OBJS): boot_services.h boot_ui.h boot_loaders.h global.h

$(SHLIB_TARGET): $(OBJS)
	$(LD) $(LOCAL_LDFLAGS) $(GNUEFI_LDFLAGS) $(SUBSYSTEM_LDFLAG) $(OBJS) \
	      -o $@ $(LOCAL_LIBS) $(GNUEFI_LIBS)

$(TARGET): $(SHLIB_TARGET)
	$(OBJCOPY) -j .text -j .sdata -j .data -j .dynamic -j .dynsym -j .rodata \
		   -j .rel -j .rela -j .rel.* -j .rela.* -j .rel* -j .rela* \
		   -j .reloc --strip-unneeded $(FORMAT) $< $@
ifneq ($(OMIT_SBAT), 1)
	    $(OBJCOPY) --add-section .sbat=$(BOOT_SBAT_CSV) \
		       --adjust-section-vma .sbat+10000000 $@
endif
	chmod a-x $(TARGET)

clean:
	rm -f $(TARGET) *~ *.so $(OBJS) *.efi *.obj boot_*.txt \
		boot_*.dll *.lib
