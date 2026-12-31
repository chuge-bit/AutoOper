#pragma once
#include "Aoper.hpp"
#include <cwchar>

namespace overlay {
inline HWND panel{};
inline bool countdown=true, running=true;
inline int position=0;
inline RECT work{};
inline float dpi=1;
inline Mode last=Mode::Idle;
inline ULONGLONG started{}, nextPaint{};
inline wchar_t label[100]{};
inline double progress{};
inline bool waiting{}, recording{};

inline int px(int n) { return int(n*dpi+.5f); }

inline LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (msg==WM_NCHITTEST) return HTTRANSPARENT;
    if (msg==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
    if (msg!=WM_PAINT) return DefWindowProcW(h,msg,w,l);
    PAINTSTRUCT ps{};
    HDC dc=BeginPaint(h,&ps);
    RECT r{};
    GetClientRect(h,&r);
    const auto accent=recording?RGB(255,122,130):RGB(82,222,189);
    auto fill=[&](RECT box,COLORREF color) {
        SetDCBrushColor(dc,color);
        FillRect(dc,&box,(HBRUSH)GetStockObject(DC_BRUSH));
    };
    fill(r,RGB(18,23,32));
    if (waiting || !recording) {
        RECT bar{px(16),r.bottom-px(10),r.right-px(16),r.bottom-px(6)};
        fill(bar,RGB(55,65,80));
        bar.right=bar.left+LONG((bar.right-bar.left)*progress);
        fill(bar,accent);
    }
    SetBkMode(dc,TRANSPARENT);
    auto line=[&](const wchar_t* text,int top,int bottom,int size,COLORREF color) {
        HFONT font=CreateFontW(-px(size),0,0,0,FW_SEMIBOLD,FALSE,FALSE,FALSE,
            DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Microsoft YaHei UI");
        auto old=SelectObject(dc,font);
        RECT box{0,px(top),r.right,px(bottom)};
        SetTextColor(dc,color);
        DrawTextW(dc,text,-1,&box,DT_CENTER|DT_VCENTER|DT_SINGLELINE);
        SelectObject(dc,old);
        DeleteObject(font);
    };
    if (waiting) {
        line(recording?L"即将开始录制":L"即将开始回放",8,34,17,RGB(236,240,246));
        line(label,31,88,42,accent);
    } else line(label,0,44,16,accent);
    EndPaint(h,&ps);
    return 0;
}

inline void init(HINSTANCE instance) {
    WNDCLASSW wc{};
    wc.hInstance=instance;
    wc.lpfnWndProc=proc;
    wc.lpszClassName=L"AutoOperOverlay";
    RegisterClassW(&wc);
    panel=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|
        WS_EX_NOACTIVATE|WS_EX_TOPMOST,wc.lpszClassName,L"",WS_POPUP,
        0,0,0,0,nullptr,nullptr,instance,nullptr);
    if (panel) SetLayeredWindowAttributes(panel,0,240,LWA_ALPHA);
}

inline void update() {
    if (!panel) return;
    const auto now=nowMs();
    const bool changed=last!=mode;
    if (!changed && (mode==Mode::Idle || now<nextPaint)) return;
    last=mode;
    waiting=mode==Mode::RecordWait || mode==Mode::PlayWait;
    recording=mode==Mode::Recording || mode==Mode::RecordWait;
    nextPaint=now+(waiting?33:100);
    if (mode==Mode::Idle || !(waiting?countdown:running)) {
        if (changed) ShowWindow(panel,SW_HIDE);
        return;
    }
    if (changed) started=now;
    if (waiting) {
        auto left=due>now?due-now:0;
        std::swprintf(label,100,L"%llu",(left+999)/1000);
        progress=std::min(1.,double(left)/std::max(100,delay*1000));
    } else if (recording) {
        auto seconds=(now-started)/1000;
        std::swprintf(label,100,L"●  正在录制    %02llu:%02llu    |    Esc 停止",seconds/60,seconds%60);
    } else {
        progress=events.empty()?0.:double(cursor)/events.size();
        std::swprintf(label,100,L"正在回放   %d / %d    %d%%    |    Esc 停止",
            roundNumber,loops,int(progress*100));
    }
    if (changed) {
        int width=px(waiting?228:recording?280:360);
        int height=px(waiting?104:recording?44:54);
        int x=position==1?work.right-width-px(16):(work.left+work.right-width)/2;
        int y=position==2?work.bottom-height-px(16):work.top+px(16);
        SetWindowPos(panel,HWND_TOPMOST,x,y,width,height,SWP_NOACTIVATE);
        auto region=CreateRoundRectRgn(0,0,width+1,height+1,px(24),px(24));
        if (!SetWindowRgn(panel,region,FALSE)) DeleteObject(region);
        ShowWindow(panel,SW_SHOWNOACTIVATE);
    }
    RedrawWindow(panel,nullptr,nullptr,RDW_INVALIDATE|RDW_UPDATENOW);
}
}
