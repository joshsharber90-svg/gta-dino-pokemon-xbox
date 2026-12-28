#define CGLTF_IMPLEMENTATION
#include "cgltf.h"
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#include "gltf_model.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>
#include <unordered_map>

static ComPtr<ID3D11ShaderResourceView> CreateTextureRGBA(
    ID3D11Device* device,
    ID3D11DeviceContext* ctx,
    const unsigned char* pixels,
    int w,
    int h)
{
    if (!pixels || w <= 0 || h <= 0) return nullptr;

    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = static_cast<UINT>(w);
    desc.Height = static_cast<UINT>(h);
    desc.MipLevels = 0;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &tex)))
        return nullptr;

    ctx->UpdateSubresource(tex.Get(), 0, nullptr, pixels, static_cast<UINT>(w * 4), 0);

    D3D11_SHADER_RESOURCE_VIEW_DESC srvd = {};
    srvd.Format = desc.Format;
    srvd.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvd.Texture2D.MostDetailedMip = 0;
    srvd.Texture2D.MipLevels = static_cast<UINT>(-1);

    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(device->CreateShaderResourceView(tex.Get(), &srvd, &srv)))
        return nullptr;

    ctx->GenerateMips(srv.Get());
    return srv;
}

ComPtr<ID3D11ShaderResourceView> LoadTextureFromFile(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path)
{
    int w = 0, h = 0, ch = 0;
    unsigned char* pixels = stbi_load(path.c_str(), &w, &h, &ch, 4);
    if (!pixels) return nullptr;
    auto srv = CreateTextureRGBA(device, ctx, pixels, w, h);
    stbi_image_free(pixels);
    return srv;
}

ComPtr<ID3D11ShaderResourceView> LoadTextureFromMemory(ID3D11Device* device, ID3D11DeviceContext* ctx, const unsigned char* data, int sizeBytes)
{
    int w = 0, h = 0, ch = 0;
    unsigned char* pixels = stbi_load_from_memory(data, sizeBytes, &w, &h, &ch, 4);
    if (!pixels) return nullptr;
    auto srv = CreateTextureRGBA(device, ctx, pixels, w, h);
    stbi_image_free(pixels);
    return srv;
}

ComPtr<ID3D11ShaderResourceView> CreateSolidTexture(ID3D11Device* device, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    uint8_t px[4] = { r, g, b, a };
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = 1;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init = { px, 4, 0 };
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(device->CreateTexture2D(&desc, &init, &tex))) return nullptr;
    ComPtr<ID3D11ShaderResourceView> srv;
    device->CreateShaderResourceView(tex.Get(), nullptr, &srv);
    return srv;
}

static ComPtr<ID3D11ShaderResourceView> LoadGltfImage(
    ID3D11Device* device,
    ID3D11DeviceContext* ctx,
    const cgltf_image* img,
    const std::string& baseDir)
{
    if (!img) return nullptr;
    if (img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data)
    {
        const unsigned char* bytes = static_cast<const unsigned char*>(img->buffer_view->buffer->data) + img->buffer_view->offset;
        return LoadTextureFromMemory(device, ctx, bytes, static_cast<int>(img->buffer_view->size));
    }
    if (img->uri && img->uri[0] != '\0')
    {
        return LoadTextureFromFile(device, ctx, baseDir + "/" + img->uri);
    }
    return nullptr;
}

static void GenerateTangents(std::vector<PbrVertex>& verts, const std::vector<uint32_t>& indices)
{
    std::vector<XMFLOAT3> tan1(verts.size(), XMFLOAT3(0, 0, 0));
    for (size_t i = 0; i + 2 < indices.size(); i += 3)
    {
        uint32_t i0 = indices[i], i1 = indices[i + 1], i2 = indices[i + 2];
        if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
        const auto& p0 = verts[i0].pos;
        const auto& p1 = verts[i1].pos;
        const auto& p2 = verts[i2].pos;
        const auto& w0 = verts[i0].uv;
        const auto& w1 = verts[i1].uv;
        const auto& w2 = verts[i2].uv;

        float x1 = p1.x - p0.x, x2 = p2.x - p0.x;
        float y1 = p1.y - p0.y, y2 = p2.y - p0.y;
        float z1 = p1.z - p0.z, z2 = p2.z - p0.z;
        float s1 = w1.x - w0.x, s2 = w2.x - w0.x;
        float t1 = w1.y - w0.y, t2 = w2.y - w0.y;
        float det = s1 * t2 - s2 * t1;
        if (std::fabs(det) < 1e-6f) continue;
        float r = 1.0f / det;
        XMFLOAT3 sdir((t2 * x1 - t1 * x2) * r, (t2 * y1 - t1 * y2) * r, (t2 * z1 - t1 * z2) * r);
        for (uint32_t idx : { i0, i1, i2 })
        {
            tan1[idx].x += sdir.x;
            tan1[idx].y += sdir.y;
            tan1[idx].z += sdir.z;
        }
    }
    for (size_t i = 0; i < verts.size(); ++i)
    {
        XMVECTOR n = XMLoadFloat3(&verts[i].normal);
        XMVECTOR t = XMLoadFloat3(&tan1[i]);
        XMVECTOR ortho = XMVectorSubtract(t, XMVectorScale(n, XMVectorGetX(XMVector3Dot(n, t))));
        float lenSq = XMVectorGetX(XMVector3LengthSq(ortho));
        if (lenSq > 1e-6f)
        {
            XMFLOAT3 out;
            XMStoreFloat3(&out, XMVector3Normalize(ortho));
            verts[i].tangent = XMFLOAT4(out.x, out.y, out.z, 1.0f);
        }
        else
        {
            verts[i].tangent = XMFLOAT4(1.0f, 0.0f, 0.0f, 1.0f);
        }
    }
}

static bool NameLooksLikeGlass(const char* name)
{
    if (!name) return false;
    std::string s(name);
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s.find("glass") != std::string::npos || s.find("windshield") != std::string::npos || s.find("window") != std::string::npos;
}

bool GltfModel::Load(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path)
{
    cgltf_options options = {};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success)
        return false;
    if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success)
    {
        cgltf_free(data);
        return false;
    }

    std::string baseDir = ".";
    size_t slash = path.find_last_of("/\\");
    if (slash != std::string::npos) baseDir = path.substr(0, slash);

    // Materials (with alphaMode, glass detection, and KHR_texture_transform metadata)
    struct UvXform { bool has = false; float ox = 0, oy = 0, sx = 1, sy = 1, rot = 0; };
    std::vector<UvXform> matUvXforms(data->materials_count);

    m_materials.resize(data->materials_count);
    m_materialNames.assign(data->materials_count, std::string());
    // v3.0.0 audit fix: upload each embedded glTF image ONCE per model and share the SRV
    // across every material that references it (deduplicates redundant texture loads).
    std::unordered_map<const cgltf_image*, ComPtr<ID3D11ShaderResourceView>> imageCache;
    auto loadImageCached = [&](const cgltf_image* img) -> ComPtr<ID3D11ShaderResourceView> {
        if (!img) return nullptr;
        auto it = imageCache.find(img);
        if (it != imageCache.end()) return it->second;
        auto srv = LoadGltfImage(device, ctx, img, baseDir);
        imageCache.emplace(img, srv);
        return srv;
    };
    // Vehicle GLBs: only the verified exterior paint material ("BodyPaint") receives traffic tint.
    std::string fileLower = path;
    {
        size_t sl = fileLower.find_last_of("/\\");
        if (sl != std::string::npos) fileLower = fileLower.substr(sl + 1);
        for (char& c : fileLower) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    }
    const bool isVehicleModel = fileLower.rfind("car_", 0) == 0;
    for (cgltf_size i = 0; i < data->materials_count; ++i)
    {
        const cgltf_material& src = data->materials[i];
        PbrMaterial& dst = m_materials[i];
        if (src.has_pbr_metallic_roughness)
        {
            const auto& pbr = src.pbr_metallic_roughness;
            dst.baseColorFactor = {
                pbr.base_color_factor[0],
                pbr.base_color_factor[1],
                pbr.base_color_factor[2],
                pbr.base_color_factor[3]
            };
            dst.metallicFactor = pbr.metallic_factor;
            dst.roughnessFactor = pbr.roughness_factor;
            if (pbr.base_color_texture.texture && pbr.base_color_texture.texture->image)
                dst.baseColorSRV = loadImageCached(pbr.base_color_texture.texture->image);
            if (pbr.base_color_texture.has_transform)
            {
                const auto& xf = pbr.base_color_texture.transform;
                matUvXforms[i] = { true, xf.offset[0], xf.offset[1], xf.scale[0], xf.scale[1], xf.rotation };
            }
            if (pbr.metallic_roughness_texture.texture && pbr.metallic_roughness_texture.texture->image)
                dst.roughSRV = loadImageCached(pbr.metallic_roughness_texture.texture->image);
        }
        if (src.normal_texture.texture && src.normal_texture.texture->image)
            dst.normalSRV = loadImageCached(src.normal_texture.texture->image);

        if (src.alpha_mode == cgltf_alpha_mode_mask)
            dst.alphaCutoff = src.alpha_cutoff;

        if (src.name) m_materialNames[i] = src.name;
        if (src.name)
        {
            std::string mn(src.name);
            std::string lo = mn;
            for (char& c : lo) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
            if (lo == "human_skin")        dst.bodyPart = 1;
            else if (lo == "human_hair")   dst.bodyPart = 2;
            else if (lo == "human_jacket") dst.bodyPart = 3;
            else if (lo == "human_pants")  dst.bodyPart = 4;
            else if (lo == "human_shoes")  dst.bodyPart = 5;
            else if (lo == "human_eyes" || lo == "human_sclera" || lo == "human_lips" || lo == "human_belt") dst.bodyPart = 6;
            else if (lo == "bodypaint") dst.bodyPart = 10; // verified exterior paint: receives traffic tint
            else if (isVehicleModel)
                dst.bodyPart = 11; // Every other vehicle material (baked single-atlas paint, glass, tires, rims,
                                   // chrome, lights, interior, trim) keeps its authored photoreal color untinted
        }
        bool glassName = NameLooksLikeGlass(src.name);
        if (src.alpha_mode == cgltf_alpha_mode_blend || dst.baseColorFactor.w < 0.96f || glassName)
        {
            dst.isTransparent = true;
            dst.isGlass = glassName || (dst.roughnessFactor < 0.35f && dst.baseColorFactor.w < 0.95f);
            if (glassName && dst.baseColorFactor.w > 0.9f)
                dst.baseColorFactor.w = 0.42f;
        }
    }

    // Meshes
    m_meshes.resize(data->meshes_count);
    m_cpuMeshes.assign(data->meshes_count, {});
    m_anySkin = false;
    m_sourcePrimCount = 0;
    for (cgltf_size m = 0; m < data->meshes_count; ++m)
    {
        const cgltf_mesh& srcMesh = data->meshes[m];
        GltfMesh& dstMesh = m_meshes[m];
        for (cgltf_size p = 0; p < srcMesh.primitives_count; ++p)
        {
            const cgltf_primitive& prim = srcMesh.primitives[p];
            if (prim.type != cgltf_primitive_type_triangles) continue;

            const cgltf_accessor* posAcc = nullptr;
            const cgltf_accessor* normAcc = nullptr;
            const cgltf_accessor* uvAcc = nullptr;
            const cgltf_accessor* tangAcc = nullptr;
            const cgltf_accessor* jointAcc = nullptr;
            const cgltf_accessor* weightAcc = nullptr;

            for (cgltf_size a = 0; a < prim.attributes_count; ++a)
            {
                const auto& attr = prim.attributes[a];
                if (attr.type == cgltf_attribute_type_position) posAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_normal) normAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_texcoord && attr.index == 0) uvAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_tangent) tangAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_joints && attr.index == 0) jointAcc = attr.data;
                else if (attr.type == cgltf_attribute_type_weights && attr.index == 0) weightAcc = attr.data;
            }
            if (!posAcc) continue;

            int matIdx = prim.material ? static_cast<int>(prim.material - data->materials) : -1;
            UvXform uvxf;
            if (matIdx >= 0 && matIdx < static_cast<int>(matUvXforms.size()))
                uvxf = matUvXforms[matIdx];

            std::vector<PbrVertex> verts(posAcc->count);
            for (cgltf_size v = 0; v < posAcc->count; ++v)
            {
                PbrVertex& out = verts[v];
                float tmp[4] = { 0, 0, 0, 1 };
                cgltf_accessor_read_float(posAcc, v, tmp, 3);
                out.pos = { tmp[0], tmp[1], tmp[2] };

                if (normAcc) { cgltf_accessor_read_float(normAcc, v, tmp, 3); out.normal = { tmp[0], tmp[1], tmp[2] }; }
                else { out.normal = { 0, 1, 0 }; }

                if (uvAcc)
                {
                    cgltf_accessor_read_float(uvAcc, v, tmp, 2);
                    float u = tmp[0], vv = tmp[1];
                    if (uvxf.has)
                    {
                        float su = u * uvxf.sx;
                        float sv = vv * uvxf.sy;
                        float c = std::cos(uvxf.rot);
                        float s = std::sin(uvxf.rot);
                        u = su * c - sv * s + uvxf.ox;
                        vv = su * s + sv * c + uvxf.oy;
                    }
                    out.uv = { u, vv };
                }
                else { out.uv = { 0, 0 }; }

                if (tangAcc) { cgltf_accessor_read_float(tangAcc, v, tmp, 4); out.tangent = { tmp[0], tmp[1], tmp[2], tmp[3] }; }
                else { out.tangent = { 1, 0, 0, 1 }; }

                if (jointAcc && weightAcc)
                {
                    cgltf_uint jtmp[4] = { 0, 0, 0, 0 };
                    cgltf_accessor_read_uint(jointAcc, v, jtmp, 4);
                    cgltf_accessor_read_float(weightAcc, v, tmp, 4);
                    for (int k = 0; k < 4; ++k) { out.joints[k] = jtmp[k]; out.weights[k] = tmp[k]; }
                }
                else
                {
                    for (int k = 0; k < 4; ++k) { out.joints[k] = 0; out.weights[k] = 0.0f; }
                }
            }

            std::vector<uint32_t> indices;
            if (prim.indices)
            {
                indices.resize(prim.indices->count);
                for (cgltf_size i = 0; i < prim.indices->count; ++i)
                    indices[i] = static_cast<uint32_t>(cgltf_accessor_read_index(prim.indices, i));
            }
            else
            {
                indices.resize(verts.size());
                for (size_t i = 0; i < verts.size(); ++i) indices[i] = static_cast<uint32_t>(i);
            }

            if (!tangAcc) GenerateTangents(verts, indices);

            GltfPrimitive gp;
            gp.indexCount = static_cast<uint32_t>(indices.size());
            gp.hasSkin = (jointAcc != nullptr && weightAcc != nullptr);
            gp.materialIndex = matIdx;

            D3D11_BUFFER_DESC vbd = {};
            vbd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(PbrVertex));
            vbd.Usage = D3D11_USAGE_IMMUTABLE;
            vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
            D3D11_SUBRESOURCE_DATA vinit = { verts.data(), 0, 0 };
            if (FAILED(device->CreateBuffer(&vbd, &vinit, &gp.vb))) continue;

            D3D11_BUFFER_DESC ibd = {};
            ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
            ibd.Usage = D3D11_USAGE_IMMUTABLE;
            ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
            D3D11_SUBRESOURCE_DATA iinit = { indices.data(), 0, 0 };
            if (FAILED(device->CreateBuffer(&ibd, &iinit, &gp.ib))) continue;

            ++m_sourcePrimCount;
            if (gp.hasSkin) m_anySkin = true;

            CpuPrim cpu;
            cpu.materialIndex = matIdx;
            cpu.hasSkin = gp.hasSkin;
            cpu.verts = std::move(verts);
            cpu.indices = std::move(indices);
            m_cpuMeshes[m].push_back(std::move(cpu));

            dstMesh.primitives.push_back(std::move(gp));
        }
    }

    // Nodes
    m_nodes.resize(data->nodes_count);
    for (cgltf_size i = 0; i < data->nodes_count; ++i)
    {
        const cgltf_node& sn = data->nodes[i];
        GltfNode& dn = m_nodes[i];
        dn.name = sn.name ? sn.name : "";
        if (sn.parent) dn.parent = static_cast<int>(sn.parent - data->nodes);
        if (sn.mesh) dn.meshIndex = static_cast<int>(sn.mesh - data->meshes);
        if (sn.skin) dn.skinIndex = static_cast<int>(sn.skin - data->skins);
        for (cgltf_size c = 0; c < sn.children_count; ++c)
            dn.children.push_back(static_cast<int>(sn.children[c] - data->nodes));

        if (sn.has_matrix)
        {
            dn.hasMatrix = true;
            std::memcpy(&dn.baseMatrix, sn.matrix, sizeof(float) * 16);
        }
        else
        {
            if (sn.has_translation) dn.baseT = { sn.translation[0], sn.translation[1], sn.translation[2] };
            if (sn.has_rotation)    dn.baseR = { sn.rotation[0], sn.rotation[1], sn.rotation[2], sn.rotation[3] };
            if (sn.has_scale)       dn.baseS = { sn.scale[0], sn.scale[1], sn.scale[2] };
        }
        dn.animT = dn.baseT;
        dn.animR = dn.baseR;
        dn.animS = dn.baseS;
        XMStoreFloat4x4(&dn.worldMatrix, XMMatrixIdentity());
    }
    for (size_t i = 0; i < m_nodes.size(); ++i)
        if (m_nodes[i].parent == -1) m_rootNodes.push_back(static_cast<int>(i));

    // Skins
    m_skins.resize(data->skins_count);
    for (cgltf_size s = 0; s < data->skins_count; ++s)
    {
        const cgltf_skin& ss = data->skins[s];
        GltfSkin& ds = m_skins[s];
        ds.joints.resize(ss.joints_count);
        ds.inverseBindMatrices.resize(ss.joints_count);
        for (cgltf_size j = 0; j < ss.joints_count; ++j)
        {
            ds.joints[j] = static_cast<int>(ss.joints[j] - data->nodes);
            if (ss.inverse_bind_matrices)
            {
                float m[16];
                cgltf_accessor_read_float(ss.inverse_bind_matrices, j, m, 16);
                std::memcpy(&ds.inverseBindMatrices[j], m, sizeof(float) * 16);
            }
            else
            {
                XMStoreFloat4x4(&ds.inverseBindMatrices[j], XMMatrixIdentity());
            }
        }
    }

    // Animations
    m_animations.resize(data->animations_count);
    for (cgltf_size a = 0; a < data->animations_count; ++a)
    {
        const cgltf_animation& sa = data->animations[a];
        GltfAnimation& da = m_animations[a];
        da.name = sa.name ? sa.name : ("anim_" + std::to_string(a));
        for (cgltf_size c = 0; c < sa.channels_count; ++c)
        {
            const cgltf_animation_channel& sc = sa.channels[c];
            if (!sc.target_node || !sc.sampler || !sc.sampler->input || !sc.sampler->output) continue;
            GltfAnimChannel dc;
            dc.targetNode = static_cast<int>(sc.target_node - data->nodes);
            int comps = 3;
            if (sc.target_path == cgltf_animation_path_type_translation) { dc.path = AnimPath::Translation; comps = 3; }
            else if (sc.target_path == cgltf_animation_path_type_rotation) { dc.path = AnimPath::Rotation; comps = 4; }
            else if (sc.target_path == cgltf_animation_path_type_scale) { dc.path = AnimPath::Scale; comps = 3; }
            else continue;

            cgltf_size count = sc.sampler->input->count;
            dc.times.resize(count);
            dc.values.resize(count * comps);
            for (cgltf_size k = 0; k < count; ++k)
            {
                cgltf_accessor_read_float(sc.sampler->input, k, &dc.times[k], 1);
                cgltf_accessor_read_float(sc.sampler->output, k, &dc.values[k * comps], comps);
                if (dc.times[k] > da.duration) da.duration = dc.times[k];
            }
            da.channels.push_back(std::move(dc));
        }
        // v4.1.0: Classify Walk/Run clips ONLY (never Idle/Ride/Fall/Climb) and compute per-clip Hips Y bounds so damping never lifts feet or saddles!
        std::string lowName = da.name;
        for (char& ch : lowName) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
        bool isWalkClip = (lowName.find("walk") != std::string::npos);
        bool isRunClip  = (lowName.find("run") != std::string::npos);
        da.isLocomotionClip = (isWalkClip || isRunClip);
        da.soleFloorLiftY = isWalkClip ? 0.030f : (isRunClip ? 0.026f : 0.0f);
        for (const auto& ch : da.channels)
        {
            if (ch.path != AnimPath::Translation || ch.targetNode < 0 || ch.targetNode >= static_cast<int>(m_nodes.size())) continue;
            const std::string& nn = m_nodes[ch.targetNode].name;
            if (nn != "Hips" && nn != "mixamorig:Hips") continue;
            size_t nKeys = ch.values.size() / 3;
            if (nKeys > 0)
            {
                float mn = 1e9f, sum = 0.0f;
                for (size_t k = 0; k < nKeys; ++k) { float yv = ch.values[k * 3 + 1]; mn = std::min(mn, yv); sum += yv; }
                da.hipsMinY = mn;
                da.hipsMeanY = sum / static_cast<float>(nKeys);
                da.hasHipsYBounds = true;
            }
        }
    }

    cgltf_free(data);
    ComputeWorldMatrices();
    ComputeBounds();
    BuildBatches(device);
    m_cpuMeshes.clear();
    m_cpuMeshes.shrink_to_fit();
    return true;
}

int GltfModel::FindAnimation(const std::string& substr) const
{
    std::string target = substr;
    std::transform(target.begin(), target.end(), target.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    for (size_t i = 0; i < m_animations.size(); ++i)
    {
        std::string n = m_animations[i].name;
        std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        if (n.find(target) != std::string::npos) return static_cast<int>(i);
    }
    return m_animations.empty() ? -1 : 0;
}

void GltfModel::UpdateAnimation(int animIndex, float timeSec)
{
    if (animIndex < 0 || animIndex >= static_cast<int>(m_animations.size()))
    {
        ComputeWorldMatrices();
        return;
    }
    for (auto& n : m_nodes)
    {
        n.animT = n.baseT;
        n.animR = n.baseR;
        n.animS = n.baseS;
    }
    const GltfAnimation& anim = m_animations[animIndex];
    if (anim.duration <= 0.0001f) { ComputeWorldMatrices(); return; }
    if (!std::isfinite(timeSec)) timeSec = 0.0f;
    float t = std::fmod(timeSec, anim.duration);
    if (t < 0.0f) t += anim.duration;

    for (const auto& ch : anim.channels)
    {
        if (ch.targetNode < 0 || ch.targetNode >= static_cast<int>(m_nodes.size()) || ch.times.empty()) continue;
        size_t i0 = 0, i1 = 0;
        float alpha = 0.0f;
        if (t <= ch.times.front()) { i0 = i1 = 0; }
        else if (t >= ch.times.back()) { i0 = i1 = ch.times.size() - 1; }
        else
        {
            auto it = std::upper_bound(ch.times.begin(), ch.times.end(), t);
            i1 = static_cast<size_t>(it - ch.times.begin());
            i0 = i1 - 1;
            float span = ch.times[i1] - ch.times[i0];
            alpha = (span > 1e-6f) ? ((t - ch.times[i0]) / span) : 0.0f;
        }
        GltfNode& node = m_nodes[ch.targetNode];
        if (ch.path == AnimPath::Translation)
        {
            const float* a = &ch.values[i0 * 3];
            const float* b = &ch.values[i1 * 3];
            float ty = a[1] + (b[1] - a[1]) * alpha;
            // v4.1.0: Damp ONLY upward Hips hop above hipsMeanY in Walk/Run clips + soleFloorLiftY so skinned footwear soles stay >=0.0cm grounded (zero sink, Idle/Ride untouched!)
            if (anim.isLocomotionClip && anim.hasHipsYBounds && (node.name == "Hips" || node.name == "mixamorig:Hips"))
            {
                if (ty > anim.hipsMeanY) ty = anim.hipsMeanY + (ty - anim.hipsMeanY) * 0.40f;
                ty += anim.soleFloorLiftY;
            }
            node.animT = { a[0] + (b[0] - a[0]) * alpha, ty, a[2] + (b[2] - a[2]) * alpha };
        }
        else if (ch.path == AnimPath::Scale)
        {
            const float* a = &ch.values[i0 * 3];
            const float* b = &ch.values[i1 * 3];
            node.animS = { a[0] + (b[0] - a[0]) * alpha, a[1] + (b[1] - a[1]) * alpha, a[2] + (b[2] - a[2]) * alpha };
        }
        else if (ch.path == AnimPath::Rotation)
        {
            const float* a = &ch.values[i0 * 4];
            const float* b = &ch.values[i1 * 4];
            XMVECTOR qa = XMVectorSet(a[0], a[1], a[2], a[3]);
            XMVECTOR qb = XMVectorSet(b[0], b[1], b[2], b[3]);
            if (XMVectorGetX(XMQuaternionDot(qa, qb)) < 0.0f) qb = XMVectorNegate(qb);
            XMVECTOR qr = XMQuaternionSlerp(qa, qb, alpha);
            XMStoreFloat4(&node.animR, qr);
        }
    }
    ComputeWorldMatrices();
}



void GltfModel::ApplyDinoAmbientPose(float timeSec, float seed, bool isHerbivore, bool isFlyer, bool isMoving, float speed)
{
    auto toLower = [](const std::string& s) {
        std::string r = s;
        for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return r;
    };
    auto mulRot = [](GltfNode& n, float rx, float ry, float rz) {
        if (std::fabs(rx) + std::fabs(ry) + std::fabs(rz) < 1e-4f) return;
        XMVECTOR qBase = XMLoadFloat4(&n.animR);
        XMVECTOR qAdd  = XMQuaternionRotationRollPitchYaw(rx, ry, rz);
        XMStoreFloat4(&n.animR, XMQuaternionNormalize(XMQuaternionMultiply(qAdd, qBase)));
    };

    float t = timeSec + seed * 13.7f;
    float breathe = std::sin(t * 2.1f);
    // Smooth 7.5-second seeded ambient behavior cycle when stationary (feet stay 100% planted!)
    float cycle = std::fmod(std::fabs(t * 0.135f + seed * 2.3f), 4.0f);
    int routine = static_cast<int>(cycle); // 0: head scan, 1: graze/sniff, 2: alert tilt, 3: calm sway
    float frac = cycle - static_cast<float>(routine);
    float env = std::sin(std::clamp(frac, 0.0f, 1.0f) * 3.14159265f); // smooth 0->1->0 ease
    env = env * env * (3.0f - 2.0f * env);
    float idleW = isMoving ? std::clamp(1.0f - speed * 0.35f, 0.15f, 0.35f) : 1.0f;

    float neckPitch = 0.0f, neckYaw = 0.0f, headYaw = 0.0f, headRoll = 0.0f, jawPitch = 0.0f;
    if (isFlyer && !isMoving)
    {
        // Pteranodon perched on ground/rooftop: alert head bob & subtle wing tuck
        headYaw = 0.28f * std::sin(t * 1.4f) * env;
        neckPitch = 0.08f * std::sin(t * 2.6f);
    }
    else if (routine == 0)
    {
        // Curious left-right head scan
        neckYaw = 0.24f * std::sin(frac * 6.28318f) * env * idleW;
        headYaw = 0.22f * std::sin(frac * 6.28318f + 0.4f) * env * idleW;
        headRoll = 0.10f * std::cos(frac * 6.28318f) * env * idleW;
    }
    else if (routine == 1)
    {
        if (isHerbivore)
        {
            // Herbivore grazing / sniffing dip toward grass
            neckPitch = 0.34f * env * idleW + 0.05f * std::sin(t * 5.2f) * env * idleW;
            headYaw   = 0.14f * std::sin(t * 2.8f) * env * idleW;
        }
        else
        {
            // Carnivore high scent-sniff & subtle jaw flex
            neckPitch = -0.18f * env * idleW;
            headRoll  =  0.16f * std::sin(t * 2.4f) * env * idleW;
            jawPitch  =  0.14f * env * idleW;
        }
    }
    else if (routine == 2)
    {
        // Alert head-tilt listening
        headRoll = 0.18f * ((static_cast<int>(seed * 10.0f) % 2 == 0) ? 1.0f : -1.0f) * env * idleW;
        neckYaw  = 0.16f * env * idleW;
    }

    int tailIdx = 0;
    for (auto& n : m_nodes)
    {
        std::string nm = toLower(n.name);
        if (nm.find("body") != std::string::npos || nm.find("spine") != std::string::npos || nm.find("chest") != std::string::npos)
            mulRot(n, 0.025f * breathe, 0.02f * std::sin(t * 0.9f) * idleW, 0.0f);
        else if (nm.find("neck") != std::string::npos)
            mulRot(n, neckPitch + 0.02f * breathe, neckYaw, 0.0f);
        else if (nm.find("head") != std::string::npos)
            mulRot(n, 0.02f * breathe + (isHerbivore ? 0.0f : -0.04f * env * idleW), headYaw, headRoll);
        else if (nm.find("jaw") != std::string::npos)
            mulRot(n, jawPitch, 0.0f, 0.0f);
        else if (nm.find("tail") != std::string::npos)
        {
            ++tailIdx;
            float phase = t * (isMoving ? 3.2f : 1.55f) - static_cast<float>(tailIdx) * 0.65f;
            mulRot(n, 0.02f * std::cos(phase), (0.10f + 0.03f * tailIdx) * std::sin(phase), 0.0f);
        }
        else if (isFlyer && !isMoving && nm.find("wing") != std::string::npos)
        {
            float sgn = (nm.find("wingl") != std::string::npos) ? 1.0f : -1.0f;
            mulRot(n, 0.0f, 0.0f, sgn * (-0.38f + 0.04f * breathe));
        }
        else if (!isFlyer && isMoving && (nm == "legl" || nm == "legr" || nm.find("thigh") != std::string::npos || nm.find("hip_l") != std::string::npos || nm.find("hip_r") != std::string::npos))
        {
            // v4.4.0: Weighty alternating dinosaur leg stride so wild, companion, AND mounted dinos visibly walk/run (zero rigid skating!)
            float strideFreq = std::clamp(2.8f + speed * 0.48f, 3.2f, 7.2f);
            float stridePhase = timeSec * strideFreq + seed * 6.28318f;
            bool isLeft = (nm == "legl" || nm.find("_l") != std::string::npos || nm.find("left") != std::string::npos);
            float legSwing = std::sin(stridePhase + (isLeft ? 0.0f : 3.14159265f)) * std::clamp(0.28f + speed * 0.025f, 0.28f, 0.48f);
            mulRot(n, legSwing, 0.0f, 0.0f);
        }
        else if (!isFlyer && isMoving && (nm == "root" || nm == "hips" || nm == "pelvis"))
        {
            // Subtle non-negative vertical stride heave (feet never dip below y=0!)
            float strideFreq = std::clamp(2.8f + speed * 0.48f, 3.2f, 7.2f);
            float stridePhase = timeSec * strideFreq + seed * 6.28318f;
            float lift = std::fabs(std::sin(stridePhase)) * 0.045f;
            n.animT.y += lift;
            mulRot(n, 0.0f, std::sin(stridePhase) * 0.04f, std::cos(stridePhase) * 0.03f);
        }
    }
    ComputeWorldMatrices();
}



void GltfModel::ApplyFlyerGroundPose(bool moving, float flapPhase, float timeSec)
{
    // Grounded flyer: folded/perched idle, or a shallow flap while walking/taking off.
    // Downstroke is clamped so wing tips stay above the pavement.
    auto toLower = [](std::string r) {
        for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return r;
    };
    auto addRot = [](GltfNode& n, float rx, float ry, float rz) {
        if (std::fabs(rx) + std::fabs(ry) + std::fabs(rz) < 1e-5f) return;
        XMVECTOR qCur = XMLoadFloat4(&n.animR);
        XMVECTOR qAdd = XMQuaternionRotationRollPitchYaw(rx, ry, rz);
        XMStoreFloat4(&n.animR, XMQuaternionNormalize(XMQuaternionMultiply(qAdd, qCur)));
    };
    float flap = moving ? std::sin(flapPhase) : 0.0f;
    float fold = moving ? 0.35f : 1.05f;
    float stroke = moving ? std::clamp(flap * 0.28f, -0.08f, 0.32f) : 0.22f;
    (void)timeSec;
    for (auto& n : m_nodes)
    {
        const std::string nm = toLower(n.name);
        if (nm == "wing_l" || nm == "wingl_in")
            addRot(n, 0.0f, fold, -stroke);
        else if (nm == "fore_l" || nm == "wingl_out")
            addRot(n, 0.0f, fold * 0.7f, -stroke * 0.5f);
        else if (nm == "finger_l")
            addRot(n, 0.0f, fold * 0.45f, 0.0f);
        else if (nm == "wing_r" || nm == "wingr_in")
            addRot(n, 0.0f, -fold, stroke);
        else if (nm == "fore_r" || nm == "wingr_out")
            addRot(n, 0.0f, -fold * 0.7f, stroke * 0.5f);
        else if (nm == "finger_r")
            addRot(n, 0.0f, -fold * 0.45f, 0.0f);
        else if (nm == "pteranodon" || nm == "torso")
            addRot(n, moving ? -0.08f : -0.18f, 0.0f, 0.0f);
    }
    ComputeWorldMatrices();
}

void GltfModel::ApplyFlyerWingPose(float flapPhase, float flapAmp, float glideBlend, float bankRoll, float pitch, float timeSec)
{
    // v3.0.0 audit fix: drives the artist rig bones Wing_L/Fore_L/Finger_L and Wing_R/Fore_R/Finger_R
    // (plus legacy WingL_In/WingL_Out names). Rotations are ADDITIVE deltas composed on top of the
    // current bind/clip pose (animR), never absolute overwrites, so the Glide/Flap/Bank clips stay intact.
    auto toLower = [](std::string r) {
        for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return r;
    };
    auto addRot = [](GltfNode& n, float rx, float ry, float rz) {
        if (std::fabs(rx) + std::fabs(ry) + std::fabs(rz) < 1e-5f) return;
        XMVECTOR qCur = XMLoadFloat4(&n.animR);
        XMVECTOR qAdd = XMQuaternionRotationRollPitchYaw(rx, ry, rz);
        // Local-space delta applied after the clip rotation.
        XMStoreFloat4(&n.animR, XMQuaternionNormalize(XMQuaternionMultiply(qAdd, qCur)));
    };

    // Asymmetric pterosaur wingbeat: powerful downstroke, slower recovery upstroke.
    float s = std::sin(flapPhase);
    float asym = s + 0.22f * std::sin(2.0f * flapPhase - 0.55f);
    // v3.3.0: Multi-segment organic wing flex (shoulder -> elbow -> wrist/finger phase lag + camber twist)
    float outerLag = std::sin(flapPhase - 0.95f) + 0.24f * std::sin(2.0f * (flapPhase - 0.95f));
    float tipLag   = std::sin(flapPhase - 1.75f) + 0.16f * std::sin(2.0f * (flapPhase - 1.75f));
    float wristPitch = std::cos(flapPhase - 0.65f) * 0.18f;
    float thermal  = std::sin(timeSec * 1.35f) * 0.045f + std::cos(timeSec * 0.82f) * 0.03f;

    float activeFlap = flapAmp * (1.0f - glideBlend * 0.86f);
    float glideDihedral = glideBlend * (0.14f - std::clamp(pitch, -0.35f, 0.45f) * 0.35f);
    float innerAngle = asym * activeFlap * 0.56f + glideDihedral + thermal * glideBlend;
    float outerAngle = outerLag * activeFlap * 0.52f + glideDihedral * 0.30f - thermal * 0.8f * glideBlend;
    float tipAngle   = tipLag * activeFlap * 0.38f + wristPitch * activeFlap;
    float wingSweep  = std::cos(flapPhase) * activeFlap * 0.18f - std::max(0.0f, pitch) * 0.28f;
    float bodyHeave  = -std::sin(flapPhase - 0.42f) * activeFlap * 0.14f;
    float bodyPitch  = std::cos(flapPhase - 0.3f) * activeFlap * 0.06f;

    innerAngle = std::clamp(innerAngle, -0.75f, 0.75f);
    outerAngle = std::clamp(outerAngle, -0.55f, 0.55f);
    tipAngle   = std::clamp(tipAngle, -0.35f, 0.35f);
    wingSweep  = std::clamp(wingSweep, -0.45f, 0.45f);

    for (auto& n : m_nodes)
    {
        const std::string nm = toLower(n.name);
        // Wings extend along +/-X with bone axes aligned to the model, so the flap stroke is a
        // rotation about local Z; left and right use opposite signs for a symmetric wingbeat.
        if (nm == "wing_l" || nm == "wingl_in")
            addRot(n, 0.0f, wingSweep, -(innerAngle + bankRoll * 0.12f));
        else if (nm == "fore_l" || nm == "wingl_out")
            addRot(n, 0.0f, wingSweep * 0.6f, -outerAngle);
        else if (nm == "finger_l")
            addRot(n, 0.0f, wingSweep * 0.3f, -tipAngle);
        else if (nm == "wing_r" || nm == "wingr_in")
            addRot(n, 0.0f, -wingSweep, innerAngle - bankRoll * 0.12f);
        else if (nm == "fore_r" || nm == "wingr_out")
            addRot(n, 0.0f, -wingSweep * 0.6f, outerAngle);
        else if (nm == "finger_r")
            addRot(n, 0.0f, -wingSweep * 0.3f, tipAngle);
        else if (nm == "pteranodon" || nm == "torso")
        {
            n.animT.y = n.animT.y + std::clamp(bodyHeave, -0.16f, 0.16f);
            addRot(n, bodyPitch, 0.0f, 0.0f);
        }
        else if (nm == "head")
        {
            // Aerodynamic head stabilization: counter-pitch and look slightly into turns.
            addRot(n, -bodyPitch * 0.75f - pitch * 0.25f, -bankRoll * 0.35f, 0.0f);
        }
    }
    ComputeWorldMatrices();
}

void GltfModel::ApplyUpperBodyPose(const UpperBodyPose& pose)
{
    if (!pose.active) return;
    // Ensure node world matrices are current so we can map character-space rotations
    // cleanly into ANY rig's exact bone-local frame (Mixamo, ReadyPlayerMe, Microsoft Rocketbox Bip01, etc.)!
    ComputeWorldMatrices();

    auto toLower = [](const std::string& s) {
        std::string r = s;
        for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return r;
    };
    auto jointName = [&](const std::string& s) {
        std::string r = toLower(s);
        size_t colon = r.find_last_of(':');
        if (colon != std::string::npos) r = r.substr(colon + 1);
        if (r.rfind("bip01 ", 0) == 0) r = r.substr(6);
        std::string out;
        out.reserve(r.size());
        for (char c : r) if (c != ' ' && c != '_') out.push_back(c);
        return out;
    };
    auto isZero = [](const XMFLOAT3& e) {
        return std::fabs(e.x) < 1e-5f && std::fabs(e.y) < 1e-5f && std::fabs(e.z) < 1e-5f;
    };

    // v4.3.0: Rig-Independent Character-Space Quaternion Posing!
    // In canonical glTF character space: +X = Character Left, +Y = Character Up, +Z = Character Forward.
    // For any bone with current world rotation R_world (normalized 3x3 basis of node.worldMatrix):
    //   A desired character-space rotation around axis_char by angle maps into bone-local space as:
    //     axis_local = normalize(axis_char * R_world^T)   (row-vector DirectXMath convention)
    //     q_new_local = normalize(RotAxis(axis_local, angle) * q_cur)
    //   Proof: (u_local * R_delta) * R_world = u_local * (R_world * R_char * R_world^T) * R_world = u_world * R_char!
    //   This guarantees 100% identical, anatomically human motion on Mixamo/RPM AND Rocketbox Bip01 (ZERO twisted arms!).
    auto findBone = [&](const char* exact1, const char* exact2, const char* exact3) -> int {
        std::string k1 = exact1 ? toLower(exact1) : std::string();
        std::string k2 = exact2 ? toLower(exact2) : std::string();
        std::string k3 = exact3 ? toLower(exact3) : std::string();
        for (size_t i = 0; i < m_nodes.size(); ++i)
        {
            std::string jn = jointName(m_nodes[i].name);
            if (jn == k1 || (!k2.empty() && jn == k2) || (!k3.empty() && jn == k3))
                return static_cast<int>(i);
        }
        return -1;
    };

    auto applyCharSpaceRot = [&](int nodeIdx, XMVECTOR axisChar, float angleRad) {
        if (nodeIdx < 0 || std::fabs(angleRad) < 1e-5f) return;
        XMMATRIX W = XMLoadFloat4x4(&m_nodes[nodeIdx].worldMatrix);
        // Orthonormalize 3x3 rows of W (removing any node scale)
        XMVECTOR r0 = XMVector3Normalize(W.r[0]);
        XMVECTOR r1 = XMVector3Normalize(W.r[1]);
        XMVECTOR r2 = XMVector3Normalize(W.r[2]);
        XMMATRIX Rw(r0, r1, r2, XMVectorSet(0.0f, 0.0f, 0.0f, 1.0f));
        XMMATRIX RwT = XMMatrixTranspose(Rw);
        XMVECTOR axisLocal = XMVector3Normalize(XMVector3TransformNormal(XMVector3Normalize(axisChar), RwT));
        if (XMVectorGetX(XMVector3LengthSq(axisLocal)) < 1e-6f) return;
        XMVECTOR qDelta = XMQuaternionRotationAxis(axisLocal, angleRad);
        XMVECTOR qCur = XMLoadFloat4(&m_nodes[nodeIdx].animR);
        XMStoreFloat4(&m_nodes[nodeIdx].animR, XMQuaternionNormalize(XMQuaternionMultiply(qDelta, qCur)));
    };

    const XMVECTOR cRight = XMVectorSet(-1.0f, 0.0f, 0.0f, 0.0f); // Pitch forward around character Right (-X)
    const XMVECTOR cUp    = XMVectorSet( 0.0f, 1.0f, 0.0f, 0.0f); // Yaw turn around character Up (+Y)
    const XMVECTOR cFwd   = XMVectorSet( 0.0f, 0.0f, 1.0f, 0.0f); // Roll lean around character Forward (+Z)

    auto poseTorso = [&](int idx, const XMFLOAT3& e) {
        if (idx < 0 || isZero(e)) return;
        float pitchFwd = std::clamp(e.x, -0.58f, 0.72f);
        float yawTurn  = std::clamp(e.y, -0.78f, 0.78f);
        float rollLean = std::clamp(e.z, -0.45f, 0.45f);
        // v4.4.0: In DirectXMath row-vector convention, rotating torso (+Y) by -pitchFwd around cRight (-X) leans forward (+Z)
        applyCharSpaceRot(idx, cRight, -pitchFwd);
        applyCharSpaceRot(idx, cUp,    yawTurn);
        applyCharSpaceRot(idx, cFwd,   rollLean);
    };

    auto poseUpperArm = [&](int idx, const XMFLOAT3& e, bool isRight) {
        if (idx < 0 || isZero(e)) return;
        // v4.4.0: Strict forward human shoulder ROM — NEVER bends behind the back!
        // In DirectXMath row-vector convention, arm hangs down (-Y); rotating by +raiseFwd around cRight (-X)
        // swings (0,-1,0) -> (0, -cos(a), +sin(a)) strictly FORWARD (+Z) in front of the chest/face!
        float raiseFwd  = std::clamp(e.x, -0.12f, 1.85f); // + raises arm forward/up toward +Z/+Y
        float swingIn   = std::clamp(e.y, -0.45f, 0.85f); // + swings arm inward toward chest
        float abductOut = std::clamp(e.z, -0.20f, 1.15f); // + raises arm outward away from torso
        float s = isRight ? 1.0f : -1.0f;
        applyCharSpaceRot(idx, cRight,  raiseFwd);
        // Abduct outward: Right arm swings toward -X (negative roll around +Z); Left arm toward +X (positive roll around +Z)
        applyCharSpaceRot(idx, cFwd,   -abductOut * s);
        // Swing inward across chest around +Y
        applyCharSpaceRot(idx, cUp,    -swingIn * s);
    };

    auto poseForeArm = [&](int idx, const XMFLOAT3& e, bool isRight) {
        if (idx < 0 || isZero(e)) return;
        // v4.4.0: Strict human elbow hinge — +flex around cRight (-X) bends forearm forward/upward [0, 1.75 rad], NEVER backwards!
        float flex = std::clamp(e.x, 0.0f, 1.75f);
        if (flex > 1e-4f)
            applyCharSpaceRot(idx, cRight, flex);
        (void)isRight;
    };

    // Apply parent-to-child and refresh world matrices between hierarchy levels so child bones
    // always transform using their up-to-date post-parent world orientation!
    int iSpine = findBone("spine", nullptr, nullptr);
    int iChest = findBone("spine2", "chest", nullptr);
    int iHead  = findBone("head", nullptr, nullptr);
    poseTorso(iSpine, pose.spineEuler);
    if (iSpine >= 0 && !isZero(pose.spineEuler)) ComputeWorldMatrices();
    poseTorso(iChest, pose.chestEuler);
    if (iChest >= 0 && !isZero(pose.chestEuler)) ComputeWorldMatrices();
    poseTorso(iHead, pose.headEuler);

    // v4.3.0: Anatomical Scapulo-Humeral Rhythm — distribute 35% of arm raise/abduction to the Clavicle
    // (RightShoulder/LeftShoulder on Mixamo/RPM, Bip01 R/L Clavicle on Rocketbox) and 65% to UpperArm
    // so linear-blend skinning preserves full deltoid volume with ZERO skinny-shoulder pinch!
    int iClavR = findBone("rightshoulder", "rclavicle", "clavicler");
    int iClavL = findBone("leftshoulder",  "lclavicle", "claviclel");
    auto poseClavicle = [&](int idx, const XMFLOAT3& e, bool isRight) {
        if (idx < 0 || isZero(e)) return;
        float raiseFwd  = std::clamp(e.x, -0.12f, 1.85f) * 0.35f;
        float abductOut = std::clamp(e.z, -0.20f, 1.15f) * 0.35f;
        float s = isRight ? 1.0f : -1.0f;
        applyCharSpaceRot(idx, cRight,  raiseFwd);
        applyCharSpaceRot(idx, cFwd,   -abductOut * s);
    };
    poseClavicle(iClavR, pose.armREuler, true);
    poseClavicle(iClavL, pose.armLEuler, false);
    if ((iClavR >= 0 && !isZero(pose.armREuler)) || (iClavL >= 0 && !isZero(pose.armLEuler)))
        ComputeWorldMatrices();

    int iArmR = findBone("rightarm", "upperarmr", "rupperarm");
    int iArmL = findBone("leftarm", "upperarml", "lupperarm");
    XMFLOAT3 armRRem = (iClavR >= 0) ? XMFLOAT3{ pose.armREuler.x * 0.65f, pose.armREuler.y, pose.armREuler.z * 0.65f } : pose.armREuler;
    XMFLOAT3 armLRem = (iClavL >= 0) ? XMFLOAT3{ pose.armLEuler.x * 0.65f, pose.armLEuler.y, pose.armLEuler.z * 0.65f } : pose.armLEuler;
    poseUpperArm(iArmR, armRRem, true);
    poseUpperArm(iArmL, armLRem, false);
    if ((iArmR >= 0 && !isZero(pose.armREuler)) || (iArmL >= 0 && !isZero(pose.armLEuler)))
        ComputeWorldMatrices();

    int iForeR = findBone("rightforearm", "forearmr", "rforearm");
    int iForeL = findBone("leftforearm", "forearml", "lforearm");
    poseForeArm(iForeR, pose.foreArmREuler, true);
    poseForeArm(iForeL, pose.foreArmLEuler, false);

    ComputeWorldMatrices();
}

XMMATRIX GltfModel::GetJointWorldMatrix(const char* nameSubstr) const
{
    std::string key = nameSubstr ? nameSubstr : "";
    for (char& c : key) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    for (const auto& n : m_nodes)
    {
        std::string ln = n.name;
        for (char& c : ln) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        if (ln.find(key) != std::string::npos)
            return XMLoadFloat4x4(&n.worldMatrix);
    }
    return XMMatrixIdentity();
}

XMMATRIX GltfModel::GetRightHandWorldMatrix(const XMMATRIX& modelRootWorld) const
{
    for (const auto& n : m_nodes)
    {
        if (n.name == "RightHand" || n.name == "mixamorig:RightHand" || n.name == "mixamorigRightHand")
            return XMMatrixTranslation(0.0f, 0.05f, 0.02f) * XMLoadFloat4x4(&n.worldMatrix) * modelRootWorld;
    }
    XMMATRIX forearmW = GetJointWorldMatrix("ForearmR");
    return XMMatrixTranslation(-0.016f, -0.201f, 0.172f) * forearmW * modelRootWorld;
}

XMMATRIX GltfModel::GetLeftHandWorldMatrix(const XMMATRIX& modelRootWorld) const
{
    for (const auto& n : m_nodes)
    {
        if (n.name == "LeftHand" || n.name == "mixamorig:LeftHand" || n.name == "mixamorigLeftHand")
            return XMMatrixTranslation(0.0f, 0.05f, 0.02f) * XMLoadFloat4x4(&n.worldMatrix) * modelRootWorld;
    }
    XMMATRIX forearmW = GetJointWorldMatrix("ForearmL");
    return XMMatrixTranslation(0.016f, -0.201f, 0.172f) * forearmW * modelRootWorld;
}

bool GltfModel::GetExactJointWorldMatrix(const char* exactName, const XMMATRIX& modelRootWorld, XMMATRIX& outWorld) const
{
    auto norm = [](std::string r) {
        for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        size_t colon = r.find_last_of(':');
        if (colon != std::string::npos) r = r.substr(colon + 1);
        return r;
    };
    const std::string key = norm(exactName ? exactName : "");
    for (const auto& n : m_nodes)
    {
        if (norm(n.name) == key)
        {
            outWorld = XMLoadFloat4x4(&n.worldMatrix) * modelRootWorld;
            return true;
        }
    }
    return false;
}

void GltfModel::ApplyFingerGripCurl(bool rightHand, float amount)
{
    // soldier.glb (Mixamo/ReadyPlayerMe rig): finger bones run along local +Y; a POSITIVE local-X
    // rotation curls the fingertips back toward the palm (+Z of the hand) into a closed grip.
    const std::string side = rightHand ? "righthand" : "lefthand";
    bool any = false;
    for (auto& n : m_nodes)
    {
        std::string jn = n.name;
        for (char& c : jn) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        size_t colon = jn.find_last_of(':');
        if (colon != std::string::npos) jn = jn.substr(colon + 1);
        if (jn.rfind(side, 0) != 0 || jn.size() <= side.size()) continue;
        const std::string rest = jn.substr(side.size());
        float ang = 0.0f;
        const char last = rest.back();
        if (rest.rfind("thumb", 0) == 0)
        {
            if (last == '2') ang = 0.45f;
            else if (last == '3') ang = 0.55f;
        }
        else if (rest.rfind("index", 0) == 0 || rest.rfind("middle", 0) == 0 || rest.rfind("ring", 0) == 0 || rest.rfind("pinky", 0) == 0)
        {
            if (last == '1') ang = 0.95f;
            else if (last == '2') ang = 1.25f;
            else if (last == '3') ang = 0.95f;
        }
        if (ang == 0.0f) continue;
        XMVECTOR qCur = XMLoadFloat4(&n.animR);
        XMVECTOR qAdd = XMQuaternionRotationRollPitchYaw(ang * amount, 0.0f, 0.0f);
        XMStoreFloat4(&n.animR, XMQuaternionNormalize(XMQuaternionMultiply(qAdd, qCur)));
        any = true;
    }
    if (any) ComputeWorldMatrices();
}

void GltfModel::ComputeWorldMatrices()
{
    std::function<void(int, const XMMATRIX&)> visit = [&](int idx, const XMMATRIX& parentWorld) {
        GltfNode& n = m_nodes[idx];
        XMMATRIX local;
        if (n.hasMatrix)
        {
            local = XMLoadFloat4x4(&n.baseMatrix);
        }
        else
        {
            XMMATRIX S = XMMatrixScaling(n.animS.x, n.animS.y, n.animS.z);
            XMMATRIX R = XMMatrixRotationQuaternion(XMLoadFloat4(&n.animR));
            XMMATRIX T = XMMatrixTranslation(n.animT.x, n.animT.y, n.animT.z);
            local = S * R * T;
        }
        XMMATRIX world = local * parentWorld;
        XMStoreFloat4x4(&n.worldMatrix, world);
        for (int child : n.children) visit(child, world);
    };
    XMMATRIX id = XMMatrixIdentity();
    for (int root : m_rootNodes) visit(root, id);
}

namespace
{
struct BatchGroup
{
    int materialIndex = -1;
    std::vector<PbrVertex> verts;
    std::vector<uint32_t> indices;
};

bool SameSrv(const ComPtr<ID3D11ShaderResourceView>& a, const ComPtr<ID3D11ShaderResourceView>& b)
{
    return a.Get() == b.Get();
}

bool NearlyEq(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// Two materials belong to the same batch group when they bind the same textures and
// carry the same alpha mode / factors (so one ObjectCB + SRV set shades both).
bool SameMaterialGroup(const PbrMaterial& a, const PbrMaterial& b)
{
    return SameSrv(a.baseColorSRV, b.baseColorSRV) &&
           SameSrv(a.normalSRV, b.normalSRV) &&
           SameSrv(a.roughSRV, b.roughSRV) &&
           a.isTransparent == b.isTransparent &&
           a.bodyPart == b.bodyPart && // keep tintable BodyPaint separate from untinted glass/tires/trim
           a.isGlass == b.isGlass &&
           a.normalFlipY == b.normalFlipY &&
           a.nightEmissive == b.nightEmissive &&
           NearlyEq(a.alphaCutoff, b.alphaCutoff) &&
           NearlyEq(a.metallicFactor, b.metallicFactor) &&
           NearlyEq(a.roughnessFactor, b.roughnessFactor) &&
           NearlyEq(a.uvScale, b.uvScale) &&
           NearlyEq(a.emissiveBoost, b.emissiveBoost) &&
           NearlyEq(a.baseColorFactor.x, b.baseColorFactor.x) &&
           NearlyEq(a.baseColorFactor.y, b.baseColorFactor.y) &&
           NearlyEq(a.baseColorFactor.z, b.baseColorFactor.z) &&
           NearlyEq(a.baseColorFactor.w, b.baseColorFactor.w);
}

bool CreateVBIB(ID3D11Device* device, const std::vector<PbrVertex>& verts, const std::vector<uint32_t>& indices,
                ComPtr<ID3D11Buffer>& vb, ComPtr<ID3D11Buffer>& ib)
{
    if (verts.empty() || indices.empty()) return false;
    D3D11_BUFFER_DESC vbd = {};
    vbd.ByteWidth = static_cast<UINT>(verts.size() * sizeof(PbrVertex));
    vbd.Usage = D3D11_USAGE_IMMUTABLE;
    vbd.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA vi = { verts.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&vbd, &vi, &vb))) return false;

    D3D11_BUFFER_DESC ibd = {};
    ibd.ByteWidth = static_cast<UINT>(indices.size() * sizeof(uint32_t));
    ibd.Usage = D3D11_USAGE_IMMUTABLE;
    ibd.BindFlags = D3D11_BIND_INDEX_BUFFER;
    D3D11_SUBRESOURCE_DATA ii = { indices.data(), 0, 0 };
    if (FAILED(device->CreateBuffer(&ibd, &ii, &ib))) return false;
    return true;
}
}

void GltfModel::ComputeBounds()
{
    // Accurate bounds over every mesh instance, transformed by its node's bind-pose world matrix.
    bool any = false;
    XMFLOAT3 mn = { 0, 0, 0 }, mx = { 0, 0, 0 };
    for (const auto& node : m_nodes)
    {
        if (node.meshIndex < 0 || node.meshIndex >= static_cast<int>(m_cpuMeshes.size())) continue;
        XMMATRIX world = XMLoadFloat4x4(&node.worldMatrix);
        for (const auto& prim : m_cpuMeshes[node.meshIndex])
        {
            for (const auto& v : prim.verts)
            {
                XMFLOAT3 wp;
                XMStoreFloat3(&wp, XMVector3TransformCoord(XMLoadFloat3(&v.pos), world));
                if (!std::isfinite(wp.x) || !std::isfinite(wp.y) || !std::isfinite(wp.z)) continue;
                if (!any) { mn = mx = wp; any = true; continue; }
                mn.x = std::min(mn.x, wp.x); mn.y = std::min(mn.y, wp.y); mn.z = std::min(mn.z, wp.z);
                mx.x = std::max(mx.x, wp.x); mx.y = std::max(mx.y, wp.y); mx.z = std::max(mx.z, wp.z);
            }
        }
    }
    if (!any)
    {
        m_minY = 0.0f;
        m_maxY = 2.0f;
        m_radius = 1.5f;
        return;
    }
    m_minY = mn.y;
    m_maxY = mx.y;
    float rx = std::max(std::fabs(mn.x), std::fabs(mx.x));
    float rz = std::max(std::fabs(mn.z), std::fabs(mx.z));
    m_radius = std::max(0.1f, std::sqrt(rx * rx + rz * rz));
}

bool GltfModel::LoadVehicle(ID3D11Device* device, ID3D11DeviceContext* ctx, const std::string& path)
{
    m_isVehicleRig = true;
    bool ok = Load(device, ctx, path);
    m_isVehicleRig = false;
    return ok;
}

void GltfModel::BuildBatches(ID3D11Device* device)
{
    m_batches.clear();
    m_shadowVB.Reset();
    m_shadowIB.Reset();
    m_shadowIndexCount = 0;
    m_batched = false;
    m_hasAlphaMask = false;
    m_batchesUseNodePalette = false;
    m_opaqueBatchCount = 0;
    m_transparentBatchCount = 0;

    // Skinned models (e.g. soldier.glb) keep their per-primitive path: joints index a
    // per-skin palette, so merging across skins would be incorrect.
    if (m_anySkin || !m_skins.empty()) return;

    const bool animated = !m_animations.empty();
    if (animated && m_nodes.size() > static_cast<size_t>(MAX_BONES)) return; // cannot address nodes as bones
    const bool useVehRig = m_isVehicleRig && !animated;
    const bool bakeStatic = !animated;
    m_batchesUseNodePalette = animated || useVehRig;
    m_vehRigReady = useVehRig;

    auto toLowerStr = [](const std::string& s) {
        std::string r = s;
        for (char& c : r) if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return r;
    };
    auto fullNodeName = [&](int ni) {
        std::string acc;
        int cur = ni;
        for (int depth = 0; depth < 4 && cur >= 0 && cur < static_cast<int>(m_nodes.size()); ++depth)
        {
            acc += " " + m_nodes[cur].name;
            cur = m_nodes[cur].parent;
        }
        return acc;
    };
    auto isWheelNodeName = [&](const std::string& nm) {
        std::string l = toLowerStr(nm);
        // "steering_wheel" contains "wheel" but is cabin interior, not a road wheel.
        if (l.find("steering") != std::string::npos || l.find("steer") != std::string::npos ||
            l.find("dash") != std::string::npos || l.find("interior") != std::string::npos ||
            l.find("cockpit") != std::string::npos)
            return false;
        return l.find("wheel") != std::string::npos || l.find("tire") != std::string::npos ||
               l.find("tyre") != std::string::npos || l.find("_rim") != std::string::npos ||
               l.find("rim_") != std::string::npos || l.find("roda") != std::string::npos;
    };
    auto isCabinInteriorName = [&](const std::string& nm) {
        std::string l = toLowerStr(nm);
        static const char* kKeys[] = { "seat", "carpet", "interior", "leather", "dash", "console",
                                      "cockpit", "floor", "carbon_fibre_trim", "steering" };
        for (const char* k : kKeys) if (l.find(k) != std::string::npos) return true;
        return false;
    };
    auto isDoorFLNodeName = [&](const std::string& nm) {
        std::string l = toLowerStr(nm);
        return l.find("door_fl") != std::string::npos || l.find("door_lf") != std::string::npos ||
               l.find("door_fr") != std::string::npos || l.find("door_rf") != std::string::npos ||
               l.find("door.l") != std::string::npos || l.find("front_left_door") != std::string::npos;
    };

    // Precompute baked model-space AABB and check if the model already has named wheel/door nodes
    XMFLOAT3 vMn = { 1e9f, 1e9f, 1e9f }, vMx = { -1e9f, -1e9f, -1e9f };
    bool modelHasNamedWheels = false;
    bool modelHasNamedDoorFL = false;
    if (useVehRig)
    {
        for (size_t ni = 0; ni < m_nodes.size(); ++ni)
        {
            const GltfNode& node = m_nodes[ni];
            if (node.meshIndex < 0 || node.meshIndex >= static_cast<int>(m_cpuMeshes.size()) || node.skinIndex >= 0) continue;
            const std::string fName = fullNodeName(static_cast<int>(ni));
            if (isWheelNodeName(fName)) modelHasNamedWheels = true;
            if (isDoorFLNodeName(fName)) modelHasNamedDoorFL = true;
            XMMATRIX nw = XMLoadFloat4x4(&node.worldMatrix);
            for (const auto& prim : m_cpuMeshes[node.meshIndex])
            {
                for (const auto& src : prim.verts)
                {
                    XMFLOAT3 p;
                    XMStoreFloat3(&p, XMVector3TransformCoord(XMLoadFloat3(&src.pos), nw));
                    vMn.x = std::min(vMn.x, p.x); vMx.x = std::max(vMx.x, p.x);
                    vMn.y = std::min(vMn.y, p.y); vMx.y = std::max(vMx.y, p.y);
                    vMn.z = std::min(vMn.z, p.z); vMx.z = std::max(vMx.z, p.z);
                }
            }
        }
    }
    const float vehW = std::max(0.2f, vMx.x - vMn.x);
    const float vehH = std::max(0.2f, vMx.y - vMn.y);
    const float vehL = std::max(0.2f, vMx.z - vMn.z);
    const float vehCX = 0.5f * (vMn.x + vMx.x);
    const float vehCZ = 0.5f * (vMn.z + vMx.z);
    const float estWheelR = std::clamp(vehH * 0.21f, 0.28f, 0.42f);
    const float estFrontZ = vehCZ + vehL * 0.29f;
    const float estRearZ  = vehCZ - vehL * 0.29f;
    XMFLOAT3 pivSum[6] = {};
    uint32_t pivCnt[6] = {};
    float doorFrontZ = vehCZ + vehL * 0.24f;
    float doorMaxZ = -1e9f;
    float doorOuterX = 1e9f;
    bool fallbackDoorBuilt = false;

    std::vector<BatchGroup> groups;
    std::vector<PbrVertex> shadowVerts;
    std::vector<uint32_t> shadowIndices;

    for (size_t ni = 0; ni < m_nodes.size(); ++ni)
    {
        const GltfNode& node = m_nodes[ni];
        if (node.meshIndex < 0 || node.meshIndex >= static_cast<int>(m_cpuMeshes.size())) continue;
        if (node.skinIndex >= 0) continue;
        XMMATRIX nodeWorld = XMLoadFloat4x4(&node.worldMatrix);

        for (const auto& prim : m_cpuMeshes[node.meshIndex])
        {
            const bool hasMat = prim.materialIndex >= 0 && prim.materialIndex < static_cast<int>(m_materials.size());

            // Find or create the material group
            int gi = -1;
            for (size_t g = 0; g < groups.size(); ++g)
            {
                const int gm = groups[g].materialIndex;
                const bool gHasMat = gm >= 0 && gm < static_cast<int>(m_materials.size());
                if (gHasMat != hasMat) continue;
                if (!hasMat || gm == prim.materialIndex || SameMaterialGroup(m_materials[gm], m_materials[prim.materialIndex]))
                {
                    gi = static_cast<int>(g);
                    break;
                }
            }
            if (gi < 0)
            {
                BatchGroup ng;
                ng.materialIndex = hasMat ? prim.materialIndex : -1;
                groups.push_back(std::move(ng));
                gi = static_cast<int>(groups.size()) - 1;
            }

            const bool transparent = hasMat ? m_materials[prim.materialIndex].isTransparent : false;
            BatchGroup& grp = groups[gi];
            const uint32_t base = static_cast<uint32_t>(grp.verts.size());
            const uint32_t shadowBase = static_cast<uint32_t>(shadowVerts.size());

            for (const auto& src : prim.verts)
            {
                PbrVertex v = src;
                if (bakeStatic)
                {
                    // Static model (no animations): bake the node transform into the vertex.
                    XMStoreFloat3(&v.pos, XMVector3TransformCoord(XMLoadFloat3(&src.pos), nodeWorld));
                    XMFLOAT3 n;
                    XMStoreFloat3(&n, XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat3(&src.normal), nodeWorld)));
                    v.normal = n;
                    XMFLOAT3 t;
                    XMStoreFloat3(&t, XMVector3Normalize(XMVector3TransformNormal(XMLoadFloat4(&src.tangent), nodeWorld)));
                    v.tangent = { t.x, t.y, t.z, src.tangent.w };
                    if (useVehRig)
                    {
                        uint32_t boneIdx = 0;
                        const std::string fName = fullNodeName(static_cast<int>(ni));
                        const bool namedWheel = isWheelNodeName(fName);
                        const bool namedDoorFL = isDoorFLNodeName(fName);
                        const float dx = v.pos.x - vehCX;
                        const float dz = v.pos.z - vehCZ;
                        const float dyF = v.pos.y - (vMn.y + estWheelR);
                        const float dFront = std::sqrt(dyF * dyF + (v.pos.z - estFrontZ) * (v.pos.z - estFrontZ));
                        const float dRear  = std::sqrt(dyF * dyF + (v.pos.z - estRearZ) * (v.pos.z - estRearZ));
                        const bool inTightWheelCyl = (!modelHasNamedWheels) && (std::fabs(dx) > vehW * 0.34f) &&
                                                     (v.pos.y < vMn.y + estWheelR * 1.92f) &&
                                                     (dFront < estWheelR * 0.96f || dRear < estWheelR * 0.96f);
                        if (namedWheel || inTightWheelCyl)
                        {
                            if (dx < 0.0f && dz >= 0.0f) boneIdx = 1;      // FL
                            else if (dx >= 0.0f && dz >= 0.0f) boneIdx = 2; // FR
                            else if (dx < 0.0f && dz < 0.0f) boneIdx = 3;   // RL
                            else boneIdx = 4;                               // RR
                        }
                        else if (namedDoorFL && v.pos.x < vehCX &&
                                 !isCabinInteriorName(fName) &&
                                 !(prim.materialIndex >= 0 && prim.materialIndex < static_cast<int>(m_materialNames.size()) &&
                                   isCabinInteriorName(m_materialNames[prim.materialIndex])))
                        {
                            boneIdx = 5; // Driver-side (-X) named front door (zero body tearing!)
                            doorMaxZ = std::max(doorMaxZ, v.pos.z);
                        }
                        v.joints[0] = boneIdx;
                        v.joints[1] = v.joints[2] = v.joints[3] = 0;
                        if (boneIdx == 0)
                        {
                            const bool cabinMat = prim.materialIndex >= 0 &&
                                prim.materialIndex < static_cast<int>(m_materialNames.size()) &&
                                isCabinInteriorName(m_materialNames[prim.materialIndex]);
                            if (isCabinInteriorName(fName) || cabinMat)
                                v.joints[1] = 1; // temporary cabin marker; cleared after the door cut
                        }
                        v.weights[0] = 1.0f;
                        v.weights[1] = v.weights[2] = v.weights[3] = 0.0f;
                        pivSum[boneIdx].x += v.pos.x;
                        pivSum[boneIdx].y += v.pos.y;
                        pivSum[boneIdx].z += v.pos.z;
                        pivCnt[boneIdx] += 1;
                    }
                    else
                    {
                        for (int k = 0; k < 4; ++k) { v.joints[k] = 0; v.weights[k] = 0.0f; }
                    }
                }
                else
                {
                    // Animated rigid hierarchy: vertex stays in node-local space; the node's
                    // animated world matrix is supplied through the bone palette each draw.
                    v.joints[0] = static_cast<uint32_t>(ni);
                    v.joints[1] = v.joints[2] = v.joints[3] = 0;
                    v.weights[0] = 1.0f;
                    v.weights[1] = v.weights[2] = v.weights[3] = 0.0f;
                }
                grp.verts.push_back(v);
                if (!transparent) shadowVerts.push_back(v);
            }
            for (uint32_t idx : prim.indices)
            {
                if (idx >= prim.verts.size()) idx = 0;
                grp.indices.push_back(base + idx);
                if (!transparent) shadowIndices.push_back(shadowBase + idx);
            }
        }
    }

    // v3.1.0 audit fix: only car_suv.glb has named door_lf/door_rf nodes, so every other car
    // bound 0 vertices to driver-door bone 5 and its door never opened. For those cars, cut the
    // left (driver-side) front door out of the body: triangles are clipped against the door-zone
    // planes so the door panel separates cleanly (no stretched boundary triangles), and the
    // inside pieces are bound to bone 5. Wheels (bones 1-4) are never touched.
    if (useVehRig && pivCnt[5] == 0)
    {
        const float flZ = (pivCnt[1] > 0) ? pivSum[1].z / static_cast<float>(pivCnt[1]) : estFrontZ;
        const float rlZ = (pivCnt[3] > 0) ? pivSum[3].z / static_cast<float>(pivCnt[3]) : estRearZ;
        const float doorZFront = flZ - 0.55f;                 // just behind the front wheel arch
        const float doorZRear  = flZ + 0.60f * (rlZ - flZ);   // near the B-pillar
        const float doorYLow   = vMn.y + vehH * 0.24f;        // above the rocker sill
        const float doorYHigh  = vMn.y + vehH * 0.93f;        // below the roofline
        // Outer door shell only: keep the cut on the outer skin so cabin geometry stays put.
        const float doorXCut   = vehCX - 0.74f * (vehW * 0.5f);

        struct ClipPlane { int axis; float value; bool keepLess; };
        const ClipPlane planes[5] = {
            { 0, doorXCut, true },
            { 2, doorZRear, false },
            { 2, doorZFront, true },
            { 1, doorYLow, false },
            { 1, doorYHigh, true },
        };
        auto coord = [](const PbrVertex& v, int axis) { return axis == 0 ? v.pos.x : (axis == 1 ? v.pos.y : v.pos.z); };
        auto lerpV = [](const PbrVertex& a, const PbrVertex& b, float t) {
            PbrVertex o = a;
            o.pos = { a.pos.x + (b.pos.x - a.pos.x) * t, a.pos.y + (b.pos.y - a.pos.y) * t, a.pos.z + (b.pos.z - a.pos.z) * t };
            o.normal = { a.normal.x + (b.normal.x - a.normal.x) * t, a.normal.y + (b.normal.y - a.normal.y) * t, a.normal.z + (b.normal.z - a.normal.z) * t };
            o.uv = { a.uv.x + (b.uv.x - a.uv.x) * t, a.uv.y + (b.uv.y - a.uv.y) * t };
            o.tangent = { a.tangent.x + (b.tangent.x - a.tangent.x) * t, a.tangent.y + (b.tangent.y - a.tangent.y) * t,
                          a.tangent.z + (b.tangent.z - a.tangent.z) * t, a.tangent.w };
            return o;
        };
        auto splitPoly = [&](const std::vector<PbrVertex>& in, const ClipPlane& pl,
                             std::vector<PbrVertex>& inside, std::vector<PbrVertex>& outside) {
            inside.clear(); outside.clear();
            const size_t n = in.size();
            for (size_t i = 0; i < n; ++i)
            {
                const PbrVertex& a = in[i];
                const PbrVertex& b = in[(i + 1) % n];
                const float da = coord(a, pl.axis) - pl.value;
                const float db = coord(b, pl.axis) - pl.value;
                const bool aIn = pl.keepLess ? (da <= 0.0f) : (da >= 0.0f);
                const bool bIn = pl.keepLess ? (db <= 0.0f) : (db >= 0.0f);
                (aIn ? inside : outside).push_back(a);
                if (aIn != bIn)
                {
                    const float t = da / (da - db);
                    PbrVertex m = lerpV(a, b, t);
                    inside.push_back(m);
                    outside.push_back(m);
                }
            }
        };
        auto emitPoly = [&](BatchGroup& g, const std::vector<PbrVertex>& poly, bool door, bool shadow) {
            if (poly.size() < 3) return;
            const uint32_t base = static_cast<uint32_t>(g.verts.size());
            const uint32_t sbase = static_cast<uint32_t>(shadowVerts.size());
            for (PbrVertex v : poly)
            {
                if (door)
                {
                    v.joints[0] = 5; v.joints[1] = v.joints[2] = v.joints[3] = 0;
                    v.weights[0] = 1.0f; v.weights[1] = v.weights[2] = v.weights[3] = 0.0f;
                    doorMaxZ = std::max(doorMaxZ, v.pos.z);
                    doorOuterX = std::min(doorOuterX, v.pos.x);
                    ++pivCnt[5];
                }
                g.verts.push_back(v);
                if (shadow) shadowVerts.push_back(v);
            }
            for (size_t k = 1; k + 1 < poly.size(); ++k)
            {
                g.indices.push_back(base);
                g.indices.push_back(base + static_cast<uint32_t>(k));
                g.indices.push_back(base + static_cast<uint32_t>(k + 1));
                if (shadow)
                {
                    shadowIndices.push_back(sbase);
                    shadowIndices.push_back(sbase + static_cast<uint32_t>(k));
                    shadowIndices.push_back(sbase + static_cast<uint32_t>(k + 1));
                }
            }
        };

        doorMaxZ = -1e9f;
        for (auto& g : groups)
        {
            const bool shadow = !((g.materialIndex >= 0 && g.materialIndex < static_cast<int>(m_materials.size()))
                                  ? m_materials[g.materialIndex].isTransparent : false);
            // Rebuild this group (and its shadow slice) so clipped pieces stay consistent.
            // Shadow vertices were appended in group order, so rebuild the whole shadow mesh after.
            BatchGroup out;
            out.materialIndex = g.materialIndex;
            for (size_t t = 0; t + 2 < g.indices.size(); t += 3)
            {
                const PbrVertex& a = g.verts[g.indices[t]];
                const PbrVertex& b = g.verts[g.indices[t + 1]];
                const PbrVertex& c = g.verts[g.indices[t + 2]];
                const bool cabin = a.joints[1] == 1 || b.joints[1] == 1 || c.joints[1] == 1;
                const bool body = !cabin && a.joints[0] == 0 && b.joints[0] == 0 && c.joints[0] == 0;
                const bool overlaps = body &&
                    std::min({ a.pos.x, b.pos.x, c.pos.x }) <= doorXCut &&
                    std::max({ a.pos.z, b.pos.z, c.pos.z }) >= doorZRear &&
                    std::min({ a.pos.z, b.pos.z, c.pos.z }) <= doorZFront &&
                    std::max({ a.pos.y, b.pos.y, c.pos.y }) >= doorYLow &&
                    std::min({ a.pos.y, b.pos.y, c.pos.y }) <= doorYHigh;
                if (!overlaps)
                {
                    const uint32_t base = static_cast<uint32_t>(out.verts.size());
                    out.verts.push_back(a); out.verts.push_back(b); out.verts.push_back(c);
                    out.indices.push_back(base); out.indices.push_back(base + 1); out.indices.push_back(base + 2);
                    continue;
                }
                std::vector<PbrVertex> inside = { a, b, c };
                std::vector<PbrVertex> pieceIn, pieceOut;
                for (const ClipPlane& pl : planes)
                {
                    if (inside.size() < 3) break;
                    splitPoly(inside, pl, pieceIn, pieceOut);
                    emitPoly(out, pieceOut, false, false);
                    inside = pieceIn;
                }
                emitPoly(out, inside, true, false);
            }
            g.verts.swap(out.verts);
            g.indices.swap(out.indices);
        }
        // Rebuild shadow mesh from the updated opaque groups.
        shadowVerts.clear();
        shadowIndices.clear();
        for (auto& g : groups)
        {
            const bool transparent = (g.materialIndex >= 0 && g.materialIndex < static_cast<int>(m_materials.size()))
                                     ? m_materials[g.materialIndex].isTransparent : false;
            if (transparent) continue;
            const uint32_t sb = static_cast<uint32_t>(shadowVerts.size());
            shadowVerts.insert(shadowVerts.end(), g.verts.begin(), g.verts.end());
            for (uint32_t idx : g.indices) shadowIndices.push_back(sb + idx);
        }
        fallbackDoorBuilt = pivCnt[5] > 0;
    }
    if (useVehRig)
    {
        for (auto& g : groups)
            for (auto& v : g.verts) v.joints[1] = 0;
        for (auto& v : shadowVerts) v.joints[1] = 0;
    }

    for (auto& g : groups)
    {
        GltfBatch b;
        b.materialIndex = g.materialIndex;
        b.indexCount = static_cast<uint32_t>(g.indices.size());
        b.transparent = (g.materialIndex >= 0) ? m_materials[g.materialIndex].isTransparent : false;
        if (!CreateVBIB(device, g.verts, g.indices, b.vb, b.ib)) continue;
        if (b.transparent) ++m_transparentBatchCount; else ++m_opaqueBatchCount;
        m_batches.push_back(std::move(b));
    }

    if (!shadowVerts.empty() && !shadowIndices.empty())
    {
        if (CreateVBIB(device, shadowVerts, shadowIndices, m_shadowVB, m_shadowIB))
            m_shadowIndexCount = static_cast<uint32_t>(shadowIndices.size());
    }

    if (useVehRig)
    {
        m_vehPivots[0] = { vehCX, vMn.y, vehCZ };
        for (int bi = 1; bi <= 4; ++bi)
        {
            if (pivCnt[bi] > 0)
            {
                float inv = 1.0f / static_cast<float>(pivCnt[bi]);
                m_vehPivots[bi] = { pivSum[bi].x * inv, pivSum[bi].y * inv, pivSum[bi].z * inv };
            }
            else
            {
                float sx = (bi == 1 || bi == 3) ? -vehW * 0.42f : vehW * 0.42f;
                float sz = (bi == 1 || bi == 2) ?  vehL * 0.30f : -vehL * 0.30f;
                m_vehPivots[bi] = { vehCX + sx, vMn.y + 0.34f, vehCZ + sz };
            }
        }
        // Hinge at the front-outer edge (A-pillar) of the driver door.
        const float hingeX = (fallbackDoorBuilt && doorOuterX < 1e8f) ? doorOuterX + 0.02f : vMn.x + 0.04f;
        m_vehPivots[5] = { hingeX, vMn.y + vehH * 0.46f, (doorMaxZ > -1e8f) ? doorMaxZ : doorFrontZ };
    }

    m_batched = !m_batches.empty();
    // v3.2.0 audit fix: alpha-MASK foliage must cast per-material shadows (leaf cutouts + wind sway).
    for (const auto& m : m_materials)
        if (m.alphaCutoff > 0.01f) { m_hasAlphaMask = true; break; }

    // Merged batches (and the combined shadow mesh) are the only buffers drawn when
    // m_batched is true, so free the per-primitive GPU buffers instead of keeping a
    // second copy of the geometry in VRAM.
    if (m_batched)
    {
        for (auto& mesh : m_meshes)
        {
            for (auto& prim : mesh.primitives)
            {
                prim.vb.Reset();
                prim.ib.Reset();
            }
        }
    }
}

void GltfModel::UploadNodePalette(ID3D11DeviceContext* ctx, ID3D11Buffer* boneCB) const
{
    BoneCB bcb = {};
    size_t count = std::min<size_t>(m_nodes.size(), MAX_BONES);
    for (size_t i = 0; i < count; ++i)
        bcb.bones[i] = m_nodes[i].worldMatrix;
    for (size_t i = count; i < MAX_BONES; ++i)
        XMStoreFloat4x4(&bcb.bones[i], XMMatrixIdentity());
    ctx->UpdateSubresource(boneCB, 0, nullptr, &bcb, 0, 0);
}

void GltfModel::DrawLegacy(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    const XMMATRIX& rootWorld,
    ID3D11ShaderResourceView* fallbackWhite,
    bool shadowPass,
    bool transparentPass,
    const XMFLOAT4& tintMul,
    const HumanAppearance* appearance,
    uint8_t surfaceTypeOverride) const
{
    UINT stride = sizeof(PbrVertex);
    UINT offset = 0;

    for (const auto& node : m_nodes)
    {
        if (node.meshIndex < 0 || node.meshIndex >= static_cast<int>(m_meshes.size())) continue;
        const GltfMesh& mesh = m_meshes[node.meshIndex];

        XMMATRIX nodeWorld = XMLoadFloat4x4(&node.worldMatrix) * rootWorld;
        bool useSkin = (node.skinIndex >= 0 && node.skinIndex < static_cast<int>(m_skins.size()));

        if (useSkin)
        {
            const GltfSkin& skin = m_skins[node.skinIndex];
            BoneCB bcb = {};
            XMVECTOR detV;
            XMMATRIX nodeM = XMLoadFloat4x4(&node.worldMatrix);
            XMMATRIX invNodeWorld = XMMatrixInverse(&detV, nodeM);
            if (std::fabs(XMVectorGetX(detV)) < 1e-6f) invNodeWorld = XMMatrixIdentity();
            size_t count = std::min<size_t>(skin.joints.size(), MAX_BONES);
            for (size_t j = 0; j < count; ++j)
            {
                int jointNode = skin.joints[j];
                if (jointNode < 0 || jointNode >= static_cast<int>(m_nodes.size()))
                {
                    XMStoreFloat4x4(&bcb.bones[j], XMMatrixIdentity());
                    continue;
                }
                XMMATRIX ibm = XMLoadFloat4x4(&skin.inverseBindMatrices[j]);
                XMMATRIX jWorld = XMLoadFloat4x4(&m_nodes[jointNode].worldMatrix);
                XMMATRIX boneMat = ibm * jWorld * invNodeWorld;
                XMFLOAT4X4 bm;
                XMStoreFloat4x4(&bm, boneMat);
                bool finiteOk = true;
                for (int r = 0; r < 4 && finiteOk; ++r)
                    for (int c = 0; c < 4; ++c)
                        if (!std::isfinite(bm.m[r][c]) || std::fabs(bm.m[r][c]) > 1e4f) { finiteOk = false; break; }
                bcb.bones[j] = finiteOk ? bm : XMFLOAT4X4{ 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
            }
            for (size_t j = count; j < MAX_BONES; ++j)
                XMStoreFloat4x4(&bcb.bones[j], XMMatrixIdentity());

            ctx->UpdateSubresource(boneCB, 0, nullptr, &bcb, 0, 0);
        }

        for (const auto& prim : mesh.primitives)
        {
            const PbrMaterial* mat = (prim.materialIndex >= 0 && prim.materialIndex < static_cast<int>(m_materials.size()))
                ? &m_materials[prim.materialIndex] : nullptr;

            bool isTrans = mat ? mat->isTransparent : false;
            if (shadowPass && isTrans) continue;
            if (!shadowPass && isTrans != transparentPass) continue;

            ObjectCB ocb = {};
            XMStoreFloat4x4(&ocb.world, nodeWorld);
            XMMATRIX invT = XMMatrixTranspose(XMMatrixInverse(nullptr, nodeWorld));
            XMStoreFloat4x4(&ocb.normalMatrix, invT);

            if (mat)
            {
                if (appearance && mat->bodyPart != 0)
                {
                    switch (mat->bodyPart)
                    {
                    case 1: ocb.baseColorFactor = appearance->skin; break;
                    case 2: ocb.baseColorFactor = appearance->hair; break;
                    case 3: ocb.baseColorFactor = appearance->jacket; break;
                    case 4: ocb.baseColorFactor = appearance->pants; break;
                    case 5: ocb.baseColorFactor = appearance->shoes; break;
                    default: ocb.baseColorFactor = mat->baseColorFactor; break;
                    }
                }
                else if ((mat->bodyPart != 0 && mat->bodyPart != 3 && mat->bodyPart != 10) || mat->bodyPart == 11)
                {
                    // Preserve realistic skin/hair/eyes/pants/shoes AND car glass/chrome/lights/tires/interior!
                    ocb.baseColorFactor = mat->baseColorFactor;
                }
                else
                {
                    ocb.baseColorFactor = {
                        mat->baseColorFactor.x * tintMul.x,
                        mat->baseColorFactor.y * tintMul.y,
                        mat->baseColorFactor.z * tintMul.z,
                        mat->baseColorFactor.w * tintMul.w
                    };
                }
                ocb.pbrFactors = {
                    mat->metallicFactor,
                    mat->roughnessFactor,
                    mat->normalSRV ? 1.0f : 0.0f,
                    (useSkin && prim.hasSkin) ? 1.0f : 0.0f
                };
                ocb.texFlags = {
                    mat->baseColorSRV ? 1.0f : 0.0f,
                    mat->roughSRV ? 1.0f : 0.0f,
                    mat->uvScale,
                    mat->emissiveBoost
                };
                float surfFlag = (surfaceTypeOverride > 0) ? static_cast<float>(surfaceTypeOverride) : (mat->surfaceType > 0 ? static_cast<float>(mat->surfaceType) : (mat->isGlass ? 1.0f : 0.0f));
                ocb.extraFlags = {
                    mat->normalFlipY ? 1.0f : 0.0f,
                    surfFlag,
                    mat->alphaCutoff,
                    mat->nightEmissive ? 1.0f : 0.0f
                };
                if (!shadowPass)
                {
                    ID3D11ShaderResourceView* srvs[3] = {
                        mat->baseColorSRV ? mat->baseColorSRV.Get() : fallbackWhite,
                        mat->normalSRV ? mat->normalSRV.Get() : fallbackWhite,
                        mat->roughSRV ? mat->roughSRV.Get() : fallbackWhite
                    };
                    ctx->PSSetShaderResources(0, 3, srvs);
                }
            }
            else
            {
                ocb.baseColorFactor = tintMul;
                ocb.pbrFactors = { 0.0f, 0.7f, 0.0f, (useSkin && prim.hasSkin) ? 1.0f : 0.0f };
                ocb.texFlags = { 0.0f, 0.0f, 1.0f, 0.0f };
                ocb.extraFlags = { 0.0f, static_cast<float>(surfaceTypeOverride), 0.0f, 0.0f };
                if (!shadowPass)
                {
                    ID3D11ShaderResourceView* srvs[3] = { fallbackWhite, fallbackWhite, fallbackWhite };
                    ctx->PSSetShaderResources(0, 3, srvs);
                }
            }

            ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);
            ID3D11Buffer* vb = prim.vb.Get();
            ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
            ctx->IASetIndexBuffer(prim.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
            ctx->DrawIndexed(prim.indexCount, 0, 0);
        }
    }
}

void GltfModel::Draw(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    const XMMATRIX& rootWorld,
    ID3D11ShaderResourceView* fallbackWhite,
    bool shadowPass,
    bool transparentPass,
    const XMFLOAT4& tintMul,
    const HumanAppearance* appearance,
    uint8_t surfaceTypeOverride,
    bool allowAlphaMaskShadow) const
{
    // v4.3.0: Automatic foot/tire/base grounding (-m_minY) so EVERY grounded model's lowest vertex
    // rests strictly at local y = 0.000 on terrain, roads, sidewalks, lots, overpasses, AND rooftops!
    XMMATRIX groundedRoot = (m_autoGround && std::fabs(m_minY) > 0.0005f)
        ? (XMMatrixTranslation(0.0f, -m_minY, 0.0f) * rootWorld)
        : rootWorld;
    if (!m_batched)
    {
        DrawLegacy(ctx, objectCB, boneCB, groundedRoot, fallbackWhite, shadowPass, transparentPass, tintMul, appearance, surfaceTypeOverride);
        return;
    }

    if (m_vehRigReady)
        UploadVehiclePalette(ctx, boneCB, 0.0f, 0.0f, 0.0f);
    else if (m_batchesUseNodePalette)
        UploadNodePalette(ctx, boneCB);
    DrawBatchesOnly(ctx, objectCB, groundedRoot, fallbackWhite, shadowPass, transparentPass, tintMul, surfaceTypeOverride, allowAlphaMaskShadow);
}

void GltfModel::UploadVehiclePalette(ID3D11DeviceContext* ctx, ID3D11Buffer* boneCB, float wheelSpin, float steerAngle, float driverDoorAngle, float rearWheelSpin, float bodyRoll, float bodyPitch, float suspHeave) const
{
    const float rSpin = (rearWheelSpin < -1e8f) ? wheelSpin : rearWheelSpin;
    BoneCB bcb = {};
    // v3.2.0: Apply suspension body roll, pitch & heave ONLY to chassis (bone 0) and door (bone 5)
    // around the suspension CG (~0.48m), so all 4 tires (bones 1..4) stay 100% flush on the asphalt!
    XMMATRIX bodySusp = XMMatrixTranslation(0.0f, -0.48f, 0.0f)
                      * XMMatrixRotationZ(bodyRoll)
                      * XMMatrixRotationX(bodyPitch)
                      * XMMatrixTranslation(0.0f, 0.48f + suspHeave, 0.0f);
    XMStoreFloat4x4(&bcb.bones[0], bodySusp);
    auto makeWheelMat = [](const XMFLOAT3& p, float spin, float steer) {
        return XMMatrixTranslation(-p.x, -p.y, -p.z)
             * XMMatrixRotationX(spin)
             * XMMatrixRotationY(steer)
             * XMMatrixTranslation(p.x, p.y, p.z);
    };
    XMStoreFloat4x4(&bcb.bones[1], makeWheelMat(m_vehPivots[1], wheelSpin, steerAngle));
    XMStoreFloat4x4(&bcb.bones[2], makeWheelMat(m_vehPivots[2], wheelSpin, steerAngle));
    XMStoreFloat4x4(&bcb.bones[3], makeWheelMat(m_vehPivots[3], rSpin, 0.0f));
    XMStoreFloat4x4(&bcb.bones[4], makeWheelMat(m_vehPivots[4], rSpin, 0.0f));
    const XMFLOAT3& dh = m_vehPivots[5];
    XMMATRIX doorM = XMMatrixTranslation(-dh.x, -dh.y, -dh.z)
                   * XMMatrixRotationY(-driverDoorAngle)
                   * XMMatrixTranslation(dh.x, dh.y, dh.z)
                   * bodySusp;
    XMStoreFloat4x4(&bcb.bones[5], doorM);
    for (size_t i = 6; i < MAX_BONES; ++i)
        XMStoreFloat4x4(&bcb.bones[i], XMMatrixIdentity());
    ctx->UpdateSubresource(boneCB, 0, nullptr, &bcb, 0, 0);
}

void GltfModel::DrawVehicle(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    const XMMATRIX& rootWorld,
    ID3D11ShaderResourceView* fallbackWhite,
    bool shadowPass,
    bool transparentPass,
    const XMFLOAT4& tintMul,
    float wheelSpin,
    float steerAngle,
    float driverDoorAngle,
    float rearWheelSpin,
    float bodyRoll,
    float bodyPitch,
    float suspHeave) const
{
    // v4.4.0: Automatic tire-bottom grounding (-m_minY) on ALL vehicles so tires rest strictly flush on road/lot surfaces!
    const XMMATRIX groundedRoot = (m_autoGround && std::isfinite(m_minY) && std::fabs(m_minY) > 0.0005f && std::fabs(m_minY) < 2.5f)
        ? (XMMatrixTranslation(0.0f, -m_minY, 0.0f) * rootWorld)
        : rootWorld;
    if (!m_batched)
    {
        DrawLegacy(ctx, objectCB, boneCB, groundedRoot, fallbackWhite, shadowPass, transparentPass, tintMul, nullptr, 0);
        return;
    }
    if (m_vehRigReady)
        UploadVehiclePalette(ctx, boneCB, wheelSpin, steerAngle, driverDoorAngle, rearWheelSpin, bodyRoll, bodyPitch, suspHeave);
    else if (m_batchesUseNodePalette)
        UploadNodePalette(ctx, boneCB);
    DrawBatchesOnly(ctx, objectCB, groundedRoot, fallbackWhite, shadowPass, transparentPass, tintMul, 0);
}

void GltfModel::DrawBatchesOnly(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    const XMMATRIX& rootWorld,
    ID3D11ShaderResourceView* fallbackWhite,
    bool shadowPass,
    bool transparentPass,
    const XMFLOAT4& tintMul,
    uint8_t surfaceTypeOverride,
    bool allowAlphaMaskShadow) const
{
    UINT stride = sizeof(PbrVertex);
    UINT offset = 0;

    auto fillCommon = [&](ObjectCB& ocb) {
        XMStoreFloat4x4(&ocb.world, rootWorld);
        XMMATRIX invT = XMMatrixTranspose(XMMatrixInverse(nullptr, rootWorld));
        XMStoreFloat4x4(&ocb.normalMatrix, invT);
    };

    // Shadow cascades: one combined opaque mesh -> exactly 1 DrawIndexed per model instance.
    if (shadowPass)
    {
        // v3.2.0 audit fix: alpha-tested foliage (tree_oak / tree_pine / bush) draws per material
        // batch so ShadowPS gets the leaf base-color texture + alphaCutoff (dappled leaf shadows)
        // and ShadowVS gets alphaCutoff so ApplyFoliageWind sways the shadow with the leaves.
        if (m_hasAlphaMask && allowAlphaMaskShadow)
        {
            for (const auto& b : m_batches)
            {
                if (b.transparent || b.indexCount == 0 || !b.vb || !b.ib) continue;
                const PbrMaterial* mat = (b.materialIndex >= 0 && b.materialIndex < static_cast<int>(m_materials.size()))
                    ? &m_materials[b.materialIndex] : nullptr;
                ObjectCB ocb = {};
                fillCommon(ocb);
                if (mat)
                {
                    ocb.baseColorFactor = mat->baseColorFactor;
                    ocb.pbrFactors = { 0.0f, 0.7f, 0.0f, m_batchesUseNodePalette ? 1.0f : 0.0f };
                    ocb.texFlags = { mat->baseColorSRV ? 1.0f : 0.0f, 0.0f, mat->uvScale, 0.0f };
                    ocb.extraFlags = { 0.0f, 0.0f, mat->alphaCutoff, 0.0f };
                    ID3D11ShaderResourceView* srv = mat->baseColorSRV ? mat->baseColorSRV.Get() : fallbackWhite;
                    ctx->PSSetShaderResources(0, 1, &srv);
                }
                else
                {
                    ocb.baseColorFactor = tintMul;
                    ocb.pbrFactors = { 0.0f, 0.7f, 0.0f, m_batchesUseNodePalette ? 1.0f : 0.0f };
                    ocb.texFlags = { 0.0f, 0.0f, 1.0f, 0.0f };
                    ocb.extraFlags = { 0.0f, 0.0f, 0.0f, 0.0f };
                    ctx->PSSetShaderResources(0, 1, &fallbackWhite);
                }
                ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);
                ID3D11Buffer* bvb = b.vb.Get();
                ctx->IASetVertexBuffers(0, 1, &bvb, &stride, &offset);
                ctx->IASetIndexBuffer(b.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
                ctx->DrawIndexed(b.indexCount, 0, 0);
            }
            return;
        }
        if (m_shadowIndexCount == 0 || !m_shadowVB || !m_shadowIB) return;
        ObjectCB ocb = {};
        fillCommon(ocb);
        ocb.baseColorFactor = tintMul;
        ocb.pbrFactors = { 0.0f, 0.7f, 0.0f, m_batchesUseNodePalette ? 1.0f : 0.0f };
        ocb.texFlags = { 0.0f, 0.0f, 1.0f, 0.0f };
        ocb.extraFlags = { 0.0f, 0.0f, 0.0f, 0.0f };
        ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);
        ID3D11Buffer* vb = m_shadowVB.Get();
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetIndexBuffer(m_shadowIB.Get(), DXGI_FORMAT_R32_UINT, 0);
        ctx->DrawIndexed(m_shadowIndexCount, 0, 0);
        return;
    }

    // Color passes: one draw per material group (opaque and glass/alpha-blend kept separate).
    for (const auto& b : m_batches)
    {
        if (b.transparent != transparentPass) continue;
        const PbrMaterial* mat = (b.materialIndex >= 0 && b.materialIndex < static_cast<int>(m_materials.size()))
            ? &m_materials[b.materialIndex] : nullptr;

        ObjectCB ocb = {};
        fillCommon(ocb);
        if (mat)
        {
            if (mat->bodyPart == 11)
            {
                ocb.baseColorFactor = mat->baseColorFactor;
            }
            else
            {
                ocb.baseColorFactor = {
                    mat->baseColorFactor.x * tintMul.x,
                    mat->baseColorFactor.y * tintMul.y,
                    mat->baseColorFactor.z * tintMul.z,
                    mat->baseColorFactor.w * tintMul.w
                };
            }
            ocb.pbrFactors = {
                mat->metallicFactor,
                mat->roughnessFactor,
                mat->normalSRV ? 1.0f : 0.0f,
                m_batchesUseNodePalette ? 1.0f : 0.0f
            };
            ocb.texFlags = {
                mat->baseColorSRV ? 1.0f : 0.0f,
                mat->roughSRV ? 1.0f : 0.0f,
                mat->uvScale,
                mat->emissiveBoost
            };
            float surfFlag = (surfaceTypeOverride > 0) ? static_cast<float>(surfaceTypeOverride) : (mat->surfaceType > 0 ? static_cast<float>(mat->surfaceType) : (mat->isGlass ? 1.0f : 0.0f));
            ocb.extraFlags = {
                mat->normalFlipY ? 1.0f : 0.0f,
                surfFlag,
                mat->alphaCutoff,
                mat->nightEmissive ? 1.0f : 0.0f
            };
            ID3D11ShaderResourceView* srvs[3] = {
                mat->baseColorSRV ? mat->baseColorSRV.Get() : fallbackWhite,
                mat->normalSRV ? mat->normalSRV.Get() : fallbackWhite,
                mat->roughSRV ? mat->roughSRV.Get() : fallbackWhite
            };
            ctx->PSSetShaderResources(0, 3, srvs);
        }
        else
        {
            ocb.baseColorFactor = tintMul;
            ocb.pbrFactors = { 0.0f, 0.7f, 0.0f, m_batchesUseNodePalette ? 1.0f : 0.0f };
            ocb.texFlags = { 0.0f, 0.0f, 1.0f, 0.0f };
            ocb.extraFlags = { 0.0f, static_cast<float>(surfaceTypeOverride), 0.0f, 0.0f };
            ID3D11ShaderResourceView* srvs[3] = { fallbackWhite, fallbackWhite, fallbackWhite };
            ctx->PSSetShaderResources(0, 3, srvs);
        }

        ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);
        ID3D11Buffer* vb = b.vb.Get();
        ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
        ctx->IASetIndexBuffer(b.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
        ctx->DrawIndexed(b.indexCount, 0, 0);
    }
}
