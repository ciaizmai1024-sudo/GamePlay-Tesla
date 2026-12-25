#include "d3d11_common.h"

static const char *TEX_HLSL =
    "Texture2D tex0 : register(t0);\n"
    "SamplerState samp0 : register(s0);\n"
    "cbuffer CB : register(b0) { float time_s; float pad0; float pad1; float pad2; };\n"
    "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
    "VSOut vs_main(uint vid : SV_VertexID) {\n"
    "  float2 p[3] = { float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0) };\n"
    "  float2 u[3] = { float2(0.0, 1.0), float2(0.0, -1.0), float2(2.0, 1.0) };\n"
    "  VSOut o; o.pos = float4(p[vid], 0.0, 1.0); o.uv = u[vid]; return o;\n"
    "}\n"
    "float4 ps_main(VSOut i) : SV_TARGET {\n"
    "  float2 uv = i.uv + float2(time_s * 0.1, time_s * 0.05);\n"
    "  float4 c = tex0.Sample(samp0, uv);\n"
    "  return c;\n"
    "}\n";

int main(int argc, char **argv) {
    GptBenchOpts opts;
    gpt_parse_opts(argc, argv, &opts, "d3d11_texture");
    GptD3D11 g;
    if (!gpt_d3d11_init(&g, &opts)) return 1;

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    double t0 = gpt_now_ms(freq);

    ID3DBlob *vsb = NULL, *psb = NULL;
    if (FAILED(gpt_compile_shader(TEX_HLSL, "vs_main", "vs_4_0", &vsb)) ||
        FAILED(gpt_compile_shader(TEX_HLSL, "ps_main", "ps_4_0", &psb))) {
        gpt_d3d11_shutdown(&g);
        return 2;
    }
    ID3D11VertexShader *vs = NULL;
    ID3D11PixelShader *ps = NULL;
    ID3D11Device_CreateVertexShader(g.device, ID3D10Blob_GetBufferPointer(vsb), ID3D10Blob_GetBufferSize(vsb), NULL, &vs);
    ID3D11Device_CreatePixelShader(g.device, ID3D10Blob_GetBufferPointer(psb), ID3D10Blob_GetBufferSize(psb), NULL, &ps);
    ID3D10Blob_Release(vsb);
    ID3D10Blob_Release(psb);
    double compile_ms = gpt_now_ms(freq) - t0;

    /* Create 512x512 procedural RGBA8 checkerboard + gradient texture */
    const UINT TW = 512, TH = 512;
    uint32_t *pixels = (uint32_t *)malloc(TW * TH * sizeof(uint32_t));
    for (UINT y = 0; y < TH; y++) {
        for (UINT x = 0; x < TW; x++) {
            UINT chk = ((x >> 5) ^ (y >> 5)) & 1;
            uint8_t r = (uint8_t)(chk ? 220 : (x * 255 / TW));
            uint8_t gr = (uint8_t)(chk ? 90 : (y * 255 / TH));
            uint8_t b = (uint8_t)(chk ? 50 : 180);
            pixels[y * TW + x] = (0xFFu << 24) | (b << 16) | (gr << 8) | r;
        }
    }
    D3D11_TEXTURE2D_DESC td;
    memset(&td, 0, sizeof(td));
    td.Width = TW; td.Height = TH; td.MipLevels = 1; td.ArraySize = 1;
    td.Format = DXGI_FORMAT_R8G8B8A8_UNORM; td.SampleDesc.Count = 1;
    td.Usage = D3D11_USAGE_IMMUTABLE; td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA init = { pixels, TW * 4, 0 };
    ID3D11Texture2D *tex = NULL;
    ID3D11ShaderResourceView *srv = NULL;
    ID3D11Device_CreateTexture2D(g.device, &td, &init, &tex);
    free(pixels);
    ID3D11Device_CreateShaderResourceView(g.device, (ID3D11Resource *)tex, NULL, &srv);

    D3D11_SAMPLER_DESC sd;
    memset(&sd, 0, sizeof(sd));
    sd.Filter = D3D11_FILTER_MIN_MAG_MIP_LINEAR;
    sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
    ID3D11SamplerState *samp = NULL;
    ID3D11Device_CreateSamplerState(g.device, &sd, &samp);

    D3D11_BUFFER_DESC cbd = { 16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    ID3D11Buffer *cb = NULL;
    ID3D11Device_CreateBuffer(g.device, &cbd, NULL, &cb);

    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)opts.width, (float)opts.height, 0.0f, 1.0f };
    int cap = opts.duration_s > 0.0 ? 20000 : opts.frames;
    double *ft = (double *)calloc((size_t)cap, sizeof(double));
    int count = 0;
    double start_ms = gpt_now_ms(freq);

    while (count < cap) {
        gpt_pump_msgs();
        double f0 = gpt_now_ms(freq);
        float cvals[4] = { (float)((f0 - start_ms) / 1000.0), 0.0f, 0.0f, 0.0f };
        ID3D11DeviceContext_UpdateSubresource(g.ctx, (ID3D11Resource *)cb, 0, NULL, cvals, 0, 0);
        ID3D11DeviceContext_OMSetRenderTargets(g.ctx, 1, &g.rtv, NULL);
        ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &vp);
        ID3D11DeviceContext_IASetInputLayout(g.ctx, NULL);
        ID3D11DeviceContext_IASetPrimitiveTopology(g.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_VSSetShader(g.ctx, vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, ps, NULL, 0);
        ID3D11DeviceContext_PSSetConstantBuffers(g.ctx, 0, 1, &cb);
        ID3D11DeviceContext_PSSetShaderResources(g.ctx, 0, 1, &srv);
        ID3D11DeviceContext_PSSetSamplers(g.ctx, 0, 1, &samp);
        ID3D11DeviceContext_Draw(g.ctx, 3, 0);
        IDXGISwapChain_Present(g.swap, 0, 0);
        double f1 = gpt_now_ms(freq);
        ft[count++] = f1 - f0;
        if (opts.duration_s > 0.0 && (f1 - start_ms) >= opts.duration_s * 1000.0) break;
    }

    double total_s = (gpt_now_ms(freq) - start_ms) / 1000.0;
    gpt_emit_json(&g, &opts, ft, count, total_s, compile_ms);
    free(ft);
    if (cb) ID3D11Buffer_Release(cb);
    if (samp) ID3D11SamplerState_Release(samp);
    if (srv) ID3D11ShaderResourceView_Release(srv);
    if (tex) ID3D11Texture2D_Release(tex);
    if (vs) ID3D11VertexShader_Release(vs);
    if (ps) ID3D11PixelShader_Release(ps);
    gpt_d3d11_shutdown(&g);
    return 0;
}
