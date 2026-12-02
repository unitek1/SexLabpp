#include "VRPassiveHUD.h"

#include <cstddef>
#include <climits>
#include <d3d11_1.h>
#include <d3dcompiler.h>
#include <wrl/client.h>

namespace Thread::Interface::UI::VRPassiveHUD
{
    namespace Helper
    {
        struct Frame;
        struct PanelHandle { uint32_t width, height; ID3D11RenderTargetView* rtv; };
        static_assert(sizeof(PanelHandle) == 16 && offsetof(PanelHandle, rtv) == 8);
        constexpr uint32_t kClientFlag_HUDMode = 1u << 1;
        // Only the unchanged prefix of ImGuiVRHelper's public interface v1 is used.
        struct Interface
        {
            virtual uint32_t GetBuildNumber() = 0;
            virtual uint32_t RegisterClient(const char*, const char*, void (*)(const Frame*, void*), void*, uint32_t) = 0;
            virtual void UnregisterClient(uint32_t) = 0;
            virtual bool GetPanel(uint32_t, PanelHandle*) = 0;
        };
        Interface* GetImGuiVRHelperInterface001()
        {
            struct Message { void* (*getAPI)(uint32_t) = nullptr; } message;
            SKSE::GetMessagingInterface()->Dispatch(0xEACB2BFAu, &message, sizeof(Message*), "ImGuiVRHelper");
            return message.getAPI ? static_cast<Interface*>(message.getAPI(1)) : nullptr;
        }
    }
    namespace
    {
        using Microsoft::WRL::ComPtr;

        Helper::Interface* helper{};
        std::uint32_t client{};
        void OnHelperFrame(const Helper::Frame*, void*) {}
        ImGuiMCP::ImGuiContext* context{};
        ComPtr<ID3D11Device> device;
        ComPtr<ID3D11DeviceContext1> immediate;
        ComPtr<ID3DDeviceContextState> hudState;
        ComPtr<ID3D11VertexShader> vertexShader;
        ComPtr<ID3D11PixelShader> pixelShader;
        ComPtr<ID3D11InputLayout> layout;
        ComPtr<ID3D11Buffer> geometry, projection;
        ComPtr<ID3D11BlendState> blend;
        ComPtr<ID3D11RasterizerState> rasterizer;
        ComPtr<ID3D11DepthStencilState> depth;
        ComPtr<ID3D11SamplerState> sampler;
        int geometryCapacity{};

        bool Initialize(ID3D11RenderTargetView* target)
        {
            if (hudState)
                return true;
            target->GetDevice(device.ReleaseAndGetAddressOf());
            ComPtr<ID3D11Device1> modern;
            ComPtr<ID3D11DeviceContext> base;
            device->GetImmediateContext(&base);
            if (FAILED(device.As(&modern)) || FAILED(base.As(&immediate)))
                return false;
            D3D_FEATURE_LEVEL selected{};
            const D3D_FEATURE_LEVEL levels[]{ D3D_FEATURE_LEVEL_11_0 };
            if (FAILED(modern->CreateDeviceContextState(0, levels, 1, D3D11_SDK_VERSION,
                    __uuidof(ID3D11Device), &selected, hudState.ReleaseAndGetAddressOf())))
                return false;

            constexpr char shader[] = R"(
                cbuffer Projection : register(b0) { float4x4 matrix; };
                struct Vertex { float2 pos : POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
                struct Pixel { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; float4 col : COLOR0; };
                Pixel VS(Vertex v) { Pixel p; p.pos=mul(matrix,float4(v.pos,0,1)); p.uv=v.uv; p.col=v.col; return p; }
                Texture2D texture0 : register(t0); SamplerState sampler0 : register(s0);
                float4 PS(Pixel p) : SV_Target { return p.col*texture0.Sample(sampler0,p.uv); }
            )";
            ComPtr<ID3DBlob> vs, ps, errors;
            auto compile = [&](const char* entry, const char* profile, ID3DBlob** output) {
                return D3DCompile(shader, sizeof(shader), nullptr, nullptr, nullptr, entry,
                    profile, D3DCOMPILE_OPTIMIZATION_LEVEL3, 0, output, errors.ReleaseAndGetAddressOf());
            };
            if (FAILED(compile("VS", "vs_4_0", &vs)) || FAILED(compile("PS", "ps_4_0", &ps)))
                return false;
            if (FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &vertexShader)) ||
                FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &pixelShader)))
                return false;
            const D3D11_INPUT_ELEMENT_DESC elements[]{
                { "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, 8, D3D11_INPUT_PER_VERTEX_DATA, 0 },
                { "COLOR", 0, DXGI_FORMAT_R8G8B8A8_UNORM, 0, 16, D3D11_INPUT_PER_VERTEX_DATA, 0 }
            };
            if (FAILED(device->CreateInputLayout(elements, 3, vs->GetBufferPointer(), vs->GetBufferSize(), &layout)))
                return false;
            const CD3D11_BUFFER_DESC buffer{64, D3D11_BIND_CONSTANT_BUFFER, D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE};
            if (FAILED(device->CreateBuffer(&buffer, nullptr, &projection)))
                return false;
            CD3D11_BLEND_DESC blending{D3D11_DEFAULT};
            auto& rt = blending.RenderTarget[0];
            rt.BlendEnable = true;
            rt.SrcBlend = D3D11_BLEND_SRC_ALPHA;
            rt.DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
            rt.BlendOp = D3D11_BLEND_OP_ADD;
            rt.DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
            rt.BlendOpAlpha = D3D11_BLEND_OP_ADD;
            CD3D11_RASTERIZER_DESC raster{D3D11_DEFAULT};
            raster.CullMode = D3D11_CULL_NONE;
            raster.ScissorEnable = true;
            D3D11_DEPTH_STENCIL_DESC z{};
            z.DepthEnable = false;
            z.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
            z.DepthFunc = D3D11_COMPARISON_ALWAYS;
            D3D11_SAMPLER_DESC sampling{};
            sampling.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
            sampling.AddressU = sampling.AddressV = sampling.AddressW = D3D11_TEXTURE_ADDRESS_CLAMP;
            sampling.ComparisonFunc = D3D11_COMPARISON_ALWAYS;
            sampling.MaxLOD = D3D11_FLOAT32_MAX;
            if (FAILED(device->CreateBlendState(&blending, &blend)) ||
                FAILED(device->CreateRasterizerState(&raster, &rasterizer)) ||
                FAILED(device->CreateDepthStencilState(&z, &depth)) ||
                FAILED(device->CreateSamplerState(&sampling, &sampler)))
                return false;
            return true;
        }

        bool GrowBuffer(int required)
        {
            if (geometry && geometryCapacity >= required)
                return true;
            const int next = required + 65536;
            const CD3D11_BUFFER_DESC desc{static_cast<UINT>(next), D3D11_BIND_VERTEX_BUFFER | D3D11_BIND_INDEX_BUFFER,
                D3D11_USAGE_DYNAMIC, D3D11_CPU_ACCESS_WRITE};
            if (FAILED(device->CreateBuffer(&desc, nullptr, geometry.ReleaseAndGetAddressOf())))
                return false;
            geometryCapacity = next;
            return true;
        }

        bool Draw(const Helper::PanelHandle& panel, ImGuiMCP::ImDrawData* data)
        {
            if (!data || data->TotalVtxCount == 0)
                return true;
            if (data->TotalVtxCount < 0 || data->TotalIdxCount < 0)
                return false;
            const auto vertexBytes = data->TotalVtxCount * sizeof(ImGuiMCP::ImDrawVert);
            const auto requiredBytes = vertexBytes + data->TotalIdxCount * sizeof(ImGuiMCP::ImDrawIdx);
            if (requiredBytes > INT_MAX - 65536 || !GrowBuffer(static_cast<int>(requiredBytes)))
                return false;
            D3D11_MAPPED_SUBRESOURCE vm{}, pm{};
            if (FAILED(immediate->Map(geometry.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &vm)))
                return false;
            auto* v = static_cast<ImGuiMCP::ImDrawVert*>(vm.pData);
            auto* i = reinterpret_cast<ImGuiMCP::ImDrawIdx*>(static_cast<char*>(vm.pData) + vertexBytes);
            for (int n = 0; n < data->CmdListsCount; ++n) {
                const auto* list = data->CmdLists.Data[n];
                std::memcpy(v, list->VtxBuffer.Data, static_cast<size_t>(list->VtxBuffer.Size) * sizeof(*v));
                std::memcpy(i, list->IdxBuffer.Data, static_cast<size_t>(list->IdxBuffer.Size) * sizeof(*i));
                v += list->VtxBuffer.Size;
                i += list->IdxBuffer.Size;
            }
            immediate->Unmap(geometry.Get(), 0);
            if (FAILED(immediate->Map(projection.Get(), 0, D3D11_MAP_WRITE_DISCARD, 0, &pm)))
                return false;
            const float l = data->DisplayPos.x, t = data->DisplayPos.y;
            const float w = data->DisplaySize.x, h = data->DisplaySize.y;
            const float matrix[4][4]{ { 2 / w, 0, 0, 0 }, { 0, -2 / h, 0, 0 }, { 0, 0, 0.5f, 0 }, { -1 - 2 * l / w, 1 + 2 * t / h, 0.5f, 1 } };
            std::memcpy(pm.pData, matrix, sizeof(matrix));
            immediate->Unmap(projection.Get(), 0);

            ComPtr<ID3DDeviceContextState> previous;
            immediate->SwapDeviceContextState(hudState.Get(), &previous);
            auto setup = [&] {
                ID3D11RenderTargetView* target = panel.rtv;
                immediate->OMSetRenderTargets(1, &target, nullptr);
                const D3D11_VIEWPORT viewport{ 0, 0, static_cast<float>(panel.width), static_cast<float>(panel.height), 0, 1 };
                immediate->RSSetViewports(1, &viewport);
                immediate->RSSetState(rasterizer.Get());
                immediate->OMSetBlendState(blend.Get(), nullptr, 0xffffffff);
                immediate->OMSetDepthStencilState(depth.Get(), 0);
                immediate->IASetInputLayout(layout.Get());
                const UINT stride = sizeof(ImGuiMCP::ImDrawVert), offset = 0;
                ID3D11Buffer* vb = geometry.Get();
                immediate->IASetVertexBuffers(0, 1, &vb, &stride, &offset);
                immediate->IASetIndexBuffer(geometry.Get(), sizeof(ImGuiMCP::ImDrawIdx) == 2 ? DXGI_FORMAT_R16_UINT : DXGI_FORMAT_R32_UINT, static_cast<UINT>(vertexBytes));
                immediate->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
                immediate->VSSetShader(vertexShader.Get(), nullptr, 0);
                ID3D11Buffer* cb = projection.Get();
                immediate->VSSetConstantBuffers(0, 1, &cb);
                immediate->PSSetShader(pixelShader.Get(), nullptr, 0);
                ID3D11SamplerState* sm = sampler.Get();
                immediate->PSSetSamplers(0, 1, &sm);
            };
            setup();
            int vertexOffset = 0;
            UINT indexOffset = 0;
            const float sx = static_cast<float>(panel.width) / w, sy = static_cast<float>(panel.height) / h;
            for (int n = 0; n < data->CmdListsCount; ++n) {
                const auto* list = data->CmdLists.Data[n];
                for (int c = 0; c < list->CmdBuffer.Size; ++c) {
                    const auto& cmd = list->CmdBuffer.Data[c];
                    if (cmd.UserCallback) {
                        if (cmd.UserCallback == reinterpret_cast<ImGuiMCP::ImDrawCallback>(-8))
                            setup();
                        else
                            cmd.UserCallback(list, &cmd);
                        continue;
                    }
                    const D3D11_RECT clip{
                        static_cast<LONG>(std::max(0.f, (cmd.ClipRect.x - l) * sx)),
                        static_cast<LONG>(std::max(0.f, (cmd.ClipRect.y - t) * sy)),
                        static_cast<LONG>(std::min(static_cast<float>(panel.width), (cmd.ClipRect.z - l) * sx)),
                        static_cast<LONG>(std::min(static_cast<float>(panel.height), (cmd.ClipRect.w - t) * sy))
                    };
                    if (clip.right <= clip.left || clip.bottom <= clip.top)
                        continue;
                    immediate->RSSetScissorRects(1, &clip);
                    auto* texture = static_cast<ID3D11ShaderResourceView*>(cmd.TextureId);
                    immediate->PSSetShaderResources(0, 1, &texture);
                    immediate->DrawIndexed(cmd.ElemCount, indexOffset + cmd.IdxOffset, vertexOffset + static_cast<INT>(cmd.VtxOffset));
                }
                vertexOffset += list->VtxBuffer.Size;
                indexOffset += static_cast<UINT>(list->IdxBuffer.Size);
            }
            immediate->SwapDeviceContextState(previous.Get(), nullptr);
            return true;
        }
    }

    bool Render(void (*draw)(), bool visible)
    {
        if (!REL::Module::IsVR())
            return false;
        if (!helper)
            helper = Helper::GetImGuiVRHelperInterface001();
        if (!helper)
            return false;
        if (!client) {
            client = helper->RegisterClient("SexLab PPlus Passive HUD", "minimal-hud", OnHelperFrame, nullptr, Helper::kClientFlag_HUDMode);
            if (!client)
                return false;
            logger::info("[SLP_VR_HUD] registered passive HUD; Framework DLL unchanged; modal focus never requested");
        }
        Helper::PanelHandle panel{};
        if (!helper->GetPanel(client, &panel) || !panel.rtv || !panel.width || !panel.height)
            return false;
        if (!Initialize(panel.rtv)) {
            hudState.Reset();
            return false;
        }
        const float clear[4]{};
        immediate->ClearRenderTargetView(panel.rtv, clear);
        if (!visible)
            return true;
        auto* host = ImGuiMCP::GetCurrentContext();
        auto* hostIO = ImGuiMCP::GetIO();
        if (!context)
            context = ImGuiMCP::CreateContext(hostIO->Fonts);
        if (!context) {
            ImGuiMCP::SetCurrentContext(host);
            return false;
        }
        ImGuiMCP::SetCurrentContext(context);
        auto* io = ImGuiMCP::GetIO();
        io->Fonts = hostIO->Fonts;
        io->FontDefault = hostIO->FontDefault;
        io->DisplaySize = hostIO->DisplaySize;
        io->DisplayFramebufferScale = { 1, 1 };
        io->DeltaTime = hostIO->DeltaTime;
        io->IniFilename = nullptr;
        ImGuiMCP::NewFrame();
        draw();
        ImGuiMCP::Render();
        const bool result = Draw(panel, ImGuiMCP::GetDrawData());
        ImGuiMCP::SetCurrentContext(host);
        hostIO->Fonts->Locked = true;
        return result;
    }
}
