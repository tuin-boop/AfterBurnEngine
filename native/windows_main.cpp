#define NOMINMAX
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>
#include <shellapi.h>
#include <uxtheme.h>
#include "td_scene.h"
#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

namespace {
td::Scene scene;
td::Options options;
td::Image plan;
std::filesystem::path directory,ini,grpPath;
HWND windowHandle,lightsCheck,visibilityCheck,focusCheck,intensitySlider,rangeSlider,viewCombo,tileCombo;
std::vector<HWND> optionControls;
std::vector<int> tileIds;
HFONT font,titleFont;
HBRUSH background,controlBackground;
bool optionsVisible=true;
int selectedTile=0;
constexpr int lightsId=101,visibilityId=102,viewId=103,tileId=104,resetId=105,saveId=106,exportId=107,focusId=108;

std::wstring widen(const std::string &text) { return std::wstring(text.begin(),text.end()); }
int setting(const wchar_t *key,int fallback,int low,int high) {
    return std::clamp(int(GetPrivateProfileIntW(L"Lighting",key,fallback,ini.c_str())),low,high);
}
void save() {
    auto write=[](const wchar_t *key,int value) {
        WritePrivateProfileStringW(L"Lighting",key,std::to_wstring(value).c_str(),ini.c_str());
    };
    write(L"TextureLights",options.textureLights);write(L"Occlusion",options.occlusion);
    write(L"Focus",options.focus);
    write(L"Intensity",options.intensity);write(L"Range",options.range);write(L"View",options.view);
    WritePrivateProfileStringW(L"Data",L"GRP",grpPath.c_str(),ini.c_str());
}
void refresh() {
    plan=td::renderPlan(scene,options,500);
    InvalidateRect(windowHandle,nullptr,FALSE);
}
void syncControls() {
    SendMessageW(lightsCheck,BM_SETCHECK,options.textureLights?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(visibilityCheck,BM_SETCHECK,options.occlusion?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(focusCheck,BM_SETCHECK,options.focus?BST_CHECKED:BST_UNCHECKED,0);
    SendMessageW(intensitySlider,TBM_SETPOS,TRUE,options.intensity);
    SendMessageW(rangeSlider,TBM_SETPOS,TRUE,options.range);
    SendMessageW(viewCombo,CB_SETCURSEL,options.view,0);
    for(HWND control:{visibilityCheck,intensitySlider,rangeSlider}) EnableWindow(control,options.textureLights);
}
void showOptions() {
    optionsVisible=!optionsVisible;
    for(HWND control:optionControls) ShowWindow(control,optionsVisible?SW_SHOW:SW_HIDE);
    InvalidateRect(windowHandle,nullptr,TRUE);
}
HWND control(const wchar_t *kind,const wchar_t *text,DWORD style,int x,int y,int w,int h,int id) {
    HWND result=CreateWindowExW(0,kind,text,WS_CHILD|WS_VISIBLE|style,x,y,w,h,windowHandle,
        reinterpret_cast<HMENU>(INT_PTR(id)),GetModuleHandleW(nullptr),nullptr);
    SendMessageW(result,WM_SETFONT,reinterpret_cast<WPARAM>(font),TRUE);
    if(std::wstring(kind)==L"BUTTON"&&(style&BS_TYPEMASK)==BS_AUTOCHECKBOX)
        SetWindowTheme(result,L"",L"");
    optionControls.push_back(result);return result;
}
void label(HDC dc,int x,int y,const std::wstring &text,COLORREF color=RGB(213,223,230),HFONT type=nullptr) {
    SetTextColor(dc,color);SelectObject(dc,type?type:font);
    TextOutW(dc,x,y,text.c_str(),int(text.size()));
}
void drawImage(HDC dc,const td::Image &im,int x,int y,int width,int height) {
    BITMAPINFO info={};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=im.width;info.bmiHeader.biHeight=-im.height;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    SetStretchBltMode(dc,COLORONCOLOR);
    StretchDIBits(dc,x,y,width,height,0,0,im.width,im.height,im.pixels.data(),&info,DIB_RGB_COLORS,SRCCOPY);
}
td::Image tileImage(int id,bool mask) {
    const auto &tile=scene.tiles.at(id);const auto &emission=scene.emissions.at(id);
    td::Image im;im.width=tile.width;im.height=tile.height;im.pixels.resize(tile.pixels.size());
    for(int y=0;y<tile.height;++y) for(int x=0;x<tile.width;++x) {
        const size_t source=size_t(x)*tile.height+y;const auto index=tile.pixels[source];
        const auto c=scene.palette[index];uint32_t color;
        if(mask) {const auto v=emission.mask[source];color=(uint32_t(v)<<16)|(uint32_t(v)<<8)|v;}
        else if(index==255) color=((x/8+y/8)&1)?0x38414b:0x202832;
        else color=(uint32_t(std::clamp(c.r*255,0.0,255.0))<<16)|
                   (uint32_t(std::clamp(c.g*255,0.0,255.0))<<8)|uint32_t(std::clamp(c.b*255,0.0,255.0));
        im.pixels[size_t(y)*tile.width+x]=color;
    }
    return im;
}
void paint(HDC dc) {
    RECT rect;GetClientRect(windowHandle,&rect);FillRect(dc,&rect,background);SetBkMode(dc,TRANSPARENT);
    label(dc,28,22,L"TUIN DUKE ENHANCED",RGB(244,186,70),titleFont);
    label(dc,28,58,L"Original engine development  /  Native lighting workbench",RGB(148,166,183));
    label(dc,28,rect.bottom-30,L"F4  Options     Space  Compare lighting     Esc  Hide options / Exit",RGB(148,166,183));
    const int mapX=optionsVisible?340:28;
    const int mapSize=std::max(100,std::min(int(rect.right)-mapX-32,int(rect.bottom)-330));
    label(dc,mapX,100,L"HOLLYWOOD HOLOCAUST  /  E1L1",RGB(238,242,246));
    label(dc,mapX,126,std::to_wstring(scene.sectors.size())+L" sectors    "+
        std::to_wstring(scene.emitters.size())+L" texture emitters    "+
        (options.view?L"Texture illumination":L"Classic ambient comparison"),RGB(148,166,183));
    drawImage(dc,plan,mapX,156,mapSize,mapSize);
    label(dc,mapX,164+mapSize,L"Plan view: interior light sample, fixture markers, and original map geometry",RGB(148,166,183));
    if(optionsVisible) {
        label(dc,28,102,L"LIGHTING OPTIONS",RGB(238,242,246));
        label(dc,28,222,L"Intensity  "+std::to_wstring(options.intensity)+L"%");
        label(dc,28,302,L"Light range  "+std::to_wstring(options.range)+L"%");
        label(dc,28,382,L"Comparison view");
        label(dc,28,476,L"Inspect an original texture");
        label(dc,28,550,L"Texture lights illuminate nearby surfaces.",RGB(148,166,183));
        label(dc,28,574,L"Occlusion checks solid walls and portals.",RGB(148,166,183));
    }
    if(!tileIds.empty()) {
        const int id=tileIds[size_t(selectedTile)];const int baseY=200+mapSize;
        const auto &tile=scene.tiles.at(id);const auto &emission=scene.emissions.at(id);
        const auto original=tileImage(id,false),mask=tileImage(id,true);
        const double scale=std::min(120.0/tile.width,72.0/tile.height);
        const int w=std::max(1,int(tile.width*scale)),h=std::max(1,int(tile.height*scale));
        drawImage(dc,original,mapX,baseY,w,h);drawImage(dc,mask,mapX+144,baseY,w,h);
        label(dc,mapX+300,baseY,L"Tile "+std::to_wstring(id)+L"  "+widen(scene.rules.at(id).name));
        label(dc,mapX+300,baseY+24,L"Emission coverage: "+std::to_wstring(int(emission.coverage*100))+L"%",RGB(148,166,183));
        label(dc,mapX,baseY+76,L"Original pixels              Emission mask",RGB(148,166,183));
    }
}
LRESULT CALLBACK procedure(HWND hwnd,UINT message,WPARAM wp,LPARAM lp) {
    switch(message) {
    case WM_CREATE: {
        windowHandle=hwnd;
        font=CreateFontW(-17,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        titleFont=CreateFontW(-26,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,CLEARTYPE_QUALITY,0,L"Segoe UI");
        background=CreateSolidBrush(RGB(16,20,27));controlBackground=CreateSolidBrush(RGB(29,37,48));
        lightsCheck=control(L"BUTTON",L"Texture light sources",BS_AUTOCHECKBOX|WS_TABSTOP,28,143,280,28,lightsId);
        visibilityCheck=control(L"BUTTON",L"Walls block light",BS_AUTOCHECKBOX|WS_TABSTOP,28,181,280,28,visibilityId);
        intensitySlider=control(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,22,251,280,36,201);
        SendMessageW(intensitySlider,TBM_SETRANGE,TRUE,MAKELONG(0,200));
        SendMessageW(intensitySlider,TBM_SETTICFREQ,25,0);
        rangeSlider=control(TRACKBAR_CLASSW,L"",TBS_AUTOTICKS|WS_TABSTOP,22,331,280,36,202);
        SendMessageW(rangeSlider,TBM_SETRANGE,TRUE,MAKELONG(25,200));
        SendMessageW(rangeSlider,TBM_SETTICFREQ,25,0);
        viewCombo=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,28,413,272,100,viewId);
        for(const auto *name:{L"Classic ambient",L"Texture illumination"}) SendMessageW(viewCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(name));
        focusCheck=control(L"BUTTON",L"Frame light sources",BS_AUTOCHECKBOX|WS_TABSTOP,28,445,280,28,focusId);
        tileCombo=control(L"COMBOBOX",L"",CBS_DROPDOWNLIST|WS_TABSTOP|WS_VSCROLL,28,507,272,220,tileId);
        for(const auto &[id,tile]:scene.tiles) {
            (void)tile;tileIds.push_back(id);
            const auto title=std::to_wstring(id)+L"  "+widen(scene.rules.at(id).name);
            SendMessageW(tileCombo,CB_ADDSTRING,0,reinterpret_cast<LPARAM>(title.c_str()));
        }
        SendMessageW(tileCombo,CB_SETCURSEL,0,0);
        control(L"BUTTON",L"Reset",BS_PUSHBUTTON|WS_TABSTOP,28,619,78,32,resetId);
        control(L"BUTTON",L"Save options",BS_PUSHBUTTON|WS_TABSTOP,115,619,127,32,saveId);
        control(L"BUTTON",L"Export light map",BS_PUSHBUTTON|WS_TABSTOP,28,665,214,32,exportId);
        syncControls();return 0;
    }
    case WM_PAINT: {PAINTSTRUCT ps;HDC dc=BeginPaint(hwnd,&ps);paint(dc);EndPaint(hwnd,&ps);return 0;}
    case WM_ERASEBKGND:return 1;
    case WM_SIZE:InvalidateRect(hwnd,nullptr,TRUE);return 0;
    case WM_GETMINMAXINFO: {
        auto *limits=reinterpret_cast<MINMAXINFO*>(lp);limits->ptMinTrackSize={1160,860};return 0;
    }
    case WM_CTLCOLORBTN: case WM_CTLCOLORSTATIC: {
        HDC dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(213,223,230));SetBkColor(dc,RGB(16,20,27));
        return reinterpret_cast<LRESULT>(background);
    }
    case WM_CTLCOLOREDIT:case WM_CTLCOLORLISTBOX: {
        HDC dc=reinterpret_cast<HDC>(wp);SetTextColor(dc,RGB(238,242,246));SetBkColor(dc,RGB(29,37,48));
        return reinterpret_cast<LRESULT>(controlBackground);
    }
    case WM_HSCROLL:
        options.intensity=int(SendMessageW(intensitySlider,TBM_GETPOS,0,0));
        options.range=int(SendMessageW(rangeSlider,TBM_GETPOS,0,0));
        InvalidateRect(hwnd,nullptr,FALSE);
        if(LOWORD(wp)!=TB_THUMBTRACK) refresh();
        return 0;
    case WM_COMMAND:
        if(LOWORD(wp)==lightsId||LOWORD(wp)==visibilityId||LOWORD(wp)==focusId) {
            options.textureLights=SendMessageW(lightsCheck,BM_GETCHECK,0,0)==BST_CHECKED;
            options.occlusion=SendMessageW(visibilityCheck,BM_GETCHECK,0,0)==BST_CHECKED;
            options.focus=SendMessageW(focusCheck,BM_GETCHECK,0,0)==BST_CHECKED;
            syncControls();refresh();return 0;
        }
        if(LOWORD(wp)==viewId&&HIWORD(wp)==CBN_SELCHANGE) {
            options.view=int(SendMessageW(viewCombo,CB_GETCURSEL,0,0));refresh();return 0;
        }
        if(LOWORD(wp)==tileId&&HIWORD(wp)==CBN_SELCHANGE) {
            selectedTile=int(SendMessageW(tileCombo,CB_GETCURSEL,0,0));InvalidateRect(hwnd,nullptr,FALSE);return 0;
        }
        if(LOWORD(wp)==resetId) {options={};syncControls();refresh();return 0;}
        if(LOWORD(wp)==saveId) {save();MessageBoxW(hwnd,L"Lighting options saved.",L"TuinDukeEnhanced",MB_OK);return 0;}
        if(LOWORD(wp)==exportId) {
            try {td::writeBmp(plan,directory/L"lighting-preview.bmp");td::writeReport(scene,directory/L"texture-emitters.csv");
                MessageBoxW(hwnd,L"Saved lighting-preview.bmp and texture-emitters.csv beside this program.",L"Exported",MB_OK);
            } catch(const std::exception &error) { MessageBoxW(hwnd,widen(error.what()).c_str(),L"Export failed",MB_ICONERROR); }
            return 0;
        }
        break;
    case WM_CLOSE:save();DestroyWindow(hwnd);return 0;
    case WM_DESTROY:DeleteObject(font);DeleteObject(titleFont);DeleteObject(background);DeleteObject(controlBackground);PostQuitMessage(0);return 0;
    }
    return DefWindowProcW(hwnd,message,wp,lp);
}
}

int WINAPI wWinMain(HINSTANCE instance,HINSTANCE,LPWSTR,int show) {
    SetProcessDPIAware();
    wchar_t exe[32768];GetModuleFileNameW(nullptr,exe,32768);directory=std::filesystem::path(exe).parent_path();ini=directory/L"TuinDukeEnhanced.ini";
    int count=0;LPWSTR *args=CommandLineToArgvW(GetCommandLineW(),&count);
    bool smoke=false;
    for(int i=1;i<count;++i) {
        if(std::wstring(args[i])==L"--grp"&&i+1<count) grpPath=args[++i];
        else if(std::wstring(args[i])==L"--smoke") smoke=true;
    }
    LocalFree(args);
    if(grpPath.empty()) {wchar_t saved[32768];GetPrivateProfileStringW(L"Data",L"GRP",L"",saved,32768,ini.c_str());grpPath=saved;}
    if(grpPath.empty()&&!smoke) {
        wchar_t chosen[32768]={};OPENFILENAMEW dialog={};dialog.lStructSize=sizeof dialog;
        dialog.lpstrFilter=L"Duke Nukem 3D data\0*.grp\0";dialog.lpstrFile=chosen;dialog.nMaxFile=32768;
        dialog.lpstrTitle=L"Select your Duke Nukem 3D GRP";dialog.Flags=OFN_FILEMUSTEXIST|OFN_NOCHANGEDIR;
        if(!GetOpenFileNameW(&dialog)) return 0;grpPath=chosen;
    }
    try {
        scene.load(grpPath,directory/L"texture-lights.csv");
        if(smoke) {
            const auto output=td::renderPlan(scene,options,640);
            td::writeBmp(output,directory/L"lighting-preview.bmp");td::writeReport(scene,directory/L"texture-emitters.csv");
            std::ofstream status(directory/L"smoke-result.txt");status<<"PASS: loaded original GRP and E1L1; "<<scene.emitters.size()<<" emitters; native x64.\n";
            return scene.emitters.empty()?2:0;
        }
        options.textureLights=setting(L"TextureLights",1,0,1)!=0;options.occlusion=setting(L"Occlusion",1,0,1)!=0;
        options.focus=setting(L"Focus",1,0,1)!=0;
        options.intensity=setting(L"Intensity",100,0,200);options.range=setting(L"Range",100,25,200);options.view=setting(L"View",1,0,1);
        plan=td::renderPlan(scene,options,500);
        INITCOMMONCONTROLSEX init={sizeof init,ICC_BAR_CLASSES};InitCommonControlsEx(&init);
        WNDCLASSW type={};type.lpfnWndProc=procedure;type.hInstance=instance;type.lpszClassName=L"TuinDukeLighting";
        type.hCursor=LoadCursorW(nullptr,IDC_ARROW);RegisterClassW(&type);
        HWND hwnd=CreateWindowExW(0,type.lpszClassName,L"TuinDukeEnhanced - Lighting Workbench",WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT,CW_USEDEFAULT,1280,920,nullptr,nullptr,instance,nullptr);
        if(!hwnd) throw std::runtime_error("Cannot create Windows window");
        ShowWindow(hwnd,show);MSG message;
        while(GetMessageW(&message,nullptr,0,0)>0) {
            if(message.message==WM_KEYDOWN) {
                if(message.wParam==VK_F4) {showOptions();continue;}
                if(message.wParam==VK_ESCAPE) {if(optionsVisible) showOptions();else SendMessageW(hwnd,WM_CLOSE,0,0);continue;}
                if(message.wParam==VK_SPACE&&message.hwnd!=lightsCheck&&message.hwnd!=visibilityCheck&&
                   message.hwnd!=viewCombo&&message.hwnd!=tileCombo) {
                    options.view=1-options.view;syncControls();refresh();continue;
                }
            }
            if(!IsDialogMessageW(hwnd,&message)) {TranslateMessage(&message);DispatchMessageW(&message);}
        }
        return int(message.wParam);
    } catch(const std::exception &error) {
        if(smoke) {std::ofstream status(directory/L"smoke-result.txt");status<<"FAIL: "<<error.what()<<'\n';}
        else MessageBoxW(nullptr,widen(error.what()).c_str(),L"TuinDukeEnhanced",MB_ICONERROR);
        return 1;
    }
}
