#define CGLTF_IMPLEMENTATION
#include "../third_party/cgltf.h"

#define STB_IMAGE_IMPLEMENTATION
#include "../third_party/stb_image.h"

#include "gltf_model.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <functional>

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
    desc.MipLevels = 0; // full mip chain
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;
    desc.MiscFlags = D3D11_RESOURCE_MISC_GENERATE_MIPS;

    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(device->CreateTexture2D(&desc, nullptr, &tex))) return nullptr;

    ctx->UpdateSubresource(tex.Get(), 0, nullptr, pixels, static_cast<UINT>(w * 4), 0);

    D3D11_SHADER_RESOURCE_VIEW_DESC srvDesc = {};
    srvDesc.Format = desc.Format;
    srvDesc.ViewDimension = D3D11_SRV_DIMENSION_TEXTURE2D;
    srvDesc.Texture2D.MostDetailedMip = 0;
    srvDesc.Texture2D.MipLevels = static_cast<UINT>(-1);

    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(device->CreateShaderResourceView(tex.Get(), &srvDesc, &srv))) return nullptr;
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
    uint8_t pixel[4] = { r, g, b, a };
    D3D11_TEXTURE2D_DESC desc = {};
    desc.Width = 1;
    desc.Height = 1;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_SHADER_RESOURCE;

    D3D11_SUBRESOURCE_DATA init = { pixel, 4, 4 };
    ComPtr<ID3D11Texture2D> tex;
    if (FAILED(device->CreateTexture2D(&desc, &init, &tex))) return nullptr;
    ComPtr<ID3D11ShaderResourceView> srv;
    if (FAILED(device->CreateShaderResourceView(tex.Get(), nullptr, &srv))) return nullptr;
    return srv;
}

static ComPtr<ID3D11ShaderResourceView> LoadCgltfTexture(
    ID3D11Device* device,
    ID3D11DeviceContext* ctx,
    const cgltf_texture* tex,
    std::unordered_map<const cgltf_image*, ComPtr<ID3D11ShaderResourceView>>& cache)
{
    if (!tex || !tex->image) return nullptr;
    const cgltf_image* img = tex->image;
    auto it = cache.find(img);
    if (it != cache.end()) return it->second;

    ComPtr<ID3D11ShaderResourceView> srv;
    if (img->buffer_view && img->buffer_view->buffer && img->buffer_view->buffer->data)
    {
        const unsigned char* bytes = static_cast<const unsigned char*>(img->buffer_view->buffer->data) + img->buffer_view->offset;
        srv = LoadTextureFromMemory(device, ctx, bytes, static_cast<int>(img->buffer_view->size));
    }
    cache[img] = srv;
    return srv;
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

    // Load materials
    std::unordered_map<const cgltf_image*, ComPtr<ID3D11ShaderResourceView>> imgCache;
    m_materials.resize(data->materials_count);
    for (cgltf_size i = 0; i < data->materials_count; ++i)
    {
        const cgltf_material& src = data->materials[i];
        PbrMaterial& dst = m_materials[i];
        if (src.has_pbr_metallic_roughness)
        {
            const auto& pbr = src.pbr_metallic_roughness;
            dst.baseColorFactor = { pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2], pbr.base_color_factor[3] };
            dst.metallicFactor = pbr.metallic_factor;
            dst.roughnessFactor = pbr.roughness_factor;
            if (pbr.base_color_texture.texture)
                dst.baseColorSRV = LoadCgltfTexture(device, ctx, pbr.base_color_texture.texture, imgCache);
            if (pbr.metallic_roughness_texture.texture)
                dst.roughSRV = LoadCgltfTexture(device, ctx, pbr.metallic_roughness_texture.texture, imgCache);
        }
        if (src.normal_texture.texture)
            dst.normalSRV = LoadCgltfTexture(device, ctx, src.normal_texture.texture, imgCache);
    }

    // Load meshes
    m_meshes.resize(data->meshes_count);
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

            std::vector<PbrVertex> verts(posAcc->count);
            for (cgltf_size v = 0; v < posAcc->count; ++v)
            {
                PbrVertex& out = verts[v];
                float tmp[4] = { 0, 0, 0, 1 };
                cgltf_accessor_read_float(posAcc, v, tmp, 3);
                out.pos = { tmp[0], tmp[1], tmp[2] };

                if (normAcc) { cgltf_accessor_read_float(normAcc, v, tmp, 3); out.normal = { tmp[0], tmp[1], tmp[2] }; }
                else { out.normal = { 0, 1, 0 }; }

                if (uvAcc) { cgltf_accessor_read_float(uvAcc, v, tmp, 2); out.uv = { tmp[0], tmp[1] }; }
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
            if (prim.material)
                gp.materialIndex = static_cast<int>(prim.material - data->materials);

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

            dstMesh.primitives.push_back(std::move(gp));
        }
    }

    // Load nodes
    m_nodes.resize(data->nodes_count);
    for (cgltf_size i = 0; i < data->nodes_count; ++i)
    {
        const cgltf_node& src = data->nodes[i];
        GltfNode& dst = m_nodes[i];
        dst.name = src.name ? src.name : "";
        if (src.parent) dst.parent = static_cast<int>(src.parent - data->nodes);
        if (src.mesh) dst.meshIndex = static_cast<int>(src.mesh - data->meshes);
        if (src.skin) dst.skinIndex = static_cast<int>(src.skin - data->skins);
        for (cgltf_size c = 0; c < src.children_count; ++c)
            dst.children.push_back(static_cast<int>(src.children[c] - data->nodes));

        if (src.has_translation) dst.baseT = { src.translation[0], src.translation[1], src.translation[2] };
        if (src.has_rotation)    dst.baseR = { src.rotation[0], src.rotation[1], src.rotation[2], src.rotation[3] };
        if (src.has_scale)       dst.baseS = { src.scale[0], src.scale[1], src.scale[2] };
        if (src.has_matrix)
        {
            dst.hasMatrix = true;
            // glTF column-major -> DirectXMath row-major (transpose)
            XMMATRIX m = XMMATRIX(src.matrix);
            XMStoreFloat4x4(&dst.baseMatrix, m);
        }
        dst.animT = dst.baseT;
        dst.animR = dst.baseR;
        dst.animS = dst.baseS;
        XMStoreFloat4x4(&dst.worldMatrix, XMMatrixIdentity());
    }
    for (size_t i = 0; i < m_nodes.size(); ++i)
    {
        if (m_nodes[i].parent == -1) m_rootNodes.push_back(static_cast<int>(i));
    }

    // Load skins
    m_skins.resize(data->skins_count);
    for (cgltf_size s = 0; s < data->skins_count; ++s)
    {
        const cgltf_skin& src = data->skins[s];
        GltfSkin& dst = m_skins[s];
        dst.joints.resize(src.joints_count);
        dst.inverseBindMatrices.resize(src.joints_count);
        for (cgltf_size j = 0; j < src.joints_count; ++j)
        {
            dst.joints[j] = static_cast<int>(src.joints[j] - data->nodes);
            if (src.inverse_bind_matrices)
            {
                float m[16];
                cgltf_accessor_read_float(src.inverse_bind_matrices, j, m, 16);
                XMStoreFloat4x4(&dst.inverseBindMatrices[j], XMMATRIX(m));
            }
            else
            {
                XMStoreFloat4x4(&dst.inverseBindMatrices[j], XMMatrixIdentity());
            }
        }
    }

    // Load animations
    m_animations.resize(data->animations_count);
    for (cgltf_size a = 0; a < data->animations_count; ++a)
    {
        const cgltf_animation& src = data->animations[a];
        GltfAnimation& dst = m_animations[a];
        dst.name = src.name ? src.name : ("anim_" + std::to_string(a));
        for (cgltf_size c = 0; c < src.channels_count; ++c)
        {
            const cgltf_animation_channel& ch = src.channels[c];
            if (!ch.target_node || !ch.sampler || !ch.sampler->input || !ch.sampler->output) continue;
            GltfAnimChannel outCh;
            outCh.targetNode = static_cast<int>(ch.target_node - data->nodes);
            if (ch.target_path == cgltf_animation_path_type_translation) outCh.path = AnimPath::Translation;
            else if (ch.target_path == cgltf_animation_path_type_rotation) outCh.path = AnimPath::Rotation;
            else if (ch.target_path == cgltf_animation_path_type_scale) outCh.path = AnimPath::Scale;
            else continue;

            cgltf_size count = ch.sampler->input->count;
            outCh.times.resize(count);
            for (cgltf_size k = 0; k < count; ++k)
            {
                cgltf_accessor_read_float(ch.sampler->input, k, &outCh.times[k], 1);
                dst.duration = std::max(dst.duration, outCh.times[k]);
            }
            int comps = (outCh.path == AnimPath::Rotation) ? 4 : 3;
            outCh.values.resize(count * comps);
            for (cgltf_size k = 0; k < count; ++k)
            {
                cgltf_accessor_read_float(ch.sampler->output, k, &outCh.values[k * comps], comps);
            }
            dst.channels.push_back(std::move(outCh));
        }
    }

    cgltf_free(data);
    ComputeWorldMatrices();
    ComputeBounds();
    return true;
}

int GltfModel::FindAnimation(const std::string& substr) const
{
    std::string needle = substr;
    std::transform(needle.begin(), needle.end(), needle.begin(), ::tolower);
    for (size_t i = 0; i < m_animations.size(); ++i)
    {
        std::string hay = m_animations[i].name;
        std::transform(hay.begin(), hay.end(), hay.begin(), ::tolower);
        if (hay.find(needle) != std::string::npos) return static_cast<int>(i);
    }
    return m_animations.empty() ? -1 : 0;
}

void GltfModel::UpdateAnimation(int animIndex, float timeSec)
{
    for (auto& n : m_nodes)
    {
        n.animT = n.baseT;
        n.animR = n.baseR;
        n.animS = n.baseS;
    }

    if (animIndex >= 0 && animIndex < static_cast<int>(m_animations.size()))
    {
        const auto& anim = m_animations[animIndex];
        float t = (anim.duration > 0.001f) ? std::fmod(timeSec, anim.duration) : 0.0f;
        if (t < 0.0f) t += anim.duration;

        for (const auto& ch : anim.channels)
        {
            if (ch.times.empty() || ch.targetNode < 0 || ch.targetNode >= static_cast<int>(m_nodes.size())) continue;
            size_t k0 = 0, k1 = 0;
            float alpha = 0.0f;
            if (ch.times.size() == 1 || t <= ch.times.front())
            {
                k0 = k1 = 0;
            }
            else if (t >= ch.times.back())
            {
                k0 = k1 = ch.times.size() - 1;
            }
            else
            {
                auto it = std::upper_bound(ch.times.begin(), ch.times.end(), t);
                k1 = static_cast<size_t>(it - ch.times.begin());
                k0 = k1 - 1;
                float dt = ch.times[k1] - ch.times[k0];
                alpha = (dt > 1e-6f) ? (t - ch.times[k0]) / dt : 0.0f;
            }

            GltfNode& node = m_nodes[ch.targetNode];
            if (ch.path == AnimPath::Translation)
            {
                const float* a = &ch.values[k0 * 3];
                const float* b = &ch.values[k1 * 3];
                node.animT = { a[0] + (b[0] - a[0]) * alpha, a[1] + (b[1] - a[1]) * alpha, a[2] + (b[2] - a[2]) * alpha };
            }
            else if (ch.path == AnimPath::Scale)
            {
                const float* a = &ch.values[k0 * 3];
                const float* b = &ch.values[k1 * 3];
                node.animS = { a[0] + (b[0] - a[0]) * alpha, a[1] + (b[1] - a[1]) * alpha, a[2] + (b[2] - a[2]) * alpha };
            }
            else if (ch.path == AnimPath::Rotation)
            {
                const float* a = &ch.values[k0 * 4];
                const float* b = &ch.values[k1 * 4];
                XMVECTOR qa = XMVectorSet(a[0], a[1], a[2], a[3]);
                XMVECTOR qb = XMVectorSet(b[0], b[1], b[2], b[3]);
                XMVECTOR q = XMQuaternionSlerp(qa, qb, alpha);
                XMStoreFloat4(&node.animR, XMQuaternionNormalize(q));
            }
        }
    }

    ComputeWorldMatrices();
}

void GltfModel::ComputeWorldMatrices()
{
    std::function<void(int, const XMMATRIX&)> visit = [&](int idx, const XMMATRIX& parentWorld)
    {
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

void GltfModel::ComputeBounds()
{
    m_minY = 0.0f;
    m_maxY = 2.0f;
    m_radius = 1.5f;
}

void GltfModel::Draw(
    ID3D11DeviceContext* ctx,
    ID3D11Buffer* objectCB,
    ID3D11Buffer* boneCB,
    const XMMATRIX& rootWorld,
    ID3D11ShaderResourceView* fallbackWhite,
    bool shadowPass) const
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
            XMMATRIX invNodeWorld = XMMatrixInverse(nullptr, XMLoadFloat4x4(&node.worldMatrix));
            size_t count = std::min<size_t>(skin.joints.size(), MAX_BONES);
            for (size_t j = 0; j < count; ++j)
            {
                int jointNode = skin.joints[j];
                XMMATRIX ibm = XMLoadFloat4x4(&skin.inverseBindMatrices[j]);
                XMMATRIX jWorld = XMLoadFloat4x4(&m_nodes[jointNode].worldMatrix);
                XMMATRIX boneMat = ibm * jWorld * invNodeWorld;
                XMStoreFloat4x4(&bcb.bones[j], boneMat);
            }
            for (size_t j = count; j < MAX_BONES; ++j)
                XMStoreFloat4x4(&bcb.bones[j], XMMatrixIdentity());

            ctx->UpdateSubresource(boneCB, 0, nullptr, &bcb, 0, 0);
        }

        for (const auto& prim : mesh.primitives)
        {
            ObjectCB ocb = {};
            XMStoreFloat4x4(&ocb.world, nodeWorld);
            XMMATRIX invT = XMMatrixTranspose(XMMatrixInverse(nullptr, nodeWorld));
            XMStoreFloat4x4(&ocb.normalMatrix, invT);

            PbrMaterial defaultMat;
            const PbrMaterial& mat = (prim.materialIndex >= 0 && prim.materialIndex < static_cast<int>(m_materials.size()))
                ? m_materials[prim.materialIndex] : defaultMat;

            ocb.baseColorFactor = mat.baseColorFactor;
            ocb.pbrFactors = {
                mat.metallicFactor,
                mat.roughnessFactor,
                mat.normalSRV ? 1.0f : 0.0f,
                (useSkin && prim.hasSkin) ? 1.0f : 0.0f
            };
            ocb.texFlags = {
                mat.baseColorSRV ? 1.0f : 0.0f,
                mat.roughSRV ? 1.0f : 0.0f,
                mat.uvScale,
                mat.emissiveBoost
            };
            ctx->UpdateSubresource(objectCB, 0, nullptr, &ocb, 0, 0);

            if (!shadowPass)
            {
                ID3D11ShaderResourceView* srvs[3] = {
                    mat.baseColorSRV ? mat.baseColorSRV.Get() : fallbackWhite,
                    mat.normalSRV ? mat.normalSRV.Get() : fallbackWhite,
                    mat.roughSRV ? mat.roughSRV.Get() : fallbackWhite
                };
                ctx->PSSetShaderResources(0, 3, srvs);
            }

            ID3D11Buffer* vb = prim.vb.Get();
            ctx->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
            ctx->IASetIndexBuffer(prim.ib.Get(), DXGI_FORMAT_R32_UINT, 0);
            ctx->DrawIndexed(prim.indexCount, 0, 0);
        }
    }
}
