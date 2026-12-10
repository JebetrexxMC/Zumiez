#pragma once
#include <cstdio>
#include <cstdlib>
#include <string>
struct AAssetManager { std::string root; };
struct AAsset { FILE* f; long n; };
enum { AASSET_MODE_BUFFER = 3 };
inline AAsset* AAssetManager_open(AAssetManager* m, const char* p, int) { FILE* f = std::fopen((m->root + "/" + p).c_str(), "rb"); if (!f) return nullptr; std::fseek(f, 0, SEEK_END); long n = std::ftell(f); std::fseek(f, 0, SEEK_SET); return new AAsset{ f, n }; }
inline long AAsset_getLength(AAsset* a) { return a->n; }
inline int AAsset_read(AAsset* a, void* d, size_t n) { return (int)std::fread(d, 1, n, a->f); }
inline void AAsset_close(AAsset* a) { std::fclose(a->f); delete a; }
