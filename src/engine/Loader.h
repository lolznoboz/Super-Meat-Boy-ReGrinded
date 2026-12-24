// Background loading jobs (Src\Loader.cpp).
//
// A job is a function run on its own thread. Jobs carry a group number
// (from Loader_NewGroup) so that a whole group can be waited for, as an
// animation library does before it is released. The animation library
// loads its texture package this way, which is why "Creating Texture
// Package" lines land in the engine log after the main thread has moved
// on, at a point that differs from run to run.
#pragma once

#include <windows.h>

struct LoaderJobDesc
{
    void (*func)(void* arg);   // +0x00
    void* arg;                 // +0x04
    int   group;               // +0x08
    int   blocking;            // +0x0c  1 = Loader_WaitGroup always waits for it
};

// 0x00510850: returns a new group number.
int Loader_NewGroup();

// 0x00510690: starts `desc.func(desc.arg)` on a new thread. If the thread
// cannot be created, the job runs here instead.
void Loader_Start(const LoaderJobDesc& desc);

// 0x00510ff0: waits for the unfinished jobs of `group` that are blocking,
// or all of them if `waitAll` is 1.
void Loader_WaitGroup(int group, int waitAll);

// 0x00511180: waits for every unfinished job.
void Loader_WaitAll();

// 0x00510e70: frees the finished jobs; called every frame.
void Loader_Update();
