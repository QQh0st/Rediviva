/* SPDX-License-Identifier: GPL-2.0-only
 *
 * bloom.rvbl — Rediviva bloom container.
 *
 * Little-endian. The picture is the approved 640x480 frames. Pixels that
 * match the static background are stored as zeros so deflate can shrink
 * them. puff.c inflates the raw deflate streams (RFC 1951, no zlib wrapper).
 *
 * The status band is not in this file. The generator PNGs draw sample
 * console text there; on the device that text is the real console.
 */
#ifndef REDIVIVA_RVBL_H
#define REDIVIVA_RVBL_H

#include <stddef.h>
#include <stdint.h>

#define RVBL_MAGIC "RVBL"
#define RVBL_VERSION 1
#define RVBL_HEADER_BYTES 80
#define RVBL_FRAME_BYTES 32
#define RVBL_ART_W 640
#define RVBL_ART_H 480

struct rvbl_header {
    char magic[4];
    uint16_t version;
    uint16_t header_bytes;
    uint16_t width;
    uint16_t height;
    uint16_t frames;
    uint16_t fps;
    uint16_t bloom_x;
    uint16_t bloom_y;
    uint16_t bloom_w;
    uint16_t bloom_h;
    uint16_t word_x;
    uint16_t word_y;
    uint16_t word_w;
    uint16_t word_h;
    uint16_t redraw_x;
    uint16_t redraw_y;
    uint16_t redraw_w;
    uint16_t redraw_h;
    uint16_t art_max_y; /* rows at and below this are not art */
    uint16_t reserved0;
    uint32_t background_comp; /* raw deflate size */
    uint32_t background_raw;  /* width * height * 3 RGB bytes */
    uint32_t background_crc;  /* crc32 of those RGB bytes */
    uint32_t frame_table;     /* file offset of rvbl_frame[frames] */
    uint32_t reserved1;
    uint32_t file_crc; /* crc32 of the file with this field zero */
    uint32_t reserved2;
    uint32_t reserved3;
    uint32_t reserved4;
} __attribute__((packed));

/* One frame. A comp size of 0 means that rect matches the background. */
struct rvbl_frame {
    uint32_t bloom_comp;
    uint32_t bloom_raw; /* bloom_w * bloom_h * 4, or 0 */
    uint32_t bloom_crc;
    uint32_t word_comp;
    uint32_t word_raw;
    uint32_t word_crc;
    uint32_t bloom_off; /* file offset of the deflate stream */
    uint32_t word_off;
} __attribute__((packed));

/*
 * Delta pixels are tightly packed RGBA, row-major, R then G then B then A.
 * A == 0 means "leave the background". A == 255 means "write this RGB".
 * The background stream is tightly packed RGB, row-major.
 */

_Static_assert(sizeof(struct rvbl_header) == RVBL_HEADER_BYTES, "rvbl header size");
_Static_assert(offsetof(struct rvbl_header, file_crc) == 64, "file crc offset");
_Static_assert(sizeof(struct rvbl_frame) == RVBL_FRAME_BYTES, "rvbl frame size");

#endif
