#include "Aoper.hpp"
#include "Overlay.hpp"
#include "imgui.h"
#include "imgui_impl_win32.h"
#include "imgui_impl_dx11.h"
#include <d3d11.h>
#include <dwmapi.h>

namespace ui=ImGui;
static float scale=1;
static HWND window;
static ImVec4 mint{.32f,.87f,.74f,1}, muted{.61f,.67f,.75f,1}, coral{1,.48f,.51f,1};
static void theme() {
    auto& s=ui::GetStyle();
    s.WindowPadding={24,20};
    s.FramePadding={10,8};
    s.ItemSpacing={10,12};
    s.CellPadding={10,7};
    s.ChildRounding=12;
    s.FrameRounding=7;
    s.WindowBorderSize=0;
    s.Colors[ImGuiCol_WindowBg]={.055f,.067f,.09f,1};
    s.Colors[ImGuiCol_ChildBg]={.094f,.11f,.145f,1};
    s.Colors[ImGuiCol_FrameBg]={.055f,.07f,.10f,1};
    s.Colors[ImGuiCol_Button]={.16f,.20f,.26f,1};
    s.Colors[ImGuiCol_ButtonHovered]={.22f,.31f,.37f,1};
    s.Colors[ImGuiCol_ButtonActive]={.17f,.4f,.4f,1};
    s.Colors[ImGuiCol_TableHeaderBg]={.13f,.16f,.21f,1};
    s.Colors[ImGuiCol_Separator]={.19f,.22f,.28f,1};
    s.ScaleAllSizes(scale);
    s.FontScaleDpi=scale;
}
static void field(const char* label,int& value,int low,int high) {
    ui::TextColored(muted,"%s",label);
    ui::SetNextItemWidth(-1);
    ui::PushID(label);
    ui::InputInt("##value",&value,1,10);
    value=std::clamp(value,low,high);
    ui::PopID();
}
static void action(bool record) {
    auto color=record?coral:mint;
    ui::PushStyleColor(ImGuiCol_Button,color);
    ui::PushStyleColor(ImGuiCol_ButtonHovered,ImVec4(color.x+.1f,color.y+.1f,color.z+.1f,1));
    ui::PushStyleColor(ImGuiCol_ButtonActive,ImVec4(color.x*.8f,color.y*.8f,color.z*.8f,1));
    ui::PushStyleColor(ImGuiCol_Text,ImVec4(.04f,.06f,.08f,1));
    if (ui::Button(record?"开始录制":"执行回放",{-1,44*scale})) {
        auto monitor=MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST);
        MONITORINFO info{};
        info.cbSize=sizeof(info);
        GetMonitorInfoW(monitor,&info);
        overlay::work=info.rcWork;
        overlay::dpi=ImGui_ImplWin32_GetDpiScaleForMonitor(monitor);
        start(record);
        if (mode!=Mode::Idle && overlay::panel) {
            ShowWindow(window,SW_MINIMIZE);
            overlay::update();
        }
    }
    ui::PopStyleColor(4);
}
static void sequence() {
    ui::Text("操作序列   /   %zu 条",events.size());
    ui::SameLine();
    long long total=0;
    static bool hideMoves=false;
    static std::vector<int> visible;
    visible.clear();
    for (int i=0;i<int(events.size());++i) {
        total+=events[i].delay;
        if (!events[i].motion()) visible.push_back(i);
    }
    ui::TextColored(muted,"    单次 %.2f 秒",total/1000.);
    ui::SameLine();
    ui::Checkbox("隐藏移动",&hideMoves);
    if (hideMoves && visible.empty() && !events.empty()) {
        ui::TextDisabled("本次只有鼠标移动，取消隐藏即可查看。");
        return;
    }
    if (events.empty()) {
        auto space=ui::GetContentRegionAvail();
        ui::SetCursorPosY(ui::GetCursorPosY()+space.y*.39f);
        for (auto line:{"还没有操作","点击左侧开始录制，或读取已有存档"}) {
            ui::SetCursorPosX((ui::GetWindowWidth()-ui::CalcTextSize(line).x)/2);
            ui::TextColored(muted,"%s",line);
        }
        return;
    }
    if (ui::BeginTable("steps",5,ImGuiTableFlags_ScrollY|ImGuiTableFlags_RowBg|ImGuiTableFlags_SizingStretchProp)) {
        ui::TableSetupScrollFreeze(0,1);
        ui::TableSetupColumn("序号",0,.7f);
        ui::TableSetupColumn("按键 / VK",0,1.4f);
        ui::TableSetupColumn("动作",0,.85f);
        ui::TableSetupColumn("坐标",0,1.5f);
        ui::TableSetupColumn("间隔 ms",0,1.1f);
        ui::TableHeadersRow();
        ImGuiListClipper clip;
        clip.Begin(int(hideMoves?visible.size():events.size()));
        while (clip.Step()) for(int row=clip.DisplayStart;row<clip.DisplayEnd;++row) {
            int i=hideMoves?visible[row]:row;
            auto e=events[i];
            ui::TableNextRow();
            ui::TableNextColumn(); ui::TextColored(muted,"%d",i+1);
            ui::TableNextColumn();
            if (e.key) ui::Text("VK %02X",e.vk);
            else if (e.motion()) ui::TextDisabled("鼠标");
            else if (e.wheel()) ui::TextUnformatted(e.vk==VerticalWheel?"垂直滚轮":"水平滚轮");
            else ui::TextUnformatted(e.vk==1?"鼠标左键":e.vk==2?"鼠标右键":"鼠标中键");
            ui::TableNextColumn();
            if (e.motion()) ui::TextDisabled("移动");
            else if (e.wheel()) ui::TextColored(mint,"%+d",e.down);
            else ui::TextColored(e.down?mint:muted,"%s",e.down?"按下":"松开");
            ui::TableNextColumn();
            if (e.key) ui::TextDisabled("-");
            else ui::Text("%d, %d",e.x,e.y);
            ui::TableNextColumn(); ui::Text("%d",e.delay);
        }
        ui::EndTable();
    }
}
static void draw() {
    auto size=ui::GetIO().DisplaySize;
    ui::SetNextWindowPos({0,0});
    ui::SetNextWindowSize(size);
    ui::Begin("AutoOper",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoMove);
    ui::PushFont(nullptr,25);
    ui::TextColored(mint,"AutoOper");
    ui::PopFont();
    ui::SameLine(165*scale); ui::AlignTextToFramePadding(); ui::TextColored(muted,"键鼠录制与回放");
    ui::SameLine(size.x-398*scale);
    ui::BeginDisabled(mode!=Mode::Idle);
    if (ui::Button("提示设置",{86*scale,0})) ui::OpenPopup("视觉提示");
    if (ui::BeginPopupModal("视觉提示",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ui::Checkbox("显示悬浮倒计时",&overlay::countdown);
        ui::Checkbox("显示运行状态条",&overlay::running);
        ui::SetNextItemWidth(180*scale);
        ui::Combo("悬浮位置",&overlay::position,"顶部居中\0右上角\0底部居中\0");
        ui::TextDisabled("仅本次运行有效，重启后恢复默认设置。");
        if (ui::Button("完成",{-1,0})) ui::CloseCurrentPopup();
        ui::EndPopup();
    }
    ui::SameLine();
    if (ui::Button("读取",{86*scale,0})) status=load(savePath(),events)?"已读取存档":"读取失败，请检查存档";
    ui::SameLine();
    ui::BeginDisabled(events.empty());
    if (ui::Button("保存",{86*scale,0})) status=save(savePath(),events)?"已保存到 save/data.bin":"保存失败，请检查目录权限";
    ui::EndDisabled();
    ui::SameLine();
    if (ui::Button("帮助",{86*scale,0})) ui::OpenPopup("使用帮助");
    if (ui::BeginPopupModal("使用帮助",nullptr,ImGuiWindowFlags_AlwaysAutoResize)) {
        ui::TextUnformatted("启动后窗口自动最小化，请切换到目标窗口。\n录制会替换当前序列，记录全局按键和鼠标左、中、右键。\n同时记录移动、拖动和滚轮。隐藏移动仅影响列表显示。\n录制期间请勿输入密码。\n按 Esc 结束录制、取消等待或停止回放。\n间隔指本条操作后的等待时间，包括最后一条。\n保存会覆盖原存档，读取会替换当前序列。\n目标窗口权限和屏幕布局可能影响回放。");
        if (ui::Button("知道了",{-1,0})) ui::CloseCurrentPopup();
        ui::EndPopup();
    }
    float height=ui::GetContentRegionAvail().y-36*scale;
    ui::BeginChild("control",{260*scale,height},ImGuiChildFlags_AlwaysUseWindowPadding);
    ui::TextUnformatted("任务设置");
    field("启动延迟（秒）",delay,0,86400);
    field("回放次数",loops,1,99999);
    action(true);
    ui::BeginDisabled(events.empty());
    action(false);
    ui::Separator();
    static int interval=100;
    field("统一间隔（毫秒）",interval,0,INT_MAX);
    if (ui::Button("应用到全部（含移动）",{-1,0})) {
        for (auto& e:events) e.delay=interval;
        status="已更新全部间隔";
    }
    ui::EndDisabled();
    ui::EndChild();
    ui::SameLine();
    ui::BeginChild("list",{0,height},ImGuiChildFlags_AlwaysUseWindowPadding);
    sequence();
    ui::EndChild();
    ui::EndDisabled();
    if (mode==Mode::Recording) ui::TextColored(coral,"正在录制");
    else if (mode==Mode::Playing) ui::TextColored(mint,"正在回放  %d / %d",roundNumber,loops);
    else if (mode!=Mode::Idle) ui::Text("等待启动  %.1f 秒",(double(due)-nowMs())/1000.);
    else ui::TextColored(mint,"%s",status);
    ui::SameLine(size.x-335*scale); ui::TextColored(muted,"启动后自动最小化    /    Esc 停止任务");
    ui::End();
}

extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(HWND,UINT,WPARAM,LPARAM);
static LRESULT CALLBACK proc(HWND h,UINT msg,WPARAM w,LPARAM l) {
    if (ImGui_ImplWin32_WndProcHandler(h,msg,w,l)) return 1;
    if (msg==WM_GETMINMAXINFO) {
        reinterpret_cast<MINMAXINFO*>(l)->ptMinTrackSize={LONG(920*scale),LONG(650*scale)};
        return 0;
    }
    if (msg==WM_CLOSE) { PostQuitMessage(0); return 0; }
    return DefWindowProcW(h,msg,w,l);
}

int WINAPI WinMain(HINSTANCE instance,HINSTANCE,LPSTR,int show) {
    ImGui_ImplWin32_EnableDpiAwareness();
    scale=ImGui_ImplWin32_GetDpiScaleForMonitor(MonitorFromPoint({0,0},MONITOR_DEFAULTTOPRIMARY));
    WNDCLASSW wc{};
    wc.lpfnWndProc=proc;
    wc.hInstance=instance;
    wc.hCursor=LoadCursor(nullptr,IDC_ARROW);
    wc.lpszClassName=L"AutoOper";
    RegisterClassW(&wc);
    window=CreateWindowW(wc.lpszClassName,L"AutoOper",WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT,CW_USEDEFAULT,int(1040*scale),int(710*scale),nullptr,nullptr,instance,nullptr);
    if (!window) return 1;
    BOOL dark=TRUE;
    DwmSetWindowAttribute(window,20,&dark,sizeof(dark));
    DXGI_SWAP_CHAIN_DESC desc{};
    desc.BufferCount=2;
    desc.BufferDesc.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
    desc.OutputWindow=window;
    desc.SampleDesc.Count=1;
    desc.Windowed=TRUE;
    IDXGISwapChain* chain=nullptr;
    ID3D11Device* device=nullptr;
    ID3D11DeviceContext* context=nullptr;
    for (auto driver:{D3D_DRIVER_TYPE_HARDWARE,D3D_DRIVER_TYPE_WARP})
        if (SUCCEEDED(D3D11CreateDeviceAndSwapChain(nullptr,driver,nullptr,0,nullptr,0,
            D3D11_SDK_VERSION,&desc,&chain,&device,nullptr,&context))) break;
    if (!chain) {
        MessageBoxW(window,L"DirectX 11 初始化失败",L"AutoOper",MB_ICONERROR);
        return 1;
    }
    IMGUI_CHECKVERSION();
    ui::CreateContext();
    auto& io=ui::GetIO();
    io.IniFilename=nullptr;
    io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/msyh.ttc",17);
    theme();
    ImGui_ImplWin32_Init(window);
    ImGui_ImplDX11_Init(device,context);
    overlay::init(instance);
    ShowWindow(window,show);
    ID3D11RenderTargetView* target=nullptr;
    int width=0,height=0;
    bool running=true;
    while (running) {
        MSG msg;
        while (PeekMessageW(&msg,nullptr,0,0,PM_REMOVE)) {
            if (msg.message==WM_QUIT) { running=false; break; }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        if (!running) break;
        bool busy=mode!=Mode::Idle;
        tick();
        overlay::update();
        if (busy && mode==Mode::Idle) ShowWindow(window,SW_RESTORE);
        RECT rect{};
        GetClientRect(window,&rect);
        if (IsIconic(window) || !rect.right || !rect.bottom) {
            DWORD timeout=mode==Mode::Idle?INFINITE:10;
            if (mode==Mode::Playing) {
                auto now=nowMs();
                timeout=due<=now?0:DWORD(std::min<ULONGLONG>(due-now,10));
            }
            MsgWaitForMultipleObjects(0,nullptr,FALSE,timeout,QS_ALLINPUT);
            continue;
        }
        if (width!=rect.right || height!=rect.bottom) {
            width=rect.right; height=rect.bottom;
            context->OMSetRenderTargets(0,nullptr,nullptr);
            if (target) { target->Release(); target=nullptr; }
            if (FAILED(chain->ResizeBuffers(0,width,height,DXGI_FORMAT_UNKNOWN,0))) break;
            ID3D11Texture2D* buffer=nullptr;
            if (FAILED(chain->GetBuffer(0,IID_PPV_ARGS(&buffer)))) break;
            device->CreateRenderTargetView(buffer,nullptr,&target);
            buffer->Release();
            if (!target) break;
        }
        ImGui_ImplDX11_NewFrame();
        ImGui_ImplWin32_NewFrame();
        ui::NewFrame();
        draw();
        ui::Render();
        context->OMSetRenderTargets(1,&target,nullptr);
        ImGui_ImplDX11_RenderDrawData(ui::GetDrawData());
        if (chain->Present(1,0)==DXGI_STATUS_OCCLUDED) Sleep(50);
    }
    finish("");
    if (overlay::panel) DestroyWindow(overlay::panel);
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ui::DestroyContext();
    if (target) target->Release();
    chain->Release();
    context->Release();
    device->Release();
    DestroyWindow(window);
    return 0;
}
