#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <shellapi.h>
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string_view>
#include <vector>
#include "patrol.hpp"
#include "resource.h"

namespace {
using Microsoft::WRL::ComPtr;
using namespace wizard;
constexpr int columns = 6;
constexpr UINT_PTR timer_id = 1;
constexpr UINT tray_msg = WM_APP + 1;
constexpr UINT tray_exit = 1;
constexpr wchar_t class_name[] = L"OMGWizardCatOverlay";
constexpr wchar_t title[] = L"OMG Wizard Cat";
using Clock=std::chrono::steady_clock;
void check(HRESULT hr) { if (FAILED(hr)) throw std::runtime_error("PNG decoder failed"); }

struct ComApartment {
    HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    ComApartment(){check(status);}
    ~ComApartment(){if(SUCCEEDED(status))CoUninitialize();}
};

struct Atlas {
    std::vector<std::uint8_t> data;
    UINT width=0, height=0;
    int count=0;
    int bottom=0;
    void load(IWICImagingFactory* factory,HINSTANCE inst,int id,int expected) {
        HRSRC res=FindResourceW(inst,MAKEINTRESOURCEW(id),RT_RCDATA);
        if(!res) throw std::runtime_error("Missing embedded atlas");
        HGLOBAL handle=LoadResource(inst,res);
        DWORD bytes=SizeofResource(inst,res);
        auto* raw=static_cast<BYTE*>(LockResource(handle));
        if(!raw||!bytes) throw std::runtime_error("Invalid atlas");
        ComPtr<IWICStream> stream; check(factory->CreateStream(stream.GetAddressOf()));
        check(stream->InitializeFromMemory(raw,bytes));
        ComPtr<IWICBitmapDecoder> decoder;
        check(factory->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,decoder.GetAddressOf()));
        ComPtr<IWICBitmapFrameDecode> frame;check(decoder->GetFrame(0,frame.GetAddressOf()));
        check(frame->GetSize(&width,&height));
        if(width!=columns*frame_size||height!=((expected+columns-1)/columns)*frame_size)
            throw std::runtime_error("Atlas dimensions are incorrect");
        ComPtr<IWICFormatConverter> convert;check(factory->CreateFormatConverter(convert.GetAddressOf()));
        check(convert->Initialize(frame.Get(),GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,nullptr,0,WICBitmapPaletteTypeCustom));
        data.resize(static_cast<size_t>(width)*height*4);
        check(convert->CopyPixels(nullptr,width*4,static_cast<UINT>(data.size()),data.data()));
        count=expected;
        // Verify every animation tile is nonempty with transparent pixels, and compute the floor bound.
        for(int i=0;i<count;++i) {
            bool opaque=false,transparent=false;
            for(int y=0;y<frame_size;++y) {
                const auto* row=pixel_row(i,y);
                for(int x=0;x<frame_size;++x) {
                    const auto a=row[x*4+3];
                    if(a==0)transparent=true;
                    if(a>8){opaque=true;bottom=std::max(bottom,y+1);}
                    // WIC guarantees premultiplied BGRA, verify the loaded buffers.
                    if(row[x*4]>a||row[x*4+1]>a||row[x*4+2]>a)
                        throw std::runtime_error("Invalid alpha data");
                }
            }
            if(!opaque||!transparent)throw std::runtime_error("Invalid sprite frame");
        }
    }
    const std::uint8_t* pixel_row(int i,int y) const noexcept {
        const size_t x0=static_cast<size_t>(i%columns)*frame_size;
        const size_t y0=static_cast<size_t>(i/columns)*frame_size;
        return data.data()+((y0+y)*width+x0)*4;
    }
    void copy(int i,void* target) const noexcept {
        auto* dest=static_cast<std::uint8_t*>(target);
        for(int y=0;y<frame_size;++y)
            std::memcpy(dest+static_cast<size_t>(y)*frame_size*4,pixel_row(i,y),frame_size*4);
    }
};
struct Assets {
    Atlas right,left,turn;
    explicit Assets(HINSTANCE inst) {
        ComPtr<IWICImagingFactory> f;
        check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(f.GetAddressOf())));
        right.load(f.Get(),inst,IDR_WALK_RIGHT,walk_frames);
        left.load(f.Get(),inst,IDR_WALK_LEFT,walk_frames);
        turn.load(f.Get(),inst,IDR_TURN,turn_frames);
    }
    const Atlas& at(Clip c) const noexcept {return c==Clip::right?right:c==Clip::left?left:turn;}
    int floor() const noexcept {return std::max({right.bottom,left.bottom,turn.bottom});}
};

struct Dib {
    HDC dc=nullptr;
    HBITMAP image=nullptr;
    HGDIOBJ previous=nullptr;
    void* bits=nullptr;
    Dib() {
        dc=CreateCompatibleDC(nullptr);
        if(!dc) throw std::runtime_error("Cannot create drawing surface");
        BITMAPINFO bi{};
        bi.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
        bi.bmiHeader.biWidth=frame_size;
        bi.bmiHeader.biHeight=-frame_size;
        bi.bmiHeader.biPlanes=1;
        bi.bmiHeader.biBitCount=32;
        bi.bmiHeader.biCompression=BI_RGB;
        image=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&bits,nullptr,0);
        if(!image||!bits){DeleteDC(dc);dc=nullptr;throw std::runtime_error("Cannot allocate drawing surface");}
        previous=SelectObject(dc,image);
        if(!previous||previous==HGDI_ERROR){DeleteObject(image);DeleteDC(dc);throw std::runtime_error("Cannot select drawing surface");}
    }
    ~Dib() {
        if(dc){if(previous)SelectObject(dc,previous);if(image)DeleteObject(image);DeleteDC(dc);}
    }
};

struct App {
    HINSTANCE inst;
    Assets assets;
    Dib dib;
    Patrol patrol;
    HWND hwnd=nullptr;
    HICON icon=nullptr;
    NOTIFYICONDATAW nid{};
    bool tray=false;
    bool escape_down=false;
    bool smoke=false;
    int result=0;
    int floor_y=0;
    UINT taskbar_restart=0;
    Clock::time_point last{},start{};
    double remainder=0.0;
    int drawn_frame=-1;
    Clip drawn_clip=Clip::right;
    explicit App(HINSTANCE i,bool test):inst(i),assets(i),smoke(test){}
    ~App(){remove_tray();if(icon)DestroyIcon(icon);}
    void bounds() noexcept {
        RECT work{};
        if(!SystemParametersInfoW(SPI_GETWORKAREA,0,&work,0)){
            work={0,0,GetSystemMetrics(SM_CXSCREEN),GetSystemMetrics(SM_CYSCREEN)};
        }
        const int minx=work.left+2;
        const int maxx=std::max(minx,static_cast<int>(work.right)-frame_size-2);
        patrol.reset(minx,maxx);
        floor_y=work.bottom-assets.floor()-3;
        drawn_frame=-1;
    }
    bool draw() noexcept {
        const Pose p=patrol.pose();
        if(p.frame!=drawn_frame||p.clip!=drawn_clip){
            assets.at(p.clip).copy(p.frame,dib.bits);
            drawn_frame=p.frame;drawn_clip=p.clip;
        }
        POINT pt{static_cast<LONG>(std::lround(p.x)),static_cast<LONG>(floor_y)};
        SIZE size{frame_size,frame_size};
        POINT src{0,0};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        return UpdateLayeredWindow(hwnd,nullptr,&pt,&size,dib.dc,&src,0,&blend,ULW_ALPHA)!=FALSE;
    }
    void add_tray() noexcept {
        if(smoke)return;
        if(!icon){
            icon=static_cast<HICON>(LoadImageW(inst,MAKEINTRESOURCEW(IDI_CAT),IMAGE_ICON,
                GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_DEFAULTCOLOR));
        }
        nid={};nid.cbSize=sizeof(nid);nid.hWnd=hwnd;nid.uID=1;
        nid.uFlags=NIF_MESSAGE|NIF_ICON|NIF_TIP;nid.uCallbackMessage=tray_msg;
        nid.hIcon=icon?icon:LoadIconW(nullptr,IDI_APPLICATION);
        lstrcpynW(nid.szTip,L"OMG Wizard Cat — Esc: выход",ARRAYSIZE(nid.szTip));
        tray=Shell_NotifyIconW(NIM_ADD,&nid)!=FALSE;
    }
    void remove_tray() noexcept {if(tray){Shell_NotifyIconW(NIM_DELETE,&nid);tray=false;}}
    void menu() noexcept {
        HMENU m=CreatePopupMenu();if(!m)return;
        AppendMenuW(m,MF_STRING,tray_exit,L"Закрыть кота");
        POINT pt{};GetCursorPos(&pt);SetForegroundWindow(hwnd);
        UINT command=TrackPopupMenu(m,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,hwnd,nullptr);
        DestroyMenu(m);PostMessageW(hwnd,WM_NULL,0,0);
        if(command==tray_exit)PostMessageW(hwnd,WM_CLOSE,0,0);
    }
    void tick() noexcept {
        const bool down=(GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0;
        if(!smoke&&down&&!escape_down){PostMessageW(hwnd,WM_CLOSE,0,0);return;}
        escape_down=down;
        auto now=Clock::now();
        if(smoke&&now-start>std::chrono::milliseconds(1800)){
            PostMessageW(hwnd,WM_CLOSE,0,0);return;
        }
        // Message pump sleeps between timer events. No busy loop and no global keyboard hooks.
        remainder+=std::clamp(std::chrono::duration<double>(now-last).count(),0.0,0.15)*fps;
        last=now;
        const int ticks=static_cast<int>(remainder);
        if(ticks>0){
            remainder-=ticks;
            for(int n=0;n<ticks;++n)patrol.advance();
            if(!draw()){result=3;PostMessageW(hwnd,WM_CLOSE,0,0);}
        }
    }
};

LRESULT CALLBACK WindowProc(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) noexcept {
    auto* a=reinterpret_cast<App*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
    if(msg==WM_NCCREATE){
        const auto* cs=reinterpret_cast<CREATESTRUCTW*>(lp);
        a=static_cast<App*>(cs->lpCreateParams);a->hwnd=hwnd;
        SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(a));
    }
    if(!a)return DefWindowProcW(hwnd,msg,wp,lp);
    if(msg==a->taskbar_restart){a->tray=false;a->add_tray();return 0;}
    switch(msg) {
    case WM_TIMER: if(wp==timer_id)a->tick();return 0;
    case WM_DISPLAYCHANGE:
    case WM_SETTINGCHANGE: a->bounds();if(!a->draw()){a->result=3;PostMessageW(hwnd,WM_CLOSE,0,0);}return 0;
    case WM_NCHITTEST:return HTTRANSPARENT;
    case WM_MOUSEACTIVATE:return MA_NOACTIVATE;
    case tray_msg:
        if(lp==WM_RBUTTONUP||lp==WM_CONTEXTMENU||lp==WM_LBUTTONUP)a->menu();
        return 0;
    case WM_CLOSE:DestroyWindow(hwnd);return 0;
    case WM_DESTROY:KillTimer(hwnd,timer_id);a->remove_tray();PostQuitMessage(a->result);return 0;
    default:return DefWindowProcW(hwnd,msg,wp,lp);
    }
}

int self_test(HINSTANCE inst){
    Assets a(inst);
    if(a.floor()<100||a.floor()>frame_size)return 2;
    Patrol p;p.reset(10,1100);
    const int steps=p.walk_ticks();
    for(int i=0;i<steps;i++){
        Pose f=p.pose();if(f.clip!=Clip::right||f.frame!=i%walk_frames||f.x<10||f.x>1100)return 2;
        p.advance();
    }
    for(int i=0;i<turn_frames;++i){Pose f=p.pose();if(f.clip!=Clip::turn||f.frame!=i)return 2;p.advance();}
    for(int i=0;i<steps;++i){Pose f=p.pose();if(f.clip!=Clip::left||f.x<10||f.x>1100)return 2;p.advance();}
    for(int i=0;i<turn_frames;++i){Pose f=p.pose();if(f.clip!=Clip::turn||f.frame!=turn_frames-1-i)return 2;p.advance();}
    return p.pose().clip==Clip::right?0:2;
}
}

int WINAPI wWinMain(HINSTANCE inst,HINSTANCE,LPWSTR cmd,int) {
    const std::wstring_view args(cmd?cmd:L"");
    const bool test=args==L"--self-test";
    const bool smoke=args==L"--smoke-test";
    HANDLE single=nullptr;
    if(!test&&!smoke){
        single=CreateMutexW(nullptr,FALSE,L"Local\\OMGWizardCatOnMyDesk");
        if(!single)return 1;
        if(GetLastError()==ERROR_ALREADY_EXISTS){CloseHandle(single);return 0;}
    }
    int result=0;
    try{
        // Fixed pixel sprite scale and virtual desktop coordinates, including high-DPI systems.
        SetProcessDPIAware();
        ComApartment com;
        if(test)result=self_test(inst);
        else{
            App a(inst,smoke);
            a.taskbar_restart=RegisterWindowMessageW(L"TaskbarCreated");
            WNDCLASSEXW wc{};wc.cbSize=sizeof(wc);wc.hInstance=inst;wc.lpfnWndProc=WindowProc;
            wc.lpszClassName=class_name;wc.hCursor=LoadCursorW(nullptr,IDC_ARROW);
            wc.hIcon=LoadIconW(inst,MAKEINTRESOURCEW(IDI_CAT));
            if(!RegisterClassExW(&wc))throw std::runtime_error("Window class registration failed");
            a.bounds();
            HWND hwnd=CreateWindowExW(WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_NOACTIVATE|WS_EX_TOOLWINDOW|WS_EX_TOPMOST,
                class_name,title,WS_POPUP,0,0,frame_size,frame_size,nullptr,nullptr,inst,&a);
            if(!hwnd)throw std::runtime_error("Overlay creation failed");
            if(!a.draw()){DestroyWindow(hwnd);throw std::runtime_error("Layered repaint failed");}
            ShowWindow(hwnd,SW_SHOWNOACTIVATE);
            a.add_tray();
            a.escape_down=(GetAsyncKeyState(VK_ESCAPE)&0x8000)!=0;
            a.start=a.last=Clock::now();
            if(!SetTimer(hwnd,timer_id,1000/fps,nullptr)){
                DestroyWindow(hwnd);throw std::runtime_error("Timer creation failed");
            }
            MSG msg{};BOOL ok=0;
            while((ok=GetMessageW(&msg,nullptr,0,0))>0){TranslateMessage(&msg);DispatchMessageW(&msg);}
            result=ok<0?1:static_cast<int>(msg.wParam);
        }
    } catch(...) {
        result=1;
        if(!test&&!smoke)MessageBoxW(nullptr,L"Не удалось запустить кота.",title,MB_OK|MB_ICONERROR);
    }
    if(single)CloseHandle(single);
    return result;
}
