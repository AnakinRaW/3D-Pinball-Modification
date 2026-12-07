/* The test image's linker script: teensy41.ld with lines added. The code and the constant data
   of the test programs, the objects compiled from firmware/tests/teensy/src, go into the flash.
   The firmware's code, the library under test, stays in ITCM as in the release firmware, and a
   test function marked FASTRUN stays there as well. The tables of character classes that scanf
   reads go into the flash too, since only the tests parse text with it. Everything else is
   teensy41.ld unchanged. A pattern that starts with a colon matches a file outside an archive, so
   the members of the firmware's archive that share a name with a test program stay out of it. The
   host's fonts go into the flash as well, since the test image's code leaves RAM1 no room for them.
   The show player's code goes there too, since in ITCM it would take a further bank of 32 KB. */

MEMORY
{
	ITCM (rx):  ORIGIN = 0x00000000, LENGTH = 512K
	DTCM (rw):  ORIGIN = 0x20000000, LENGTH = 512K
	RAM (rw):   ORIGIN = 0x20200000, LENGTH = 512K
	FLASH (rx): ORIGIN = 0x60000000, LENGTH = 7936K
	ERAM (rw):  ORIGIN = 0x70000000, LENGTH = 32768K
}

ENTRY(ImageVectorTable)

SECTIONS
{
	.text.headers : {
		KEEP(*(.flashconfig))
		FILL(0xFF)
		. = ORIGIN(FLASH) + 0x1000;
		KEEP(*(.ivt))
		KEEP(*(.bootdata))
		. = ALIGN(1024);
	} > FLASH

	.text.code : {
		KEEP(*(.startup))
		*(.flashmem*)
		*liblvgl.a:*(.text*)   /* LVGL's code, all but its FASTRUN loops */
		*libyaml.a:*(.text*)   /* libyaml's code */
		*yaml-tree.cpp.o(.text*) *:yaml-tree.cpp.o(.text*)
		*slide-reader.cpp.o(.text*) *:slide-reader.cpp.o(.text*)
		*slide-files.cpp.o(.text*) *:slide-files.cpp.o(.text*)
		*view-files.cpp.o(.text*) *:view-files.cpp.o(.text*)
		*view.cpp.o(.text*) *:*view.cpp.o(.text*)   /* the host's views, which build its pages */
		*host-lights.cpp.o(.text*) *:host-lights.cpp.o(.text*)
		*show-player.cpp.o(.text*) *:show-player.cpp.o(.text*)
		*config.cpp.o(.text*) *:config.cpp.o(.text*)
		*libc*.a:*printf*.o(.text*) *libc*.a:*scanf*.o(.text*)   /* the C library's formatting */
		*libc*.a:*strto*.o(.text*) *libc*.a:*dtoa*.o(.text*)
		:*teensy41?src?*.o(.text*)   /* the test programs' code */
		. = ALIGN(4);
		KEEP(*(.init))
		__preinit_array_start = .;
		KEEP (*(.preinit_array))
		__preinit_array_end = .;
		__init_array_start = .;
		KEEP (*(.init_array))
		__init_array_end = .;
		. = ALIGN(4);
	} > FLASH

	.text.progmem : {
		*(.progmem*)
		*liblvgl.a:*(.rodata*) /* LVGL's tables and strings */
		*libyaml.a:*(.rodata*) /* libyaml's tables and strings */
		*yaml-tree.cpp.o(.rodata*) *:yaml-tree.cpp.o(.rodata*)
		*slide-reader.cpp.o(.rodata*) *:slide-reader.cpp.o(.rodata*)
		*slide-files.cpp.o(.rodata*) *:slide-files.cpp.o(.rodata*)
		*view-files.cpp.o(.rodata*) *:view-files.cpp.o(.rodata*)
		*host-lights.cpp.o(.rodata*) *:host-lights.cpp.o(.rodata*)
		*libsrc.a:archivo_black_*.c.o(.rodata*) *libsrc.a:host_icons_*.c.o(.rodata*)   /* the host's fonts */
		*libsrc.a:jetbrains_mono_*.c.o(.rodata*) *libsrc.a:montserrat_*.c.o(.rodata*)
		:*teensy41?src?*.o(.rodata*)   /* the test programs' tables and texts */
		*libc*.a:*categories.o(.rodata*) *libc*.a:*jp2uc.o(.rodata*)   /* scanf's tables */
		. = ALIGN(4);
	} > FLASH

	.text.itcm : {
		. = . + 32; /* MPU to trap NULL pointer deref */
		*(.fastrun)
		*(.text*)
		. = ALIGN(16);
	} > ITCM  AT> FLASH

	.ARM.exidx : {
		__exidx_start = .;
		*(.ARM.exidx* .ARM.extab.text* .gnu.linkonce.armexidx.*)
		__exidx_end = .;
	} > ITCM  AT> FLASH

	.data : {
		*(.endpoint_queue)   
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(.rodata*)))
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(.data*)))
		KEEP(*(.vectorsram))
	} > DTCM  AT> FLASH

	.bss ALIGN(4) : {
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(COMMON)))
		. = ALIGN(32);
		. = . + 32; /* MPU to trap stack overflow */
	} > DTCM

	.bss.dma (NOLOAD) : {
		*(.hab_log)
		*(.dmabuffers)
		. = ALIGN(32);
	} > RAM

	.bss.extram (NOLOAD) : {
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(.externalram)))
		. = ALIGN(32);
	} > ERAM

	.text.csf : {
		FILL(0xFF)
		. = ALIGN(1024);
		KEEP(*(.csf))
		__text_csf_end = .;
	} > FLASH

	_stext = ADDR(.text.itcm);
	_etext = ADDR(.text.itcm) + SIZEOF(.text.itcm) + SIZEOF(.ARM.exidx);
	_stextload = LOADADDR(.text.itcm);

	_sdata = ADDR(.data);
	_edata = ADDR(.data) + SIZEOF(.data);
	_sdataload = LOADADDR(.data);

	_sbss = ADDR(.bss);
	_ebss = ADDR(.bss) + SIZEOF(.bss);

	_heap_start = ADDR(.bss.dma) + SIZEOF(.bss.dma);
	_heap_end = ORIGIN(RAM) + LENGTH(RAM);

	_extram_start = ADDR(.bss.extram);
	_extram_end = ADDR(.bss.extram) + SIZEOF(.bss.extram);

	_itcm_block_count = (SIZEOF(.text.itcm) + SIZEOF(.ARM.exidx) + 0x7FFF) >> 15;
	_flexram_bank_config = 0xAAAAAAAA | ((1 << (_itcm_block_count * 2)) - 1);
	_estack = ORIGIN(DTCM) + ((16 - _itcm_block_count) << 15);

	_flashimagelen = __text_csf_end - ORIGIN(FLASH);
	_teensy_model_identifier = 0x25;

	.debug_info     0 : { *(.debug_info) }
	.debug_abbrev   0 : { *(.debug_abbrev) }
	.debug_line     0 : { *(.debug_line) }
	.debug_frame    0 : { *(.debug_frame) }
	.debug_str      0 : { *(.debug_str) }
	.debug_loc      0 : { *(.debug_loc) }

}
