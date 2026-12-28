/*
 * Frame generation (frame_generation in game.ini), NVN service thread.
 *
 * For a game that takes two refreshes or more for a frame: at each present
 * a picture halfway between the frame before and this one is made and shown
 * first, this one after it (nvn_dk.c present). The menu's stronger profiles
 * (o2n/fpsblock.h O2nFgProfile) make two or three, for a picture a refresh. Nothing of the game is asked
 * for: the motion comes from the two pictures themselves.
 *
 *   fgdown  three smaller pictures of the frame (320x180, 160x90, 80x45)
 *   fgflow  the motion of each block, coarse to fine (40x23, 80x45, 160x90)
 *   fgwarp  the halfway picture, the size of the window texture
 *
 * What is shown, made or the game's own, is a copy here (two frames of them)
 * and goes to the display from this queue once the GPU is done with it
 * (nvn_dk.c fs_step). Sent with the frame, before the GPU had drawn it, all
 * of a frame's pictures came due at once.
 *
 * The passes are compute work on a queue of their own, as the present
 * upscalers' (nvn_upscale.c), so nothing the game's queue has bound changes.
 * The older picture is the window texture the game presented before: the
 * game's queue waits for these passes, so no later work has drawn over it.
 *
 * It costs lag: a frame is shown one part of its time later. And it adds no
 * frame to the game, which runs and reads the buttons as often as before.
 */

#include <switch.h>

#include <deko3d.h>
#include <string.h>

#include "nvn_priv.h"
#include "o2n/fpsblock.h"
#include "o2n/gfx.h"
#include "o2n/log.h"

#include "fgdown_csh_dksh.h"
#include "fgflow_csh_dksh.h"
#include "fgwarp_csh_dksh.h"

#define FG_LEVELS 3u
static const uint32_t k_level[FG_LEVELS][2] = {{320, 180}, {160, 90}, {80, 45}};
/* The flow pass l reads the pictures of level l; its result's blocks are two
   texels of them. */
static const uint32_t k_flow[FG_LEVELS][2] = {{160, 90}, {80, 45}, {40, 23}};
#define FG_SMOOTH 0.08f

enum { FG_SH_DOWN, FG_SH_FLOW, FG_SH_WARP, FG_SH_COUNT };
#define FG_PASSES (FG_LEVELS + FG_LEVELS + O2N_FG_SHOWN)

/* Image descriptors: for sampling, then the same for stores. */
enum {
    FG_D_NEW,
    FG_D_OLD,
    FG_D_SMALL,                              /* [2][FG_LEVELS] */
    FG_D_FLOW = FG_D_SMALL + 2 * FG_LEVELS,  /* [FG_LEVELS] */
    FG_D_OUT = FG_D_FLOW + FG_LEVELS,
    FG_D_N = FG_D_OUT + O2N_FG_SHOWN,
};
#define FG_SLICES 4u
#define FG_SLICE 0x4000u
#define FG_O_CMD 0x0u
#define FG_CMD_SIZE 0x3000u
#define FG_O_UBO 0x3000u /* FG_PASSES, 0x100 apart */
#define FG_O_DESC 0x3A00u
#define FG_O_SAMP 0x3E00u
#define FG_O_TS 0x3E40u
_Static_assert(FG_O_UBO + FG_PASSES * 0x100u <= FG_O_DESC, "slice layout");
_Static_assert(FG_O_DESC + 2u * FG_D_N * 0x20u <= FG_O_SAMP, "slice layout");
/* The lists that copy a picture to the display's image. */
#define FG_SENDS 12u
#define FG_SEND_SIZE 0x1000u
#define FG_DATA_SIZE (FG_SLICES * FG_SLICE + FG_SENDS * FG_SEND_SIZE)
_Static_assert(FG_DATA_SIZE % DK_MEMBLOCK_ALIGNMENT == 0, "data block size");

static struct {
    bool tried, ready;
    DkMemBlock code, data, mem;
    DkShader sh[FG_SH_COUNT];
    DkQueue q;
    DkCmdBuf cb;
    DkImage small[2][FG_LEVELS], flow[FG_LEVELS], out[O2N_FG_SETS][O2N_FG_SHOWN];
    DkCmdBuf send;
    DkFence sfence[FG_SENDS];
    bool sarmed[FG_SENDS];
    uint32_t sat;
    uint32_t w, h;
    uint32_t cur;   /* which of small[] the last frame has */
    bool have_last; /* small[cur] is the last frame's */
    bool other;     /* the pictures are not of the frame's size */
    uint32_t wait;  /* frames until the pictures are tried again */
    DkFence fence[FG_SLICES];
    bool armed[FG_SLICES], timed[FG_SLICES];
    uint32_t slice, pass;
    uint64_t made, w_made, w_only, w_ticks;
    uint32_t w_timed;
} g_fg;

static uint32_t fg_align(uint32_t v, uint32_t a)
{
    return (v + a - 1) & ~(a - 1);
}

static uint8_t *fg_cpu(uint32_t off)
{
    return (uint8_t *)dkMemBlockGetCpuAddr(g_fg.data) + off;
}

static DkGpuAddr fg_gpu(uint32_t off)
{
    return dkMemBlockGetGpuAddr(g_fg.data) + off;
}

static bool fg_layout(uint32_t w, uint32_t h, DkImageFormat f, uint32_t flags, DkImageLayout *l)
{
    DkImageLayoutMaker lm;
    dkImageLayoutMakerDefaults(&lm, g_nvn.dev);
    lm.flags = flags;
    lm.format = f;
    lm.dimensions[0] = w;
    lm.dimensions[1] = h;
    uint32_t e0 = o2n_nvn_dk_errors();
    dkImageLayoutInitialize(l, &lm);
    return o2n_nvn_dk_errors() == e0;
}

/* Every image, in one block. */
static bool fg_images(uint32_t w, uint32_t h)
{
    DkImageLayout l[2 * FG_LEVELS + 1];
    uint32_t off[2 * FG_LEVELS + 1], off2[FG_LEVELS], offo[O2N_FG_SETS * O2N_FG_SHOWN], at = 0;
    for (uint32_t i = 0; i < 2 * FG_LEVELS + 1; i++) {
        bool small = i < FG_LEVELS, flow = !small && i < 2 * FG_LEVELS;
        const uint32_t *s = small ? k_level[i] : flow ? k_flow[i - FG_LEVELS] : NULL;
        if (!fg_layout(s ? s[0] : w, s ? s[1] : h,
                       flow ? DkImageFormat_RGBA16_Float : DkImageFormat_RGBA8_Unorm,
                       DkImageFlags_UsageLoadStore | (s ? 0u : (uint32_t)DkImageFlags_Usage2DEngine),
                       &l[i])) {
            return false;
        }
        uint32_t a = dkImageLayoutGetAlignment(&l[i]), n = (uint32_t)dkImageLayoutGetSize(&l[i]);
        off[i] = fg_align(at, a);
        at = off[i] + n;
        if (small) {
            off2[i] = fg_align(at, a);
            at = off2[i] + n;
        }
        if (i == 2 * FG_LEVELS) {
            offo[0] = off[i];
            for (uint32_t j = 1; j < O2N_FG_SETS * O2N_FG_SHOWN; j++) {
                offo[j] = fg_align(at, a);
                at = offo[j] + n;
            }
        }
    }
    DkMemBlockMaker mm;
    dkMemBlockMakerDefaults(&mm, g_nvn.dev, fg_align(at, DK_MEMBLOCK_ALIGNMENT));
    mm.flags = DkMemBlockFlags_GpuCached | DkMemBlockFlags_Image;
    g_fg.mem = o2n_nvn_memblock(&mm);
    if (!g_fg.mem) {
        O2N_ERR("NVN: frame generation: no memory for its pictures (%u KiB)", at >> 10);
        return false;
    }
    for (uint32_t i = 0; i < FG_LEVELS; i++) {
        dkImageInitialize(&g_fg.small[0][i], &l[i], g_fg.mem, off[i]);
        dkImageInitialize(&g_fg.small[1][i], &l[i], g_fg.mem, off2[i]);
        dkImageInitialize(&g_fg.flow[i], &l[FG_LEVELS + i], g_fg.mem, off[FG_LEVELS + i]);
    }
    for (uint32_t j = 0; j < O2N_FG_SETS * O2N_FG_SHOWN; j++) {
        dkImageInitialize(&g_fg.out[j / O2N_FG_SHOWN][j % O2N_FG_SHOWN], &l[2 * FG_LEVELS], g_fg.mem, offo[j]);
    }
    g_fg.w = w;
    g_fg.h = h;
    O2N_INFO("NVN: frame generation: on for %ux%u pictures, %u KiB of images", w, h, at >> 10);
    return true;
}

void o2n_fg_drop(void)
{
    g_fg.have_last = false;
    if (!g_fg.mem) {
        return;
    }
    dkQueueWaitIdle(g_fg.q);
    dkMemBlockDestroy(g_fg.mem);
    g_fg.mem = NULL;
    O2N_INFO("NVN: frame generation: its pictures' memory given back");
}

void o2n_fg_tidy(void)
{
    if (g_fg.other) {
        g_fg.other = false;
        o2n_fg_drop();
    }
}

static bool fg_setup(uint32_t w, uint32_t h)
{
    const struct {
        const uint8_t *data;
        uint32_t size;
    } k_mods[FG_SH_COUNT] = {
        {fgdown_csh_dksh, fgdown_csh_dksh_size},
        {fgflow_csh_dksh, fgflow_csh_dksh_size},
        {fgwarp_csh_dksh, fgwarp_csh_dksh_size},
    };
    uint32_t ctl[FG_SH_COUNT], csz[FG_SH_COUNT], off[FG_SH_COUNT], total = 0;
    for (uint32_t i = 0; i < FG_SH_COUNT; i++) {
        uint32_t m[4];
        memcpy(m, k_mods[i].data, sizeof(m));
        if (m[0] != 0x48534B44u || (uint64_t)m[2] + m[3] > k_mods[i].size || !m[3]) {
            O2N_ERR("NVN: frame generation: built-in shader %u is not a DKSH module", i);
            return false;
        }
        ctl[i] = m[2];
        csz[i] = m[3];
        off[i] = total;
        total = fg_align(total + m[3], DK_SHADER_CODE_ALIGNMENT);
    }
    DkMemBlockMaker mm;
    dkMemBlockMakerDefaults(&mm, g_nvn.dev,
                            fg_align(total + DK_SHADER_CODE_UNUSABLE_SIZE, DK_MEMBLOCK_ALIGNMENT));
    mm.flags = DkMemBlockFlags_CpuUncached | DkMemBlockFlags_GpuCached | DkMemBlockFlags_Code;
    g_fg.code = o2n_nvn_memblock(&mm);
    dkMemBlockMakerDefaults(&mm, g_nvn.dev, FG_DATA_SIZE);
    g_fg.data = o2n_nvn_memblock(&mm);
    if (!g_fg.code || !g_fg.data) {
        O2N_ERR("NVN: frame generation: no memory for its code or data");
        return false;
    }
    uint32_t e0 = o2n_nvn_dk_errors();
    for (uint32_t i = 0; i < FG_SH_COUNT; i++) {
        memcpy((uint8_t *)dkMemBlockGetCpuAddr(g_fg.code) + off[i], k_mods[i].data + ctl[i],
               csz[i]);
        DkShaderMaker sm;
        dkShaderMakerDefaults(&sm, g_fg.code, off[i]);
        sm.control = k_mods[i].data;
        dkShaderInitialize(&g_fg.sh[i], &sm);
        if (o2n_nvn_dk_errors() != e0 || !dkShaderIsValid(&g_fg.sh[i])) {
            O2N_ERR("NVN: frame generation: deko3d refused built-in shader %u", i);
            return false;
        }
    }
    memset(dkMemBlockGetCpuAddr(g_fg.data), 0, FG_DATA_SIZE);
    DkQueueMaker qm;
    dkQueueMakerDefaults(&qm, g_nvn.dev);
    /* Graphics for the copies; ahead of the game's next frame, whose work is
       under way when this frame's pictures are due. */
    qm.flags = DkQueueFlags_Graphics | DkQueueFlags_Compute | DkQueueFlags_HighPrio |
               DkQueueFlags_DisableZcull;
    qm.perWarpScratchMemorySize = 8u * DK_PER_WARP_SCRATCH_MEM_ALIGNMENT;
    g_fg.q = dkQueueCreate(&qm);
    DkCmdBufMaker cbm;
    dkCmdBufMakerDefaults(&cbm, g_nvn.dev);
    g_fg.cb = g_fg.q ? dkCmdBufCreate(&cbm) : NULL;
    g_fg.send = g_fg.q ? dkCmdBufCreate(&cbm) : NULL;
    if (!g_fg.cb || !g_fg.send || o2n_nvn_dk_errors() != e0) {
        O2N_ERR("NVN: frame generation: queue or command buffer: failed");
        return false;
    }
    g_fg.w = w;
    g_fg.h = h;
    return true;
}

/* The pictures of w x h, made when they are first needed. Without memory for
   them the frame is shown as it is and they are tried again FG_AGAIN frames
   later. */
#define FG_AGAIN 60u
static bool fg_room(uint32_t w, uint32_t h)
{
    if (g_fg.mem) {
        /* Another size: the old ones may still be on their way to the display;
           the caller sends those, then o2n_fg_tidy drops them. */
        g_fg.other = g_fg.w != w || g_fg.h != h;
        return !g_fg.other;
    }
    if (g_fg.wait) {
        g_fg.wait--;
        return false;
    }
    if (!fg_images(w, h)) {
        g_fg.wait = FG_AGAIN;
        return false;
    }
    return true;
}

/* One pass: shader sh from the textures t (n of them) onto image dst of
   w x h texels, after everything before it. */
static void fg_pass(uint32_t s, uint32_t sh, const O2nFgProfile *p, const uint32_t *t, uint32_t n,
                    uint32_t dst, uint32_t w, uint32_t h, float m0, float m1, float m2, float m3)
{
    DkCmdBuf cb = g_fg.cb;
    uint32_t uo = s * FG_SLICE + FG_O_UBO + g_fg.pass++ * 0x100u;
    float u[8] = {(float)w, (float)h, 1.0f / (float)w, 1.0f / (float)h, m0, m1, m2, m3};
    const int32_t ends[4] = {7, 4, 5, (int32_t)p->steps}; /* fgflow's loops */
    const float look[4] = {p->soft > 0.0f ? 0.02f : 0.06f, p->soft > 0.0f ? 0.03f : 0.12f, p->soft, 0};
    memcpy(fg_cpu(uo), u, sizeof(u));
    memcpy(fg_cpu(uo + sizeof(u)), ends, sizeof(ends));
    memcpy(fg_cpu(uo + sizeof(u) + sizeof(ends)), look, sizeof(look));
    const DkShader *one = &g_fg.sh[sh];
    dkCmdBufBindShaders(cb, DkStageFlag_Compute, &one, 1);
    dkCmdBufBindUniformBuffer(cb, DkStage_Compute, 0, fg_gpu(uo), 0x100);
    DkResHandle th[3];
    for (uint32_t i = 0; i < n; i++) {
        th[i] = dkMakeTextureHandle(t[i], 0);
    }
    dkCmdBufBindTextures(cb, DkStage_Compute, 0, th, n);
    dkCmdBufBindImage(cb, DkStage_Compute, 0, dkMakeImageHandle(FG_D_N + dst));
    dkCmdBufDispatchCompute(cb, (w + 7) / 8, (h + 7) / 8, 1);
    if (sh != FG_SH_WARP) { /* the made pictures read nothing of each other's */
        dkCmdBufBarrier(cb, DkBarrier_Full, DkInvalidateFlags_Image);
    }
}

static void fg_desc(uint32_t s, uint32_t k, const DkImage *img, uint32_t nvn_format, bool store)
{
    DkImageDescriptor *d = (DkImageDescriptor *)fg_cpu(s * FG_SLICE + FG_O_DESC);
    DkImageView v;
    dkImageViewDefaults(&v, img);
    v.format = nvn_window_raw_format(nvn_format);
    dkImageDescriptorInitialize(&d[k], &v, false, false);
    if (store) {
        dkImageDescriptorInitialize(&d[FG_D_N + k], &v, true, false);
    }
}

static uint32_t fg_take(void)
{
    uint32_t s = g_fg.slice;
    if (g_fg.armed[s]) {
        dkFenceWait(&g_fg.fence[s], -1);
        g_fg.armed[s] = false;
        const volatile uint64_t *ts = (const volatile uint64_t *)fg_cpu(s * FG_SLICE + FG_O_TS);
        if (g_fg.timed[s] && ts[1] && ts[3] > ts[1]) {
            g_fg.w_ticks += ts[3] - ts[1];
            g_fg.w_timed++;
        }
    }
    g_fg.slice = (s + 1) % FG_SLICES;
    dkCmdBufClear(g_fg.cb);
    dkCmdBufAddMemory(g_fg.cb, g_fg.data, s * FG_SLICE + FG_O_CMD, FG_CMD_SIZE);
    return s;
}

void o2n_fg_failed(void)
{
    g_fg.tried = true;
    g_fg.ready = false;
}

void o2n_fg_forget(void)
{
    g_fg.have_last = false;
}

bool o2n_fg_prepare(uint32_t w, uint32_t h)
{
#ifdef O2N_UAM_PATCHED
    if (!g_fg.tried) {
        g_fg.tried = true;
        g_fg.ready = fg_setup(w, h);
    }
#endif
    return g_fg.ready;
}

bool o2n_fg_frame(const DkFence *before, const DkImage *now, const DkImage *last,
                  uint32_t nvn_format, uint32_t w, uint32_t h, const O2nFgProfile *p,
                  const float *at, uint32_t n_at, uint32_t set, DkFence *done,
                  const DkImage **out, bool *made)
{
    *out = g_fg.out[set]; /* the array; its images may be made below */
    *made = false;
    n_at = n_at < O2N_FG_SHOWN ? n_at : O2N_FG_SHOWN;
#ifndef O2N_UAM_PATCHED
    if (!g_fg.tried) {
        g_fg.tried = true;
        O2N_ERR("NVN: frame generation: this runtime was built without Ounce2NX's uam (make "
                "shader-tools); it stays off");
    }
#endif
    if (!g_fg.tried) {
        g_fg.tried = true;
        g_fg.ready = fg_setup(w, h);
    }
    if (!g_fg.ready || !fg_room(w, h)) {
        g_fg.have_last = false;
        return false;
    }
    bool make = last && g_fg.have_last && n_at;
    uint32_t s = fg_take();
    uint32_t o = g_fg.cur, n = o ^ 1u;
    DkCmdBuf cb = g_fg.cb;
    fg_desc(s, FG_D_NEW, now, nvn_format, false);
    fg_desc(s, FG_D_OLD, last ? last : now, nvn_format, false);
    for (uint32_t i = 0; i < FG_LEVELS; i++) {
        fg_desc(s, FG_D_SMALL + i, &g_fg.small[0][i], 0, true);
        fg_desc(s, FG_D_SMALL + FG_LEVELS + i, &g_fg.small[1][i], 0, true);
        fg_desc(s, FG_D_FLOW + i, &g_fg.flow[i], 0, true);
    }
    for (uint32_t j = 0; j < O2N_FG_SHOWN; j++) {
        fg_desc(s, FG_D_OUT + j, &g_fg.out[set][j], 0, true);
    }
    DkSampler smp;
    dkSamplerDefaults(&smp);
    smp.minFilter = smp.magFilter = DkFilter_Linear;
    smp.wrapMode[0] = smp.wrapMode[1] = smp.wrapMode[2] = DkWrapMode_ClampToEdge;
    dkSamplerDescriptorInitialize((DkSamplerDescriptor *)fg_cpu(s * FG_SLICE + FG_O_SAMP), &smp);
    volatile uint64_t *ts = (volatile uint64_t *)fg_cpu(s * FG_SLICE + FG_O_TS);
    ts[0] = ts[1] = ts[2] = ts[3] = 0;

    dkCmdBufWaitFence(cb, (DkFence *)before);
    dkCmdBufReportCounter(cb, DkCounter_Timestamp, fg_gpu(s * FG_SLICE + FG_O_TS));
    dkCmdBufBarrier(cb, DkBarrier_Full,
                    DkInvalidateFlags_Image | DkInvalidateFlags_Descriptors |
                        DkInvalidateFlags_L2Cache);
    dkCmdBufBindImageDescriptorSet(cb, fg_gpu(s * FG_SLICE + FG_O_DESC), 2u * FG_D_N);
    dkCmdBufBindSamplerDescriptorSet(cb, fg_gpu(s * FG_SLICE + FG_O_SAMP), 1);
    g_fg.pass = 0;
    const uint32_t sn = FG_D_SMALL + n * FG_LEVELS, so = FG_D_SMALL + o * FG_LEVELS;
    for (uint32_t i = 0; i < FG_LEVELS; i++) {
        uint32_t t = i ? sn + i - 1 : (uint32_t)FG_D_NEW;
        fg_pass(s, FG_SH_DOWN, p, &t, 1, sn + i, k_level[i][0], k_level[i][1], 0, 0, 0, 0);
    }
    if (make) {
        for (uint32_t i = FG_LEVELS; i-- > p->last;) {
            /* The first pass reads no level before it: it gets the next one's
               image, which it does not write. */
            bool first = i == FG_LEVELS - 1;
            uint32_t t[3] = {so + i, sn + i, FG_D_FLOW + (first ? i - 1 : i + 1)};
            fg_pass(s, FG_SH_FLOW, p, t, 3, FG_D_FLOW + i, k_flow[i][0], k_flow[i][1],
                    1.0f / (float)k_level[i][0], 1.0f / (float)k_level[i][1], first ? 1.0f : 0.0f,
                    FG_SMOOTH);
        }
        uint32_t t[3] = {FG_D_OLD, FG_D_NEW, FG_D_FLOW + p->last};
        for (uint32_t j = 0; j < n_at; j++) {
            fg_pass(s, FG_SH_WARP, p, t, 3, FG_D_OUT + j, w, h, 1.0f / (float)k_flow[p->last][0],
                    1.0f / (float)k_flow[p->last][1], at[j], 0);
        }
    }
    if (!make) { /* the frame itself is shown */
        DkImageView from, to;
        dkImageViewDefaults(&from, now);
        from.format = nvn_window_raw_format(nvn_format);
        dkImageViewDefaults(&to, &g_fg.out[set][0]);
        const DkImageRect all = {0, 0, 0, w, h, 1};
        dkCmdBufBlitImage(cb, &from, &all, &to, &all, DkBlitFlag_FilterNearest, 0);
    }
    dkCmdBufBarrier(cb, DkBarrier_Full, DkInvalidateFlags_Image | DkInvalidateFlags_L2Cache);
    dkCmdBufReportCounter(cb, DkCounter_Timestamp, fg_gpu(s * FG_SLICE + FG_O_TS + 16));
    dkCmdBufSignalFence(cb, done, true);
    dkCmdBufSignalFence(cb, &g_fg.fence[s], false);
    g_fg.armed[s] = true;
    g_fg.timed[s] = make;
    __atomic_thread_fence(__ATOMIC_SEQ_CST);
    dkQueueSubmitCommands(g_fg.q, dkCmdBufFinishList(cb));
    dkQueueFlush(g_fg.q);
    g_fg.cur = n;
    g_fg.have_last = true;
    if (make) {
        g_fg.made += n_at;
        g_fg.w_made += n_at;
        *made = true;
    } else {
        g_fg.w_only++;
    }
    return true;
}

void o2n_fg_send(DkSwapchain sc, const DkImage *images, uint32_t img_w, uint32_t img_h,
                 const DkImage *pic, const DkImageRect *sr, uint32_t w, uint32_t h, bool sharp)
{
    const uint32_t k = g_fg.sat;
    g_fg.sat = (k + 1u) % FG_SENDS;
    if (g_fg.sarmed[k]) {
        dkFenceWait(&g_fg.sfence[k], -1);
        g_fg.sarmed[k] = false;
    }
    DkCmdBuf cb = g_fg.send;
    const int img = dkQueueAcquireImage(g_fg.q, sc);
    const O2nUpRect src = {sr->x, sr->y, sr->width, sr->height}, dst = {0, 0, w, h};
    if (sharp && o2n_up_wants(O2N_UP_SHARP, src, dst, 0x38)) {
        static DkFence before, done;
        dkQueueSignalFence(g_fg.q, &before, true);
        dkQueueFlush(g_fg.q);
        if (o2n_up_present(O2N_UP_SHARP, &before, pic, 0x38, g_fg.w, g_fg.h, src, &images[img],
                           img_w, img_h, dst, &done)) {
            dkQueueWaitFence(g_fg.q, &done);
            dkQueuePresentImage(g_fg.q, sc, img);
            return;
        }
    }
    dkCmdBufClear(cb);
    dkCmdBufAddMemory(cb, g_fg.data, FG_SLICES * FG_SLICE + k * FG_SEND_SIZE, FG_SEND_SIZE);
    DkImageView from, to;
    dkImageViewDefaults(&from, pic);
    dkImageViewDefaults(&to, &images[img]);
    const DkImageRect dr = {0, 0, 0, w, h, 1};
    dkCmdBufBlitImage(cb, &from, sr, &to, &dr, DkBlitFlag_FilterLinear, 0);
    dkCmdBufSignalFence(cb, &g_fg.sfence[k], false);
    dkQueueSubmitCommands(g_fg.q, dkCmdBufFinishList(cb));
    dkQueuePresentImage(g_fg.q, sc, img);
    g_fg.sarmed[k] = true;
}

void o2n_fg_idle(void)
{
    if (g_fg.q) {
        dkQueueWaitIdle(g_fg.q);
    }
}

void o2n_fg_window_log(uint64_t frames)
{
    if (!frames || (!g_fg.w_made && !g_fg.w_only)) {
        return;
    }
    uint64_t us = g_fg.w_timed ? g_fg.w_ticks * 625u / 384u / 1000u / g_fg.w_timed : 0;
    O2N_INFO("frame pacing: frame generation: %lu pictures made for %lu frames, %lu.%02lu ms of "
             "GPU time a frame (%u measured); %lu frames without one; %lu made in all",
             (unsigned long)g_fg.w_made, (unsigned long)frames, (unsigned long)(us / 1000),
             (unsigned long)(us % 1000 / 10), g_fg.w_timed, (unsigned long)g_fg.w_only,
             (unsigned long)g_fg.made);
    g_fg.w_made = g_fg.w_only = g_fg.w_ticks = 0;
    g_fg.w_timed = 0;
}

void o2n_fg_fini(void)
{
    if (g_fg.q) {
        dkQueueWaitIdle(g_fg.q);
        dkQueueDestroy(g_fg.q);
    }
    if (g_fg.cb) {
        dkCmdBufDestroy(g_fg.cb);
    }
    if (g_fg.send) {
        dkCmdBufDestroy(g_fg.send);
    }
    DkMemBlock m[3] = {g_fg.mem, g_fg.data, g_fg.code};
    for (uint32_t i = 0; i < 3; i++) {
        if (m[i]) {
            dkMemBlockDestroy(m[i]);
        }
    }
    memset(&g_fg, 0, sizeof(g_fg));
}
