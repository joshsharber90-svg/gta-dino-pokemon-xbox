#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb_image.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <ctype.h>


/* ---- v3.0.0 audit checks: strict JSON validation of every assets/data/*.json ---- */
typedef struct { const char* p; const char* err; } jp;
static void jws(jp* j) { while (*j->p == ' ' || *j->p == '\t' || *j->p == '\n' || *j->p == '\r') j->p++; }
static int jval(jp* j, int depth);
static int jstr(jp* j) {
    if (*j->p != '"') { j->err = "expected string"; return 0; }
    j->p++;
    while (*j->p && *j->p != '"') {
        unsigned char c = (unsigned char)*j->p;
        if (c < 0x20) { j->err = "control char in string"; return 0; }
        if (c == '\\') {
            j->p++;
            if (!strchr("\"\\/bfnrtu", *j->p) || !*j->p) { j->err = "bad escape"; return 0; }
            if (*j->p == 'u') {
                for (int k = 0; k < 4; ++k) { j->p++; if (!isxdigit((unsigned char)*j->p)) { j->err = "bad \\u escape"; return 0; } }
            }
        }
        j->p++;
    }
    if (*j->p != '"') { j->err = "unterminated string"; return 0; }
    j->p++;
    return 1;
}
static int jnum(jp* j) {
    const char* s = j->p;
    if (*j->p == '-') j->p++;
    if (*j->p == '0') j->p++;
    else if (*j->p >= '1' && *j->p <= '9') { while (isdigit((unsigned char)*j->p)) j->p++; }
    else { j->err = "bad number"; return 0; }
    if (*j->p == '.') { j->p++; if (!isdigit((unsigned char)*j->p)) { j->err = "bad fraction"; return 0; } while (isdigit((unsigned char)*j->p)) j->p++; }
    if (*j->p == 'e' || *j->p == 'E') { j->p++; if (*j->p == '+' || *j->p == '-') j->p++; if (!isdigit((unsigned char)*j->p)) { j->err = "bad exponent"; return 0; } while (isdigit((unsigned char)*j->p)) j->p++; }
    return j->p > s;
}
static int jval(jp* j, int depth) {
    if (depth > 200) { j->err = "too deep"; return 0; }
    jws(j);
    if (*j->p == '{') {
        j->p++; jws(j);
        if (*j->p == '}') { j->p++; return 1; }
        for (;;) {
            jws(j);
            if (!jstr(j)) return 0;
            jws(j);
            if (*j->p != ':') { j->err = "expected ':'"; return 0; }
            j->p++;
            if (!jval(j, depth + 1)) return 0;
            jws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == '}') { j->p++; return 1; }
            j->err = "expected ',' or '}'"; return 0;
        }
    }
    if (*j->p == '[') {
        j->p++; jws(j);
        if (*j->p == ']') { j->p++; return 1; }
        for (;;) {
            if (!jval(j, depth + 1)) return 0;
            jws(j);
            if (*j->p == ',') { j->p++; continue; }
            if (*j->p == ']') { j->p++; return 1; }
            j->err = "expected ',' or ']'"; return 0;
        }
    }
    if (*j->p == '"') return jstr(j);
    if (!strncmp(j->p, "true", 4)) { j->p += 4; return 1; }
    if (!strncmp(j->p, "false", 5)) { j->p += 5; return 1; }
    if (!strncmp(j->p, "null", 4)) { j->p += 4; return 1; }
    if (*j->p == '-' || isdigit((unsigned char)*j->p)) return jnum(j);
    j->err = *j->p ? "unexpected token" : "unexpected end of file";
    return 0;
}
static int check_json(const char* path) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "FAIL json open: %s\n", path); return 1; }
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    char* buf = (char*)malloc((size_t)n + 1);
    if (!buf || fread(buf, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(buf); fprintf(stderr, "FAIL json read: %s\n", path); return 1; }
    fclose(f);
    buf[n] = 0;
    char* start = buf;
    if (n >= 3 && (unsigned char)buf[0] == 0xEF && (unsigned char)buf[1] == 0xBB && (unsigned char)buf[2] == 0xBF) start += 3;
    jp j = { start, NULL };
    int ok = jval(&j, 0);
    if (ok) { jws(&j); if (*j.p) { ok = 0; j.err = "trailing data"; } }
    if (!ok) fprintf(stderr, "FAIL invalid JSON %s: %s near byte %ld\n", path, j.err ? j.err : "?", (long)(j.p - buf));
    else printf("OK JSON %-34s | %ld bytes\n", path, n);
    free(buf);
    return ok ? 0 : 1;
}
static int has_suffix(const char* s, const char* suf) {
    size_t a = strlen(s), b = strlen(suf);
    return a >= b && !strcmp(s + a - b, suf);
}
static int check_dir_json(void) {
    DIR* d = opendir("assets/data");
    if (!d) { fprintf(stderr, "FAIL cannot open assets/data\n"); return 1; }
    int fails = 0, count = 0;
    struct dirent* e;
    while ((e = readdir(d)) != NULL) {
        if (!has_suffix(e->d_name, ".json")) continue;
        char path[512];
        snprintf(path, sizeof(path), "assets/data/%s", e->d_name);
        fails += check_json(path);
        count++;
    }
    closedir(d);
    if (count == 0) { fprintf(stderr, "FAIL no JSON files in assets/data\n"); fails++; }
    return fails;
}

static int check_glb(const char* path) {
    cgltf_options opt = {0};
    cgltf_data* data = NULL;
    if (cgltf_parse_file(&opt, path, &data) != cgltf_result_success) {
        fprintf(stderr, "FAIL parse: %s\n", path);
        return 1;
    }
    for (cgltf_size t = 0; t < data->textures_count; ++t) {
        if (data->textures[t].has_webp) {
            fprintf(stderr, "FAIL EXT_texture_webp texture %zu in %s\n", (size_t)t, path);
            cgltf_free(data);
            return 1;
        }
    }
    for (cgltf_size e = 0; e < data->extensions_used_count; ++e) {
        if (data->extensions_used[e] && !strcmp(data->extensions_used[e], "EXT_texture_webp")) {
            fprintf(stderr, "FAIL EXT_texture_webp extension used in %s\n", path);
            cgltf_free(data);
            return 1;
        }
    }
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const char* mt = data->images[i].mime_type;
        if (mt && !strcmp(mt, "image/webp")) {
            fprintf(stderr, "FAIL image/webp image %zu in %s\n", (size_t)i, path);
            cgltf_free(data);
            return 1;
        }
        if (data->images[i].buffer_view && data->images[i].buffer_view->buffer && data->images[i].buffer_view->buffer->data
            && data->images[i].buffer_view->size >= 12) {
            const unsigned char* b = (const unsigned char*)data->images[i].buffer_view->buffer->data + data->images[i].buffer_view->offset;
            if (!memcmp(b, "RIFF", 4) && !memcmp(b + 8, "WEBP", 4)) {
                fprintf(stderr, "FAIL WebP image bytes %zu in %s\n", (size_t)i, path);
                cgltf_free(data);
                return 1;
            }
        }
    }
    if (cgltf_load_buffers(&opt, data, path) != cgltf_result_success) {
        fprintf(stderr, "FAIL buffers: %s\n", path);
        cgltf_free(data);
        return 1;
    }
    size_t total_tris = 0;
    for (cgltf_size m = 0; m < data->meshes_count; ++m) {
        for (cgltf_size p = 0; p < data->meshes[m].primitives_count; ++p) {
            const cgltf_primitive* prim = &data->meshes[m].primitives[p];
            if (prim->indices) total_tris += prim->indices->count / 3;
        }
    }
    int decoded_imgs = 0;
    for (cgltf_size i = 0; i < data->images_count; ++i) {
        const cgltf_image* img = &data->images[i];
        if (img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data) {
            const unsigned char* bytes = (const unsigned char*)img->buffer_view->buffer->data + img->buffer_view->offset;
            int w = 0, h = 0, ch = 0;
            unsigned char* px = stbi_load_from_memory(bytes, (int)img->buffer_view->size, &w, &h, &ch, 4);
            if (!px || w <= 0 || h <= 0) {
                fprintf(stderr, "FAIL embedded image %zu in %s\n", (size_t)i, path);
                cgltf_free(data);
                return 1;
            }
            stbi_image_free(px);
            decoded_imgs++;
        }
    }
    printf("OK GLB %-32s | tris=%-7zu | meshes=%-3zu | skins=%zu | anims=%zu | imgs=%d\n",
           path, total_tris, (size_t)data->meshes_count, (size_t)data->skins_count,
           (size_t)data->animations_count, decoded_imgs);
    cgltf_free(data);
    return 0;
}

static int check_tex(const char* path) {
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load(path, &w, &h, &ch, 4);
    if (!px || w <= 0 || h <= 0) {
        fprintf(stderr, "FAIL texture: %s\n", path);
        return 1;
    }
    printf("OK TEX %-36s | %dx%d (ch=%d)\n", path, w, h, ch);
    stbi_image_free(px);
    return 0;
}

int main(void) {
    /* every assets/models/*.glb is checked below */
    const char* texs[] = {
        "assets/textures/asphalt_diff.jpg", "assets/textures/asphalt_nor.jpg", "assets/textures/asphalt_rough.jpg",
        "assets/textures/concrete_diff.jpg", "assets/textures/concrete_nor.jpg", "assets/textures/concrete_rough.jpg",
        "assets/textures/brick_diff.jpg", "assets/textures/brick_nor.jpg", "assets/textures/brick_rough.jpg",
        "assets/textures/grass_diff.jpg", "assets/textures/grass_nor.jpg", "assets/textures/grass_rough.jpg",
        "assets/textures/bark_diff.jpg", "assets/textures/bark_nor.jpg", "assets/textures/bark_rough.jpg",
        "assets/textures/sky_equirect.jpg"
    };
    int fails = 0;
    fails += check_dir_json();
    {
        DIR* d = opendir("assets/models");
        if (!d) { fprintf(stderr, "FAIL cannot open assets/models\n"); fails++; }
        else {
            struct dirent* e;
            int count = 0;
            while ((e = readdir(d)) != NULL) {
                if (!has_suffix(e->d_name, ".glb")) continue;
                char path[512];
                snprintf(path, sizeof(path), "assets/models/%s", e->d_name);
                fails += check_glb(path);
                count++;
            }
            closedir(d);
            if (count == 0) { fprintf(stderr, "FAIL no GLB files in assets/models\n"); fails++; }
        }
    }
    for (size_t i = 0; i < sizeof(texs)/sizeof(texs[0]); ++i) fails += check_tex(texs[i]);
    if (fails == 0) printf("ALL ASSETS VERIFIED CLEANLY (0 errors)!\n");
    return fails ? 1 : 0;
}
