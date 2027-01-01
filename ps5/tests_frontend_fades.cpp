#include "../upstream/titles/oot3d/topscreen/triaevum_frontend_fades.h"
#include <cstdio>
#include <cstdlib>
using namespace Oot3dNativeGame;
static void R(bool ok, const char* what) { if (!ok) { std::printf("FAILED %s\n", what); std::exit(1); } }
int main() {
    { FileChosenCover c; R(!c.Observe(1,0), "title"); R(!c.Observe(2,3) && !c.Observe(2,8), "menu");
      R(c.Observe(0,8) && c.Observe(0,0), "mode leaves first"); c.PlayerUpdated(0); c.PlayerUpdated(0); R(c.Chosen(), "stale updates");
      c.PlayerUpdated(0); c.PlayerUpdated(0); R(!c.Observe(0,0), "play ends it"); }
    { FileChosenCover c; c.Observe(2,9); R(c.Observe(2,0) && c.Observe(0,0), "board leaves first"); R(!c.Observe(2,1), "menu again"); }
    { FileChosenCover c; c.Observe(2,2); R(!c.Observe(2,0) && !c.Observe(1,0), "back to the title"); }
    { ModeChoiceClose m; R(!m.Hold(8,false) && !m.Widen(), "choice"); R(!m.Hold(4,false) && m.Widen() && !m.Hold(6,false), "leaving");
      R(m.Hold(9,false) && m.Hold(0,false), "held"); R(!m.Hold(0,true) && !m.Widen() && !m.Hold(0,false), "file select"); }
    { ModeChoiceClose m; m.Hold(5,false); int n = 0; while (m.Hold(9,false)) ++n; R(n == 6 && !m.Hold(9,false), "limit"); }
    std::puts("frontend fades: ok");
}
