// Static tables behind the shader fragment system, copied from the
// original's data section (addresses noted on each table).
//
// Parameter and fragment indices are 1-based: entry 0 of every table is
// empty. FragmentCall tables are indexed by the GPUState values that pick
// them (see GPUState.h).
#pragma once

#include "ShaderLibrary.h"

enum { PS_NUM_PARAMS = 34, VS_NUM_PARAMS = 37 };

extern const char* const kPsDeclarations[PS_NUM_PARAMS];
extern const char* const kPsArguments[PS_NUM_PARAMS];
extern const char* const kPsFragments[20];
extern const char* const kVsDeclarations[VS_NUM_PARAMS];
extern const char* const kVsArguments[VS_NUM_PARAMS];
extern const char* const kVsFragments[6];

extern const FragmentCall kPsInputPosition;       // declares vPos
extern const FragmentCall kPsInputColor;          // declares cVertexColor0
extern const FragmentCall kVsPositionTransform;   // _fragPosTrans(vInPos, vOutPos)
extern const FragmentCall kVsColor;               // _fragColor(cInColor0, cOutColor0)
extern const FragmentCall kPsTexCoordToRegister[9];   // by texcoord (1-8)
extern const FragmentCall kPsChannel1Sources[22];     // by PixelStage source
extern const FragmentCall kPsChannel2Sources[22];
extern const FragmentCall kPsOperations[10];          // by PixelStage operation
extern const FragmentCall kPsOutputs[6];              // by PixelStage output
extern const FragmentCall kVsTexCoordTransforms[16];  // by TexGen transform
extern const FragmentCall kVsTexCoordOut[8];          // by texcoord element
