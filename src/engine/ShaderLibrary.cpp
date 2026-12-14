#include "ShaderLibrary.h"
#include "Win32/File.h"

#include <ctype.h>
#include <string.h>

// 0x00521060
ShaderLibrary::ShaderLibrary(const char* fileName, Type type)
    : m_type(type)
{
    // ShaderMacros.h is opened first, then the fragment file; both are
    // logged as "Loading file:" by File.
    std::string fragPath = std::string("resources/Shaders/") + fileName;
    FileDesc macrosDesc;
    macrosDesc.path = "resources/Shaders/ShaderMacros.h";
    File macros(macrosDesc);
    FileDesc fragDesc;
    fragDesc.path = fragPath.c_str();
    File frags(fragDesc);

    std::string macrosText(macros.Size(), '\0');
    if (!macrosText.empty())
        macros.Read(&macrosText[0], macros.Size());
    std::string fragsText(frags.Size(), '\0');
    if (!fragsText.empty())
        frags.Read(&fragsText[0], frags.Size());

    m_source = "\n#define SHADER_DX 1\n\n";
    m_source += macrosText;
    m_source += "\n";
    m_source += fragsText;
    ParseFragments(fragsText);
}

void ShaderLibrary::ParseFragments(const std::string& frags)
{
    size_t pos = 0;
    while ((pos = frags.find("_frag", pos)) != std::string::npos) {
        size_t end = pos;
        while (end < frags.size() && (isalnum((unsigned char)frags[end]) || frags[end] == '_'))
            ++end;
        // Only definitions: "void _fragX(" at the start of a line.
        if (pos >= 5 && frags.compare(pos - 5, 5, "void ") == 0)
            m_fragments.push_back(frags.substr(pos, end - pos));
        pos = end;
    }
}
