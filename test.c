// Self-check for ps_core.h: cc -O2 test.c -lm -o test && ./test
#include <stdio.h>
#include <assert.h>
#include "ps_core.h"

static double rms(const float *a, const float *b, int n) {
    double s = 0; for (int i = 0; i < n; i++) for (int c = 0; c < 3; c++) { double d = a[i*4+c] - b[i*4+c]; s += d*d; }
    return sqrt(s / (n * 3.0));
}
static void dump(const char *name, const float *p, int w, int h) {
    FILE *f = fopen(name, "wb"); fprintf(f, "P6 %d %d 255\n", w, h);
    for (int i = 0; i < w*h; i++) for (int c = 0; c < 3; c++) { float v = p[i*4+c]; fputc(v < 0 ? 0 : v > 1 ? 255 : (int)(v*255+.5f), f); }
    fclose(f);
}
int main(void) {
    int w = 700, h = 500, n = w*h;
    float *clean = malloc(n*16), *dirty = malloc(n*16), *out = malloc(n*16);
    srand(1);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        float *p = clean + (y*w+x)*4;
        double g = 0.25 + 0.4 * x / w + 0.15 * sin(y / 60.0);                   // smooth shading
        if ((x-250)*(x-250) + (y-220)*(y-220) < 120*120) g += 0.2;              // hard-edged disc
        if (x > 480 && x < 620 && y > 100 && y < 380) g -= 0.15;                // hard-edged box
        g += 0.03 * (rand() / (double)RAND_MAX - 0.5);                          // fine grain
        p[0] = g; p[1] = g * 0.9; p[2] = g * 0.8 + 0.05; p[3] = 1;
        // axis-aligned dot screen (5.3 px), a harmonic, and a 30-degree line screen (7 px)
        double u = (x + y) / 5.3, v = (x - y) / 5.3;
        double ht = 0.12 * cos(2*PS_PI*u) * cos(2*PS_PI*v) + 0.04 * cos(4*PS_PI*u)
                  + 0.08 * cos(2*PS_PI*(x*0.866 + y*0.5)/7.0);
        float *q = dirty + (y*w+x)*4;
        for (int c = 0; c < 3; c++) q[c] = p[c] + ht;
        q[3] = 1;
    }
    double before = rms(dirty, clean, n);
    memcpy(out, dirty, n*16); assert(ps_suppress(out, w, h, 4) == 0);
    double after = rms(out, clean, n);
    dump("dirty.ppm", dirty, w, h); dump("fixed.ppm", out, w, h);
    memcpy(out, clean, n*16); assert(ps_suppress(out, w, h, 4) == 0);
    double harm = rms(out, clean, n);
    dump("clean_processed.ppm", out, w, h);
    printf("pattern error before %.4f, after %.4f; change to a pattern-free image %.4f\n", before, after, harm);
    fflush(stdout); assert(after < before / 5);   // pattern mostly gone
    assert(harm < 0.01);          // clean image left nearly alone
    for (int i = 0; i < n; i++) assert(out[i*4+3] == 1); // alpha untouched
    puts("ok");
    return 0;
}
