#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    float x, y, z;
} V;
static V v(float a, float b, float c) {
    V r = {a, b, c};
    return r;
}
static V add(V a, V b) {
    return v(a.x + b.x, a.y + b.y, a.z + b.z);
}
static V sub(V a, V b) {
    return v(a.x - b.x, a.y - b.y, a.z - b.z);
}
static V mul(V a, float s) {
    return v(a.x * s, a.y * s, a.z * s);
}
static V had(V a, V b) {
    return v(a.x * b.x, a.y * b.y, a.z * b.z);
}
static float dot(V a, V b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
static V cross(V a, V b) {
    return v(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
static V nrm(V a) {
    float l = sqrtf(dot(a, a));
    return l > 1e-12f ? mul(a, 1 / l) : v(0, 1, 0);
}
typedef struct {
    V p[3], n[3];
    float uv[6];
    int mat;
} Tri;
typedef struct {
    float base[3], metal, rough, emit, bump;
    int tex;
    float clear;
} Mat;
typedef struct {
    int w, h;
    unsigned char *d;
} Tex;
typedef struct {
    V lo, hi;
    int l, r, s, n;
} Node;
static Tri *T;
static int nt;
static Mat *M;
static int nm;
static Tex *X;
static int nx;
static Node *N;
static int nn;
static int *ix;
static V *cen;
static int W, H, SPP, EW, EH, transparent;
static float *env;
static V eye, fw, rt, up, sunD, sunC;
static float tanf_, sunR, aper, focus;
static float *out;
static float FK, FS, CL = 12;
static V FC;
static int ax_, dep;
static int cmp(const void *a, const void *b) {
    float x = ((float *)&cen[*(int *)a])[ax_], y = ((float *)&cen[*(int *)b])[ax_];
    return x < y ? -1 : x > y;
}
static int build(int s, int e) {
    int me = nn++;
    dep++;
    V lo = v(1e30f, 1e30f, 1e30f), hi = v(-1e30f, -1e30f, -1e30f);
    for (int i = s; i < e; i++)
        for (int k = 0; k < 3; k++) {
            V p = T[ix[i]].p[k];
            lo = v(fminf(lo.x, p.x), fminf(lo.y, p.y), fminf(lo.z, p.z));
            hi = v(fmaxf(hi.x, p.x), fmaxf(hi.y, p.y), fmaxf(hi.z, p.z));
        }
    N[me].lo = lo;
    N[me].hi = hi;
    N[me].n = 0;
    if (e - s <= 4) {
        N[me].s = s;
        N[me].n = e - s;
        dep--;
        return me;
    }
    V d = sub(hi, lo);
    ax_ = d.x > d.y ? (d.x > d.z ? 0 : 2) : (d.y > d.z ? 1 : 2);
    qsort(ix + s, e - s, 4, cmp);
    int n = e - s, best = s + n / 2;
    float bc = 1e30f;
    float *ar = malloc(4 * (n + 1));
    V a = v(1e30f, 1e30f, 1e30f), b = v(-1e30f, -1e30f, -1e30f);
    for (int i = n - 1; i >= 0; i--) {
        for (int k = 0; k < 3; k++) {
            V p = T[ix[s + i]].p[k];
            a = v(fminf(a.x, p.x), fminf(a.y, p.y), fminf(a.z, p.z));
            b = v(fmaxf(b.x, p.x), fmaxf(b.y, p.y), fmaxf(b.z, p.z));
        }
        V q = sub(b, a);
        ar[i] = (q.x * q.y + q.y * q.z + q.z * q.x) * (n - i);
    }
    a = v(1e30f, 1e30f, 1e30f);
    b = v(-1e30f, -1e30f, -1e30f);
    for (int i = 0; i < n - 1; i++) {
        for (int k = 0; k < 3; k++) {
            V p = T[ix[s + i]].p[k];
            a = v(fminf(a.x, p.x), fminf(a.y, p.y), fminf(a.z, p.z));
            b = v(fmaxf(b.x, p.x), fmaxf(b.y, p.y), fmaxf(b.z, p.z));
        }
        V q = sub(b, a);
        float c = (q.x * q.y + q.y * q.z + q.z * q.x) * (i + 1) + ar[i + 1];
        if (c < bc) {
            bc = c;
            best = s + i + 1;
        }
    }
    free(ar);
    if (dep > 36)
        best = s + n / 2;
    int l = build(s, best), r = build(best, e);
    N[me].l = l;
    N[me].r = r;
    dep--;
    return me;
}
static inline float box(const Node *n, V o, V id, float tm) {
    float a = (n->lo.x - o.x) * id.x, b = (n->hi.x - o.x) * id.x, t0 = fminf(a, b), t1 = fmaxf(a, b);
    a = (n->lo.y - o.y) * id.y;
    b = (n->hi.y - o.y) * id.y;
    t0 = fmaxf(t0, fminf(a, b));
    t1 = fminf(t1, fmaxf(a, b));
    a = (n->lo.z - o.z) * id.z;
    b = (n->hi.z - o.z) * id.z;
    t0 = fmaxf(t0, fminf(a, b));
    t1 = fminf(t1, fmaxf(a, b));
    return t1 >= fmaxf(t0, 0) && t0 < tm ? t0 : 1e30f;
}
static int hit(V o, V d, float tm, float *t, float *u, float *w, int any) {
    V id = v(1 / d.x, 1 / d.y, 1 / d.z);
    int st[96], sp = 0, h = -1;
    st[sp++] = 0;
    *t = tm;
    while (sp) {
        Node *n = &N[st[--sp]];
        if (box(n, o, id, *t) >= 1e30f)
            continue;
        if (n->n) {
            for (int i = n->s; i < n->s + n->n; i++) {
                Tri *q = &T[ix[i]];
                V e1 = sub(q->p[1], q->p[0]), e2 = sub(q->p[2], q->p[0]), p = cross(d, e2);
                float de = dot(e1, p);
                if (fabsf(de) < 1e-14f)
                    continue;
                float f = 1 / de;
                V s = sub(o, q->p[0]);
                float a = f * dot(s, p);
                if (a < 0 || a > 1)
                    continue;
                V r = cross(s, e1);
                float b = f * dot(d, r);
                if (b < 0 || a + b > 1)
                    continue;
                float tt = f * dot(e2, r);
                if (tt > 1e-5f && tt < *t) {
                    *t = tt;
                    *u = a;
                    *w = b;
                    h = ix[i];
                    if (any)
                        return h;
                }
            }
        } else {
            float a = box(&N[n->l], o, id, *t), b = box(&N[n->r], o, id, *t);
            if (a < b) {
                if (b < 1e30f)
                    st[sp++] = n->r;
                st[sp++] = n->l;
            } else {
                if (a < 1e30f)
                    st[sp++] = n->l;
                if (b < 1e30f)
                    st[sp++] = n->r;
            }
        }
    }
    return h;
}
static unsigned rn(unsigned *s) {
    *s ^= *s << 13;
    *s ^= *s >> 17;
    *s ^= *s << 5;
    return *s;
}
static float rf(unsigned *s) {
    return (rn(s) >> 8) * (1.f / 16777216.f);
}
static V envl(V d) {
    float a = atan2f(d.x, d.z) / (2 * 3.14159265f) + .5f, b = acosf(fmaxf(-1, fminf(1, d.y))) / 3.14159265f;
    float x = a * EW - .5f, y = b * EH - .5f;
    int x0 = floorf(x), y0 = floorf(y);
    float fx = x - x0, fy = y - y0;
    V r = v(0, 0, 0);
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            int yy = y0 + j;
            if (yy < 0)
                yy = 0;
            if (yy >= EH)
                yy = EH - 1;
            float *p = env + 3 * (yy * EW + ((x0 + i) % EW + EW) % EW);
            r = add(r, mul(v(p[0], p[1], p[2]), (i ? fx : 1 - fx) * (j ? fy : 1 - fy)));
        }
    return r;
}
static void smp(Tex *t, float u, float w, float *c) {
    float x = u * t->w - .5f, y = w * t->h - .5f;
    int x0 = floorf(x), y0 = floorf(y);
    float fx = x - x0, fy = y - y0;
    c[0] = c[1] = c[2] = c[3] = 0;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            unsigned char *p = t->d + 4 * ((((y0 + j) % t->h + t->h) % t->h) * t->w + ((x0 + i) % t->w + t->w) % t->w);
            float k = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            for (int q = 0; q < 4; q++)
                c[q] += k * p[q] / 255.f;
        }
}
static float lin(float c) {
    return c <= .04045f ? c / 12.92f : powf((c + .055f) / 1.055f, 2.4f);
}
static void basis(V n, V *a, V *b) {
    *a = nrm(fabsf(n.x) > .7f ? cross(n, v(0, 1, 0)) : cross(n, v(1, 0, 0)));
    *b = cross(n, *a);
}
static V trace(V o, V d, unsigned *s, float *alpha) {
    V L = v(0, 0, 0), th = v(1, 1, 1);
    *alpha = 1;
    for (int b = 0; b < 6; b++) {
        float t, u, w;
        int h = hit(o, d, 1e30f, &t, &u, &w, 0);
        if (h < 0) {
            if (b == 0 && transparent) {
                *alpha = 0;
                return L;
            }
            V e = envl(d);
            L = add(L, had(th, e));
            break;
        }
        if (b == 0) {
            *alpha = 1;
            if (FK > 0) {
                float q = 1 - expf(-FK * fmaxf(0, t - FS));
                L = add(L, mul(FC, q));
                th = mul(th, 1 - q);
            }
        }
        Tri *q = &T[h];
        Mat *m = &M[q->mat];
        V p = add(o, mul(d, t));
        V ng = nrm(cross(sub(q->p[1], q->p[0]), sub(q->p[2], q->p[0])));
        float k = 1 - u - w;
        V n = nrm(add(add(mul(q->n[0], k), mul(q->n[1], u)), mul(q->n[2], w)));
        if (dot(ng, d) > 0)
            ng = mul(ng, -1);
        if (dot(n, ng) < 0)
            n = mul(n, -1);
        V c = v(m->base[0], m->base[1], m->base[2]);
        float rough = m->rough;
        if (m->tex >= 0) {
            Tex *x = &X[m->tex];
            float U = q->uv[0] * k + q->uv[2] * u + q->uv[4] * w, Y = q->uv[1] * k + q->uv[3] * u + q->uv[5] * w, g[4];
            smp(x, U, Y, g);
            if (m->bump < 0 && g[3] < .5f) {
                o = add(p, mul(d, 1e-3f));
                b--;
                static __thread int pass;
                if (++pass > 64) {
                    pass = 0;
                    break;
                }
                continue;
            }
            c = had(c, v(lin(g[0]), lin(g[1]), lin(g[2])));
            if (m->bump > 0) {
                float du1 = q->uv[2] - q->uv[0], dv1 = q->uv[3] - q->uv[1], du2 = q->uv[4] - q->uv[0],
                      dv2 = q->uv[5] - q->uv[1], de = du1 * dv2 - du2 * dv1;
                if (fabsf(de) > 1e-12f) {
                    V e1 = sub(q->p[1], q->p[0]), e2 = sub(q->p[2], q->p[0]);
                    V tu = mul(sub(mul(e1, dv2), mul(e2, dv1)), 1 / de),
                      tv = mul(sub(mul(e2, du1), mul(e1, du2)), 1 / de);
                    float a[4], bb[4];
                    smp(x, U + 1.f / x->w, Y, a);
                    smp(x, U, Y + 1.f / x->h, bb);
                    float lu = sqrtf(dot(tu, tu)), lv = sqrtf(dot(tv, tv));
                    float gu = (a[3] - g[3]) * x->w / lu, gv = (bb[3] - g[3]) * x->h / lv;
                    V nn2 = sub(n, add(mul(tu, m->bump * gu / lu), mul(tv, m->bump * gv / lv)));
                    n = nrm(nn2);
                    if (dot(n, ng) < .05f)
                        n = nrm(add(n, mul(ng, .1f - dot(n, ng))));
                }
                rough = fminf(1, rough + (.5f - g[3]) * .25f * (g[3] < .5f));
            }
        }
        if (m->emit > 0) {
            float ek = m->emit;
            if (ek < .9f) {
                float mx = fmaxf(c.x, fmaxf(c.y, c.z));
                ek *= mx * mx * 4;
            }
            L = add(L, had(th, mul(c, ek)));
            if (m->emit > .99f)
                break;
        }
        if (dot(n, d) > -.01f)
            n = nrm(sub(n, mul(d, dot(n, d) + .02f)));
        V f0 = add(mul(v(.04f, .04f, .04f), 1 - m->metal), mul(c, m->metal)), diff = mul(c, 1 - m->metal);
        float al = fmaxf(rough * rough, .002f), a2 = al * al;
        V vw = mul(d, -1);
        float nv = fmaxf(dot(n, vw), 1e-3f);
        o = add(p, mul(ng, 2e-4f * (1 + t)));
        V ta, tb;
        basis(sunD, &ta, &tb);
        float r1 = sqrtf(rf(s)) * sunR, r2 = 6.2831853f * rf(s);
        V l = nrm(add(sunD, add(mul(ta, r1 * cosf(r2)), mul(tb, r1 * sinf(r2)))));
        float nl = dot(n, l);
        if (nl > 0 && dot(ng, l) > 0 && sunC.x + sunC.y + sunC.z > 0) {
            float tt, uu, ww;
            if (hit(o, l, 1e30f, &tt, &uu, &ww, 1) < 0) {
                V hv = nrm(add(l, vw));
                float nh = dot(n, hv), vh = fmaxf(0, dot(vw, hv));
                float D = a2 / (3.14159f * powf(nh * nh * (a2 - 1) + 1, 2));
                float G = .5f / (nl * sqrtf(nv * nv * (1 - a2) + a2) + nv * sqrtf(nl * nl * (1 - a2) + a2));
                float fr = powf(1 - vh, 5);
                V F = add(f0, mul(sub(v(1, 1, 1), f0), fr));
                V f = add(mul(F, fminf(D * G, 40)), mul(diff, (1 - F.y) / 3.14159f));
                L = add(L, had(th, had(sunC, mul(f, nl))));
            }
        }
        float fr = powf(1 - nv, 5) * (1 - rough * .7f);
        V F = add(f0, mul(sub(v(1, 1, 1), f0), fr));
        float ps = fmaxf(F.x, fmaxf(F.y, F.z)), pd = (diff.x + diff.y + diff.z) / 3;
        ps = fmaxf(.1f, ps / (ps + pd + 1e-6f));
        V x, y;
        basis(n, &x, &y);
        if (rf(s) < ps) {
            float e = rf(s), ph = 6.2831853f * rf(s), ct = sqrtf((1 - e) / (1 + (a2 - 1) * e)),
                  sn = sqrtf(fmaxf(0, 1 - ct * ct));
            V hv = add(mul(n, ct), add(mul(x, sn * cosf(ph)), mul(y, sn * sinf(ph))));
            d = sub(d, mul(hv, 2 * dot(d, hv)));
            if (dot(d, ng) <= 0)
                break;
            th = mul(had(th, F), 1 / ps);
        } else {
            float e = rf(s), ph = 6.2831853f * rf(s), r = sqrtf(e);
            d = nrm(add(mul(n, sqrtf(1 - e)), add(mul(x, r * cosf(ph)), mul(y, r * sinf(ph)))));
            if (dot(d, ng) <= 0)
                break;
            th = mul(had(th, mul(diff, 1 - F.y)), 1 / (1 - ps));
        }
        if (b > 2) {
            float pp = fminf(.95f, fmaxf(th.x, fmaxf(th.y, th.z)));
            if (rf(s) > pp)
                break;
            th = mul(th, 1 / pp);
        }
    }
    return L;
}
static int row;
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static void *work(void *z) {
    (void)z;
    for (;;) {
        pthread_mutex_lock(&mu);
        int y = row++;
        pthread_mutex_unlock(&mu);
        if (y >= H)
            return 0;
        for (int x = 0; x < W; x++) {
            unsigned s = (y * W + x) * 2654435761u + 12345;
            if (!s)
                s = 1;
            for (int i = 0; i < 4; i++)
                rn(&s);
            V a = v(0, 0, 0);
            float al = 0;
            for (int i = 0; i < SPP; i++) {
                float px = ((x + rf(&s)) / W * 2 - 1) * tanf_ * W / H, py = (1 - (y + rf(&s)) / H * 2) * tanf_;
                V d = nrm(add(fw, add(mul(rt, px), mul(up, py))));
                V o = eye;
                if (aper > 0) {
                    V fp = add(eye, mul(d, focus / dot(d, fw)));
                    float r = sqrtf(rf(&s)) * aper, q = 6.2831853f * rf(&s);
                    o = add(eye, add(mul(rt, r * cosf(q)), mul(up, r * sinf(q))));
                    d = nrm(sub(fp, o));
                }
                float aa;
                V c = trace(o, d, &s, &aa);
                float m = fmaxf(c.x, fmaxf(c.y, c.z));
                if (!(m < 1e6f))
                    continue;
                if (m > CL)
                    c = mul(c, CL / m);
                a = add(a, c);
                al += aa;
            }
            float *p = out + 4 * (y * W + x);
            p[0] = a.x / SPP;
            p[1] = a.y / SPP;
            p[2] = a.z / SPP;
            p[3] = al / SPP;
        }
    }
}
#define RD(p, n)                                                                                                       \
    if (fread(p, 1, n, f) != (size_t)(n))                                                                              \
    return 1
int main(int c, char **a) {
    char *ce = getenv("CLAMP");
    if (ce)
        CL = atof(ce);
    char *fe = getenv("FOG");
    if (fe)
        sscanf(fe, "%f,%f,%f,%f,%f", &FK, &FS, &FC.x, &FC.y, &FC.z);
    if (c < 4)
        return 2;
    FILE *f = fopen(a[1], "rb");
    if (!f)
        return 1;
    int h[8];
    RD(h, 32);
    W = h[0];
    H = h[1];
    SPP = h[2];
    nt = h[3];
    nm = h[4];
    nx = h[5];
    EW = h[6];
    EH = h[7];
    float g[18];
    RD(g, 72);
    eye = v(g[0], g[1], g[2]);
    V at = v(g[3], g[4], g[5]);
    tanf_ = tanf(g[6] * 3.14159265f / 360);
    aper = g[7];
    focus = g[8];
    sunD = nrm(v(g[9], g[10], g[11]));
    sunC = v(g[12], g[13], g[14]);
    sunR = g[15];
    transparent = g[16] > 0;
    float roll = g[17];
    fw = nrm(sub(at, eye));
    V r0 = nrm(cross(fw, v(0, 1, 0))), u0 = cross(r0, fw);
    rt = add(mul(r0, cosf(roll)), mul(u0, sinf(roll)));
    up = cross(rt, fw);
    T = malloc(sizeof(Tri) * nt);
    RD(T, sizeof(Tri) * nt);
    M = malloc(sizeof(Mat) * nm);
    RD(M, sizeof(Mat) * nm);
    X = malloc(sizeof(Tex) * (nx + 1));
    for (int i = 0; i < nx; i++) {
        RD(&X[i].w, 8);
        X[i].d = malloc(4 * X[i].w * X[i].h);
        RD(X[i].d, 4 * X[i].w * X[i].h);
    }
    env = malloc(12 * EW * EH);
    RD(env, 12 * EW * EH);
    fclose(f);
    ix = malloc(4 * nt);
    cen = malloc(12 * nt);
    for (int i = 0; i < nt; i++) {
        ix[i] = i;
        cen[i] = mul(add(T[i].p[0], add(T[i].p[1], T[i].p[2])), 1 / 3.f);
    }
    N = malloc(sizeof(Node) * 2 * nt);
    build(0, nt);
    out = malloc(16 * W * H);
    int th = atoi(a[3]);
    pthread_t p[64];
    for (int i = 0; i < th; i++)
        pthread_create(p + i, 0, work, 0);
    for (int i = 0; i < th; i++)
        pthread_join(p[i], 0);
    f = fopen(a[2], "wb");
    fwrite(out, 16, W * H, f);
    fclose(f);
    return 0;
}
