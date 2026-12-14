// Src\D3DGraphics.cpp (shader fragment library) and Src\Shader.cpp
#include "ShaderLibrary.h"
#include "D3DGraphics.h"
#include "Log.h"
#include "ShaderFragments.h"
#include "Win32/File.h"

#include <d3dcompiler.h>
#include <stdio.h>
#include <string.h>
#include <vector>

#pragma comment(lib, "d3dcompiler.lib")

static std::string ReadText(File& file)
{
    std::string text(file.Size(), '\0');
    if (!text.empty())
        file.Read(&text[0], file.Size());
    // The original reads into a malloc'd buffer and appends it as a C
    // string, so anything after a NUL would be dropped.
    text.resize(strlen(text.c_str()));
    return text;
}

// 0x00521060
ShaderLibrary::ShaderLibrary(const char* fileName, Type type)
    : m_type(type)
{
    // Both files are opened before either is read, so the log shows
    // ShaderMacros.h, then the fragment file.
    std::string fragPath = std::string("resources/Shaders/") + fileName;
    FileDesc macrosDesc;
    macrosDesc.path = "resources/Shaders/ShaderMacros.h";
    File macros(macrosDesc);
    FileDesc fragDesc;
    fragDesc.path = fragPath.c_str();
    File frags(fragDesc);

    m_source = "\n#define SHADER_DX 1\n\n";
    m_source += ReadText(macros);
    m_source += '\n';
    m_source += ReadText(frags);
    m_source += '\n';

    if (type == PIXEL) {
        m_fragmentNames = kPsFragments;
        m_arguments = kPsArguments;
        m_declarations = kPsDeclarations;
        m_numParams = PS_NUM_PARAMS;   // the "declared" marks: 0x88 bytes at DAT_0070c4e0
    } else {
        m_fragmentNames = kVsFragments;
        m_arguments = kVsArguments;
        m_declarations = kVsDeclarations;
        m_numParams = VS_NUM_PARAMS;   // 0x94 bytes at DAT_0070c568
    }
    Begin();
    // 0x00521d20: TODO (probably precompiles the common shaders).
}

// 0x00521560
ShaderLibrary::~ShaderLibrary()
{
    for (auto& entry : m_cache)
        if (entry.second)
            entry.second->Release();
}

// 0x00522460
void ShaderLibrary::Begin()
{
    m_numCalls = 0;
}

// 0x00521830
void ShaderLibrary::Add(const FragmentCall& call)
{
    if (m_numCalls >= MAX_CALLS) {
        FatalError("Too many shader fragments");
        return;
    }
    m_calls[m_numCalls++] = call;
}

// 0x005219f0. Builds, for the pixel library:
//     void _fragMain(<decl>, <decl>, out float4 cFinalColor:COLOR)
//     {
//     _fragA(arg, arg);
//     ...
//     cFinalColor = cFinal;
//     }
// and for the vertex library the same without cFinalColor (the outputs
// are among the declarations). Each parameter is declared once, the
// first time a call uses it, and only if it has a declaration (uniforms
// such as texture0 come from ShaderMacros.h).
std::string ShaderLibrary::GenerateMain()
{
    std::string text = "void _fragMain(";
    std::vector<bool> declared(m_numParams, false);
    int numDeclared = 0;
    for (int i = 0; i < m_numCalls; ++i) {
        for (int p = 0; p < m_calls[i].numParams; ++p) {
            int param = m_calls[i].params[p];
            if (declared[param])
                continue;
            declared[param] = true;
            const char* decl = m_declarations[param];
            if (!decl)
                continue;
            if (m_type == VERTEX) {
                if (numDeclared > 0)
                    text += ", ";
                text += decl;
                ++numDeclared;
            } else {
                text += decl;
                text += ", ";
            }
        }
    }
    text += m_type == PIXEL ? "out float4 cFinalColor:COLOR)\n{\n" : ")\n{\n";

    for (int i = 0; i < m_numCalls; ++i) {
        const char* name = m_fragmentNames[m_calls[i].fragment];
        if (!name)
            continue;   // fragment 0 only declares its parameters
        text += name;
        text += '(';
        int numArgs = 0;
        for (int p = 0; p < m_calls[i].numParams; ++p) {
            const char* arg = m_arguments[m_calls[i].params[p]];
            if (!arg)
                continue;
            if (numArgs > 0)
                text += ", ";
            text += arg;
            ++numArgs;
        }
        text += ");\n";
    }
    text += m_type == PIXEL ? "cFinalColor = cFinal;\n}\n" : "\n}\n";
    return text;
}

// 0x00521fe0
IUnknown* ShaderLibrary::GetShader()
{
    std::string main = GenerateMain();
    auto found = m_cache.find(main);
    if (found != m_cache.end())
        return found->second;
    IUnknown* shader = Compile(m_source + main);
    m_cache[main] = shader;
    return shader;
}

// 0x0052d8a0 (Shader::Create) -> 0x006296c0 (vertex) / 0x00629a10 (pixel).
// D3DX replacement: the original calls D3DXCompileShader with the macro
// COMPILEFORDX9=1, entry point "_fragMain", the device's best profile and
// D3DXSHADER_ENABLE_BACKWARDS_COMPATIBILITY (0x1000). D3DCompile from the
// Windows SDK takes the same arguments.
IUnknown* ShaderLibrary::Compile(const std::string& text)
{
    static const D3D_SHADER_MACRO macros[] = { { "COMPILEFORDX9", "1" }, { nullptr, nullptr } };
    const char* profile = m_type == VERTEX ? g_vertexShaderProfile : g_pixelShaderProfile;
    ID3DBlob* code = nullptr;
    ID3DBlob* errors = nullptr;
    HRESULT hr = D3DCompile(text.data(), text.size(), nullptr, macros, nullptr, "_fragMain", profile,
                            D3DCOMPILE_ENABLE_BACKWARDS_COMPATIBILITY, 0, &code, &errors);
    if (FAILED(hr)) {
        char msg[0x800];
        snprintf(msg, sizeof(msg), m_type == VERTEX ? "Vertex Shader Error: %s" : "Pixel Shader Error: %s",
                 errors ? (const char*)errors->GetBufferPointer() : "(no message)");
        if (errors) errors->Release();
        // Not in the original: the generated main helps when a shader fails.
        Log_Printf(g_engineLog, "%s", text.c_str() + m_source.size());
        FatalError(msg);
    }
    if (errors) errors->Release();

    IDirect3DDevice9* device = g_d3dGraphics->Device();
    IUnknown* shader = nullptr;
    if (m_type == VERTEX) {
        IDirect3DVertexShader9* vs = nullptr;
        device->CreateVertexShader((const DWORD*)code->GetBufferPointer(), &vs);
        shader = vs;
    } else {
        IDirect3DPixelShader9* ps = nullptr;
        device->CreatePixelShader((const DWORD*)code->GetBufferPointer(), &ps);
        shader = ps;
    }
    code->Release();
    return shader;
}
