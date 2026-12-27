// The compiled shaders: see shaders/Shaders.cmake.
#pragma once

namespace Platform {

struct Ps3PixelShader
{
    const char* name;      // null: the end
    const void* program;   // rsxFragmentProgram
};
extern const void* const    kPs3VertexShader;   // rsxVertexProgram
extern const Ps3PixelShader kPs3PixelShaders[];

} // namespace Platform
