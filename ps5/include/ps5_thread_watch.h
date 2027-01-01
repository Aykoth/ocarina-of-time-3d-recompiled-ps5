#pragma once
// Adds the calling thread to the freeze reporter of ps5_start.cpp. Call it
// first thing in the thread's own function.
extern "C" void Ps5WatchThread(const char* name);
