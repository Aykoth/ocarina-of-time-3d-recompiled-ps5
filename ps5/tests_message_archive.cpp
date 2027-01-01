#include "tools/oot3d/native_game_runtime/triaevum_message_archive.h"
#include <fstream>
#include <iterator>
#include <cstdio>
int main(int c,char**v){std::ifstream i(v[1],std::ios::binary);std::vector<uint8_t> b((std::istreambuf_iterator<char>(i)),{});
auto r=Oot3dNativeGame::AlignMessageArchive(b);if(!r){puts("unchanged");return 0;}std::printf("%zu -> %zu again=%d\n",b.size(),r->size(),(int)Oot3dNativeGame::AlignMessageArchive(*r).has_value());
if(c>2)std::ofstream(v[2],std::ios::binary).write((char*)r->data(),r->size());}
