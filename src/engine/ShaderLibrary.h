// Shader fragment library (0x9f0 bytes; constructor 0x00521060, code in
// Src\D3DGraphics.cpp).
//
// resources/Shaders/psshaders.frags and vsshaders.frags hold HLSL
// "fragments": small functions named _frag<Name>. The engine never loads
// finished shaders. Instead, every time the render state changes it
// records a list of fragment calls (Begin / Add), and GetShader writes a
// `_fragMain` that declares the inputs those calls need and calls them in
// order, appends it to the library source, and compiles the result. The
// compiled shaders are cached by the generated text.
//
// The library source is:
//     "\n#define SHADER_DX 1\n\n" + ShaderMacros.h + "\n" + <type>shaders.frags + "\n"
#pragma once

#include "platform/PlatformGraphics.h"

#include <string>
#include <unordered_map>
#include <vector>

// One recorded fragment call: an index into the library's fragment-name
// table and up to 10 parameter indices into its declaration/argument
// tables. Static instances of this (0x30 bytes each in the original) live
// in ShaderFragments.cpp.
struct FragmentCall
{
    int fragment;
    int numParams;
    int params[10];
};

class ShaderLibrary
{
public:
    enum Type { PIXEL = 0, VERTEX = 1 };
    enum { MAX_CALLS = 50 };

    ShaderLibrary(const char* fileName, Type type);   // 0x00521060
    ~ShaderLibrary();                                 // 0x00521560

    // 0x00522410: device reset. TODO: the compiled shaders are kept; D3D9
    // shaders live in the managed pool and survive a reset.
    void OnDeviceReset() {}

    void Begin();                          // 0x00522460
    void Add(const FragmentCall& call);    // 0x00521830 (0x005218c0 starts the call)
    // 0x00521fe0: returns the cached shader for the current recording, or
    // generates and compiles it.
    Platform::GfxShader* GetShader();

    Type GetType() const { return m_type; }
    const std::string& Source() const { return m_source; }

private:
    std::string GenerateMain();            // 0x005219f0
    Platform::GfxShader* Compile(const std::string& text);   // 0x0052d8a0

    Type          m_type;                  // +0x9d8: 0 pixel, 1 vertex
    FragmentCall  m_calls[MAX_CALLS];      // +0x000
    int           m_numCalls = 0;          // +0x960 (holds the last index, -1 when empty)
    std::string   m_source;                // +0x9a8
    const char* const* m_declarations;     // +0x9dc
    const char* const* m_fragmentNames;    // +0x9e0
    const char* const* m_arguments;        // +0x9e4
    int           m_numParams;
    // The recordings seen so far, by their numbers (not in the original): to
    // write the text for each draw took a PS3 longer than the draw itself.
    struct Known { uint32_t hash; std::vector<int> calls; Platform::GfxShader* shader; };
    std::vector<Known> m_known;
    std::unordered_map<std::string, Platform::GfxShader*> m_cache;   // +0x984 (keyed by a hash in the original)
};
