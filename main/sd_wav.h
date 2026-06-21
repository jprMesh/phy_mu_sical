// sd_wav.h
#pragma once
#include <stdint.h>
#include <stdbool.h>
#include <stdio.h>

typedef struct {
    uint32_t sample_rate;
    uint16_t bits_per_sample;
    uint16_t num_channels;
    uint32_t data_offset;
    uint32_t data_size;
} wav_info_t;

// Opens the WAV file at `path`, parses its header, and returns an open
// FILE* positioned at the start of PCM data (info_out->data_offset).
// Caller takes ownership of the returned FILE* and is responsible for
// calling fclose() on it when done (e.g. on BT disconnect or shutdown).
// Returns false on failure (info_out is left untouched).
bool sd_wav_mount_and_open(const char *path, FILE **f_out, wav_info_t *info_out);

