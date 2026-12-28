/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <errno.h>
#include <unistd.h>
#include <string.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <stdint.h>

#include "ft8_constants.h"
#include "ft8_core.h"
#include "options.h"
#include "serialize_ints.h"
#include "wav.h"
#include "gen_ft8_wrapper.h"

// encoding_switches is a function to setup encoding options used by all encoding functions
static void encoding_switches(
    optionList * const encoding_options,
    optionEntry ** const verbose_opt,
    optionEntry ** const sample_rate_opt,
    optionEntry ** const baseband_freq_hz_opt) {
    
    *verbose_opt = optionList_append(encoding_options, optionEntry_create(
        'v',
        OPT_VERBOSE,
        false,
        OPTION_BOOL,
        "enable verbose output"));
    (*verbose_opt)->value.v_bool = false; // verbose output off
    
    *sample_rate_opt = optionList_append(encoding_options, optionEntry_create(
        'r',
        OPT_SAMPLE_RATE,
        false,
        OPTION_UNSIGNED_LONG,
        "the sample rate of the output file"));
    (*sample_rate_opt)->value.v_ulong = SAMPLE_RATE_DEFAULT; // default sample rate
    
    *baseband_freq_hz_opt = optionList_append(encoding_options, optionEntry_create(
        'b',
        OPT_BASEBAND,
        false,
        OPTION_DOUBLE,
        "the baseband freq of the signal in hertz"));
    (*baseband_freq_hz_opt)->value.v_double = BASEBAND_FT8; // default baseband freq in hz
}

static optionEntry * encoding_output_file_name(optionList * const encoding_options){
    optionEntry * const output_file_name_opt = optionList_append(encoding_options, optionEntry_create(
        0x0,
        ARG_OUTPUT,
        true,
        OPTION_STR,
        "the path to the output file, - for stdout"));        
    return output_file_name_opt;
}

static void free_char_pointer_array(char ** samples, size_t cnt) {
    for(size_t i = 0; i != cnt; i++) {
        char * ptr = samples[i];
        if (ptr == NULL) {
            continue;
        }
        free(ptr);
    }
}

static void free_float_pointer_array(float ** samples, size_t cnt) {
    for(size_t i = 0; i != cnt; i++) {
        float * ptr = samples[i];
        if (ptr == NULL) {
            continue;
        }
        free(ptr);
    }
}


static int validate_sample_rate_opt(optionEntry const * const sample_rate_opt){
    const unsigned long sample_rate = sample_rate_opt->value.v_ulong;
    if (sample_rate != SAMPLE_RATE_LOW && sample_rate != SAMPLE_RATE_HIGH) {
        fprintf(stderr, "sample rate must be %d or %d, not %lu\n", SAMPLE_RATE_LOW, SAMPLE_RATE_HIGH, sample_rate);
        return 1;
    }
    return 0;      
}

static int validate_baseband_freq_hz_opt(optionEntry const * const baseband_freq_hz_opt){
    const double baseband_freq_hz = baseband_freq_hz_opt->value.v_double;
    if (baseband_freq_hz < BASEBAND_MIN) {
        fprintf(stderr, "baseband freq must be at least %f Hz, not %f Hz\n", BASEBAND_MIN, baseband_freq_hz);
        return 1;
    }
    return 0;
}
    
static int validate_output_file_name_opt(optionEntry const * const output_file_name_opt){
    char const * const output_file_name = output_file_name_opt->value.v_str;
    if (0 == strcmp(output_file_name, STD_STREAM)) { // standard output
        return 0;
    }
    struct stat file_status;
    errno = 0;
    if (0 != stat(output_file_name, &file_status)) {
        const int err = errno;        
        if (err == ENOENT){
            return 0;
        }
        // TODO - output the status of err
        fprintf(stderr, "could not stat() file %s\n", output_file_name);
        return 1;
        
    } 
    // file exists
    fprintf(stderr, "file %s already exists, not overwriting\n", output_file_name);
    return 1;
}


int encode_multift8_cli(int argc, char* argv[], int cmdpos) {
    optionList encoding_options;
    optionList_init(&encoding_options);
    optionList_add_help(&encoding_options);
    optionList_description(&encoding_options, "encode multiple FT8 messages from a text file as a WAVE audio file");
    
    optionEntry * sample_rate_opt = NULL;
    optionEntry * baseband_freq_hz_opt = NULL;
    optionEntry * verbose_opt = NULL;
    
    encoding_switches(&encoding_options,
        &verbose_opt,
        &sample_rate_opt,
        &baseband_freq_hz_opt);
    baseband_freq_hz_opt->value.v_double = BASEBAND_MULTIFT8; // lower the default here in this encoding mode
    
    optionEntry * const single_channel_opt = optionList_append(&encoding_options, optionEntry_create(
        'c',
        OPT_SINGLE_CHANNEL,
        false,
        OPTION_BOOL,
        "create a single channel output file"));
        
    optionEntry * const spacing_hz_opt = optionList_append(&encoding_options, optionEntry_create(
        0x0,
        OPT_SPACING,
        false,
        OPTION_UNSIGNED_LONG,
        "spacing between transmitted signals in Hz"));
    spacing_hz_opt->value.v_ulong = SPACING_DEFAULT; // default spacing of 10% higher than the signal bandwidth
    
    optionEntry * const output_file_name_opt = encoding_output_file_name(&encoding_options);
    
    optionEntry * const source_file_name_opt = optionList_append(&encoding_options, optionEntry_create(
        0x0,
        ARG_SOURCE,
        true,
        OPTION_STR,
        "the path to the source file, - for stdin"));
        
    if (0 != optionList_parse(&encoding_options, cmdpos, argc, argv)) {
        optionList_showError(&encoding_options, stderr);
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }        
    
    if (0 != optionList_is_help(&encoding_options)) {
        return EXIT_OK; // help is successful
    }
    
    if (0 != validate_sample_rate_opt(sample_rate_opt)) {
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }    
    if (0 != validate_baseband_freq_hz_opt(baseband_freq_hz_opt)) {
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }    
    if (0 != validate_output_file_name_opt(output_file_name_opt)) {
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }

    const bool single_channel_mode = single_channel_opt->value.v_bool;        
    const unsigned long sample_rate = sample_rate_opt->value.v_ulong;
    const unsigned long spacing_hz = spacing_hz_opt->value.v_ulong;
    const double baseband_freq_hz = baseband_freq_hz_opt->value.v_double;
    char const * const output_file_name = output_file_name_opt->value.v_str;
    const bool verbose = verbose_opt->value.v_bool;
    FILE * log = NULL;
    if (verbose) {
        log = stderr;
    }
        
    const char * const text_input_file_name = source_file_name_opt->value.v_str;        
    const bool from_stdin = 0 == strcmp(text_input_file_name, STD_STREAM);
    FILE * const text_in = from_stdin ? stdin : fopen(text_input_file_name, "r");
    if (NULL == text_in) {
        perror("fopen() failed");
        return INPUT_ERROR;
    }
    
    char * messages[MULTIFT8_MAX_MESSAGES];
    size_t message_lengths[MULTIFT8_MAX_MESSAGES];
    size_t messages_i = 0;
    memset(messages, 0x0, sizeof(messages));
    memset(message_lengths, 0x0, sizeof(message_lengths));
    size_t line_number = 0;
    while(1) {
        char line_buf[INPUT_LINE_LEN];
        memset(line_buf, 0x0, sizeof(line_buf));
        char * line = fgets(line_buf, sizeof(line_buf)-1, text_in);
        if (NULL == line) {
            if (0 != feof(text_in)) {
                break;
            }
            fclose(text_in);
            return INPUT_ERROR;
        }
        line_number++;
        size_t l = strlen(line);
        // if the line ends with a newline (LF or CR LF), remove it
        if (l > 0 && line[l-1] == '\n') {
            l--;
        }
        if (l > 0 && line[l-1] == '\r') {
            l--;
        }
        
        if (l == 0) {
            continue;
        }
        // the buffers below hold MSGLEN characters. A line too long
        // for line_buf is caught here too, by its first part
        if (l > MSGLEN) {
            fprintf(stderr, "line %zu is too long, a message has at most %d characters: %.*s\n",
                line_number, MSGLEN, (int)l, line);
            fclose(text_in);
            free_char_pointer_array(messages, messages_i);
            optionList_free(&encoding_options);
            return ENCODE_NOT_POSSIBLE;
        }
        
        size_t new_buf_len = sizeof(char) * (l+1);
        char * const new_buf = malloc(new_buf_len);
        memset(new_buf, 0x0, new_buf_len);
        memcpy(new_buf, line, l);
        // save the message        
        messages[messages_i] = new_buf;
        message_lengths[messages_i] = l;
        messages_i++; 
        
        // check for going past the end of the array
        if (messages_i == MULTIFT8_MAX_MESSAGES) {
            fclose(text_in);
            return BAD_MESSAGE_COUNT;
        }
    }    
    // done with file input
    if (0 != fclose(text_in)) {
        return INPUT_ERROR;
    }
    // check that at least one message was decoded
    if (messages_i == 0) {
        return BAD_MESSAGE_COUNT;
    }
    
    
    int itone[MAX_NUM_SYMBOLS];   // Audio tones for all Tx symbols    
    
    // FUTURE - free all pointers in this array returns
    float * messages_encoded[MULTIFT8_MAX_MESSAGES];
    memset(messages_encoded, 0x0, sizeof(messages_encoded));
    // FUTURE - free all pointers in this array returns
    uint32_t sample_counts[MULTIFT8_MAX_MESSAGES];
    memset(sample_counts, 0x0, sizeof(sample_counts));
    const float freq_hz_shift = (float)spacing_hz;

    void * context = NULL;
    float sample_rate_float = sample_rate;
    new_decode_context(&context, &sample_rate_float);

    for(size_t i = 0; i != messages_i; i++){        
        char * const message = messages[i];
        size_t const message_len = message_lengths[i];
        memset(itone, 0x0, sizeof(itone));

        const float target_freq_hz = baseband_freq_hz + (i * freq_hz_shift);
        
        char local_msg[MSG_LENGTH];
        memset(local_msg, 0x0, sizeof(local_msg));
        memcpy(local_msg, message, message_len);
        
        if (NULL != log) {
            fprintf(log, "encoding message #%zu at %.1f Hz: %s\n",
            i+1,     
            target_freq_hz,       
            local_msg);
        }
        
        int result = gen_ft8(local_msg, message_len, itone, context);
        if (result != 0) {
            return result;
        }        
        float * samples = NULL;
        int num_samples = gen_ft8wave(itone, sample_rate, target_freq_hz, &samples, context);
        if (num_samples < 0) {
            // generation failed
            if (samples != NULL) {
                free(samples);
            }
            optionList_free(&encoding_options);
            destroy_decode_context(&context);
            return WAVEFORM_ERROR;
        }
        if (single_channel_mode && i != 0) {
            for(int j = 0; j != num_samples; j++) {
                messages_encoded[0][j] += samples[j];
            }            
            free(samples);
            if (num_samples > sample_counts[0]) {
                sample_counts[0] = num_samples;
            }                        
        } else {
            messages_encoded[i] = samples;
            sample_counts[i] = num_samples;        
        }
    }
    destroy_decode_context(&context);
    context = NULL;
    
    size_t channel_count = messages_i;
    if (single_channel_mode) {
        channel_count = 1;
        // rescale audio to the range of [-1,1]
        for (int i = 0; i != sample_counts[0]; i++) {
            messages_encoded[0][i] /= messages_i;
        }
    }    
    int result = write_wav_file(output_file_name, sample_rate, channel_count, (const float ** const)messages_encoded, sample_counts, log);
    
    free_float_pointer_array(messages_encoded, MULTIFT8_MAX_MESSAGES);
    free_char_pointer_array(messages, MULTIFT8_MAX_MESSAGES);
    
    optionList_free(&encoding_options);
    return result;
}


int encode_ft8_cli(int argc, char* argv[], int cmdpos) {
    optionList encoding_options;
    optionList_init(&encoding_options);
    optionList_description(&encoding_options, "encode an FT8 message on the command line as a WAVE audio file");
    optionList_add_help(&encoding_options);
    
    optionEntry * sample_rate_opt = NULL;
    optionEntry * baseband_freq_hz_opt = NULL;
    optionEntry * verbose_opt = NULL;
    
    encoding_switches(&encoding_options,
        &verbose_opt,
        &sample_rate_opt,
        &baseband_freq_hz_opt);

    optionEntry * const speedup_opt = optionList_append(&encoding_options, optionEntry_create(
        0x0,
        OPT_SPEEDUP,
        false,
        OPTION_UNSIGNED_LONG,
        "speedup signal by factor"));
    speedup_opt->value.v_ulong = SPEEDUP_DEFAULT; // default no speedup        
        
    // positional arguments
    optionEntry * const output_file_name_opt = encoding_output_file_name(&encoding_options);
            
    optionEntry * const encode_msg_opt = optionList_append(&encoding_options, optionEntry_create(
        0x0,
        ARG_MESSAGE,
        true,
        OPTION_STR,
        "the message to transmit"));        
    encode_msg_opt->repeated = -1; // repeat this option forever
        
    if (0 != optionList_parse(&encoding_options, cmdpos, argc, argv)) {
        optionList_showError(&encoding_options, stderr);
                optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }
    
    if (0 != optionList_is_help(&encoding_options)) {
        return EXIT_OK; // help is successful
    }
    
    if (0 != validate_sample_rate_opt(sample_rate_opt)) {
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }    
    if (0 != validate_baseband_freq_hz_opt(baseband_freq_hz_opt)) {
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }    
    if (0 != validate_output_file_name_opt(output_file_name_opt)) {
        optionList_free(&encoding_options);
        return EXIT_BAD_INPUT;
    }

    const unsigned long sample_rate = sample_rate_opt->value.v_ulong;
    const double baseband_freq_hz = baseband_freq_hz_opt->value.v_double;
    char const * const output_file_name = output_file_name_opt->value.v_str;
    const bool verbose = verbose_opt->value.v_bool;
    const unsigned long speedup = speedup_opt->value.v_ulong;
    FILE * log = NULL;
    if (verbose) {
        log = stderr;
    }
    
    char const * msg_parts[MAX_MSG_PARTS];
    memset(msg_parts, 0x0, sizeof(msg_parts));
    optionEntry_collect_strings(encode_msg_opt, msg_parts, MAX_MSG_PARTS);

    // create a single string with the message    
    char message[MSG_LENGTH];
    memset(message, 0x0, sizeof(message));
    size_t remaining = MSG_LENGTH - 1;
    size_t offset = 0;
    for(size_t i=0; i != MAX_MSG_PARTS && msg_parts[i] != NULL;i++){
        size_t amt = strlen(msg_parts[i]);
        size_t required_length = amt;
        bool is_end = i == (MAX_MSG_PARTS - 1) || msg_parts[i+1] == NULL;
        if (is_end) {
            required_length++;
        }
        if (required_length > remaining) {
            optionList_free(&encoding_options);
            return ENCODE_NOT_POSSIBLE; 
        }
        // TODO - check for overrun
        memcpy(message + offset, msg_parts[i], amt);
        offset += amt;
        remaining -= amt;
        
        if (!is_end){
        // TODO - check for overrun
            message[offset] = ' ';
            offset++;
            remaining--;
        }        
    }
    
    if (NULL != log) {
        fprintf(log, "message to encode: %s\n", message);
    }

    int i3=0;
    int n3=0;
    char ft8msgbits[MSGBITS];
    int itone[MAX_NUM_SYMBOLS];   // Audio tones for all Tx symbols
    void * context = NULL;
    float sample_rate_float = sample_rate;
    new_decode_context(&context, &sample_rate_float);

    int result = gen_ft8(message, offset, (int*)itone, context);
    if (result != 0) {
        optionList_free(&encoding_options);
        destroy_decode_context(&context);
        return result;
    }
    

    float * samples = NULL;
    int num_samples = gen_ft8wave(itone, sample_rate, baseband_freq_hz, &samples, context);
    destroy_decode_context(&context);
    context = NULL;

    if (num_samples < 0) {
        if (samples != NULL) {
            free(samples);
        }
        optionList_free(&encoding_options);
        return WAVEFORM_ERROR;
    }

    float const * samples_array[1];
    samples_array[0] = samples;
    uint32_t sample_counts[1];
    sample_counts[0] = num_samples;
    const unsigned long effective_sample_rate = speedup * sample_rate;
    result = write_wav_file(output_file_name, effective_sample_rate, 1, samples_array, sample_counts, log);
    free(samples);
    optionList_free(&encoding_options);
    return result;
}


