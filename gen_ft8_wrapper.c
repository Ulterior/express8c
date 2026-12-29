/* Part of express8c. License: GPL-3.0-only, see LICENSE; credits and additional terms: see NOTICE. */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

#include "ft8_constants.h"
#include "ft8_core.h"


int gen_ft8wave(int * itone, int sample_rate, float baseband_freq_hz, float ** const samples, void *ctx) {
    // sizes from WSJT-X: 58 data and 21 sync symbols, 1920 samples each at
    // 12000 samples per second, so 151,680 samples in all

    int nsym=NSYMBOLS;
    int nsps=NSPS; // number of samples per symbol, at FT8_FS samples per second    
    
    // this has to be done with floating point math to get a reasonable final value
    double nsps_double = nsps;
    nsps_double *= sample_rate;
    nsps_double /= (double)FT8_FS;    
    nsps = (int)nsps_double; 
    
    const int sample_count = nsym * nsps;
    
    float fsample=sample_rate; // audio sample rate
    float bt=GFSK_BT; // never been able to identify what this is
    float f0 = baseband_freq_hz; // carrier baseband in Hz.
    int icmplx=0; // 0 to generate real valued samples, 1 to generate complex valued samples
    int nwave=nsym*nsps; // total number of samples the audio output has

    float * const xjunk = malloc(sizeof(float) * nwave);
    if (NULL == xjunk) {
        return -1;
    }
    *samples = malloc(sizeof(float) * nwave);
    if (NULL == *samples) {
        free(xjunk);
        return -1;
    }
    synth_ft8wave((int*)itone,&nsym,&nsps,&bt,&fsample,&f0, xjunk, *samples, &icmplx,&nwave, ctx);
    free(xjunk);
    return sample_count;
}

// message must point to a char buffer of at least MSG_LENGTH length
// itone_out must point to a region of memory at least MAX_NUM_SYMBOLS long
int gen_ft8(char * message, size_t msglen, int * itone_out, void * ctx) {
    char msgsent[MSG_LENGTH];
    char localmsg[MSG_LENGTH];
    int i3=0;
    int n3=0;
    char ft8msgbits[MSGBITS];

    memset(msgsent, 0x0, MSG_LENGTH);
    memset(localmsg, 0x0, MSG_LENGTH);
    strncpy(localmsg, message, MSG_LENGTH - 1);
    memset(ft8msgbits, 0x0, sizeof(ft8msgbits));
    memset(itone_out, 0x0, sizeof(int) * MAX_NUM_SYMBOLS);

    genft8(localmsg, &i3, &n3, msgsent, (signed char*)ft8msgbits, itone_out, ctx, MSGLEN, MSGLEN);
    
    size_t first_non_space_idx = sizeof(msgsent) - 1;
    while(1){
        first_non_space_idx--;
        if (msgsent[first_non_space_idx] != ' ') {
            break;
        }
        if (first_non_space_idx == 0) {
            // something is wrong, the message should have a space at the end            
            return WAVEFORM_ERROR; 
        }   
    }
    
    size_t msgsent_length = first_non_space_idx + 1;
    if (msglen != msgsent_length) {
        fprintf(stderr, "cannot encode message\n" "input message (%zu chars): %s\n" "what FT8 can encode (%zu chars): %s\n" ,
        msglen, 
        message, 
        msgsent_length, 
        msgsent);
        return ENCODE_NOT_POSSIBLE;
    }
    return 0;
    
}
