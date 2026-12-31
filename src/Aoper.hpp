#pragma once
#define NOMINMAX
#include <windows.h>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <vector>
#include <array>
#include <chrono>

ULONGLONG nowMs() {
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}

// Mouse codes 1..3 retain the original button mapping.
enum MouseCode { Motion=0, VerticalWheel=4, HorizontalWheel=5 };

struct Event {
    int key, vk, x, y, down, delay;
    bool motion() const { return !key && vk==Motion; }
    bool wheel() const { return !key && vk>=VerticalWheel; }
    void send() const {
        if (key) {
            keybd_event(vk, 0, down ? 0 : KEYEVENTF_KEYUP, 0);
        } else {
            SetCursorPos(x, y);
            if (motion()) return;
            if (wheel()) {
                mouse_event(vk==VerticalWheel?MOUSEEVENTF_WHEEL:MOUSEEVENTF_HWHEEL,0,0,DWORD(down),0);
                return;
            }
            mouse_event((down ? MOUSEEVENTF_LEFTDOWN : MOUSEEVENTF_LEFTUP) << (2*(vk-1)),0,0,0,0);
        }
    }
};

namespace fs = std::filesystem;
fs::path savePath() {
    wchar_t path[32768]{};
    GetModuleFileNameW(nullptr,path,32768);
    return fs::path(path).parent_path().parent_path()/L"save"/L"data.bin";
}

// Legacy format: count, then four integers per key or six per mouse event.
bool save(const fs::path& path, const std::vector<Event>& events) {
    std::error_code ec;
    fs::create_directories(path.parent_path(),ec);
    if (ec || events.size()>INT_MAX) return false;
    auto temp = path;
    temp += L".tmp";
    std::ofstream out(temp,std::ios::binary);
    auto put = [&](int v){ out.write(reinterpret_cast<char*>(&v),4); };
    put(events.size());
    for (auto e:events) {
        put(e.key); put(e.vk);
        if (!e.key) { put(e.x); put(e.y); }
        put(e.down); put(e.delay);
    }
    out.close();
    return out && MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING);
}

bool load(const fs::path& path, std::vector<Event>& events) {
    std::ifstream in(path,std::ios::binary);
    auto get = [&](int& v){ in.read(reinterpret_cast<char*>(&v),4); };
    int count{};
    get(count);
    if (!in || count<0) return false;
    std::vector<Event> result;
    while (count--) {
        Event e{};
        get(e.key); get(e.vk);
        if (!e.key) { get(e.x); get(e.y); }
        get(e.down); get(e.delay);
        if (!in || unsigned(e.key)>1 || e.delay<0 ||
            (e.key ? e.vk<1 || e.vk>255 : e.vk<0 || e.vk>HorizontalWheel)) return false;
        if (e.wheel() ? (e.down<SHRT_MIN || e.down>SHRT_MAX) :
            unsigned(e.down)>unsigned(!e.motion())) return false;
        result.push_back(e);
    }
    events.swap(result);
    return true;
}

enum class Mode { Idle, RecordWait, PlayWait, Recording, Playing };
Mode mode{};
std::vector<Event> events;
DWORD previous;
bool stopRequested;
HHOOK keyboard, mouse;
void append(Event e,DWORD time) {
    if (stopRequested) return;
    if (!events.empty()) {
        auto& last=events.back();
        if (e.motion() && last.motion() && e.x==last.x && e.y==last.y) return;
        DWORD elapsed=time-previous;
        if (elapsed>INT_MAX) time=previous;
        last.delay=int(time-previous);
    }
    previous=time;
    events.push_back(e);
}

LRESULT CALLBACK onKey(int code,WPARAM msg,LPARAM data) {
    if (code==HC_ACTION) {
        auto& k=*reinterpret_cast<KBDLLHOOKSTRUCT*>(data);
        bool down=!(k.flags & LLKHF_UP);
        if (k.vkCode==VK_ESCAPE) stopRequested |= down;
        else if (mode==Mode::Recording) append({1,int(k.vkCode),0,0,down,0},k.time);
    }
    return CallNextHookEx(nullptr,code,msg,data);
}
LRESULT CALLBACK onMouse(int code,WPARAM msg,LPARAM data) {
    if (code==HC_ACTION && mode==Mode::Recording) {
        auto& m=*reinterpret_cast<MSLLHOOKSTRUCT*>(data);
        int vk=0;
        switch (msg) {
            case WM_MOUSEMOVE:
                append({0,Motion,int(m.pt.x),int(m.pt.y),0,0},m.time);
                break;
            case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
                append({0,msg==WM_MOUSEWHEEL?VerticalWheel:HorizontalWheel,
                    int(m.pt.x),int(m.pt.y),GET_WHEEL_DELTA_WPARAM(m.mouseData),0},m.time);
                break;
            case WM_LBUTTONDOWN: case WM_LBUTTONUP: vk=1; break;
            case WM_RBUTTONDOWN: case WM_RBUTTONUP: vk=2; break;
            case WM_MBUTTONDOWN: case WM_MBUTTONUP: vk=3; break;
        }
        if (vk) append({0,vk,int(m.pt.x),int(m.pt.y),
            msg==WM_LBUTTONDOWN || msg==WM_RBUTTONDOWN || msg==WM_MBUTTONDOWN,0},m.time);
    }
    return CallNextHookEx(nullptr,code,msg,data);
}

int loops=1, delay=3, roundNumber;
size_t cursor;
ULONGLONG due;
const char* status="就绪";
std::array<bool,260> held{};

void releaseHeld() {
    for (int i=0;i<int(held.size());++i) {
        if (!held[i]) continue;
        if (i<256) keybd_event(i,0,KEYEVENTF_KEYUP,0);
        else mouse_event(MOUSEEVENTF_LEFTUP << (2*(i-257)),0,0,0,0);
        held[i]=false;
    }
}
void finish(const char* message) {
    if (keyboard) UnhookWindowsHookEx(keyboard);
    if (mouse) UnhookWindowsHookEx(mouse);
    keyboard=mouse=nullptr;
    releaseHeld();
    mode=Mode::Idle;
    status=message;
}
void start(bool record) {
    stopRequested=false;
    keyboard=SetWindowsHookExW(WH_KEYBOARD_LL,onKey,GetModuleHandleW(nullptr),0);
    if (!keyboard) return finish("键盘监听启动失败");
    mode=record?Mode::RecordWait:Mode::PlayWait;
    due=nowMs()+std::max(100,delay*1000);
    cursor=0;
    roundNumber=1;
}
void tick() {
    if (mode==Mode::Idle) return;
    if (stopRequested) return finish(mode==Mode::Recording?"录制完成":"已停止");
    if (nowMs()<due) return;
    if (mode==Mode::RecordWait) {
        mouse=SetWindowsHookExW(WH_MOUSE_LL,onMouse,GetModuleHandleW(nullptr),0);
        if (!mouse) return finish("鼠标监听启动失败");
        events.clear();
        mode=Mode::Recording;
    }
    if (mode==Mode::PlayWait) mode=Mode::Playing;
    // Bound zero-delay batches so the message pump can handle Esc.
    for (int batch=0;mode==Mode::Playing && batch<32 && nowMs()>=due;++batch) {
        if (cursor==events.size()) {
            if (roundNumber==loops) return finish("回放完成");
            releaseHeld();
            ++roundNumber;
            cursor=0;
        }
        auto e=events[cursor++];
        e.send();
        if (!e.motion() && !e.wheel()) held[e.key?e.vk:256+e.vk]=e.down;
        due+=e.delay;
    }
}
