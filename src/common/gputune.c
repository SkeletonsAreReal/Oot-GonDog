#include "o2n/gputune.h"

#include <string.h>

#define BLOCK (4u * O2N_GPU_TUNE_TURN)

static bool turn_on(uint32_t at)
{
    const uint32_t q = at % BLOCK / O2N_GPU_TUNE_TURN;
    return q == 0 || q == 3;
}

static void decide(O2nGpuTune *t)
{
    uint64_t s[2] = {0, 0};
    uint32_t c[2] = {0, 0}, better = 0, worse = 0;
    for (uint32_t b = 0; b < O2N_GPU_TUNE_BLOCKS; b++) {
        if (!t->cnt[b][0] || !t->cnt[b][1]) {
            return; /* loads: nothing is known */
        }
        const uint64_t off = t->sum[b][0] / t->cnt[b][0], on = t->sum[b][1] / t->cnt[b][1];
        better += on < off;
        worse += on > off;
        for (uint32_t i = 0; i < 2; i++) {
            s[i] += t->sum[b][i];
            c[i] += t->cnt[b][i];
        }
    }
    const uint32_t off = (uint32_t)(s[0] / c[0]), on = (uint32_t)(s[1] / c[1]), bit = 1u << t->k;
    const uint32_t before = t->want;
    if (better == O2N_GPU_TUNE_BLOCKS && off - on > off / 100u) {
        t->want |= bit;
    } else if (worse == O2N_GPU_TUNE_BLOCKS && on - off > off / 100u) {
        t->want &= ~bit;
    }
    t->changed = t->want != before;
    t->last = t->k;
    t->last_us[0] = off;
    t->last_us[1] = on;
    t->done++;
}

uint32_t o2n_gpu_tune(O2nGpuTune *t, uint32_t gpu_us)
{
    const bool counts = gpu_us >= O2N_GPU_TUNE_MIN_US && gpu_us < O2N_GPU_TUNE_MAX_US;
    if (!t->n) {
        return 0;
    }
    if (t->rest) {
        t->rest -= counts;
        return t->want;
    }
    if (t->at % O2N_GPU_TUNE_TURN >= O2N_GPU_TUNE_LAG && counts) {
        const uint32_t b = t->at / BLOCK, on = turn_on(t->at);
        t->sum[b][on] += gpu_us;
        t->cnt[b][on]++;
    }
    if (++t->at == BLOCK * O2N_GPU_TUNE_BLOCKS) {
        decide(t);
        t->at = 0;
        memset(t->sum, 0, sizeof(t->sum));
        memset(t->cnt, 0, sizeof(t->cnt));
        if (++t->k == t->n) {
            t->k = 0;
            t->rest = O2N_GPU_TUNE_REST;
            return t->want;
        }
    }
    const uint32_t bit = 1u << t->k;
    return turn_on(t->at) ? t->want | bit : t->want & ~bit;
}
