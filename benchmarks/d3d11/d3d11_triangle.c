#include "d3d11_common.h"

static const char *TRI_HLSL =
    "struct VSOut { float4 pos : SV_POSITION; float4 col : COLOR; };\n"
    "VSOut vs_main(uint vid : SV_VertexID) {\n"
    "  float2 p[3] = { float2(0.0, 0.7), float2(0.7, -0.6), float2(-0.7, -0.6) };\n"
    "  float3 c[3] = { float3(1.0, 0.2, 0.2), float3(0.2, 1.0, 0.3), float3(0.2, 0.4, 1.0) };\n"
    "  VSOut o; o.pos = float4(p[vid], 0.0, 1.0); o.col = float4(c[vid], 1.0); return o;\n"
    "}\n"
    "float4 ps_main(VSOut i) : SV_TARGET { return i.col; }\n";

int main(int argc, char **argv) {
    GptBenchOpts opts;
    gpt_parse_opts(argc, argv, &opts, "d3d11_triangle");
    GptD3D11 g;
    if (!gpt_d3d11_init(&g, &opts)) return 1;

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    double t0 = gpt_now_ms(freq);

    ID3DBlob *vsb = NULL, *psb = NULL;
    if (FAILED(gpt_compile_shader(TRI_HLSL, "vs_main", "vs_4_0", &vsb)) ||
        FAILED(gpt_compile_shader(TRI_HLSL, "ps_main", "ps_4_0", &psb))) {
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

    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)opts.width, (float)opts.height, 0.0f, 1.0f };
    int cap = opts.duration_s > 0.0 ? 20000 : opts.frames;
    double *ft = (double *)calloc((size_t)cap, sizeof(double));
    int count = 0;
    double start_ms = gpt_now_ms(freq);

    while (count < cap) {
        gpt_pump_msgs();
        double f0 = gpt_now_ms(freq);
        float clear[4] = { 0.08f, 0.10f, 0.14f, 1.0f };
        ID3D11DeviceContext_OMSetRenderTargets(g.ctx, 1, &g.rtv, NULL);
        ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &vp);
        ID3D11DeviceContext_ClearRenderTargetView(g.ctx, g.rtv, clear);
        ID3D11DeviceContext_IASetInputLayout(g.ctx, NULL);
        ID3D11DeviceContext_IASetPrimitiveTopology(g.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_VSSetShader(g.ctx, vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, ps, NULL, 0);
        ID3D11DeviceContext_Draw(g.ctx, 3, 0);
        IDXGISwapChain_Present(g.swap, 0, 0);
        double f1 = gpt_now_ms(freq);
        ft[count++] = f1 - f0;
        if (opts.duration_s > 0.0 && (f1 - start_ms) >= opts.duration_s * 1000.0) break;
    }

    double total_s = (gpt_now_ms(freq) - start_ms) / 1000.0;
    gpt_emit_json(&g, &opts, ft, count, total_s, compile_ms);
    free(ft);
    if (vs) ID3D11VertexShader_Release(vs);
    if (ps) ID3D11PixelShader_Release(ps);
    gpt_d3d11_shutdown(&g);
    return 0;
}
