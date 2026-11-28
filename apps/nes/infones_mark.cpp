/*
 * infones_mark.cpp — markers around the data of the InfoNES core, for save
 * states (apps/nes/infones_zaurus.cpp). Compiled twice, with -DMARK_BEGIN and
 * -DMARK_END, and linked right before and after the core's objects: GNU ld
 * lays out .data and .bss of the input files in command-line order, so the
 * core's globals (CPU, PPU, APU, mappers) lie between the two markers.
 */
#ifdef MARK_BEGIN
extern "C" {
int nes_core_data_begin[1] = { 1 };	/* .data */
int nes_core_bss_begin[1];		/* .bss */
}
#else
extern "C" {
int nes_core_data_end[1] = { 1 };
int nes_core_bss_end[1];
}
#endif
