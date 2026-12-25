#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb_image.h"

#include <stdio.h>
#include <stdlib.h>

static int check_glb(const char* path) {
    cgltf_options opt = {0};
    cgltf_data* data = NULL;
    if (cgltf_parse_file(&opt, path, &data) != cgltf_result_success) {
        fprintf(stderr, "FAIL parse: %s\n", path);
        return 1;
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
    const char* glbs[] = {
        "assets/models/trex.glb",
        "assets/models/brachiosaurus.glb",
        "assets/models/triceratops.glb",
        "assets/models/velociraptor.glb",
        "assets/models/stegosaurus.glb",
        "assets/models/soldier.glb",
        "assets/models/car_concept.glb"
    };
    const char* texs[] = {
        "assets/textures/asphalt_diff.jpg", "assets/textures/asphalt_nor.jpg", "assets/textures/asphalt_rough.jpg",
        "assets/textures/concrete_diff.jpg", "assets/textures/concrete_nor.jpg", "assets/textures/concrete_rough.jpg",
        "assets/textures/brick_diff.jpg", "assets/textures/brick_nor.jpg", "assets/textures/brick_rough.jpg",
        "assets/textures/grass_diff.jpg", "assets/textures/grass_nor.jpg", "assets/textures/grass_rough.jpg",
        "assets/textures/bark_diff.jpg", "assets/textures/bark_nor.jpg", "assets/textures/bark_rough.jpg",
        "assets/textures/sky_equirect.jpg"
    };
    int fails = 0;
    for (size_t i = 0; i < sizeof(glbs)/sizeof(glbs[0]); ++i) fails += check_glb(glbs[i]);
    for (size_t i = 0; i < sizeof(texs)/sizeof(texs[0]); ++i) fails += check_tex(texs[i]);
    if (fails == 0) printf("ALL ASSETS VERIFIED CLEANLY (0 errors)!\n");
    return fails ? 1 : 0;
}
