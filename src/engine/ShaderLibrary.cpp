// Src\D3DGraphics.cpp (shader fragment library) and Src\Shader.cpp
#include "ShaderLibrary.h"
#include "Log.h"
#include "ShaderFragments.h"
#include "Win32/File.h"

#include <stdio.h>
#include <string.h>
#include <algorithm>
#include <vector>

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
        Platform::Gfx_DestroyShader(entry.second);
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
Platform::GfxShader* ShaderLibrary::GetShader()
{
    int key[MAX_CALLS * 12];
    size_t size = 0;
    uint32_t hash = 2166136261u;
    for (int i = 0; i < m_numCalls; ++i) {
        const FragmentCall& call = m_calls[i];
        key[size++] = call.fragment;
        key[size++] = call.numParams;
        for (int p = 0; p < call.numParams; ++p)
            key[size++] = call.params[p];
    }
    for (size_t i = 0; i < size; ++i)
        hash = (hash ^ (uint32_t)key[i]) * 16777619u;
    for (const Known& k : m_known)
        if (k.hash == hash && k.calls.size() == size && std::equal(k.calls.begin(), k.calls.end(), key))
            return k.shader;

    std::string main = GenerateMain();
    auto found = m_cache.find(main);
    Platform::GfxShader* shader = found != m_cache.end() ? found->second : Compile(m_source + main);
    m_cache[main] = shader;
    m_known.push_back(Known{ hash, std::vector<int>(key, key + size), shader });
    return shader;
}

// 0x0052d8a0 (Shader::Create)
Platform::GfxShader* ShaderLibrary::Compile(const std::string& text)
{
    std::vector<Platform::GfxFragment> fragments(m_numCalls);
    for (int i = 0; i < m_numCalls; ++i) {
        Platform::GfxFragment& f = fragments[i];
        f.name = m_fragmentNames[m_calls[i].fragment];
        f.numArgs = 0;
        for (int p = 0; p < m_calls[i].numParams; ++p)
            if (const char* arg = m_arguments[m_calls[i].params[p]])
                f.args[f.numArgs++] = arg;
    }
    Platform::GfxShaderDesc desc;
    desc.vertex = m_type == VERTEX;
    desc.source = text.data();
    desc.sourceSize = text.size();
    desc.fragments = fragments.data();
    desc.numFragments = m_numCalls;
    char error[0x7e0] = "";
    Platform::GfxShader* shader = Platform::Gfx_CreateShader(desc, error, sizeof(error));
    if (!shader && error[0]) {
        char msg[0x800];
        snprintf(msg, sizeof(msg), m_type == VERTEX ? "Vertex Shader Error: %s" : "Pixel Shader Error: %s", error);
        // Not in the original: the generated main helps when a shader fails.
        Log_Printf(g_engineLog, "%s", text.c_str() + m_source.size());
        FatalError(msg);
    }
    return shader;
}
