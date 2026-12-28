/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <errno.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdint.h>
#include <inttypes.h>

#include "serialize_ints.h"
#include "ft8_constants.h"

#ifndef O_BINARY
#define O_BINARY 0   /* only Windows distinguishes text and binary files */
#endif
#ifdef _WIN32
#include <io.h>      /* _setmode */
#endif

int write_wav_header(FILE * const f, uint16_t num_channels, uint32_t sample_rate, uint32_t sample_count) {
    // all numeric quantities stored as little endian
    // write out
    // magic string - RIFF
    if (1 != fwrite(WAV_RIFF, WAV_TAG_LEN, 1, f)){
       return OUTPUT_ERROR;
    }
    // write out 
    // chunk size - uint32
    uint32_t chunk_size = sample_count * ((uint32_t)num_channels) * SAMPLE_BYTES;
    chunk_size += WAV_HEADER_REST;
    if (1 != write_le_uint32(f, (uint32_t)chunk_size)) {
        return OUTPUT_ERROR;
    }        
    // write out 
    // chunk format - WAVE
    // sub chunk ID - 'fmt '
    // sub chunk size - always the value 16 as a uint32
    // audio format - always the value 1 (PCM) as a uint16
    if (1 != fwrite(WAV_WAVE WAV_FMT WAV_FMT_START, STR_LEN(WAV_WAVE WAV_FMT WAV_FMT_START), 1, f)) {
        return OUTPUT_ERROR;
    }
    
    // number of channels - uint16_t
    if(1 != write_le_uint16(f, num_channels)) {
        return OUTPUT_ERROR;
    }
    // write out
    // sample rate - uint32
    if (1 != write_le_uint32(f, (uint32_t)sample_rate)) {
        return OUTPUT_ERROR;
    }
    // write out 
    // byte rate - the number of bytes to store 1 second of audio
    if (1 != write_le_uint32(f, (uint32_t)(sample_rate * ((uint32_t)num_channels) * SAMPLE_BYTES))){
        return OUTPUT_ERROR;
    }
    // write out 
    // block alignment - bytes for one sample 
    uint16_t block_alignment = num_channels * SAMPLE_BYTES;
    if (1 != write_le_uint16(f, block_alignment)) {
        return OUTPUT_ERROR;
    }
    // bits per sample - always 16
    // sub chunk ID - 'data'
    if (1 != fwrite(WAV_BITS_16 WAV_DATA, STR_LEN(WAV_BITS_16 WAV_DATA), 1, f)){
        return OUTPUT_ERROR;
    }
    // write out - sub chunk size - twice the number of samples
    uint32_t data_chunk_size = SAMPLE_BYTES * sample_count * ((uint32_t)num_channels);
    if (1 != write_le_uint32(f, data_chunk_size)){
        return OUTPUT_ERROR;
    }

    return 0;
}

// dest is a file name, or - for standard output
int write_wav_file(const char * const dest, uint32_t sample_rate, uint16_t num_channels, float const * const * const samples, uint32_t const * const sample_counts, FILE * const log) {
    if (num_channels == 0) {
        return -1;
    }
    uint32_t sample_count = 0;
    for (uint16_t i = 0; i != num_channels; i++) {
        uint32_t local_sample_count = sample_counts[i];
        // find the maximum
        if (local_sample_count > sample_count) {
            sample_count = local_sample_count;
        }
    }

    const bool to_stdout = 0 == strcmp(dest, STD_STREAM);
    if (NULL != log && !to_stdout) {
        fprintf(log, "opening file %s for output as wave file with %" PRIu16 " channels, %" PRIu32 " samples at %" PRIu32 " sample per second\n", 
        dest,
        num_channels,
        sample_count,
        sample_rate);
    }
    // Windows opens files in text mode unless told otherwise, which would turn
    // every 0x0A byte of audio into 0x0D 0x0A
    FILE * f = stdout;
    if (to_stdout) {
#ifdef _WIN32
        _setmode(_fileno(stdout), O_BINARY);
#endif
    } else {
        int fd = open(dest, O_WRONLY | O_CREAT | O_BINARY, FILE_MODE);
        if (-1 == fd) {
            return OUTPUT_ERROR;
        }    
        f = fdopen(fd, "wb"); // note - docs say this option does not truncate
        if (f == NULL) {
            close(fd);
            return OUTPUT_ERROR;
        }
    }
    
    int result = write_wav_header(f, num_channels, sample_rate, sample_count);
    if (0 != result) {
        fclose(f);
        return result;
    }
    
    // write all output 
    for(int i = 0; i != sample_count; i++) {
        // write out each channel
        for (uint16_t channel_idx = 0; channel_idx != num_channels; channel_idx++) {
            float v = 0.0f;
            // if this channel has data then load the sample
            if (i < sample_counts[channel_idx]){
                v = samples[channel_idx][i];
            }
            v *= SAMPLE_MAX;
            const int16_t v_int = (int16_t)v;
            // write one sample
            if (1 != write_le_int16(f, v_int)){
                fclose(f);
                return OUTPUT_ERROR;
            }            
        }            
    }    
    if (0 != fclose(f)) {
        return OUTPUT_ERROR;
    }
    if (NULL != log && !to_stdout) {
        fprintf(log, "file %s written successfully\n", dest);
    }
    return 0;
}

