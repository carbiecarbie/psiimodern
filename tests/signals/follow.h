// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <errno.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef _WIN32
#include <windows.h>
#include <io.h>
static void pause_ms(void) { Sleep(2); }
#else
#include <time.h>
#include <sys/stat.h>
#include <unistd.h>
static void pause_ms(void) { struct timespec ts={0,2000000}; nanosleep(&ts,NULL); }
#endif

// The parent publishes a unique marker only after a successful producer exit.
// EOF on a growing file can bisect any record, even a four-byte stereo pair.
static int producer_closed(const char *marker) {
    if(!marker) return 1;
    FILE *f=fopen(marker,"rb");
    if(!f && errno==ENOENT) return 0;
    if(!f || fclose(f)) { perror("Audio completion marker"); exit(4); }
    return 1;
}

// The fault-injection fixture waits for a specific reader position instead
// of assuming a child has consumed data after a fixed wall-clock delay.
static void trace_wait(const char *position) {
    if(getenv("PSII_TRACE_AUDIO_WAIT")) {
        fprintf(stderr,"waiting at %s\n",position);
        fflush(stderr);
    }
}

static int read_record(FILE *in, void *buf, size_t want, const char *marker) {
    unsigned char *p=(unsigned char*)buf;
    int closed=!marker;
    while(want) {
        size_t n=fread(p,1,want,in);
        if(ferror(in)) return 0;
        p+=n;
        want-=n;
        if(!want) return 1;
        if(closed) return 0;
        // Re-read even if the marker appeared between fread and this check.
        closed=producer_closed(marker);
        clearerr(in);
        if(!closed) {
            if(n) trace_wait("partial record");
            pause_ms();
        }
    }
    return 1;
}

static int exact_end(FILE *in, const char *marker, uint64_t consumed) {
    if(!producer_closed(marker)) {
        trace_wait("end of stream");
        while(!producer_closed(marker)) pause_ms();
    }
    if(ferror(in)) return 0;
    clearerr(in);
    if(fgetc(in)!=EOF || ferror(in)) return 0;
    // EOF alone also succeeds when the file was shortened after the read.
#ifdef _WIN32
    const int64_t length=_filelengthi64(_fileno(in));
    return length>=0 && (uint64_t)length==consumed;
#else
    struct stat info;
    return !fstat(fileno(in),&info) && info.st_size>=0 && (uint64_t)info.st_size==consumed;
#endif
}
