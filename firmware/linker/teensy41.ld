/* PJRC's imxrt1062_t41.ld of Teensyduino 1.62. The lines that name a library or a source file
   keep its code and its constant data in the flash. A function marked FASTRUN still goes into
   ITCM. Code that runs only at the start, on a change of the config, on a screen change or while
   a file is read or written stays in the flash. ITCM takes RAM1 in blocks of 32 KB, so every
   such function there takes room from the variables and the stacks. Each such file of the
   firmware and each such member of a library is named here, and a start-up function in another
   file carries FLASHMEM. No line takes the firmware's files by a pattern outside src/host and
   src/game, so code that a driver's tick or an interrupt runs stays in ITCM. The constructors of
   main.cpp's and storage.cpp's objects stay in the flash, since they run once at the start. The
   C library's text formatting and parsing stays in the flash as well, since only debug lines and
   tests take it. Its strerror() stays there too, since only libstdc++'s text of a system error
   calls it. The exception unwinder of libgcc and libstdc++ stays in ITCM. Its entries in the
   unwind table, which lies in ITCM, hold 31-bit offsets, and the flash lies too far away for
   them. The code of src/host and src/game stays in the flash, found by its folder, since it runs
   on a screen change or a game's event. Every string literal stays in the flash too. The linker
   merges the string literals of all objects into one block, which lands in RAM1 unless a line
   here names them all. The static variables of src/host and src/game that start at zero go into
   RAM2 behind the DMA buffers, found by their folder, and core/ram2-statics.cpp clears them
   before the constructors run. Everything else is PJRC's script unchanged. */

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
		*config.cpp.o(.text*) *:config.cpp.o(.text*)
		*src?host?*.o(.text*) EXCLUDE_FILE(*rules?engine?*.o *rules?objects?*.o) *src?game?*.o(.text*)   /* the host's and the game's code, but the rules' engine and objects, which every event runs */
		*libc*.a:*printf*.o(.text*) *libc*.a:*scanf*.o(.text*)   /* the C library's formatting */
		*libc*.a:*strto*.o(.text*) *libc*.a:*dtoa*.o(.text*)
		*controls.cpp.o(.text*) *:controls.cpp.o(.text*)   /* the controls of the host's screens */
		*slide.cpp.o(.text*) *:slide.cpp.o(.text*)
		*card-service.cpp.o(.text*) *:card-service.cpp.o(.text*)
		*config-settings.cpp.o(.text*) *:config-settings.cpp.o(.text*)   /* the config's readers */
		*config-settings-lamps.cpp.o(.text*) *:config-settings-lamps.cpp.o(.text*)
		*config-settings-targets.cpp.o(.text*) *:config-settings-targets.cpp.o(.text*)
		*src?main.cpp.o(.text.startup*)   /* the static objects' constructors */
		*src?drivers?storage.cpp.o(.text.startup*)
		*libc*.a:libc_a-strerror.o(.text*)   /* the C library's strerror() */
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
		*config.cpp.o(.rodata*) *:config.cpp.o(.rodata*)
		*game-keys.cpp.o(.rodata*) *:game-keys.cpp.o(.rodata*)   /* the keys of a game's files */
		*(.rodata.str1* .rodata.*.str1*)   /* every string literal */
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
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(EXCLUDE_FILE(*src?host?*.o *src?game?*.o) .bss*)))
		*(SORT_BY_ALIGNMENT(SORT_BY_NAME(EXCLUDE_FILE(*src?host?*.o *src?game?*.o) COMMON)))
		. = ALIGN(32);
		. = . + 32; /* MPU to trap stack overflow */
	} > DTCM

	.bss.dma (NOLOAD) : {
		*(.hab_log)
		*(.dmabuffers)
		. = ALIGN(32);
		/* the host's and the game's static variables that start at zero, which
		   core/ram2-statics.cpp clears; the alignment on both sides keeps every cache line
		   apart from the DMA buffers and the heap */
		_sbss_ram2 = .;
		*src?host?*.o(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
		*src?game?*.o(SORT_BY_ALIGNMENT(SORT_BY_NAME(.bss*)))
		*src?host?*.o(COMMON) *src?game?*.o(COMMON)
		. = ALIGN(32);
		_ebss_ram2 = .;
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
	ASSERT(_sbss_ram2 == _ebss_ram2 || DEFINED(clear_ram2_statics),
		"the host's or the game's static variables lie in RAM2, which only core/ram2-statics.cpp clears")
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
