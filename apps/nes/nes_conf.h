/*
 * nes_conf.h — build configuration of the PeakRacing/nes core for the Zaurus
 * (PXA255 400 MHz, no FPU, 64 MB, 16-bit RGB565 display).
 */
#pragma once

#ifdef __cplusplus
    extern "C" {
#endif

#define NES_ENABLE_SOUND            (1)
#define NES_ENABLE_EXPANSION_AUDIO  (1)     /* VRC6/VRC7/N163/5B/MMC5 audio (mapper 85 needs it to link) */
#define NES_USE_SRAM                (0)
#define NES_FRAME_SKIP              (8)     /* at most 8 frames in a row not drawn; zaurus_port.c skips only when late */
#define NES_COLOR_DEPTH             (16)    /* RGB565, the Zaurus framebuffer format */
#define NES_COLOR_SWAP              (0)
#define NES_RAM_LACK                (0)
#define NES_USE_FS                  (1)     /* ROMs, battery saves and save states on disk */
#define NES_ROM_STREAM              (0)
#define NES_ENABLE_HEAVY_MAPPERS    (1)
#define NES_ENABLE_PLANE1_MAPPERS   (1)
#define NES_ENABLE_PLANE2_MAPPERS   (1)
#define NES_VS_SYSTEM               (0)

#define NES_LOG_LEVEL NES_LOG_LEVEL_INFO
#define nes_log_printf(format,...)  printf(format, ##__VA_ARGS__)

#ifdef __cplusplus
    }
#endif
