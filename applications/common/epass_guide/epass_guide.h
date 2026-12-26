#pragma once

#include <stdbool.h>
#include <stdio.h>
#include <unistd.h>

/*
 * Shared handoff helper for jumping from any built-in app's "使用帮助" entry
 * directly into quick_start-v2 at a specific topic, then returning via execl.
 * Caller must save state and release DRM/audio before calling epass_guide_exec.
 */
static inline const char *epass_guide_find_bin(void)
{
    static const char *const kCandidates[] = {
        "/usr/bin/passport-guide",
        "/app/quick_start-v2/quick_start-v2",
        "/app/quick_start/quick_start",
    };
    for (size_t i = 0; i < sizeof(kCandidates) / sizeof(kCandidates[0]); ++i) {
        if (access(kCandidates[i], X_OK) == 0)
            return kCandidates[i];
    }
    return NULL;
}

static inline bool epass_guide_available(void)
{
    return epass_guide_find_bin() != NULL;
}

static inline int epass_guide_exec(const char *topic, const char *return_exe,
                                   const char *return_arg)
{
    const char *bin = epass_guide_find_bin();
    if (!bin)
        return -1;
    if (topic && topic[0] && return_exe && return_exe[0] && return_arg && return_arg[0]) {
        return execl(bin, bin, "--topic", topic, "--return", return_exe,
                     "--return-arg", return_arg, (char *)NULL);
    }
    if (topic && topic[0] && return_exe && return_exe[0]) {
        return execl(bin, bin, "--topic", topic, "--return", return_exe, (char *)NULL);
    }
    if (topic && topic[0]) {
        return execl(bin, bin, "--topic", topic, (char *)NULL);
    }
    return execl(bin, bin, (char *)NULL);
}
