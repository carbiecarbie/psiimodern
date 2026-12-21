// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "vdp.h"

typedef struct {
    system_header system;
    vdp_context *v;
    uint16_t open;
    unsigned count,starts;
    uint16_t data[512];
    uint32_t read[512],at[512];
} video_host;

void video_init(video_host *host);
void video_copy(video_host *dst, const video_host *src);
int video_equal(const video_host *left, const video_host *right);
