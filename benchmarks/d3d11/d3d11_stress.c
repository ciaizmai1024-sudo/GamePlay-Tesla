#include "d3d11_common.h"

/* Heavy procedural fragment ALU + overdraw stress test for AMD Vega 11 thermal & bandwidth profiling. */
static const char *STRESS_HLSL =
    "cbuffer CB : register(b0) { float time_s; float pass_idx; float pad1; float pad2; };\n"
    "struct VSOut { float4 pos : SV_POSITION; float2 uv : TEXCOORD0; };\n"
    "VSOut vs_main(uint vid : SV_VertexID) {\n"
    "  float2 p[3] = { float2(-1.0, -1.0), float2(-1.0, 3.0), float2(3.0, -1.0) };\n"
    "  float2 u[3] = { float2(0.0, 0.0), float2(0.0, 2.0), float2(2.0, 0.0) };\n"
    "  VSOut o; o.pos = float4(p[vid], 0.0, 1.0); o.uv = u[vid]; return o;\n"
    "}\n"
    "float4 ps_main(VSOut i) : SV_TARGET {\n"
    "  float2 p = i.uv * 2.0 - 1.0;\n"
    "  float3 acc = float3(0.0, 0.0, 0.0);\n"
    "  float t = time_s + pass_idx * 0.17;\n"
    "  [loop] for (int k = 0; k < 24; k++) {\n"
    "    float fk = (float)k * 0.45;\n"
    "    float2 q = float2(sin(p.x * 3.1 + t + fk), cos(p.y * 2.7 - t * 0.8 + fk));\n"
    "    float d = dot(q, q);\n"
    "    acc += float3(sin(d + fk), cos(d * 1.3 - t), sin(q.x * q.y * 4.0 + fk)) * 0.04;\n"
    "    p = q * 0.92 + p * 0.12;\n"
    "  }\n"
    "  return float4(abs(acc), 1.0);\n"
    "}\n";

int main(int argc, char **argv) {
    GptBenchOpts opts;
    gpt_parse_opts(argc, argv, &opts, "d3d11_stress");
    GptD3D11 g;
    if (!gpt_d3d11_init(&g, &opts)) return 1;

    LARGE_INTEGER freq;
    QueryPerformanceFrequency(&freq);
    double t0 = gpt_now_ms(freq);

    ID3DBlob *vsb = NULL, *psb = NULL;
    if (FAILED(gpt_compile_shader(STRESS_HLSL, "vs_main", "vs_4_0", &vsb)) ||
        FAILED(gpt_compile_shader(STRESS_HLSL, "ps_main", "ps_4_0", &psb))) {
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

    D3D11_VIEWPORT vp = { 0.0f, 0.0f, (float)opts.width, (float)opts.height, 0.0f, 1.0f };
    int cap = opts.duration_s > 0.0 ? 20000 : opts.frames;
    double *ft = (double *)calloc((size_t)cap, sizeof(double));
    int count = 0;
    double start_ms = gpt_now_ms(freq);

    while (count < cap) {
        gpt_pump_msgs();
        double f0 = gpt_now_ms(freq);
        ID3D11DeviceContext_OMSetRenderTargets(g.ctx, 1, &g.rtv, NULL);
        ID3D11DeviceContext_RSSetViewports(g.ctx, 1, &vp);
        ID3D11DeviceContext_IASetInputLayout(g.ctx, NULL);
        ID3D11DeviceContext_IASetPrimitiveTopology(g.ctx, D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ID3D11DeviceContext_VSSetShader(g.ctx, vs, NULL, 0);
        ID3D11DeviceContext_PSSetShader(g.ctx, ps, NULL, 0);
        ID3D11DeviceContext_PSSetConstantBuffers(g.ctx, 0, 1, &cb);

        float t_sec = (float)((f0 - start_ms) / 1000.0);
        for (int p = 0; p < opts.complexity; p++) {
            float cvals[4] = { t_sec, (float)p, 0.0f, 0.0f };
            ID3D11DeviceContext_UpdateSubresource(g.ctx, (ID3D11Resource *)cb, 0, NULL, cvals, 0, 0);
            ID3D11DeviceContext_Draw(g.ctx, 3, 0);
        }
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
