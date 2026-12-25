#include "d3d11_common.h"

/* Simulates two-player split-screen rendering (e.g. It Takes Two) using two D3D11 viewports. */
static const char *MVP_HLSL =
    "cbuffer CB : register(b0) { float time_s; float mode; float pad1; float pad2; };\n"
    "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
    "VSOut vs_main(uint vid : SV_VertexID) {\n"
    "  float2 p[3] = { float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0) };\n"
    "  float2 u[3] = { float2(0.0, 0.0), float2(0.0, 2.0), float2(2.0, 0.0) };\n"
    "  VSOut o; o.pos = float4(p[vid], 0.0, 1.0); o.uv = u[vid]; return o;\n"
    "}\n"
    "float4 ps_main(VSOut i) : SV_TARGET {\n"
    "  float2 p = i.uv * 2.0 - 1.0;\n"
    "  float r = length(p);\n"
    "  float w = sin(r * 14.0 - time_s * (3.0 + mode));\n"
    "  if (mode < 0.5) return float4(0.15 + 0.35 * (w * 0.5 + 0.5), 0.45, 0.85, 1.0);\n"
    "  return float4(0.88, 0.35 + 0.35 * (w * 0.5 + 0.5), 0.22, 1.0);\n"
    "}\n";

int main(int argc, char **argv) {
    GptBenchOpts opts;
    gpt_parse_opts(argc, argv, &opts, "d3d11_multiviewport");
    GptD3D11 g;
    if (!gpt_d3d11_init(&g, &opts)) return 1;

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    double t0 = gpt_now_ms(freq);

    ID3DBlob *vsb = NULL, *psb = NULL;
    if (FAILED(gpt_compile_shader(MVP_HLSL, "vs_main", "vs_4_0", &vsb)) ||
        FAILED(gpt_compile_shader(MVP_HLSL, "ps_main", "ps_4_0", &psb))) {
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

    D3D11_BUFFER_DESC cbd = { 16, D3D11_USAGE_DEFAULT, D3D11_BIND_CONSTANT_BUFFER, 0, 0, 0 };
    ID3D11Buffer *cb = NULL;
    ID3D11Device_CreateBuffer(g.device, &cbd, NULL, &cb);

    float hw = (float)(opts.width / 2);
    float hh = (float)opts.height;
    D3D11_VIEWPORT vp_left  = { 0.0f, 0.0f, hw - 2.0f, hh, 0.0f, 1.0f };
    D3D11_VIEWPORT vp_right = { hw + 2.0f, 0.0f, hw - 2.0f, hh, 0.0f, 1.0f };

    int cap = opts.duration_s > 0.0 ? 20000 : opts.frames;
    double *ft = (double *)calloc((size_t)cap, sizeof(double));
    int count = 0;
    double start_ms = gpt_now_ms(freq);

    while (count < cap) {
        gpt_pump_msgs();
        double f0 = gpt_now_ms(freq);
        float clear[4] = { 0.02f, 0.02f, 0.02f, 1.0f };
        ID3D11DeviceContext_OMSetRenderTargets(g.ctx, 1, &g.rtv, NULL);
        ID3D11DeviceContext_ClearRenderTargetView(g.ctx, g.rtv, clear);
        ID3D11DeviceContext_IASetInputLayout(g.ctx, NULL);
        ID3D11DeviceContext_IASetPrimitiveTopology(g.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_VSSetShader(g.ctx, vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, ps, NULL, 0);
        ID3D11DeviceContext_PSSetConstantBuffers(g.ctx, 0, 1, &cb);

        float t_sec = (float)((f0 - start_ms) / 1000.0);
        float p1[4] = { t_sec, 0.0f, 0.0f, 0.0f };
        ID3D11DeviceContext_UpdateSubresource(g.ctx, (ID3D11Resource *)cb, 0, NULL, p1, 0, 0);
        ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &vp_left);
        ID3D11DeviceContext_Draw(g.ctx, 3, 0);

        float p2[4] = { t_sec, 1.0f, 0.0f, 0.0f };
        ID3D11DeviceContext_UpdateSubresource(g.ctx, (ID3D11Resource *)cb, 0, NULL, p2, 0, 0);
        ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &vp_right);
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
    if (vs) ID3D11VertexShader_Release(vs);
    if (ps) ID3D11PixelShader_Release(ps);
    gpt_d3d11_shutdown(&g);
    return 0;
}
