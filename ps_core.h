// Pattern Suppressor core: FFT-domain suppression of periodic patterns (halftone
// screens, paper/canvas texture, moire). Plain C, no dependencies.
// Automatic version of the Photoshop "Pattern Suppressor" action workflow:
// pad -> FFT -> clamp spectral peaks to the local background -> Nyquist rolloff -> inverse FFT.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#define PS_PI 3.14159265358979323846

// shortcut: plain radix-2 FFT, single-threaded (~10-20 s on a 24 MP layer);
// swap for Accelerate vDSP_fft2d_zip if that is too slow.
static void ps_fft(float *re, float *im, int n, const float *wr, const float *wi) {
    for (int i = 1, j = 0; i < n; i++) {
        int bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) { float t = re[i]; re[i] = re[j]; re[j] = t; t = im[i]; im[i] = im[j]; im[j] = t; }
    }
    for (int len = 2; len <= n; len <<= 1) {
        int half = len / 2, step = n / len;
        for (int i = 0; i < n; i += len)
            for (int k = 0; k < half; k++) {
                float cr = wr[k * step], ci = wi[k * step];
                float xr = re[i + k + half], xi = im[i + k + half];
                float tr = xr * cr - xi * ci, ti = xr * ci + xi * cr;
                re[i + k + half] = re[i + k] - tr; im[i + k + half] = im[i + k] - ti;
                re[i + k] += tr; im[i + k] += ti;
            }
    }
}

static int ps_fft2d(float *re, float *im, int W, int H, int inverse) {
    int N = W > H ? W : H;
    float *wr = malloc(sizeof(float) * N * 2), *col = malloc(sizeof(float) * H * 2);
    if (!wr || !col) { free(wr); free(col); return -1; }
    float *wi = wr + N, *cim = col + H;
    for (int pass = 0; pass < 2; pass++) {
        int n = pass ? H : W;
        for (int k = 0; k < n / 2; k++) {
            wr[k] = (float)cos(2 * PS_PI * k / n);
            wi[k] = (float)sin(2 * PS_PI * k / n) * (inverse ? 1 : -1);
        }
        if (!pass) {
            for (int y = 0; y < H; y++) ps_fft(re + (size_t)y * W, im + (size_t)y * W, W, wr, wi);
        } else {
            for (int x = 0; x < W; x++) {
                for (int y = 0; y < H; y++) { col[y] = re[(size_t)y * W + x]; cim[y] = im[(size_t)y * W + x]; }
                ps_fft(col, cim, H, wr, wi);
                for (int y = 0; y < H; y++) { re[(size_t)y * W + x] = col[y]; im[(size_t)y * W + x] = cim[y]; }
            }
        }
    }
    free(wr); free(col);
    return 0;
}

// Wrap-around box blur, half-widths rx/ry. src may equal dst; tmp is scratch.
static void ps_blur(const float *src, float *dst, float *tmp, int W, int H, int rx, int ry, double *acc) {
    for (int y = 0; y < H; y++) {
        const float *s = src + (size_t)y * W; float *t = tmp + (size_t)y * W;
        double sum = 0;
        for (int k = -rx; k <= rx; k++) sum += s[(k + W) % W];
        for (int x = 0; x < W; x++) {
            t[x] = (float)(sum / (2 * rx + 1));
            sum += s[(x + rx + 1) % W] - s[(x - rx + W) % W];
        }
    }
    memset(acc, 0, sizeof(double) * W);
    for (int k = -ry; k <= ry; k++) {
        const float *t = tmp + (size_t)((k + H) % H) * W;
        for (int x = 0; x < W; x++) acc[x] += t[x];
    }
    for (int y = 0; y < H; y++) {
        float *d = dst + (size_t)y * W;
        const float *add = tmp + (size_t)((y + ry + 1) % H) * W, *sub = tmp + (size_t)((y - ry + H) % H) * W;
        for (int x = 0; x < W; x++) { d[x] = (float)(acc[x] / (2 * ry + 1)); acc[x] += add[x] - sub[x]; }
    }
}

// Background of one spectrum line (stride apart), for the two axes: they carry the image's
// own horizontal/vertical edges as a ridge, so a peak there must be judged along the line.
static void ps_line_background(const float *L, float *B, int n, size_t stride, int r, float logT, float *a, float *b) {
    for (int i = 0; i < n; i++) a[i] = L[i * stride];
    for (int pass = 0; pass < 2; pass++) {
        double sum = 0;
        for (int k = -r; k <= r; k++) sum += a[(k + n) % n];
        for (int i = 0; i < n; i++) { b[i] = (float)(sum / (2 * r + 1)); sum += a[(i + r + 1) % n] - a[(i - r + n) % n]; }
        if (!pass) for (int i = 0; i < n; i++) if (a[i] > b[i] + logT) a[i] = b[i] + logT;
    }
    for (int i = 0; i < n; i++) B[i * stride] = b[i];
}

static int ps_pow2(int n) { int p = 1; while (p < n) p <<= 1; return p; }

// Mirror index into [0,n).
static int ps_mirror(int i, int n) {
    int m = ((i % (2 * n)) + 2 * n) % (2 * n);
    return m < n ? m : 2 * n - 1 - m;
}

// Suppress periodic patterns in channels 0..2 of an interleaved float RGBA buffer, in place.
// threshold: how many times brighter than its surroundings a frequency must be to count
// as "pattern" (4 = normal, 2.5 = aggressive). Returns 0, or -1 if out of memory.
static int ps_suppress(float *rgba, int w, int h, float threshold) {
    const int PAD = 16; // minimum mirrored border per side, hides edge artefacts
    int W = ps_pow2(w + 2 * PAD), H = ps_pow2(h + 2 * PAD), ox = (W - w) / 2, oy = (H - h) / 2;
    size_t N = (size_t)W * H;
    float *re = malloc(N * sizeof(float)), *im = malloc(N * sizeof(float));
    float *L = malloc(N * sizeof(float)), *B = malloc(N * sizeof(float)), *T = malloc(N * sizeof(float));
    unsigned char *mark = malloc(N), *mtmp = malloc(N);
    double *acc = malloc(sizeof(double) * W);
    float *wx = malloc(sizeof(float) * W), *wy = malloc(sizeof(float) * H);
    float *line = malloc(sizeof(float) * 2 * (W > H ? W : H));
    int rc = -1;
    if (!re || !im || !L || !B || !T || !mark || !mtmp || !acc || !wx || !wy || !line) goto done;

    // Border weights: 1 inside the image, fading to 0 where the buffer wraps around.
    for (int x = 0; x < W; x++) {
        int d = x < ox ? ox - x : x - (ox + w - 1), side = x < ox ? ox : W - w - ox;
        wx[x] = d <= 0 ? 1 : (float)(0.5 * (1 + cos(PS_PI * d / side)));
    }
    for (int y = 0; y < H; y++) {
        int d = y < oy ? oy - y : y - (oy + h - 1), side = y < oy ? oy : H - h - oy;
        wy[y] = d <= 0 ? 1 : (float)(0.5 * (1 + cos(PS_PI * d / side)));
    }

    float logT = logf(threshold);
    int rx = W / 100 < 3 ? 3 : W / 100, ry = H / 100 < 3 ? 3 : H / 100; // background window

    for (int c = 0; c < 3; c++) {
        double mean = 0;
        for (size_t i = 0; i < (size_t)w * h; i++) mean += rgba[i * 4 + c];
        mean /= (double)w * h;
        for (int y = 0; y < H; y++) {
            const float *row = rgba + (size_t)ps_mirror(y - oy, h) * w * 4 + c;
            for (int x = 0; x < W; x++)
                re[(size_t)y * W + x] = (float)(mean + (row[ps_mirror(x - ox, w) * 4] - mean) * wx[x] * wy[y]);
        }
        memset(im, 0, N * sizeof(float));
        if (ps_fft2d(re, im, W, H, 0)) goto done;

        // Log amplitude, and its smooth local background (second pass ignores the peaks).
        for (size_t i = 0; i < N; i++) L[i] = 0.5f * logf(re[i] * re[i] + im[i] * im[i] + 1e-30f);
        ps_blur(L, B, T, W, H, rx, ry, acc);
        for (size_t i = 0; i < N; i++) if (L[i] < B[i] + logT) B[i] = L[i]; else B[i] += logT;
        ps_blur(B, B, T, W, H, rx, ry, acc);

        for (int k = -2; k <= 2; k++) {
            size_t row = (size_t)((k + H) % H) * W, col = (size_t)((k + W) % W);
            ps_line_background(L + row, B + row, W, 1, 4 * rx, logT, line, line + W);
            ps_line_background(L + col, B + col, H, W, 4 * ry, logT, line, line + H);
        }

        // Mark peaks. Never touch the low frequencies (the centre of "the star"): that is the image itself.
        for (int y = 0; y < H; y++) {
            int ky = y < H / 2 ? y : y - H;
            for (int x = 0; x < W; x++) {
                int kx = x < W / 2 ? x : x - W;
                double fx = (double)kx / W, fy = (double)ky / H;
                size_t i = (size_t)y * W + x;
                mark[i] = fx * fx + fy * fy > 0.03 * 0.03 && L[i] - B[i] > logT;
            }
        }
        // Grow marks by one bin to catch the skirts of each peak.
        for (int y = 0; y < H; y++) {
            const unsigned char *m = mark + (size_t)y * W; unsigned char *t = mtmp + (size_t)y * W;
            for (int x = 0; x < W; x++) t[x] = m[x] | m[(x + 1) % W] | m[(x + W - 1) % W];
        }
        for (int y = 0; y < H; y++) {
            const unsigned char *a = mtmp + (size_t)y * W, *b = mtmp + (size_t)((y + 1) % H) * W, *d = mtmp + (size_t)((y + H - 1) % H) * W;
            int ky = y < H / 2 ? y : y - H;
            for (int x = 0; x < W; x++) {
                int kx = x < W / 2 ? x : x - W;
                size_t i = (size_t)y * W + x;
                float g = 1;
                if ((a[x] | b[x] | d[x]) && L[i] > B[i]) g = expf(B[i] - L[i]); // clamp peak to background
                // Nyquist filter: fade the top quarter of the frequency range down to 50 %.
                double r = 2 * sqrt((double)kx * kx / ((double)W * W) + (double)ky * ky / ((double)H * H));
                if (r > 0.75) g *= r >= 1 ? 0.5f : (float)(0.75 + 0.25 * cos(PS_PI * (r - 0.75) / 0.25));
                re[i] *= g; im[i] *= g;
            }
        }

        if (ps_fft2d(re, im, W, H, 1)) goto done;
        float scale = 1.0f / (float)N;
        for (int y = 0; y < h; y++)
            for (int x = 0; x < w; x++)
                rgba[((size_t)y * w + x) * 4 + c] = re[(size_t)(y + oy) * W + x + ox] * scale;
    }
    rc = 0;
done:
    free(re); free(im); free(L); free(B); free(T); free(mark); free(mtmp); free(acc); free(wx); free(wy); free(line);
    return rc;
}
