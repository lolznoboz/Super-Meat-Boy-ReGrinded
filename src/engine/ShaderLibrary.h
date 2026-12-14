// Shader fragment library (0x9f0 bytes; constructor 0x00521060, code in
// Src\D3DGraphics.cpp).
//
// resources/Shaders/psshaders.frags and vsshaders.frags hold HLSL
// "fragments": small functions named _frag<Name>. The engine builds each
// shader it needs by chaining fragments into a main() and compiling it
// (the original uses D3DXCompileShader). The source every shader starts
// from is:
//     "\n#define SHADER_DX 1\n\n" + ShaderMacros.h + "\n" + <type>shaders.frags
#pragma once

#include <string>
#include <vector>

class ShaderLibrary
{
public:
    enum Type { PIXEL = 0, VERTEX = 1 };

    // Argument block: { const char* fileName; int type; }
    ShaderLibrary(const char* fileName, Type type);

    // 0x00522410: called instead of reloading when the device is recreated.
    // TODO: releases/recreates the compiled shaders.
    void OnDeviceReset() {}

    const std::string& Source() const { return m_source; }
    const std::vector<std::string>& Fragments() const { return m_fragments; }
    Type GetType() const { return m_type; }

private:
    // 0x00522550(1, 10): TODO, parses the fragment list. For now we only
    // collect the _frag function names.
    void ParseFragments(const std::string& frags);

    Type m_type;
    std::string m_source;
    std::vector<std::string> m_fragments;
};
