#define NOMINMAX
#include <windows.h>
#include <cassert>
#include <vector>
static std::vector<int> output;
static BOOL moveMock(int x,int y) { output.push_back(x); output.push_back(y); return TRUE; }
static void mouseMock(DWORD flag,DWORD,DWORD,DWORD delta,ULONG_PTR) {
    output.push_back(flag); output.push_back(int(delta));
}
#define SetCursorPos moveMock
#define mouse_event mouseMock
#define keybd_event(...) output.push_back(999)
#define CallNextHookEx(...) 0
#undef NOMINMAX
#include "Aoper.hpp"
int main() {
    std::vector<Event> old;
    assert(load("save/data.bin",old));
    mode=Mode::Recording;
    MSLLHOOKSTRUCT m{};
    auto emit=[&](int msg,int x,int time) {
        m.pt={x,10}; m.time=time;
        onMouse(HC_ACTION,msg,LPARAM(&m));
    };
    emit(WM_LBUTTONDOWN,-20,100);
    emit(WM_MOUSEMOVE,-10,105);
    emit(WM_MOUSEMOVE,-10,106);
    emit(WM_MOUSEMOVE,0,110);
    emit(WM_LBUTTONUP,0,115);
    m.mouseData=DWORD(-120)<<16;
    emit(WM_MOUSEWHEEL,0,125);
    emit(WM_MOUSEHWHEEL,0,130);
    KBDLLHOOKSTRUCT k{};
    k.vkCode='A'; k.time=135;
    onKey(HC_ACTION,WM_KEYDOWN,LPARAM(&k));
    k.flags=LLKHF_UP; k.time=140;
    onKey(HC_ACTION,WM_KEYUP,LPARAM(&k));
    assert(events.size()==8 && events[1].delay==5);
    assert(save("release/test.bin",events));
    events.clear();
    assert(load("release/test.bin",events) && events.size()==8);
    mode=Mode::Playing;
    roundNumber=1;
    tick();
    assert(mode==Mode::Idle);
    assert((output==std::vector<int>{-20,10,2,0,-10,10,0,10,0,10,4,0,0,10,2048,-120,0,10,4096,-120,999,999}));
}
