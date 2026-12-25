#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <math.h>

typedef struct { float x, y, z; } V3;
static inline V3 vsub(V3 a, V3 b){ return (V3){a.x-b.x, a.y-b.y, a.z-b.z}; }
static inline V3 vadd(V3 a, V3 b){ return (V3){a.x+b.x, a.y+b.y, a.z+b.z}; }
static inline V3 vmul(V3 a, float s){ return (V3){a.x*s, a.y*s, a.z*s}; }
static inline float vdot(V3 a, V3 b){ return a.x*b.x + a.y*b.y + a.z*b.z; }
static inline V3 vcross(V3 a, V3 b){ return (V3){a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x}; }
static inline float vlen2(V3 a){ return vdot(a, a); }

static float ptTriDist2(V3 p, V3 a, V3 b, V3 c) {
    V3 ab = vsub(b, a), ac = vsub(c, a), ap = vsub(p, a);
    float d1 = vdot(ab, ap), d2 = vdot(ac, ap);
    if (d1 <= 0.f && d2 <= 0.f) return vlen2(ap);
    V3 bp = vsub(p, b);
    float d3 = vdot(ab, bp), d4 = vdot(ac, bp);
    if (d3 >= 0.f && d4 <= d3) return vlen2(bp);
    float vc = d1*d4 - d3*d2;
    if (vc <= 0.f && d1 >= 0.f && d3 <= 0.f) {
        float v = d1 / (d1 - d3);
        return vlen2(vsub(p, vadd(a, vmul(ab, v))));
    }
    V3 cp = vsub(p, c);
    float d5 = vdot(ab, cp), d6 = vdot(ac, cp);
    if (d6 >= 0.f && d5 <= d6) return vlen2(cp);
    float vb = d5*d2 - d1*d6;
    if (vb <= 0.f && d2 >= 0.f && d6 <= 0.f) {
        float w = d2 / (d2 - d6);
        return vlen2(vsub(p, vadd(a, vmul(ac, w))));
    }
    float va = d3*d6 - d5*d4;
    if (va <= 0.f && (d4 - d3) >= 0.f && (d5 - d6) >= 0.f) {
        float w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        return vlen2(vsub(p, vadd(b, vmul(vsub(c, b), w))));
    }
    float denom = 1.f / (va + vb + vc);
    float v = vb * denom, w = vc * denom;
    V3 q = vadd(a, vadd(vmul(ab, v), vmul(ac, w)));
    return vlen2(vsub(p, q));
}

// Exact Van Oosterom-Strackee solid angle (Generalized Winding Number)
// 100% immune to open caps, coplanar edges, and ray-parity streaks!
static inline float triSolidAngle(V3 p, V3 a, V3 b, V3 c) {
    V3 va = vsub(a, p), vb = vsub(b, p), vc = vsub(c, p);
    float la = sqrtf(vlen2(va) + 1e-12f);
    float lb = sqrtf(vlen2(vb) + 1e-12f);
    float lc = sqrtf(vlen2(vc) + 1e-12f);
    float num = vdot(va, vcross(vb, vc));
    float den = la*lb*lc + vdot(va, vb)*lc + vdot(vb, vc)*la + vdot(vc, va)*lb;
    return 2.0f * atan2f(num, den);
}

static inline float smin(float a, float b, float k) {
    if (k <= 1e-6f) return fminf(a, b);
    float h = fmaxf(k - fabsf(a - b), 0.f) / k;
    return fminf(a, b) - h * h * k * 0.25f;
}

// Compute smooth-union SDF from multiple triangle-mesh parts
// parts_offsets: length num_parts+1 (triangle indices)
void compute_smooth_sdf(
    const float* tris, const int* part_offsets, int num_parts,
    float minx, float miny, float minz, float dx,
    int nx, int ny, int nz, float smooth_k, float* out_sdf)
{
    size_t N = (size_t)nx * ny * nz;
    for (size_t i = 0; i < N; ++i) out_sdf[i] = 1e6f;

    float pad = smooth_k * 1.5f + dx * 3.0f;
    for (int pi = 0; pi < num_parts; ++pi) {
        int t0 = part_offsets[pi], t1 = part_offsets[pi + 1];
        if (t1 <= t0) continue;
        float bx0 = 1e9f, by0 = 1e9f, bz0 = 1e9f, bx1 = -1e9f, by1 = -1e9f, bz1 = -1e9f;
        for (int t = t0; t < t1; ++t) {
            for (int k = 0; k < 3; ++k) {
                float x = tris[(t*3+k)*3+0], y = tris[(t*3+k)*3+1], z = tris[(t*3+k)*3+2];
                if (x < bx0) bx0 = x; if (x > bx1) bx1 = x;
                if (y < by0) by0 = y; if (y > by1) by1 = y;
                if (z < bz0) bz0 = z; if (z > bz1) bz1 = z;
            }
        }
        int ix0 = (int)floorf((bx0 - pad - minx) / dx); if (ix0 < 0) ix0 = 0;
        int iy0 = (int)floorf((by0 - pad - miny) / dx); if (iy0 < 0) iy0 = 0;
        int iz0 = (int)floorf((bz0 - pad - minz) / dx); if (iz0 < 0) iz0 = 0;
        int ix1 = (int)ceilf((bx1 + pad - minx) / dx);  if (ix1 >= nx) ix1 = nx - 1;
        int iy1 = (int)ceilf((by1 + pad - miny) / dx);  if (iy1 >= ny) iy1 = ny - 1;
        int iz1 = (int)ceilf((bz1 + pad - minz) / dx);  if (iz1 >= nz) iz1 = nz - 1;

        #pragma omp parallel for schedule(dynamic)
        for (int iz = iz0; iz <= iz1; ++iz) {
            float pz = minz + iz * dx;
            for (int iy = iy0; iy <= iy1; ++iy) {
                float py = miny + iy * dx;
                for (int ix = ix0; ix <= ix1; ++ix) {
                    float px = minx + ix * dx;
                    V3 p = {px, py, pz};
                    float best2 = 1e12f;
                    float wn = 0.0f;
                    for (int t = t0; t < t1; ++t) {
                        const float* f = tris + t * 9;
                        V3 a = {f[0], f[1], f[2]}, b = {f[3], f[4], f[5]}, c = {f[6], f[7], f[8]};
                        float d2 = ptTriDist2(p, a, b, c);
                        if (d2 < best2) best2 = d2;
                        wn += triSolidAngle(p, a, b, c);
                    }
                    // Inside when |wn| > 2*PI (robust to either CCW or CW part winding)
                    float sd = sqrtf(best2) * (fabsf(wn) > 6.2831853f ? -1.f : 1.f);
                    size_t idx = ((size_t)iz * ny + iy) * nx + ix;
                    out_sdf[idx] = smin(out_sdf[idx], sd, smooth_k);
                }
            }
        }
    }
}

// Hash table for edge vertex welding in Marching Tetrahedra
typedef struct { uint64_t key; int val; } Entry;
typedef struct { Entry* tab; size_t cap; } EdgeMap;

static void em_init(EdgeMap* m, size_t cap) {
    m->cap = cap;
    m->tab = (Entry*)malloc(cap * sizeof(Entry));
    for (size_t i = 0; i < cap; ++i) m->tab[i].key = UINT64_MAX;
}
static void em_free(EdgeMap* m) { free(m->tab); }
static int em_get(EdgeMap* m, uint64_t key) {
    size_t mask = m->cap - 1;
    size_t h = (size_t)((key * 11400714819323198485ULL) >> 32) & mask;
    while (m->tab[h].key != UINT64_MAX) {
        if (m->tab[h].key == key) return m->tab[h].val;
        h = (h + 1) & mask;
    }
    return -1;
}
static void em_put(EdgeMap* m, uint64_t key, int val) {
    size_t mask = m->cap - 1;
    size_t h = (size_t)((key * 11400714819323198485ULL) >> 32) & mask;
    while (m->tab[h].key != UINT64_MAX) h = (h + 1) & mask;
    m->tab[h].key = key;
    m->tab[h].val = val;
}

typedef struct {
    float* verts; int nverts, vcap;
    int* tris; int ntris, tcap;
} MeshOut;

static int get_edge_vert(EdgeMap* em, MeshOut* mo, int i0, int i1, V3 p0, V3 p1, float d0, float d1) {
    uint64_t lo = (uint64_t)(i0 < i1 ? i0 : i1), hi = (uint64_t)(i0 < i1 ? i1 : i0);
    uint64_t key = (lo << 32) | hi;
    int v = em_get(em, key);
    if (v >= 0) return v;
    float t = (fabsf(d1 - d0) > 1e-8f) ? (-d0 / (d1 - d0)) : 0.5f;
    if (t < 0.f) t = 0.f; if (t > 1.f) t = 1.f;
    if (mo->nverts >= mo->vcap) {
        mo->vcap = mo->vcap ? mo->vcap * 2 : 16384;
        mo->verts = (float*)realloc(mo->verts, (size_t)mo->vcap * 3 * sizeof(float));
    }
    int idx = mo->nverts++;
    mo->verts[idx*3+0] = p0.x + (p1.x - p0.x) * t;
    mo->verts[idx*3+1] = p0.y + (p1.y - p0.y) * t;
    mo->verts[idx*3+2] = p0.z + (p1.z - p0.z) * t;
    em_put(em, key, idx);
    return idx;
}

static void push_tri(MeshOut* mo, int a, int b, int c) {
    if (a == b || b == c || a == c) return;
    if (mo->ntris >= mo->tcap) {
        mo->tcap = mo->tcap ? mo->tcap * 2 : 32768;
        mo->tris = (int*)realloc(mo->tris, (size_t)mo->tcap * 3 * sizeof(int));
    }
    int t = mo->ntris++;
    mo->tris[t*3+0] = a; mo->tris[t*3+1] = b; mo->tris[t*3+2] = c;
}

static void emit_tet(EdgeMap* em, MeshOut* mo, int gi[4], V3 gp[4], float gd[4]) {
    int in[4], out[4], ni = 0, no = 0;
    for (int i = 0; i < 4; ++i) {
        if (gd[i] < 0.f) in[ni++] = i; else out[no++] = i;
    }
    if (ni == 0 || ni == 4) return;
    // Check orientation of tet to keep outward CCW winding (for glTF RH)
    V3 e1 = vsub(gp[1], gp[0]), e2 = vsub(gp[2], gp[0]), e3 = vsub(gp[3], gp[0]);
    float vol = vdot(vcross(e1, e2), e3);
    int flip = (vol < 0.f);
    if (ni == 1) {
        int a = in[0], b = out[0], c = out[1], d = out[2];
        int v0 = get_edge_vert(em, mo, gi[a], gi[b], gp[a], gp[b], gd[a], gd[b]);
        int v1 = get_edge_vert(em, mo, gi[a], gi[c], gp[a], gp[c], gd[a], gd[c]);
        int v2 = get_edge_vert(em, mo, gi[a], gi[d], gp[a], gp[d], gd[a], gd[d]);
        // Orient normal pointing from in[0] toward out
        V3 p0 = {mo->verts[v0*3], mo->verts[v0*3+1], mo->verts[v0*3+2]};
        V3 p1 = {mo->verts[v1*3], mo->verts[v1*3+1], mo->verts[v1*3+2]};
        V3 p2 = {mo->verts[v2*3], mo->verts[v2*3+1], mo->verts[v2*3+2]};
        V3 n = vcross(vsub(p1, p0), vsub(p2, p0));
        V3 outDir = vsub(gp[b], gp[a]);
        if (vdot(n, outDir) < 0.f) push_tri(mo, v0, v2, v1); else push_tri(mo, v0, v1, v2);
    } else if (ni == 3) {
        int a = out[0], b = in[0], c = in[1], d = in[2];
        int v0 = get_edge_vert(em, mo, gi[a], gi[b], gp[a], gp[b], gd[a], gd[b]);
        int v1 = get_edge_vert(em, mo, gi[a], gi[c], gp[a], gp[c], gd[a], gd[c]);
        int v2 = get_edge_vert(em, mo, gi[a], gi[d], gp[a], gp[d], gd[a], gd[d]);
        V3 p0 = {mo->verts[v0*3], mo->verts[v0*3+1], mo->verts[v0*3+2]};
        V3 p1 = {mo->verts[v1*3], mo->verts[v1*3+1], mo->verts[v1*3+2]};
        V3 p2 = {mo->verts[v2*3], mo->verts[v2*3+1], mo->verts[v2*3+2]};
        V3 n = vcross(vsub(p1, p0), vsub(p2, p0));
        V3 outDir = vsub(gp[a], gp[b]);
        if (vdot(n, outDir) < 0.f) push_tri(mo, v0, v2, v1); else push_tri(mo, v0, v1, v2);
    } else {
        int i0 = in[0], i1 = in[1], o0 = out[0], o1 = out[1];
        int v00 = get_edge_vert(em, mo, gi[i0], gi[o0], gp[i0], gp[o0], gd[i0], gd[o0]);
        int v01 = get_edge_vert(em, mo, gi[i0], gi[o1], gp[i0], gp[o1], gd[i0], gd[o1]);
        int v10 = get_edge_vert(em, mo, gi[i1], gi[o0], gp[i1], gp[o0], gd[i1], gd[o0]);
        int v11 = get_edge_vert(em, mo, gi[i1], gi[o1], gp[i1], gp[o1], gd[i1], gd[o1]);
        V3 p0 = {mo->verts[v00*3], mo->verts[v00*3+1], mo->verts[v00*3+2]};
        V3 p1 = {mo->verts[v01*3], mo->verts[v01*3+1], mo->verts[v01*3+2]};
        V3 p2 = {mo->verts[v11*3], mo->verts[v11*3+1], mo->verts[v11*3+2]};
        V3 n = vcross(vsub(p1, p0), vsub(p2, p0));
        V3 outDir = vsub(gp[o0], gp[i0]);
        if (vdot(n, outDir) < 0.f) {
            push_tri(mo, v00, v11, v01);
            push_tri(mo, v00, v10, v11);
        } else {
            push_tri(mo, v00, v01, v11);
            push_tri(mo, v00, v11, v10);
        }
    }
    (void)flip;
}

static void taubin_smooth(MeshOut* mo, int iters, float lam, float mu) {
    int nv = mo->nverts, nt = mo->ntris;
    float* acc = (float*)malloc((size_t)nv * 3 * sizeof(float));
    int* deg = (int*)malloc((size_t)nv * sizeof(int));
    for (int it = 0; it < iters * 2; ++it) {
        float f = (it % 2 == 0) ? lam : mu;
        memset(acc, 0, (size_t)nv * 3 * sizeof(float));
        memset(deg, 0, (size_t)nv * sizeof(int));
        for (int t = 0; t < nt; ++t) {
            int a = mo->tris[t*3], b = mo->tris[t*3+1], c = mo->tris[t*3+2];
            int e[6] = {a,b, b,c, c,a};
            for (int k = 0; k < 6; k += 2) {
                int u = e[k], v = e[k+1];
                for (int j = 0; j < 3; ++j) {
                    acc[u*3+j] += mo->verts[v*3+j];
                    acc[v*3+j] += mo->verts[u*3+j];
                }
                deg[u]++; deg[v]++;
            }
        }
        for (int i = 0; i < nv; ++i) {
            if (deg[i] > 0) {
                float inv = 1.f / deg[i];
                for (int j = 0; j < 3; ++j) {
                    float avg = acc[i*3+j] * inv;
                    mo->verts[i*3+j] += f * (avg - mo->verts[i*3+j]);
                }
            }
        }
    }
    free(acc); free(deg);
}

int extract_isosurface(
    const float* sdf, float minx, float miny, float minz, float dx,
    int nx, int ny, int nz, int smooth_iters,
    float** out_verts, int* out_nverts, int** out_tris, int* out_ntris)
{
    EdgeMap em;
    em_init(&em, 1 << 20);
    MeshOut mo = {0};

    // 6 tetrahedra per cube (Kuhn subdivision along main diagonal 0->7)
    static const int tets[6][4] = {
        {0, 1, 3, 7}, {0, 1, 7, 5}, {0, 5, 7, 4},
        {0, 4, 7, 6}, {0, 6, 7, 2}, {0, 2, 7, 3}
    };
    static const int ox[8] = {0,1,0,1,0,1,0,1};
    static const int oy[8] = {0,0,1,1,0,0,1,1};
    static const int oz[8] = {0,0,0,0,1,1,1,1};

    for (int iz = 0; iz < nz - 1; ++iz) {
        for (int iy = 0; iy < ny - 1; ++iy) {
            for (int ix = 0; ix < nx - 1; ++ix) {
                int ci[8]; float cd[8]; V3 cp[8];
                int anyIn = 0, anyOut = 0;
                for (int c = 0; c < 8; ++c) {
                    int gx = ix + ox[c], gy = iy + oy[c], gz = iz + oz[c];
                    int idx = (gz * ny + gy) * nx + gx;
                    ci[c] = idx;
                    cd[c] = sdf[idx];
                    if (cd[c] < 0.f) anyIn = 1; else anyOut = 1;
                    cp[c] = (V3){minx + gx * dx, miny + gy * dx, minz + gz * dx};
                }
                if (!anyIn || !anyOut) continue;
                for (int t = 0; t < 6; ++t) {
                    int gi[4]; V3 gp[4]; float gd[4];
                    for (int k = 0; k < 4; ++k) {
                        int c = tets[t][k];
                        gi[k] = ci[c]; gp[k] = cp[c]; gd[k] = cd[c];
                    }
                    emit_tet(&em, &mo, gi, gp, gd);
                }
            }
        }
    }
    em_free(&em);
    if (smooth_iters > 0 && mo.nverts > 0)
        taubin_smooth(&mo, smooth_iters, 0.50f, -0.53f);

    *out_verts = mo.verts;
    *out_nverts = mo.nverts;
    *out_tris = mo.tris;
    *out_ntris = mo.ntris;
    return 0;
}

void free_mesh(float* v, int* t) { free(v); free(t); }
