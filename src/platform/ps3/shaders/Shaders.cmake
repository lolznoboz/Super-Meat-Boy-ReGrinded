# Makes Ps3Shaders.cpp, the shaders of PlatformGraphics_RSX.cpp, with
# cgcomp of PSL1GHT (which needs NVIDIA's cgc). The PS3 can't compile a
# shader itself, so every one the game can ask for has to be here.
#   cmake -DCGCOMP=<cgcomp> -DOUT=<folder> -P Shaders.cmake
#
# A pixel shader's name is the colour it works out, as
# PlatformGraphics_RSX.cpp writes it down from the calls it is asked for:
#   T  the texture     V  the vertex colour     1 2 3  cColorConstant1..3
#   (a*b)  (a+b)
#   x(a,b)  y(a,b)  a's colour towards b's by vShaderParams.x or .y, a's alpha
set(PIXEL_SHADERS
    "1" "V" "T" "(T*1)" "(V*1)" "((T*1)+3)" "y(x(T,2),2)"
)

file(MAKE_DIRECTORY ${OUT})
set(ARRAYS "")
macro(add_program kind source array)
    execute_process(COMMAND ${CGCOMP} ${kind} ${source} ${OUT}/${array}.bin RESULT_VARIABLE result)
    if(NOT result EQUAL 0 OR NOT EXISTS ${OUT}/${array}.bin)
        message(FATAL_ERROR "${CGCOMP} can't compile ${source}. Is NVIDIA's cgc installed?")
    endif()
    file(READ ${OUT}/${array}.bin bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," bytes "${bytes}")
    string(APPEND ARRAYS "alignas(16) static const unsigned char ${array}[] = {${bytes}};\n")
endmacro()

add_program(-v ${CMAKE_CURRENT_LIST_DIR}/Vertex.vcg kVertex)

set(TABLE "")
set(number 0)
foreach(plain IN LISTS PIXEL_SHADERS)
    # Each with the fog of the level (engine/LevelBase.cpp) as well.
    foreach(name "${plain}" "x(${plain},2)")
        set(cg "${name}")
        string(REGEX REPLACE "([123])" "color\\1" cg "${cg}")
        string(REPLACE "T" "tex2D(image, texCoord)" cg "${cg}")
        string(REPLACE "V" "vertexColor" cg "${cg}")
        string(REPLACE "x(" "towards(params.x, " cg "${cg}")
        string(REPLACE "y(" "towards(params.y, " cg "${cg}")
        file(WRITE ${OUT}/pixel${number}.fcg
"float4 towards(float amount, float4 from, float4 to)
{
    return float4(lerp(from.rgb, to.rgb, amount), from.a);
}
void main(float2 texCoord : TEXCOORD0, float4 vertexColor : COLOR0,
          uniform sampler2D image : TEXUNIT0,
          uniform float4 color1, uniform float4 color2, uniform float4 color3, uniform float4 params,
          out float4 result : COLOR)
{
    result = ${cg};
}
")
        add_program(-f ${OUT}/pixel${number}.fcg kPixel${number})
        string(APPEND TABLE "    { \"${name}\", kPixel${number} },\n")
        math(EXPR number "${number} + 1")
    endforeach()
endforeach()

file(WRITE ${OUT}/Ps3Shaders.cpp
"// Made by src/platform/ps3/shaders/Shaders.cmake.
#include \"platform/ps3/Ps3Shaders.h\"

${ARRAYS}
namespace Platform {
const void* const kPs3VertexShader = kVertex;
const Ps3PixelShader kPs3PixelShaders[] = {
${TABLE}    { nullptr, nullptr }
};
}
")
