#pragma once

#include <stdio.h>
#include <string.h>

/* Locate an ALSA sound card index by substring in /proc/asound/cards. */
static inline int epass_find_audio_card(const char *needle)
{
    if (!needle || !needle[0])
        return -1;
    FILE *cards = fopen("/proc/asound/cards", "r");
    if (!cards)
        return -1;
    int card = -1;
    char line[256];
    while (fgets(line, sizeof(line), cards)) {
        if (strstr(line, needle) && sscanf(line, "%d [", &card) == 1)
            break;
        card = -1;
    }
    fclose(cards);
    return card;
}

static inline int epass_codec_card(void)
{
    return epass_find_audio_card("Passport-TAC5242");
}
